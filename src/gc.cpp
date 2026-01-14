#include "../stella/gc.h"
#include "src/memory.hpp"
#include "stella/runtime.h"
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <sys/types.h>

#ifdef MAX_ALLOC_SIZE
Memory<MAX_ALLOC_SIZE> memory;
#else
Memory<8 * (1 << 10)> memory; // 8KiB default value
#endif

extern "C" {

void* gc_alloc(size_t size_in_bytes)
{
    return memory.gc_alloc(size_in_bytes);
}


/** GC-specific code which must be executed on each READ operation.
 */
void gc_read_barrier(void* object, int field_index)
{
    memory.read_barrier(object, field_index);
}

/** GC-specific code which must be executed on each WRITE operation
 * (except object field initialization).
 */
void gc_write_barrier(void* object, int field_index, void* contents)
{
    memory.write_barrier(object, field_index, contents);
}

/** Push a reference to a root (variable) on the GC's stack of roots.
 */
void gc_push_root(void** object)
{
    memory.add_root(object);
}
/** Pop a reference to a root (variable) on the GC's stack of roots.
 * The argument must be at the top of the stack.
 */
void gc_pop_root(void** object)
{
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
void print_gc_alloc_stats()
{
    size_t objects_allocated     = 0;
    size_t bytes_allocated       = 0;
    uintptr_t max_residency_addr = 0;
    size_t max_residency_bytes   = 0;

    uintptr_t from = memory.is_running_ ? memory.running_.to_space_bgn : memory.not_running_.to_space_bgn;
    uintptr_t to   = memory.is_running_ ? memory.running_.to_space_end : memory.not_running_.to_space_end;

    while (from < to) {
        stella_object* object = reinterpret_cast<stella_object*>(from);
        size_t fields_cnt     = STELLA_OBJECT_HEADER_FIELD_COUNT(object->object_header);
        size_t size           = sizeof(stella_object) + sizeof(void*) * fields_cnt;
        from                  = from + sizeof(stella_object) + sizeof(void*) * fields_cnt;

        objects_allocated += 1;
        bytes_allocated += size;
        if (size > max_residency_bytes) {
            max_residency_addr  = from;
            max_residency_bytes = size;
        }
    }

    std::cout << "Total allocated memory: " << std::endl;
    std::cout << "\t objects - " << objects_allocated << std::endl;
    std::cout << "\t bytes - " << bytes_allocated << std::endl;
    std::cout << "Maximum residency: " << std::endl;
    std::cout << "\t object address - " << max_residency_addr << std::endl;
    std::cout << "\t bytes - " << max_residency_bytes << std::endl;
    std::cout << "Number of operations: " << std::endl;
    std::cout << "\t reads - " << memory.reads << std::endl;
    std::cout << "\t writes - " << memory.writes << std::endl;
    std::cout << "Number of read barriers: " << memory.reads_barriers << std::endl;
    std::cout << "Total number of ended GC cycles: " << memory.total_cycles << std::endl;

    // print_gc_state();
}

void print_gc_memory(uintptr_t from, uintptr_t to)
{
    while (from < to) {
        stella_object* object = reinterpret_cast<stella_object*>(from);
        size_t fields_cnt     = STELLA_OBJECT_HEADER_FIELD_COUNT(object->object_header);

        std::cout << "\t" << object << ": ";
        std::cout << "size: " << sizeof(stella_object) + sizeof(void*) * fields_cnt << ' ';
        std::cout << "tag: " << STELLA_OBJECT_HEADER_TAG(fields_cnt) << ' ';
        std::cout << "fields count: " << fields_cnt << "  {";
        for (std::size_t field_idx = 0; field_idx < fields_cnt; field_idx++) {
            if (field_idx != 0) {
                std::cout << ", ";
            }
            std::cout << object->object_fields[field_idx];
        }
        std::cout << "}" << std::endl;
        from = from + sizeof(stella_object) + sizeof(void*) * fields_cnt;
    }
}

/** Print GC state. Output must include at least:
 *
 * 1. Heap state.
 * 2. Set of roots (or heap pointers immediately available from roots).
 * 3. Current allocated memory (bytes and objects).
 * 4. GC variable values (e.g. scan/next/limit variables in a copying collector).
 */
void print_gc_state()
{
    if (memory.is_running_) {
        std::cout << "Heap state:" << std::endl;
        std::cout << "\t from space: [" << memory.running_.from_space_bgn << ";" << memory.running_.from_space_end << ")" << std::endl;
        std::cout << "\t to space: [" << memory.running_.to_space_bgn << ";" << memory.running_.to_space_end << ")" << std::endl;
        print_gc_roots();
        std::cout << "Variables:" << std::endl;
        std::cout << "\t State: Running" << std::endl;
        std::cout << "\t Scan: " << memory.running_.scan << std::endl;
        std::cout << "\t Next: " << memory.running_.next << std::endl;
        std::cout << "\t Limit: " << memory.running_.limit << std::endl;
        std::cout << "From space:" << std::endl;
        print_gc_memory(memory.running_.from_space_bgn, memory.running_.from_space_end);
        std::cout << "To space:" << std::endl;
        print_gc_memory(memory.running_.to_space_bgn, memory.running_.to_space_end);
    } else {
        std::cout << "Heap state:" << std::endl;
        std::cout << "\t from space: [" << memory.not_running_.from_space_bgn << ";" << memory.not_running_.from_space_end << ")" << std::endl;
        std::cout << "\t to space: [" << memory.not_running_.to_space_bgn << ";" << memory.not_running_.to_space_end << ")" << std::endl;
        print_gc_roots();
        std::cout << "\t State: Not running" << std::endl;
        std::cout << "\t End: " << memory.not_running_.end_ << std::endl;
        std::cout << "\t Limit: " << memory.not_running_.end_ << std::endl;
        std::cout << "From space:" << std::endl;
        print_gc_memory(memory.not_running_.from_space_bgn, memory.not_running_.from_space_end);
        std::cout << "To space:" << std::endl;
        print_gc_memory(memory.not_running_.to_space_bgn, memory.not_running_.to_space_end);
    }
}

/** Print current GC roots (addresses).
 * May be useful for debugging.
 */
void print_gc_roots()
{
    std::cout << "Roots:" << std::endl;
    for (void** it : memory.roots_) {
        uintptr_t it_as_number = reinterpret_cast<uintptr_t>(it);
        std::cout << "\t" << it_as_number << std::endl;
    }
}
}