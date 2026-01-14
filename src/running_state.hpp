#pragma once

#include "src/state_base.hpp"
#include "stella/runtime.h"
#include <cstdint>
#include <vector>
struct RunningGC : StateBase {
public:
  RunningGC(uintptr_t from_space_bgn, uintptr_t from_space_end, uintptr_t to_space_bgn, uintptr_t to_space_end)
      : StateBase(from_space_bgn, from_space_end, to_space_bgn, to_space_end), 
      scan(reinterpret_cast<uintptr_t>(to_space_bgn)),
      next(reinterpret_cast<uintptr_t>(to_space_bgn)),
      limit(reinterpret_cast<uintptr_t>(to_space_end))
    {}

  RunningGC(const RunningGC& other) : StateBase(static_cast<const StateBase&>(other)), scan(other.scan), next(other.next), limit(other.limit) {}

  void force_roots(std::vector<void **> &roots);

  void forward_roots(const std::vector<void **> &roots);

  void *forward(void *root);

public:
    std::uintptr_t scan;
    std::uintptr_t next;
    std::uintptr_t limit;
};
