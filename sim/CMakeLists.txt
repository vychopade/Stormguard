# Portable POSIX runtime helpers (TCP telemetry server, session recorder).
add_library(sg_runtime STATIC ../runtime/ndjson_server.cpp ../runtime/recorder.cpp)
target_include_directories(sg_runtime PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../runtime)
target_compile_options(sg_runtime PRIVATE ${SG_WARNINGS})

add_library(sg_sim STATIC scenario.cpp car_model.cpp sim_world.cpp sim_runner.cpp safety_metrics.cpp)
target_include_directories(sg_sim PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sg_sim PUBLIC sg_core)
target_compile_options(sg_sim PRIVATE ${SG_WARNINGS})

add_executable(sg-sim main.cpp)
target_link_libraries(sg-sim PRIVATE sg_sim sg_runtime)
target_compile_options(sg-sim PRIVATE ${SG_WARNINGS})

add_executable(sg-replay replay_main.cpp)
target_link_libraries(sg-replay PRIVATE sg_core sg_runtime)
target_compile_options(sg-replay PRIVATE ${SG_WARNINGS})
