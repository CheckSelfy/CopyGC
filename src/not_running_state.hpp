#pragma once

#include "src/state_base.hpp"
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

struct NotRunningGC : StateBase {
    NotRunningGC(uintptr_t from_space_bgn, uintptr_t from_space_end, uintptr_t to_space_bgn, uintptr_t to_space_end, uintptr_t end, uintptr_t limit)
        : StateBase(from_space_bgn, from_space_end, to_space_bgn, to_space_end)
        , end_(end)
        , limit_(limit)
    {
        assert(to_space_bgn <= end_);
        assert(end_ <= limit_);
        assert(limit_ <= to_space_end);
    }

    NotRunningGC(const NotRunningGC& other)
        : StateBase(static_cast<const StateBase&>(other))
        , end_(other.end_)
        , limit_(other.limit_)
    {
    }

    NotRunningGC& operator=(const NotRunningGC& other)
    {
        static_cast<StateBase&>(*this) = static_cast<const StateBase&>(other);
        end_                           = other.end_;
        limit_                         = other.limit_;

        return *this;
    }


    std::uintptr_t end_;
    std::uintptr_t limit_;
};