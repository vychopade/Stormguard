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

set(SG_WARNINGS -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion
    -Wformat=2 -Wnull-dereference)
if(SG_WERROR)
  list(APPEND SG_WARNINGS -Werror)
endif()

if(SG_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

add_subdirectory(core)

if(QNX OR CMAKE_SYSTEM_NAME STREQUAL "QNX")
  add_subdirectory(qnx)
else()
  if(SG_BUILD_SIM)
    add_subdirectory(sim)
  endif()
  if(SG_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
  endif()
endif()
