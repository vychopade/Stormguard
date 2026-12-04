# Portable POSIX runtime helpers (TCP telemetry server, session recorder).
add_library(sg_runtime STATIC ../runtime/ndjson_server.cpp ../runtime/recorder.cpp ../runtime/devtext.cpp)
target_include_directories(sg_runtime PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../runtime)
target_link_libraries(sg_runtime PUBLIC sg_core)  # devtext formats core snapshots
target_compile_options(sg_runtime PRIVATE ${SG_WARNINGS})
if(QNX OR CMAKE_SYSTEM_NAME STREQUAL "QNX")
  target_link_libraries(sg_runtime PUBLIC socket)  # TCP server; sockets are in libsocket on QNX
endif()

add_library(sg_sim STATIC scenario.cpp car_model.cpp sim_world.cpp sim_runner.cpp safety_metrics.cpp)
target_include_directories(sg_sim PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sg_sim PUBLIC sg_core)
target_compile_options(sg_sim PRIVATE ${SG_WARNINGS})
if(QNX OR CMAKE_SYSTEM_NAME STREQUAL "QNX")
  # QNX SDP 8.0 gcc 12.2 reports a false -Wnull-dereference inside libc++
  # deque::emplace_back (pair.h) for sim_world.cpp. Simulator only, not the
  # control path.
  set_source_files_properties(sim_world.cpp PROPERTIES COMPILE_OPTIONS -Wno-null-dereference)
endif()

add_executable(sg-sim main.cpp)
target_link_libraries(sg-sim PRIVATE sg_sim sg_runtime)
target_compile_options(sg-sim PRIVATE ${SG_WARNINGS})

add_executable(sg-replay replay_main.cpp)
target_link_libraries(sg-replay PRIVATE sg_core sg_runtime)
target_compile_options(sg-replay PRIVATE ${SG_WARNINGS})

# Simulated car behind a pty, in real time, for running the real sg-controld
# against it (QNX VM or Linux). POSIX only.
if(NOT WIN32)
  add_executable(sg-simlink simlink_main.cpp)
  target_link_libraries(sg-simlink PRIVATE sg_sim)
  if(QNX OR CMAKE_SYSTEM_NAME STREQUAL "QNX")
    target_link_libraries(sg-simlink PRIVATE socket)
  endif()
  target_compile_options(sg-simlink PRIVATE ${SG_WARNINGS})
endif()
