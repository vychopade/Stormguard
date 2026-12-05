cmake_minimum_required(VERSION 3.16)
project(stormguard VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(SG_BUILD_TESTS "Build unit and scenario tests" ON)
option(SG_BUILD_SIM "Build the host simulator" ON)
option(SG_SANITIZE "Build with ASan + UBSan" OFF)
option(SG_WERROR "Treat warnings as errors" ON)
option(SG_FUZZ "Build the libFuzzer targets in fuzz/ (clang)" OFF)

set(SG_WARNINGS -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion
    -Wformat=2 -Wnull-dereference)
if(SG_WERROR)
  list(APPEND SG_WARNINGS -Werror)
endif()

if(SG_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

if(SG_FUZZ)
  add_compile_options(-fsanitize=fuzzer-no-link,address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

if(QNX OR CMAKE_SYSTEM_NAME STREQUAL "QNX")
  # -std=c++17 (CMAKE_CXX_EXTENSIONS OFF) makes the QNX headers strict ANSI and
  # hides POSIX/QNX declarations (open, close, clock_gettime, timer_create,
  # pthread_setname_np, cfmakeraw, fcntl, ...). _QNX_SOURCE exposes them again.
  add_compile_definitions(_QNX_SOURCE)
endif()

add_subdirectory(core)

if(QNX OR CMAKE_SYSTEM_NAME STREQUAL "QNX")
  add_subdirectory(qnx)
  if(SG_BUILD_TESTS)
    # sg_tests runs natively on the target (scripts/qnx/deploy_pi.sh); it
    # needs the simulator library. Scenario tests are host-only (ctest).
    add_subdirectory(sim)
    add_subdirectory(tests)
  endif()
else()
  if(SG_BUILD_SIM)
    add_subdirectory(sim)
  endif()
  if(SG_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
  endif()
  if(SG_FUZZ AND SG_BUILD_SIM)
    add_subdirectory(fuzz)
  endif()
endif()
