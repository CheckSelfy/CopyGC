#include "not_running_state.hpp"
#include "src/running_state.hpp"
#include "src/utility.hpp"
#include <cstddef>
#include <stdexcept>

void* NotRunningGC::step_gc(size_t size_in_bytes, const std::vector<void**>& roots)
{
    uintptr_t aligned_addr = get_aligned_address(end_);
    void* res              = reinterpret_cast<void*>(aligned_addr);
    uintptr_t new_end      = aligned_addr + size_in_bytes;

    if (new_end >= limit_) {
        RunningGC new_state = RunningGC(from_space_bgn, from_space_end, to_space_bgn, to_space_end);
        new_state.forward_roots(roots);

        uintptr_t new_aligned_addr = get_aligned_address(new_state.limit);
        if (new_aligned_addr < new_state.next) {
            throw std::runtime_error("Out of memory");
        }

        new_state.limit = new_aligned_addr;

        // memory_->gc_state_ = new_state;

        return reinterpret_cast<void*>(new_aligned_addr);
    } else {
        end_ = new_end;
        return res;
    }
}
