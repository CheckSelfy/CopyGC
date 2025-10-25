cmake_minimum_required(VERSION 3.21)

set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 23) 

project(gc_copy_iterative_impl)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)


set(SOURCES
    src/runtime.c
    src/gc.cpp
)

add_library(myapp STATIC ${SOURCES})
