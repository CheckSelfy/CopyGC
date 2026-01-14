#include "running_state.hpp"
#include "src/not_running_state.hpp"
#include "src/utility.hpp"
#include "stella/runtime.h"
#include <stdexcept>

void RunningGC::forward_roots(const std::vector<void**>& roots)
{
    for (void** root : roots) {
        if (points_from_space(*root) || points_to_space(*root)) {
            void* new_root = forward(*root);
            *root = new_root;
        }
    }
}
[[nodiscard]] void* RunningGC::forward(void* root)
{
    if (points_from_space(root)) {
        stella_object* src = static_cast<stella_object*>(root);
        size_t fields_cnt         = STELLA_OBJECT_HEADER_FIELD_COUNT(src->object_header);
        assert(fields_cnt > 0);

        if (points_to_space(src->object_fields[0])) {
            return src->object_fields[0];
        }

        uintptr_t new_next = next + sizeof(stella_object*) + sizeof(void*) * fields_cnt;
        if (new_next > limit) {
            throw std::runtime_error("OOM while forwarding");
        }
        stella_object* dst = reinterpret_cast<stella_object*>(next);
        dst->object_header = src->object_header;
        for (std::size_t field_idx = 0; field_idx < fields_cnt; field_idx++) {
            dst->object_fields[field_idx] = src->object_fields[field_idx];
        }
        src->object_fields[0] = dst;
        next = new_next;
        return src->object_fields[0];
    }
    return root;
}
