#pragma once
#include <algorithm>
#include <cstddef>
#include <stdexcept>

#include "src/not_running_state.hpp"
#include "src/running_state.hpp"
#include "src/utility.hpp"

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
            reinterpret_cast<uintptr_t>(m2_.end())
        ))
    {
    }

    void add_root(void** object)
    {
        auto it = std::find(roots_.begin(), roots_.end(), object);
        if (it == roots_.end()) {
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

    void* gc_alloc(size_t size_in_bytes) {
        return std::visit(overloaded([size_in_bytes, this](auto& gc_state) {return gc_state.step_gc(size_in_bytes, roots_);}), gc_state_);
    }

    void read_barrier(void* object, int field_index)
    {
        void* field_data = static_cast<stella_object*>(object)->object_fields[field_index];
        std::visit(
            overloaded{
                [field_data](NotRunningGC& gc) {
                    if (gc.points_from_space(field_data)) {
                        throw std::runtime_error("I expected that no dangling references are here WHEN NOT RUNNING?");
                    }
                },
                [field_data](RunningGC& gc) {
                    if (gc.points_from_space(field_data)) {
                        gc.forward(field_data);
                    }
                },
            },
            gc_state_);
    }


    std::array<std::byte, AllocSize> m1_;
    std::array<std::byte, AllocSize> m2_;
    std::variant<NotRunningGC, RunningGC> gc_state_;
    std::vector<void**> roots_;
};
