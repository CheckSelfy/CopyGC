#pragma once

#include "src/state_base.hpp"
#include "src/utility.hpp"
#include <cstdint>

struct NotRunningGC : StateBase {
    NotRunningGC(uintptr_t from_space_bgn, uintptr_t from_space_end, uintptr_t to_space_bgn, uintptr_t to_space_end, uintptr_t end, uintptr_t limit)
      : StateBase(from_space_bgn, from_space_end, to_space_bgn, to_space_end), 
      end_(reinterpret_cast<uintptr_t>(end)),
      limit_(reinterpret_cast<uintptr_t>(limit))
    {}

    // NotRunningGC(const NotRunningGC& other);

    void* step_gc(size_t size_in_bytes, const std::vector<void**>& roots);

    NotRunningGC& operator=(const NotRunningGC& other);

    std::uintptr_t end_;
    std::uintptr_t limit_;
};