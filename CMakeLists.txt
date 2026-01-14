cmake_minimum_required(VERSION 3.21)

set(CMAKE_C_COMPILER gcc)
set(CMAKE_CXX_COMPILER g++)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 23) 
set(CMAKE_BUILD_TYPE DEBUG)

add_definitions(-DSTELLA_DEBUG)
add_definitions(-DSTELLA_GC_STATS)
add_definitions(-DSTELLA_RUNTIME_STATS)
# add_definitions(-DMAX_ALLOC_SIZE=8192)
add_definitions(-DMAX_ALLOC_SIZE=256)

project(gc_copy_iterative_impl)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(SOURCES
    stella/runtime.c
    src/gc.cpp
    src/running_state.cpp
)

include_directories(.)

add_executable(myapp ${SOURCES} stella/stella_program.c)
