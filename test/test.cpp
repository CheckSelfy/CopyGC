#include "gtest/gtest.h"
#include <cstddef>
#include <gtest/gtest.h>
#include <variant>
#include "src/memory.hpp"
#include "src/not_running_state.hpp"
#include "src/running_state.hpp"
#include "src/state_base.hpp"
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

  ASSERT_TRUE(std::holds_alternative<NotRunningGC>(memory.gc_state_));

  auto old_from_space = (std::visit(overloaded([](StateBase& x) {return std::make_pair(x.from_space_bgn, x.from_space_end);}), memory.gc_state_));
  auto old_to_space = (std::visit(overloaded([](StateBase& x) {return std::make_pair(x.to_space_bgn, x.to_space_end);}), memory.gc_state_));

  size_t SIZE_OF_Y = 30;

  void* y = memory.gc_alloc(SIZE_OF_Y);

  auto new_from_space = (std::visit(overloaded([](StateBase& x) {return std::make_pair(x.from_space_bgn, x.from_space_end);}), memory.gc_state_));
  auto new_to_space = (std::visit(overloaded([](StateBase& x) {return std::make_pair(x.to_space_bgn, x.to_space_end);}), memory.gc_state_));


  ASSERT_TRUE(std::holds_alternative<RunningGC>(memory.gc_state_));
  ASSERT_EQ(old_from_space, new_to_space);
  ASSERT_EQ(old_to_space, new_from_space);

  RunningGC& gc_state = std::get<RunningGC>(memory.gc_state_);
  ASSERT_EQ(gc_state.scan, new_to_space.first); // No roots
  ASSERT_EQ(gc_state.next, new_to_space.first);
  ASSERT_LE(gc_state.limit, new_to_space.second - SIZE_OF_Y); // Less Equal because of Alignment
}

TEST(Memory, SwitchedToRunningGCWithOneRoot) {
  Memory<80> memory;
  size_t X_COUNTS_FIELDS = 3;
  size_t X_SIZE = sizeof(stella_object) + X_COUNTS_FIELDS * sizeof(void*);
  size_t SIZE_OF_Z = 30;

  void* x = memory.gc_alloc(X_SIZE);
  STELLA_OBJECT_INIT_TAG(static_cast<stella_object*>(x), TAG_TUPLE);
  STELLA_OBJECT_INIT_FIELDS_COUNT(static_cast<stella_object*>(x), X_COUNTS_FIELDS);
  memory.add_root(&x);
  ASSERT_TRUE(std::holds_alternative<NotRunningGC>(memory.gc_state_));

  ASSERT_EQ(memory.roots_.size(), 1);

  void* y = memory.gc_alloc(30);
  ASSERT_TRUE(std::holds_alternative<NotRunningGC>(memory.gc_state_));

  void* z = memory.gc_alloc(SIZE_OF_Z);

  ASSERT_TRUE(std::holds_alternative<RunningGC>(memory.gc_state_));
  RunningGC& gc_state = std::get<RunningGC>(memory.gc_state_);
  auto new_to_space = (std::visit(overloaded([](StateBase& x) {return std::make_pair(x.to_space_bgn, x.to_space_end);}), memory.gc_state_));

  ASSERT_EQ(gc_state.scan, new_to_space.first); 
  ASSERT_LE(new_to_space.first + X_COUNTS_FIELDS, gc_state.next); // X is the only one root. First allocation is always aligned.
  ASSERT_LE(gc_state.limit, new_to_space.second - SIZE_OF_Z); // Less Equal because of Alignment
}

TEST(Memory, ForwardingCorrectness) {
  Memory<80> memory;
  size_t X_COUNTS_FIELDS = 1;
  size_t X_SIZE = sizeof(stella_object) + X_COUNTS_FIELDS * sizeof(void*);

  size_t Y_COUNTS_FIELDS = 0;
  size_t Y_SIZE = sizeof(stella_object) + Y_COUNTS_FIELDS * sizeof(void*);

  size_t SIZE_OF_GARBAGE = 50;

  size_t SIZE_OF_Z = 40;

  void* x = memory.gc_alloc(X_SIZE);
  void* old_x = x;
  STELLA_OBJECT_INIT_TAG(static_cast<stella_object*>(x), TAG_REF);
  STELLA_OBJECT_INIT_FIELDS_COUNT(static_cast<stella_object*>(x), X_COUNTS_FIELDS);
  memory.add_root(&x);
  void* y = memory.gc_alloc(Y_SIZE);
  STELLA_OBJECT_INIT_TAG(static_cast<stella_object*>(y), TAG_EMPTY);
  STELLA_OBJECT_INIT_FIELDS_COUNT(static_cast<stella_object*>(y), Y_COUNTS_FIELDS);
  static_cast<stella_object*>(x)->object_fields[0] = y;

  memory.gc_alloc(SIZE_OF_GARBAGE);

  ASSERT_EQ(old_x, x); // X was not forwarded, no cleaning yet

  void* z = memory.gc_alloc(SIZE_OF_Z);

  ASSERT_TRUE(std::holds_alternative<RunningGC>(memory.gc_state_));
  RunningGC& gc_state = std::get<RunningGC>(memory.gc_state_);
  auto new_to_space = (std::visit(overloaded([](StateBase& x) {return std::make_pair(x.to_space_bgn, x.to_space_end);}), memory.gc_state_));

  ASSERT_NE(old_x, x); // X was must be forwarded because it is root
  ASSERT_TRUE(gc_state.points_from_space(old_x)); // old X is pointing to from space
  ASSERT_TRUE(gc_state.points_to_space(x)); // new X is pointing to new space
  ASSERT_EQ(x, reinterpret_cast<void*>(gc_state.scan)); // X is the only root, it must be first allocation

  // Y is copied though, but pointer to it in X is still pointing to From-Space
  ASSERT_TRUE(gc_state.points_from_space(static_cast<stella_object*>(x)->object_fields[0]));
  ASSERT_EQ(y, static_cast<stella_object*>(x)->object_fields[0]);
  // if we do read barrier, Y should be pointing to now to To-Space
  memory.read_barrier(x, 0);
  ASSERT_TRUE(gc_state.points_to_space(static_cast<stella_object*>(x)->object_fields[0]));


  ASSERT_EQ(gc_state.scan, new_to_space.first); 
  ASSERT_LE(new_to_space.first + X_COUNTS_FIELDS, gc_state.next); // X is the only one root. First allocation is always aligned.
  ASSERT_LE(gc_state.limit, new_to_space.second - SIZE_OF_Z); // Less Equal because of Alignment
}