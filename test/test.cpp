#include <gtest/gtest.h>
#include "src/memory.hpp"
#include "src/not_running_state.hpp"
#include "src/utility.hpp"
#include "stella/gc.h"
#include "stella/runtime.h"

TEST(Memory, BaseAllocation) {
  Memory<50> memory;
  memory.gc_alloc(30);
}

TEST(Memory, LotsOfAllocationAndNotFullMemoryFulfilled) {
  Memory<250> memory;
  void* x = memory.gc_alloc(70);
  void* y = memory.gc_alloc(30);
  void* z = memory.gc_alloc(90);
  ASSERT_LE(x, y);
  ASSERT_LE(y, z);
}

TEST(Memory, SwitchedToRunningGC) {
  Memory<80> memory;
  void* x = memory.gc_alloc(70);
  void* y = memory.gc_alloc(30);
  ASSERT_TRUE(
    std::visit(
      overloaded(
        [](NotRunningGC&) {return false;},
        [](RunningGC&) {return true;}
      ),
      memory.gc_state_
    )
  );
}