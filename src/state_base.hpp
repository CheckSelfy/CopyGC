#pragma once
#include <cstdint>

struct StateBase {
    StateBase(uintptr_t from_space_bgn, uintptr_t from_space_end, uintptr_t to_space_bgn, uintptr_t to_space_end)
        : from_space_bgn(from_space_bgn)
        , from_space_end(from_space_end)
        , to_space_bgn(to_space_bgn)
        , to_space_end(to_space_end)
    {
    }

    StateBase(const StateBase& other)
        : from_space_bgn(other.from_space_bgn)
        , from_space_end(other.from_space_end)
        , to_space_bgn(other.to_space_bgn)
        , to_space_end(other.to_space_end)
    {
    }

    StateBase& operator=(const StateBase& other)
    {
        from_space_bgn = other.from_space_bgn;
        from_space_end = other.from_space_end;
        to_space_bgn   = other.to_space_bgn;
        to_space_end   = other.to_space_end;
        return *this;
    }

    bool points_from_space(void* ptr)
    {
        return from_space_bgn <= reinterpret_cast<uintptr_t>(ptr) && reinterpret_cast<uintptr_t>(ptr) < from_space_end;
    }

    bool points_to_space(void* ptr)
    {
        return to_space_bgn <= reinterpret_cast<uintptr_t>(ptr) && reinterpret_cast<uintptr_t>(ptr) < to_space_end;
    }

    std::uintptr_t from_space_bgn;
    std::uintptr_t from_space_end;
    std::uintptr_t to_space_bgn;
    std::uintptr_t to_space_end;
};