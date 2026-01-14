#pragma once
#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <variant>

#include "src/not_running_state.hpp"
#include "src/running_state.hpp"
#include "src/state_base.hpp"
#include "src/utility.hpp"
#include "stella/runtime.h"

// using gc_extended_variant = std::variant<std::monostate, NotRunningGC, RunningGC>;

// inline std::pair<void*, gc_extended_variant> step_gc(NotRunningGC& not_running, size_t size_in_bytes, const std::vector<void**>& roots)
// {
//     uintptr_t aligned_addr = get_aligned_address_up(not_running.end_);
//     void* res              = reinterpret_cast<void*>(aligned_addr);
//     uintptr_t new_end      = aligned_addr + size_in_bytes;

//     if (new_end >= not_running.limit_) {
//         RunningGC new_state = RunningGC(not_running.to_space_bgn, not_running.to_space_end, not_running.from_space_bgn, not_running.from_space_end);
//         new_state.forward_roots(roots);

//         uintptr_t new_aligned_addr = get_aligned_address_up(new_state.limit - (size_in_bytes + alignof(stella_object) - 1));
//         if (new_aligned_addr < new_state.next) {
//             throw std::runtime_error("Out of memory");
//         }

//         new_state.limit = new_aligned_addr;

//         return std::make_pair(reinterpret_cast<void*>(new_aligned_addr), new_state);
//     } else {
//         not_running.end_ = new_end;
//         return std::make_pair(res, std::monostate{});
//     }
// }

// inline std::pair<void*, gc_extended_variant> step_gc(RunningGC& g, size_t size_in_bytes, const std::vector<void**>& roots)
// {
//     stella_object* res = reinterpret_cast<stella_object*>(g.scan);
//     uintptr_t new_scan    = reinterpret_cast<uintptr_t>(g.forward(res));
//     g.scan =
//         new_scan + sizeof(stella_object) + sizeof(void*) * STELLA_OBJECT_HEADER_FIELD_COUNT(reinterpret_cast<stella_object*>(g.forward(res))->object_header);
//     if (g.scan == g.next) {
//         NotRunningGC new_state       = NotRunningGC(g.from_space_bgn, g.from_space_end, g.to_space_bgn, g.to_space_end, g.scan, g.limit);
//         auto [result, new_new_state] = step_gc(new_state, size_in_bytes, roots);
//         if (std::holds_alternative<std::monostate>(new_new_state)) {
//             return std::make_pair(result, new_state);
//         } else {
//             return std::make_pair(result, new_new_state);
//         }
//     }

//     uintptr_t aligned_addr = get_aligned_address_up(g.limit);
//     if (aligned_addr < g.next) {
//         throw std::runtime_error("Out of memory");
//     }

//     g.limit = aligned_addr;

//     return std::make_pair(reinterpret_cast<void*>(aligned_addr), std::monostate{});
// }

template <size_t AllocSize>
struct Memory {
    Memory()
        : m1_()
        , m2_()
        , is_running_(false)
        , not_running_(
              reinterpret_cast<uintptr_t>(m1_.begin()),
              reinterpret_cast<uintptr_t>(m1_.end()),
              reinterpret_cast<uintptr_t>(m2_.begin()),
              reinterpret_cast<uintptr_t>(m2_.end()),
              reinterpret_cast<uintptr_t>(m2_.begin()),
              reinterpret_cast<uintptr_t>(m2_.end()))
        , running_(-1, -1, -1, -1)
        , roots_{}
    {
    }

    void add_root(void** object)
    {
        roots_.push_back(object);
    }

    void pop_root(void** object)
    {
        if (roots_.empty()) {
            std::cerr << "Attempt to delete root while there is no roots.";
        } else {
            if (*roots_.back() != *object) {
                std::cerr << "Attempt to delete a root that not match from top of stack, top of stack '" << *roots_.back() << "', deleting: '" << *object
                          << "'";
            }
            roots_.pop_back();
        }
    }

    void* try_alloc_when_not_running(size_t size_in_bytes)
    {
        assert(!is_running_);
        uintptr_t new_end = not_running_.end_ + size_in_bytes;
        if (new_end > not_running_.limit_) {
            return nullptr;
        } else {
            void* result      = reinterpret_cast<void*>(not_running_.end_);
            not_running_.end_ = new_end;
            return result;
        }
    }

    void* try_alloc_when_running(size_t size_in_bytes)
    {
        uintptr_t new_limit = running_.limit - size_in_bytes;
        if (new_limit < running_.next) {
            throw std::runtime_error("Out of memory while running GC");
        }
        running_.limit = new_limit;

        // forward one object;
        assert(running_.scan < running_.next);
        stella_object* target = reinterpret_cast<stella_object*>(running_.scan);
        size_t field_cnt = STELLA_OBJECT_HEADER_FIELD_COUNT(target->object_header);
        running_.scan         = running_.scan + sizeof(stella_object) + sizeof(void*) * field_cnt;

        for (std::size_t field_idx = 0; field_idx < field_cnt; field_idx++) {
            target->object_fields[field_idx] = running_.forward(target->object_fields[field_idx]);
        }

        if (running_.scan == running_.next) {
            total_cycles += 1;
            std::cerr << "GC is stopped, return to normal state" << std::endl;
            is_running_ = false;
            not_running_ =
                NotRunningGC(running_.from_space_bgn, running_.from_space_end, running_.to_space_bgn, running_.to_space_end, running_.next, running_.limit);
            running_ = RunningGC(-1, -1, -1, -1);
        }

        return reinterpret_cast<void*>(new_limit);
    }

    void* gc_alloc(size_t size_in_bytes)
    {
        if (!is_running_) {
            void* result = try_alloc_when_not_running(size_in_bytes);
            if (result != nullptr) {
                objects_allocated += 1;
                bytes_allocated += size_in_bytes;
                return result;
            } else {
                std::cerr << "GC is started" << std::endl;
                running_     = RunningGC(not_running_.to_space_bgn, not_running_.to_space_end, not_running_.from_space_bgn, not_running_.from_space_end);
                not_running_ = NotRunningGC(-1, -1, -1, -1, -1, -1);
                is_running_  = true;

                // forwarding roots
                for (void** root : roots_) {
                    if (running_.points_from_space(*root) || running_.points_to_space(*root)) {
                        void* new_root = running_.forward(*root);
                        *root          = new_root;
                    }
                }

                objects_allocated += 1;
                bytes_allocated += size_in_bytes;
                return try_alloc_when_running(size_in_bytes);
            } 
        } else {
            objects_allocated += 1;
            bytes_allocated += size_in_bytes;
            return try_alloc_when_running(size_in_bytes);
        }
    }

    void read_barrier(void* object, int field_index)
    {
        reads += 1;
        if (!is_running_) {
            return;
        }
        reads_barriers += 1;
        void*& field_data = static_cast<stella_object*>(object)->object_fields[field_index];
        if (!running_.points_from_space(field_data)) {
            return;
        }

        field_data = running_.forward(field_data);
    }

    void write_barrier(void *object, int field_index, void *contents) {
        writes += 1;
    }

    void clear()
    {
        m1_.fill(std::byte{0});
        m1_.fill(std::byte{0});
        is_running_  = false;
        not_running_ = NotRunningGC(
            reinterpret_cast<uintptr_t>(m1_.begin()),
            reinterpret_cast<uintptr_t>(m1_.end()),
            reinterpret_cast<uintptr_t>(m2_.begin()),
            reinterpret_cast<uintptr_t>(m2_.end()),
            reinterpret_cast<uintptr_t>(m2_.begin()),
            reinterpret_cast<uintptr_t>(m2_.end()));
        running_ = RunningGC(-1, -1, -1, -1);
        roots_.clear();
    }

    std::array<std::byte, AllocSize> m1_;
    std::array<std::byte, AllocSize> m2_;
    bool is_running_;
    NotRunningGC not_running_;
    RunningGC running_;
    std::vector<void**> roots_;

    // GC stats
    size_t objects_allocated;
    size_t bytes_allocated;
    size_t reads_barriers;
    size_t reads;
    size_t writes;
    size_t total_cycles;
};