#include "running_state.hpp"
#include "src/not_running_state.hpp"
#include "src/utility.hpp"
#include <stdexcept>

void RunningGC::forward_roots(const std::vector<void**>& roots)
{
    for (void** root : roots) {
        *root = forward(*root);
    }
}
void* RunningGC::forward(void* root)
{
    if (points_from_space(root)) {
        stella_object* stella = static_cast<stella_object*>(root);
        size_t fields         = STELLA_OBJECT_HEADER_FIELD_COUNT(stella->object_header);
        if (fields == 0) {
            return root;
        }
        if (points_to_space(stella->object_fields[0])) {
            return stella->object_fields[0];
        }
        chase(static_cast<stella_object*>(root));
        return stella->object_fields[0];
    }
    return root;
}
void RunningGC::chase(stella_object* p)
{
    do {
        std::uintptr_t q = next;
        next             = next + sizeof(stella_object) + STELLA_OBJECT_HEADER_FIELD_COUNT(p->object_header) * sizeof(p->object_fields);
        stella_object* r = nullptr;

        stella_object* copy = reinterpret_cast<stella_object*>(q);
        copy->object_header = p->object_header;
        for (size_t i = 0; i < STELLA_OBJECT_HEADER_FIELD_COUNT(p->object_header); i++) {
            copy->object_fields[i] = p->object_fields[i];
            if (points_from_space(copy->object_fields[i])) {
                stella_object* subfield = static_cast<stella_object*>(copy->object_fields[i]);
                size_t fields           = STELLA_OBJECT_HEADER_FIELD_COUNT(subfield->object_header);
                if (fields != 0 && !points_to_space(subfield->object_fields[0])) {
                    r = subfield;
                }
            }
        }
        p->object_fields[0] = copy;
        p                   = r;
    } while (p != nullptr);
}

void* RunningGC::step_gc(size_t size_in_bytes, const std::vector<void**>& roots)
{
    stella_object* object = reinterpret_cast<stella_object*>(scan);
    uintptr_t new_scan    = reinterpret_cast<std::uintptr_t>(forward(object));
    scan                  = new_scan;
    if (scan == next) {
        NotRunningGC new_state = NotRunningGC(to_space_bgn, to_space_end, from_space_bgn, from_space_end, scan, limit);
        void* result           = new_state.step_gc(size_in_bytes, roots);
        return result;
    }

    uintptr_t aligned_addr = get_aligned_address(limit);
    if (aligned_addr < next) {
        throw std::runtime_error("Out of memory");
    }

    limit = aligned_addr;

    return reinterpret_cast<void*>(aligned_addr);
}
