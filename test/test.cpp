#include "gtest/gtest.h"
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <variant>
#include "src/memory.hpp"
#include "src/not_running_state.hpp"
#include "src/running_state.hpp"
#include "src/state_base.hpp"
#include "src/utility.hpp"
#include "stella/gc.h"
#include "stella/runtime.h"

template <size_t MEMORY_SIZE>
struct MemoryTest : public ::testing::Test {
protected:
  void SetUp() {
  }

  void TearDown() {
    memory.clear();
  }

  void AssertGcIsNotRunning() {
    ASSERT_TRUE(std::holds_alternative<NotRunningGC>(memory.gc_state_));
  }

  RunningGC& getNotRunningGC() {
    return std::get<NotRunningGC>(memory.gc_state_);
  }

  void AssertGcIsRunning() {
    ASSERT_TRUE(std::holds_alternative<RunningGC>(memory.gc_state_));
  }

  RunningGC& getRunningGC() {
    return std::get<RunningGC>(memory.gc_state_);
  }

  auto FromSpacePtrRange() {
    return (std::visit(overloaded([](StateBase& x) {return std::make_pair(x.from_space_bgn, x.from_space_end);}), memory.gc_state_));
  }

  void AssertInFromSpace(void* x) {
    auto [lhs, rhs] = FromSpacePtrRange();
    ASSERT_LE(lhs, reinterpret_cast<uintptr_t>(x));
    ASSERT_LT(reinterpret_cast<uintptr_t>(x), rhs);
  }

  auto ToSpacePtrRange() {
    return (std::visit(overloaded([](StateBase& x) {return std::make_pair(x.to_space_bgn, x.to_space_end);}), memory.gc_state_));
  }

  void AssertInToSpace(void* x) {
    auto [lhs, rhs] = ToSpacePtrRange();
    ASSERT_LE(lhs, reinterpret_cast<uintptr_t>(x));
    ASSERT_LT(reinterpret_cast<uintptr_t>(x), rhs);
  }

  void VerifyStella(void* ptr, TAG should_have_tag, size_t should_have_field_count) {
    stella_object* result = reinterpret_cast<stella_object*>(ptr);
    ASSERT_EQ(should_have_tag, STELLA_OBJECT_HEADER_TAG(result->object_header));
    ASSERT_EQ(should_have_field_count, STELLA_OBJECT_HEADER_FIELD_COUNT(result->object_header));
  }

  void*& getStellaFieldWithReadBarrier(void* ptr, size_t field) {
    memory.read_barrier(ptr, field);
    return getStellaField(ptr, field);
  }

  void*& getStellaField(void* ptr, size_t field) {
    stella_object* result = reinterpret_cast<stella_object*>(ptr);
    return result->object_fields[field];
  }

  void* AllocateStella(size_t fields_count, TAG tag) {
    void* x = memory.gc_alloc(sizeof(stella_object) + fields_count * sizeof(void*));
    STELLA_OBJECT_INIT_TAG(static_cast<stella_object*>(x), tag);
    STELLA_OBJECT_INIT_FIELDS_COUNT(static_cast<stella_object*>(x), fields_count);
    return x;
  }

  void* AllocateGarbage(size_t size) {
    void* res = memory.gc_alloc(size);
    return res;
  }

public:
  Memory<MEMORY_SIZE> memory;
};

using MemoryTest30 = MemoryTest<30>;
using MemoryTest80 = MemoryTest<80>;

TEST_F(MemoryTest30, BaseAllocation) {
  memory.gc_alloc(30);
}

TEST_F(MemoryTest80, LotsOfAllocationAndNotFullMemoryFulfilled) {
  void* x = memory.gc_alloc(10);
  void* y = memory.gc_alloc(20);
  void* z = memory.gc_alloc(30);
  ASSERT_LE(x, y);
  ASSERT_LE(y, z);
}

TEST_F(MemoryTest80, SwitchedToRunningGC) {
  void* x = memory.gc_alloc(70);

  AssertGcIsNotRunning();

  auto old_from_space = FromSpacePtrRange();
  auto old_to_space = ToSpacePtrRange();

  size_t SIZE_OF_Y = 30;

  void* y = AllocateGarbage(SIZE_OF_Y);

  AssertGcIsRunning();
  ASSERT_EQ(old_from_space, ToSpacePtrRange());
  ASSERT_EQ(old_to_space, FromSpacePtrRange());

  RunningGC& gc_state = getRunningGC();
  ASSERT_EQ(gc_state.scan, ToSpacePtrRange().first); // No roots
  ASSERT_EQ(gc_state.next, ToSpacePtrRange().first);
  ASSERT_LE(gc_state.limit, ToSpacePtrRange().second - SIZE_OF_Y); // Less Equal because of Alignment
}

TEST_F(MemoryTest80, SwitchedToRunningGCWithOneRoot) {
  size_t X_COUNTS_FIELDS = 3;
  size_t X_SIZE = sizeof(stella_object) + X_COUNTS_FIELDS * sizeof(void*);
  size_t SIZE_OF_GARGABE = 45;
  size_t SIZE_OF_Z = 30;

  ASSERT_LE(X_SIZE + SIZE_OF_GARGABE, 80) << "Bad test description, check conditions"; 
  ASSERT_GE(X_SIZE + SIZE_OF_GARGABE + SIZE_OF_Z, 80) << "Bad test description, check conditions"; 

  void* x = AllocateStella(X_COUNTS_FIELDS, TAG_TUPLE);
  memory.add_root(&x);

  AllocateGarbage(SIZE_OF_GARGABE);

  AssertGcIsNotRunning();

  void* z = AllocateGarbage(SIZE_OF_Z);

  AssertGcIsRunning();
  RunningGC& gc_state = getRunningGC();

  ASSERT_EQ(gc_state.scan, ToSpacePtrRange().first); 
  ASSERT_LE(ToSpacePtrRange().first + X_COUNTS_FIELDS, gc_state.next); // X is the only one root. First allocation is always aligned.
  ASSERT_LE(gc_state.limit, ToSpacePtrRange().second - SIZE_OF_Z); // Less Equal because of Alignment
}

TEST_F(MemoryTest80, ForwardingSimple) {
  size_t X_COUNTS_FIELDS = 1;
  size_t X_SIZE = sizeof(stella_object) + X_COUNTS_FIELDS * sizeof(void*);

  size_t Y_COUNTS_FIELDS = 0;
  size_t Y_SIZE = sizeof(stella_object) + Y_COUNTS_FIELDS * sizeof(void*);

  size_t SIZE_OF_GARBAGE = 50;

  size_t SIZE_OF_Z = 40;

  void* x = AllocateStella(X_COUNTS_FIELDS, TAG_REF);
  void* old_x = x;
  memory.add_root(&x);
  void* y = AllocateStella(Y_COUNTS_FIELDS, TAG_EMPTY);
  static_cast<stella_object*>(x)->object_fields[0] = y;

  memory.gc_alloc(SIZE_OF_GARBAGE);

  ASSERT_EQ(old_x, x); // X was not forwarded, no cleaning yet

  // MEMORY HERE IS LIKE:
  //                   x                                   y 
  // TO-SPACE   || STELLA_HEADER_X | pointer to y || STELLA_HEADER_Y || ... garbage ||;
  // 
  //
  // FROM-SPACE || EMPTY           | EMPTY        || EMPTY           || ... EMPTY   ||;

  AllocateGarbage(SIZE_OF_Z);
  // MEMORY SHOULD BE:
  //                   old_x                               old_y 
  // TO-SPACE   || STELLA_HEADER_X | pointer to y    || STELLA_HEADER_Y || ... garbage ||;
  //
  //                    x                                 new_y
  // FROM-SPACE || STELLA_HEADER_X | pointer to old_y|| STELLA_HEADER_Y || ... EMPTY   ||;

  AssertGcIsRunning();
  RunningGC& gc_state = getRunningGC();

  // check that x was forwarded

  ASSERT_NE(old_x, x); // X was must be forwarded because it is root
  ASSERT_TRUE(gc_state.points_from_space(old_x)); // old X is pointing to from space
  ASSERT_TRUE(gc_state.points_to_space(x)); // new X is pointing to new space
  ASSERT_EQ(x, reinterpret_cast<void*>(gc_state.scan)); // X is the only root, it must be first allocation
  VerifyStella(x, TAG_REF, 1);

  // Y is copied though, but pointer to it in X is still pointing to From-Space
  AssertInFromSpace(getStellaField(x, 0));
  ASSERT_EQ(y, getStellaField(x, 0));
  // if we do read barrier, Y should be pointing to now to To-Space
  memory.read_barrier(x, 0);
  AssertInToSpace(getStellaField(x, 0));

  ASSERT_EQ(gc_state.scan, ToSpacePtrRange().first); 
  ASSERT_LE(ToSpacePtrRange().first + X_COUNTS_FIELDS, gc_state.next); // X is the only one root. First allocation is always aligned.
  ASSERT_LE(gc_state.limit, ToSpacePtrRange().second - SIZE_OF_Z); // Less Equal because of Alignment
}

TEST_F(MemoryTest80, ForwardingCascade) {
  void* x = AllocateStella(2, TAG_TUPLE); // x points to y, z
  void* old_x = x;
  void* y = AllocateStella(1, TAG_TUPLE); // y points to z
  void* z = AllocateStella(1, TAG_TUPLE);

  getStellaField(x, 0) = y;
  getStellaField(x, 1) = z;
  getStellaField(y, 0) = z;
  getStellaField(z, 0) = nullptr;
  memory.add_root(&x);
  AssertGcIsNotRunning();

  AllocateGarbage(30);

  ASSERT_EQ(getStellaField(x, 0), y);
  ASSERT_EQ(getStellaField(x, 1), z);
  ASSERT_EQ(getStellaField(y, 0), z);

  AllocateGarbage(30);
  AssertGcIsRunning();

  // Verify Y:
  ASSERT_NE(x, old_x); 
  AssertInToSpace(x);
  VerifyStella(x, TAG_TUPLE, 2);
  ASSERT_EQ(getStellaField(x, 0), y);
  ASSERT_EQ(getStellaField(x, 1), z);

  // Check Y:
  uintptr_t old_scan = getRunningGC().scan; uintptr_t old_next = getRunningGC().next;
  void* new_y = getStellaFieldWithReadBarrier(x, 0);
  VerifyStella(new_y, TAG_TUPLE, 1);
  ASSERT_NE(new_y, y);
  AssertInToSpace(new_y);

  // Check Z:
  void* new_z_from_x = getStellaFieldWithReadBarrier(x, 1);
  void* new_z_from_y = getStellaFieldWithReadBarrier(new_y, 0);
  VerifyStella(new_z_from_x, TAG_TUPLE, 1);
  VerifyStella(new_z_from_y, TAG_TUPLE, 1);
  ASSERT_EQ(new_z_from_x, new_z_from_y);
}

TEST_F(MemoryTest80, SelfReferencing) {
  void* x = AllocateStella(1, TAG_TUPLE);
  getStellaField(x, 0) = x;
  memory.add_root(&x);

  AllocateGarbage(60);
  AssertGcIsNotRunning();

  AllocateGarbage(30);
  AssertGcIsRunning();

  AssertInToSpace(x);
  ASSERT_EQ(getStellaFieldWithReadBarrier(x, 0), x);
  ASSERT_EQ(getRunningGC().scan, ToSpacePtrRange().first);
  ASSERT_LE(getRunningGC().next, ToSpacePtrRange().first + sizeof(stella_object) + sizeof(void*) * 1);
}


TEST_F(MemoryTest80, SmallCircle) {
  void* x = AllocateStella(1, TAG_TUPLE);
  void* y = AllocateStella(1, TAG_TUPLE);
  getStellaField(x, 0) = y;
  getStellaField(y, 0) = x;
  memory.add_root(&x);

  AllocateGarbage(40);
  AssertGcIsNotRunning();

  AllocateGarbage(30);
  AssertGcIsRunning();

  AssertInToSpace(x);
  ASSERT_EQ(getStellaFieldWithReadBarrier(getStellaFieldWithReadBarrier(x, 0), 0), x);
  ASSERT_EQ(getStellaFieldWithReadBarrier(getStellaFieldWithReadBarrier(getStellaFieldWithReadBarrier(x, 0), 0), 0), getStellaFieldWithReadBarrier(x, 0));
}


TEST_F(MemoryTest80, EndingOfGc) {
  void* x = AllocateStella(1, TAG_TUPLE);
  memory.add_root(&x);

  AllocateGarbage(30);
  AssertGcIsNotRunning();
  AllocateGarbage(30);
  AssertGcIsNotRunning();
  AllocateGarbage(10);
  AssertGcIsRunning();

  // We need to scan only x.
  // So, here, it should be fully scanned and Gc should stop
  AllocateGarbage(10);
  AssertGcIsNotRunning();

  // Check if we can continue allocating
  AllocateGarbage(10);
  AssertGcIsNotRunning();
}

TEST_F(MemoryTest80, AllocationsDoNotChangeEachOther) {
  void* x = AllocateGarbage(10);
  memset(x, 'x', 10);
  void* y = AllocateGarbage(10);
  memset(y, 'y', 10);
  void* z = AllocateGarbage(10);
  memset(z, 'z', 10);
  void* w = AllocateGarbage(10);
  memset(w, 'w', 10);

  for (char* xx = static_cast<char*>(x); xx != static_cast<char*>(x) + 10; xx++) {
    ASSERT_EQ(*xx, 'x');
  }

  for (char* yy = static_cast<char*>(y); yy != static_cast<char*>(y) + 10; yy++) {
    ASSERT_EQ(*yy, 'y');
  }

  for (char* zz = static_cast<char*>(z); zz != static_cast<char*>(z) + 10; zz++) {
    ASSERT_EQ(*zz, 'z');
  }

  for (char* ww = static_cast<char*>(w); ww != static_cast<char*>(w) + 10; ww++) {
    ASSERT_EQ(*ww, 'w');
  }
}

using MemoryTest170 = MemoryTest<170>;

TEST_F(MemoryTest170, AnotherForwardingCascade) {
  void* x = AllocateStella(3, TAG_TUPLE);
  void* y = AllocateStella(2, TAG_TUPLE);
  void* z = AllocateStella(3, TAG_TUPLE);
  void* w = AllocateStella(2, TAG_TUPLE);
  memory.add_root(&z);
  getStellaFieldWithReadBarrier(x, 3) = x;
  getStellaFieldWithReadBarrier(x, 1) = y;
  getStellaFieldWithReadBarrier(y, 1) = z;
  getStellaFieldWithReadBarrier(z, 1) = w;
  AssertGcIsNotRunning();

  AllocateGarbage(50);
  AssertGcIsNotRunning();

  AllocateGarbage(10);
  AssertGcIsRunning();
  
  AssertInToSpace(z);
  VerifyStella(z, TAG_TUPLE, 3);
  void* new_w = getStellaFieldWithReadBarrier(z, 1);
  VerifyStella(new_w, TAG_TUPLE, 2);
}