#include "../stella/gc.h"
#include "../stella/runtime.h"
#include "src/memory.hpp"
#include "src/not_running_state.hpp"
#include "src/running_state.hpp"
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

#ifdef MAX_ALLOC_SIZE
Memory<MAX_ALLOC_SIZE> memory;
#else
Memory<512 * 1024 * 1024> memory; // 512KiB default value
#endif

extern "C" 
{

void* gc_alloc(size_t size_in_bytes) {
    return memory.gc_alloc(size_in_bytes);
}


/** GC-specific code which must be executed on each READ operation.
 */
void gc_read_barrier(void *object, int field_index) {
    memory.read_barrier(object, field_index);
}

/** GC-specific code which must be executed on each WRITE operation
 * (except object field initialization).
 */
void gc_write_barrier(void *object, int field_index, void *contents) {
}

/** Push a reference to a root (variable) on the GC's stack of roots.
 */
void gc_push_root(void **object) {
    memory.add_root(object);
}
/** Pop a reference to a root (variable) on the GC's stack of roots.
 * The argument must be at the top of the stack.
 */
void gc_pop_root(void **object) {
    memory.pop_root(object);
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
    for (void** it: memory.roots_) {
        uintptr_t it_as_number = reinterpret_cast<uintptr_t>(it);
        std::cout << "\t" << it_as_number << std::endl;
    }
}
}