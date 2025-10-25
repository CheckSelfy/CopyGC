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

void* gc_alloc(size_t size_in_bytes) {
    while (true) {
        std::visit(overloaded(
            [&](NotRunningGC& gc_state) {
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

                    memory.gc_state_ = new_state;

                    return reinterpret_cast<void*>(new_aligned_addr);
                } else {
                    gc_state.end = new_end;
                    return res;
                }
            },
            [](RunningGC& state) {
                return static_cast<void*>(nullptr);
            }), 
            memory.gc_state_);
    }

    return nullptr;
}

    // pub fn allocate(&mut self, size: usize) -> &mut [u8] {
    //     loop {
    //         match self.gc_state {
    //             GCState::NotRunning { end, limit } => {
    //                 let object_index = (end + STELLA_OBJECT_ALIGNMENT - 1) & !(STELLA_OBJECT_ALIGNMENT - 1);
    //                 let end = object_index + size;
    //                 if end >= limit {
    //                     todo!()
    //                     // self.swap_spaces();
    //                     // let next = self.forward_roots();
    //                     // let new_limit = MAX_ALLOC_SIZE - size;
    //                     // if next >= new_limit {
    //                     //     panic!("Out of memory");
    //                     // }
    //                     // self.gc_state = GCState::Running { scan: 0, next, limit: new_limit };
    //                     // let res = &mut self.to_space_mut().as_mut_slice()[new_limit..MAX_ALLOC_SIZE];
    //                     // res.fill(0);
    //                     // return res;
    //                 } else {
    //                     self.gc_state = GCState::NotRunning { end, limit };
    //                     let res = &mut self.to_space_mut().as_mut_slice()[object_index..end];
    //                     res.fill(0);
    //                     return res;
    //                 }
    //             },
    //             GCState::Running { scan, next, limit  } => {
    //                 let (new_scan, new_next) = self.gc_step();
    //                 if new_scan == new_next {
    //                     self.gc_state = GCState::NotRunning { end: 0, limit: limit };
    //                 } else {
    //                     todo!()
    //                 }
    //             },
    //         };
    //     }