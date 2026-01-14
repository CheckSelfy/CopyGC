#pragma once

#include "src/state_base.hpp"
#include "stella/runtime.h"
#include <cassert>
#include <cstdint>
#include <stdexcept>
struct RunningGC : StateBase {
public:
    RunningGC(uintptr_t from_space_bgn, uintptr_t from_space_end, uintptr_t to_space_bgn, uintptr_t to_space_end)
        : StateBase(from_space_bgn, from_space_end, to_space_bgn, to_space_end)
        , scan(reinterpret_cast<uintptr_t>(to_space_bgn))
        , next(reinterpret_cast<uintptr_t>(to_space_bgn))
        , limit(reinterpret_cast<uintptr_t>(to_space_end))
    {
    }

    RunningGC(const RunningGC& other)
        : StateBase(static_cast<const StateBase&>(other))
        , scan(other.scan)
        , next(other.next)
        , limit(other.limit)
    {
    }

    void* forward(void* ptr)
    {
        if (points_from_space(ptr)) {
            stella_object* src = static_cast<stella_object*>(ptr);
            size_t fields_cnt  = STELLA_OBJECT_HEADER_FIELD_COUNT(src->object_header);
            assert(fields_cnt > 0);

            if (points_to_space(src->object_fields[0])) {
                return src->object_fields[0];
            }

            uintptr_t new_next = next + sizeof(stella_object) + sizeof(void*) * fields_cnt;
            if (new_next > limit) {
                throw std::runtime_error("OOM while forwarding");
            }
            stella_object* dst = reinterpret_cast<stella_object*>(next);
            dst->object_header = src->object_header;
            for (std::size_t field_idx = 0; field_idx < fields_cnt; field_idx++) {
                dst->object_fields[field_idx] = src->object_fields[field_idx];
            }
            src->object_fields[0] = dst;
            next                  = new_next;
            return src->object_fields[0];
        }
        return ptr;
    }

public:
    std::uintptr_t scan;
    std::uintptr_t next;
    std::uintptr_t limit;
};
