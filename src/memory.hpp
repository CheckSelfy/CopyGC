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

using gc_extended_variant = std::variant<std::monostate, NotRunningGC, RunningGC>;

inline std::pair<void*, gc_extended_variant> step_gc(NotRunningGC& not_running, size_t size_in_bytes, const std::vector<void**>& roots)
{
    uintptr_t aligned_addr = get_aligned_address(not_running.end_);
    void* res              = reinterpret_cast<void*>(aligned_addr);
    uintptr_t new_end      = aligned_addr + size_in_bytes;

    if (new_end >= not_running.limit_) {
        RunningGC new_state = RunningGC(not_running.to_space_bgn, not_running.to_space_end, not_running.from_space_bgn, not_running.from_space_end);
        new_state.forward_roots(roots);

        uintptr_t new_aligned_addr = get_aligned_address(new_state.limit - size_in_bytes - alignof(stella_object) + 1);
        if (new_aligned_addr < new_state.next) {
            throw std::runtime_error("Out of memory");
        }

        new_state.limit = new_aligned_addr;

        return std::make_pair(reinterpret_cast<void*>(new_aligned_addr), new_state);
    } else {
        not_running.end_ = new_end;
        return std::make_pair(res, std::monostate{});
    }
}

inline std::pair<void*, gc_extended_variant> step_gc(RunningGC& g, size_t size_in_bytes, const std::vector<void**>& roots)
{
    stella_object* object = reinterpret_cast<stella_object*>(g.scan);
    uintptr_t new_scan    = reinterpret_cast<uintptr_t>(g.forward(object));
    g.scan                = new_scan + sizeof(stella_object) + sizeof(void*) * STELLA_OBJECT_HEADER_FIELD_COUNT(reinterpret_cast<stella_object*>(g.forward(object))->object_header);
    if (g.scan == g.next) {
        NotRunningGC new_state       = NotRunningGC(g.from_space_bgn, g.from_space_end, g.to_space_bgn, g.to_space_end, g.scan, g.limit);
        auto [result, new_new_state] = step_gc(new_state, size_in_bytes, roots);
        if (std::holds_alternative<std::monostate>(new_new_state)) {
            return std::make_pair(result, new_state);
        } else {
            return std::make_pair(result, new_new_state);
        }
    }

    uintptr_t aligned_addr = get_aligned_address(g.limit);
    if (aligned_addr < g.next) {
        throw std::runtime_error("Out of memory");
    }

    g.limit = aligned_addr;

    return std::make_pair(reinterpret_cast<void*>(aligned_addr), std::monostate{});
}

template <size_t AllocSize>
struct Memory {
    Memory()
        : m1_()
        , m2_()
        , gc_state_(NotRunningGC(
              reinterpret_cast<uintptr_t>(m1_.begin()),
              reinterpret_cast<uintptr_t>(m1_.end()),
              reinterpret_cast<uintptr_t>(m2_.begin()),
              reinterpret_cast<uintptr_t>(m2_.end()),
              reinterpret_cast<uintptr_t>(m2_.begin()),
              reinterpret_cast<uintptr_t>(m2_.end())))
    {
    }

    void add_root(void** object)
    {
        auto it = std::find(roots_.begin(), roots_.end(), object);
        if (it == roots_.end()) {
            bool in_to_space = false;
            if (std::holds_alternative<NotRunningGC>(gc_state_)) {
                auto& not_running = std::get<NotRunningGC>(gc_state_);
                in_to_space = not_running.points_to_space(*object);
            } else {
                auto& running = std::get<RunningGC>(gc_state_);
                in_to_space = running.points_to_space(*object);
            }
            if (!in_to_space) {
                return;
            }
            roots_.push_back(object);
        }
    }

    void pop_root(void** object)
    {
        auto it = std::find(roots_.begin(), roots_.end(), object);
        if (it != roots_.end()) {
            roots_.erase(it);
        }
    }

    void assert_all_roots_in_to_space() {
        for (void** root: roots_) {
            if (std::holds_alternative<NotRunningGC>(gc_state_)) {
                auto& gc = std::get<NotRunningGC>(gc_state_);
                assert(!gc.points_from_space(*root) && !gc.points_to_space(*root) || gc.points_to_space(*root));
            } else {
                auto& gc = std::get<RunningGC>(gc_state_);
                assert(!gc.points_from_space(*root) && !gc.points_to_space(*root) || gc.points_to_space(*root));
            }
        }
    }

    void* gc_alloc(size_t size_in_bytes)
    {
        if (std::holds_alternative<NotRunningGC>(gc_state_)) {
            auto& not_running = std::get<NotRunningGC>(gc_state_);
            auto [res, new_state] = step_gc(not_running, size_in_bytes, roots_);
            std::visit(
                overloaded(
                    [this](NotRunningGC& x) { gc_state_.emplace<NotRunningGC>(x); },
                    [this](RunningGC& x) { gc_state_.emplace<RunningGC>(x); },
                    [this](std::monostate& _) {}),
                new_state);
            assert_all_roots_in_to_space();
            return res;
        } else {
            auto& running = std::get<RunningGC>(gc_state_);
            auto [res, new_state] = step_gc(running, size_in_bytes, roots_);
            std::visit(
                overloaded(
                    [this](NotRunningGC& x) { gc_state_.emplace<NotRunningGC>(x); },
                    [this](RunningGC& x) { gc_state_.emplace<RunningGC>(x); },
                    [this](std::monostate& _) {}),
                new_state);
            assert_all_roots_in_to_space();
            return res;
        }
    }

    void read_barrier(void* object, int field_index)
    {
        void*& field_data = static_cast<stella_object*>(object)->object_fields[field_index];
        std::visit(
            overloaded{
                [&field_data](NotRunningGC& gc) {
                    if (!gc.points_from_space(field_data) && !gc.points_to_space(field_data)) {
                        return; // not our pointer
                    }
                    if (gc.points_from_space(field_data)) {
                        throw std::runtime_error("I expected that no dangling references are here WHEN NOT RUNNING?");
                    }
                },
                [&field_data, field_index, object](RunningGC& gc) {
                    if (!gc.points_from_space(field_data) && !gc.points_to_space(field_data)) {
                        return; // not our pointer
                    }
                    if (gc.points_from_space(field_data)) {
                        field_data = gc.forward(field_data);
                    }
                },
            },
            gc_state_);
    }

    void clear() {
        m1_.fill(std::byte{0});
        m1_.fill(std::byte{0});
        gc_state_.emplace<NotRunningGC>(
              reinterpret_cast<uintptr_t>(m1_.begin()),
              reinterpret_cast<uintptr_t>(m1_.end()),
              reinterpret_cast<uintptr_t>(m2_.begin()),
              reinterpret_cast<uintptr_t>(m2_.end()),
              reinterpret_cast<uintptr_t>(m2_.begin()),
              reinterpret_cast<uintptr_t>(m2_.end()));
        roots_.clear();
    }

    std::array<std::byte, AllocSize> m1_;
    std::array<std::byte, AllocSize> m2_;
    std::variant<NotRunningGC, RunningGC> gc_state_;
    std::vector<void**> roots_;
};