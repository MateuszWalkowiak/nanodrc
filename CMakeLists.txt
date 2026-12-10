cmake_minimum_required(VERSION 3.20)
project(nanodrc VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(NANODRC_BUILD_TESTS "Build unit tests (fetches GoogleTest)" ON)
option(NANODRC_NATIVE "Optimize for the build machine (-march=native)" OFF)
option(NANODRC_SANITIZE "Build with AddressSanitizer + UndefinedBehaviorSanitizer" OFF)

find_package(OpenMP)

add_library(nanodrc_core
  src/geometry.cpp
  src/sweep.cpp
  src/runs.cpp
  src/gds.cpp
  src/flatten.cpp
  src/rules.cpp
  src/checks.cpp
  src/engine.cpp
  src/report.cpp
)
target_include_directories(nanodrc_core PUBLIC include)
target_compile_definitions(nanodrc_core PUBLIC NANODRC_VERSION="${PROJECT_VERSION}")
if(OpenMP_CXX_FOUND)
  target_link_libraries(nanodrc_core PUBLIC OpenMP::OpenMP_CXX)
else()
  message(WARNING "OpenMP not found - nanodrc will run single-threaded")
endif()

if(MSVC)
  target_compile_options(nanodrc_core PRIVATE /W4)
else()
  target_compile_options(nanodrc_core PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
  if(NANODRC_NATIVE)
    target_compile_options(nanodrc_core PUBLIC -march=native)
  endif()
  if(NANODRC_SANITIZE)
    target_compile_options(nanodrc_core PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(nanodrc_core PUBLIC -fsanitize=address,undefined)
  endif()
endif()

add_executable(nanodrc src/main.cpp)
target_link_libraries(nanodrc PRIVATE nanodrc_core)

add_executable(nanodrc-gen tools/gen_layout.cpp)
target_link_libraries(nanodrc-gen PRIVATE nanodrc_core)

if(NANODRC_BUILD_TESTS)
  find_package(GTest 1.11 QUIET)
  if(NOT GTest_FOUND)
    include(FetchContent)
    FetchContent_Declare(googletest
      GIT_REPOSITORY https://github.com/google/googletest.git
      GIT_TAG v1.15.2
      GIT_SHALLOW TRUE)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
  endif()

  enable_testing()
  add_executable(nanodrc_tests
    tests/test_geometry.cpp
    tests/test_runs.cpp
    tests/test_gds.cpp
    tests/test_checks.cpp
    tests/test_engine.cpp
  )
  target_link_libraries(nanodrc_tests PRIVATE nanodrc_core GTest::gtest_main)
  include(GoogleTest)
  gtest_discover_tests(nanodrc_tests)
endif()
