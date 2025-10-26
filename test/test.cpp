#include <gtest/gtest.h>
#include <variant>
#include "src/memory.hpp"
#include "src/not_running_state.hpp"
#include "src/state_base.hpp"
#include "src/utility.hpp"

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

  ASSERT_TRUE(std::holds_alternative<NotRunningGC>(memory.gc_state_));

  auto old_from_space = (std::visit(overloaded([](StateBase& x) {return std::make_pair(x.from_space_bgn, x.from_space_end);}), memory.gc_state_));
  auto old_to_space = (std::visit(overloaded([](StateBase& x) {return std::make_pair(x.to_space_bgn, x.to_space_end);}), memory.gc_state_));

  void* y = memory.gc_alloc(30);

  auto new_from_space = (std::visit(overloaded([](StateBase& x) {return std::make_pair(x.from_space_bgn, x.from_space_end);}), memory.gc_state_));
  auto new_to_space = (std::visit(overloaded([](StateBase& x) {return std::make_pair(x.to_space_bgn, x.to_space_end);}), memory.gc_state_));

  ASSERT_TRUE(std::holds_alternative<RunningGC>(memory.gc_state_));
  ASSERT_EQ(old_from_space, new_to_space);
  ASSERT_EQ(old_to_space, new_from_space);
}