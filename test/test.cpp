#include <gtest/gtest.h>
#include "stella/gc.h"
#include "stella/runtime.h"

// Demonstrate some basic assertions.
TEST(HelloTest, BasicAssertions) {
  void* x = gc_alloc(42);
}