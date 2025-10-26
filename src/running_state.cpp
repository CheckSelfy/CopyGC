#include "running_state.hpp"
#include "src/not_running_state.hpp"
#include "src/utility.hpp"
#include "stella/runtime.h"
#include <stdexcept>

void RunningGC::forward_roots(const std::vector<void**>& roots)
{
    for (void** root : roots) {
        void* new_root = forward(*root);
        *root = new_root;
    }
}
void* RunningGC::forward(void* root)
{
    if (points_from_space(root)) {
        stella_object* stella = static_cast<stella_object*>(root);
        size_t fields         = STELLA_OBJECT_HEADER_FIELD_COUNT(stella->object_header);
        if (fields == 0) {
            stella_object* next_as_stella = reinterpret_cast<stella_object*>(next);
            *next_as_stella = *stella;
            next = get_aligned_address(next + sizeof(stella_object));
            return next_as_stella;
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
        next             = get_aligned_address(next + sizeof(stella_object) + STELLA_OBJECT_HEADER_FIELD_COUNT(p->object_header) * sizeof(void*));
        stella_object* r = nullptr;

        stella_object* copy = reinterpret_cast<stella_object*>(q);
        copy->object_header = p->object_header;
        for (size_t i = 0; i < STELLA_OBJECT_HEADER_FIELD_COUNT(p->object_header); i++) {
            copy->object_fields[i] = p->object_fields[i];
            if (points_from_space(copy->object_fields[i])) {
                stella_object* subfield = static_cast<stella_object*>(copy->object_fields[i]);
                size_t fields           = STELLA_OBJECT_HEADER_FIELD_COUNT(subfield->object_header);
                if (fields != 0 && !points_to_space(subfield->object_fields[0]) && subfield != p) {
                    r = subfield;
                }
            }
        }
        p->object_fields[0] = copy;
        p                   = r;
    } while (p != nullptr);
}