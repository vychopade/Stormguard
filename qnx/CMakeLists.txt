# QNX-only executables. Configure with the toolchain file:
#   cmake -S . -B build-qnx -DCMAKE_TOOLCHAIN_FILE=qnx/cmake/qnx-aarch64le.cmake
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

# /dev/stormguard resource manager (text layer shared with the host tests).
add_executable(sg-devd devd/main.cpp ${CMAKE_SOURCE_DIR}/runtime/devtext.cpp)
target_include_directories(sg-devd PRIVATE ${CMAKE_SOURCE_DIR}/runtime common)
target_link_libraries(sg-devd PRIVATE sg_core)
target_compile_options(sg-devd PRIVATE ${SG_WARNINGS})

add_executable(sg-supervisor supervisor/main.cpp)
target_include_directories(sg-supervisor PRIVATE common)
target_link_libraries(sg-supervisor PRIVATE sg_core)  # sg_ipc.hpp includes core headers
target_compile_options(sg-supervisor PRIVATE ${SG_WARNINGS})

# Message-passing latency to a running sg-controld (ping and GetSnapshot).
add_executable(sg-ipcbench ipcbench/main.cpp)
target_include_directories(sg-ipcbench PRIVATE common)
target_link_libraries(sg-ipcbench PRIVATE sg_core)
target_compile_options(sg-ipcbench PRIVATE ${SG_WARNINGS})

# Fault-suite helper: monotonic timestamps, timed kill, one operator command.
add_executable(sg-ctl ctl/main.cpp)
target_include_directories(sg-ctl PRIVATE common)
target_link_libraries(sg-ctl PRIVATE sg_core)
target_compile_options(sg-ctl PRIVATE ${SG_WARNINGS})

install(TARGETS sg-controld sg-telemetryd sg-load sg-devd sg-supervisor sg-ipcbench sg-ctl DESTINATION bin)
