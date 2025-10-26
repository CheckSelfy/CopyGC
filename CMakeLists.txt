cmake_minimum_required(VERSION 3.21)

set(CMAKE_C_COMPILER gcc)
set(CMAKE_CXX_COMPILER g++)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 23) 
set(CMAKE_BUILD_TYPE DEBUG)
add_definitions(-DSTELLA_DEBUG)
add_definitions(-DSTELLA_GC_STATS)
add_definitions(-DSTELLA_RUNTIME_STATS)

project(gc_copy_iterative_impl)

# set(CMAKE_TOOLCHAIN_FILE $env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake)

include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/03597a01ee50ed33e9dfd640b249b4be3799d395.zip
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(SOURCES
    stella/runtime.c
    src/gc.cpp
    src/running_state.cpp
)

include_directories(.)

add_executable(myapp ${SOURCES} stella/stella_program.c)

enable_testing()

add_executable(
  hello_test
  test/test.cpp
  ${SOURCES}
)

target_link_libraries(
  hello_test
  GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(hello_test)