# QNX-only executables. Configure with the toolchain file:
#   cmake -S . -B build-qnx -DCMAKE_TOOLCHAIN_FILE=qnx/cmake/qnx-aarch64le.cmake
# -std=c++17 (CMAKE_CXX_EXTENSIONS OFF) makes the QNX headers strict ANSI and
# hides POSIX/QNX declarations (open, close, clock_gettime, timer_create,
# pthread_setname_np, cfmakeraw, ...). _QNX_SOURCE exposes them again.
add_compile_definitions(_QNX_SOURCE)

set(SG_RUNTIME_SRC ${CMAKE_SOURCE_DIR}/runtime/ndjson_server.cpp ${CMAKE_SOURCE_DIR}/runtime/recorder.cpp)

add_executable(sg-controld controld/main.cpp ${CMAKE_SOURCE_DIR}/runtime/recorder.cpp)
target_include_directories(sg-controld PRIVATE ${CMAKE_SOURCE_DIR}/runtime common)
target_link_libraries(sg-controld PRIVATE sg_core socket)  # --vehicle RWU listener (TCP 7601)
target_compile_options(sg-controld PRIVATE ${SG_WARNINGS})

add_executable(sg-telemetryd telemetryd/main.cpp ${SG_RUNTIME_SRC})
target_include_directories(sg-telemetryd PRIVATE ${CMAKE_SOURCE_DIR}/runtime common)
target_link_libraries(sg-telemetryd PRIVATE sg_core socket)
target_compile_options(sg-telemetryd PRIVATE ${SG_WARNINGS})

add_executable(sg-load loadgen/main.cpp)
target_compile_options(sg-load PRIVATE ${SG_WARNINGS})

install(TARGETS sg-controld sg-telemetryd sg-load DESTINATION bin)
