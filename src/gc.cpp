#include "../stella/gc.h"
#include "../stella/runtime.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <sys/types.h>
#include <variant>
#include <vector>

using part_of_space_t = std::array<std::byte, MAX_ALLOC_SIZE>;


struct NotRunningGC {
    NotRunningGC(part_of_space_t* from_space, part_of_space_t* to_space)
        :from_space(from_space), to_space(to_space), end(reinterpret_cast<uintptr_t>(to_space->begin()) ),  
            limit(reinterpret_cast<uintptr_t>(to_space->end())) 
        {
            assert(end < limit);
        }

    NotRunningGC(const NotRunningGC& other) : from_space(other.from_space), to_space(other.to_space), end(other.end), limit(other.limit) {
    }

    bool points_from_space(void* ptr) {
        return from_space->begin() <= ptr && ptr <= from_space->end();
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
        :from_space(from_space), to_space(to_space), 
            scan(reinterpret_cast<uintptr_t>(to_space->begin())), 
            next(reinterpret_cast<uintptr_t>(to_space->begin())), 
            limit(reinterpret_cast<uintptr_t>(to_space->end())) 
            {}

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

static int x = 0;

void* step_gc(NotRunningGC& gc_state, size_t size_in_bytes) {
    uintptr_t aligned_addr = (gc_state.end + alignof(stella_object) - 1) & ~(alignof(stella_object) - 1);
    void* res = reinterpret_cast<void*>(aligned_addr);
    std::memset(res, x + 'A', size_in_bytes);
    x = ((x + 1) % ('Z' - 'A'));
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

extern "C" 
{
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


/** GC-specific code which must be executed on each READ operation.
 */
void gc_read_barrier(void *object, int field_index) {
    void* field_data = static_cast<stella_object*>(object)->object_fields[field_index];
    std::visit(overloaded{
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
    }, memory.gc_state_);
}

/** GC-specific code which must be executed on each WRITE operation
 * (except object field initialization).
 */
void gc_write_barrier(void *object, int field_index, void *contents) {
    // короче один из инвариантов бейкера - ничего не нужно делать уже)
    return; 
}

/** Push a reference to a root (variable) on the GC's stack of roots.
 */
void gc_push_root(void **object) {
    auto it = std::find(memory.roots.begin(), memory.roots.end(), object);
    if (it == memory.roots.end()) {
        memory.roots.push_back(object);
    }
}
/** Pop a reference to a root (variable) on the GC's stack of roots.
 * The argument must be at the top of the stack.
 */
void gc_pop_root(void **object) {
    auto it = std::find(memory.roots.begin(), memory.roots.end(), object);
    if (it != memory.roots.end()) {
        memory.roots.erase(it);
    }
}

/** Print GC statistics. Output must include at least:
 *
 * 1. Total allocated memory (bytes and objects).
 * 2. Maximum residency (bytes and object).
 * 3. Memory usage (number of reads and writes).
 * 4. Number of read/write barrier triggers.
 * 5. Total number of GC cycles (for each generation, if applicable).
 */
void print_gc_alloc_stats() {
    std::cout << "nothing";
}

/** Print GC state. Output must include at least:
 *
 * 1. Heap state.
 * 2. Set of roots (or heap pointers immediately available from roots).
 * 3. Current allocated memory (bytes and objects).
 * 4. GC variable values (e.g. scan/next/limit variables in a copying collector).
 */
void print_gc_state() {
    std::cout << "nothing";
}

/** Print current GC roots (addresses).
 * May be useful for debugging.
 */
void print_gc_roots() {
    std::cout << "Roots:" << std::endl;
    for (void** it: memory.roots) {
        uintptr_t it_as_number = reinterpret_cast<uintptr_t>(it);
        std::cout << "\t" << it_as_number << std::endl;
    }
}
}