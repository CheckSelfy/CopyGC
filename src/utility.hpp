#pragma once
#include "stella/gc.h"
#include "stella/runtime.h"
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

template<typename ... Ts>                                                 
struct overloaded : Ts ... { 
    using Ts::operator() ...;
};
template<class... Ts> overloaded(Ts...) -> overloaded<Ts...>;
