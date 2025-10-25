#include "gc.h"
#include "runtime.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <sys/types.h>
#include <variant>
#include <vector>

using part_of_space_t = std::array<std::byte, MAX_ALLOC_SIZE>;


struct NotRunningGC {
    NotRunningGC(part_of_space_t* from_space, part_of_space_t* to_space)
        :from_space(from_space), to_space(to_space), end(0), limit(to_space->size()) {}

    NotRunningGC(const NotRunningGC& other) : from_space(other.from_space), to_space(other.to_space), end(other.end), limit(other.limit) {
    }

    NotRunningGC& operator=(const NotRunningGC& other) {
        from_space = other.from_space;
        to_space = other.to_space;
        end = other.end;
        limit = other.limit;
        return *this;
    }

    part_of_space_t* from_space;
    part_of_space_t* to_space;
    std::uintptr_t end;
    std::uintptr_t limit;
};


struct RunningGC {
public:
    RunningGC(part_of_space_t* from_space, part_of_space_t* to_space)
        :from_space(from_space), to_space(to_space), scan(0), next(0), limit(to_space->size()) {}

    RunningGC(const RunningGC& other) : 
        from_space(other.from_space), to_space(other.to_space), scan(other.scan), next(other.next), limit(other.limit) {}

    RunningGC& operator=(const RunningGC& other) {
        from_space = other.from_space;
        to_space = other.to_space;
        scan = other.scan;
        next = other.next;
        limit = other.limit;
        return *this;
    }

    void forward_roots(const std::vector<void**>& roots) {
        for (void** root: roots) {
            *root = forward(*root);
        }
    }

    bool points_from_space(void* ptr) {
        return from_space->begin() <= ptr && ptr <= from_space->end();
    }

    bool points_to_space(void* ptr) {
        return to_space->begin() <= ptr && ptr <= to_space->end();
    }

    void* forward(void* root) {
        if (points_from_space(root)) {
            stella_object* stella = static_cast<stella_object*>(root);
            size_t fields = STELLA_OBJECT_HEADER_FIELD_COUNT(stella->object_header);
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

    void chase(stella_object* p) {
        do {
            std::uintptr_t q = next;
            next = next + sizeof(stella_object) + STELLA_OBJECT_HEADER_FIELD_COUNT(p->object_header) * sizeof(p->object_fields);
            stella_object* r = nullptr;

            stella_object* copy = reinterpret_cast<stella_object*>(q);
            copy->object_header = p->object_header;
            for (size_t i = 0; i < STELLA_OBJECT_HEADER_FIELD_COUNT(p->object_header); i++) {
                copy->object_fields[i] = p->object_fields[i];
                if (points_from_space(copy->object_fields[i])) {
                    stella_object* subfield = static_cast<stella_object*>(copy->object_fields[i]);
                    size_t fields = STELLA_OBJECT_HEADER_FIELD_COUNT(subfield->object_header);
                    if (fields != 0 && !points_to_space(subfield->object_fields[0])) {
                        r = subfield;
                    }
                }
            }
            p->object_fields[0] = copy;
            p = r;
        } while (p != nullptr);
    }

    void step() {
        stella_object* object = reinterpret_cast<stella_object*>(scan);
        scan = reinterpret_cast<std::uintptr_t>(forward(object));
    }

public:
    part_of_space_t* from_space;
    part_of_space_t* to_space;
    std::uintptr_t scan;
    std::uintptr_t next;
    std::uintptr_t limit;
};

struct Memory {
public:
    Memory() : m1_(), m2_(), gc_state_{NotRunningGC(&m2_, &m1_)} {

    }

public:
    part_of_space_t m1_;
    part_of_space_t m2_;
    std::variant<NotRunningGC, RunningGC> gc_state_;
    std::vector<void**> roots;
};


template<typename ... Ts>                                                 
struct overloaded : Ts ... { 
    using Ts::operator() ...;
};
template<class... Ts> overloaded(Ts...) -> overloaded<Ts...>;

Memory memory;

void* step_gc(NotRunningGC& gc_state, size_t size_in_bytes);
void* step_gc(RunningGC& gc_state, size_t size_in_bytes);

void* step_gc(NotRunningGC& gc_state, size_t size_in_bytes) {
    uintptr_t aligned_addr = (gc_state.end + alignof(stella_object) - 1) & ~(alignof(stella_object) - 1);
    void* res = reinterpret_cast<void*>(aligned_addr);
    uintptr_t new_end = aligned_addr + size_in_bytes;

    if (new_end >= gc_state.limit) {
        RunningGC new_state = RunningGC(gc_state.to_space, gc_state.from_space);
        new_state.forward_roots(memory.roots);

        uintptr_t new_aligned_addr = (new_state.limit - size_in_bytes - 1) & ~(alignof(stella_object) - 1);
        if (new_aligned_addr < new_state.next) {
            throw std::runtime_error("Out of memory");
        } 

        new_state.limit = new_aligned_addr;

        memory.gc_state_ = new_state;

        return reinterpret_cast<void*>(new_aligned_addr);
    } else {
        gc_state.end = new_end;
        return res;
    }
}

void* step_gc(RunningGC& gc_state, size_t size_in_bytes) {
    gc_state.step();
    if (gc_state.scan == gc_state.next) {
        NotRunningGC new_state = NotRunningGC(gc_state.to_space, gc_state.from_space);
        return step_gc(new_state, size_in_bytes);
    }

    uintptr_t aligned_addr = (gc_state.limit - size_in_bytes - 1) & ~(alignof(stella_object) - 1);
    if (aligned_addr < gc_state.next) {
        throw std::runtime_error("Out of memory");
    } 

    gc_state.limit = aligned_addr;

    return reinterpret_cast<void*>(aligned_addr);
}

void* gc_alloc(size_t size_in_bytes) {
    return std::visit(overloaded(
        [size_in_bytes](NotRunningGC& gc_state) {
            return step_gc(gc_state, size_in_bytes);
        },
        [size_in_bytes](RunningGC& gc_state) {
            return step_gc(gc_state, size_in_bytes);
        }), 
    memory.gc_state_);
}
