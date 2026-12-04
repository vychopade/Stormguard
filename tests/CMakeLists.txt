add_executable(sg_tests
  test_main.cpp
  test_protocol.cpp
  test_signal_estimator.cpp
  test_hazard.cpp
  test_envelope.cpp
  test_vehicle.cpp
  test_control.cpp
  test_system.cpp
  test_spsc.cpp
)
find_package(Threads REQUIRED)
target_link_libraries(sg_tests PRIVATE Threads::Threads)
target_link_libraries(sg_tests PRIVATE sg_core sg_sim sg_runtime)
target_compile_options(sg_tests PRIVATE ${SG_WARNINGS})
add_test(NAME unit COMMAND sg_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

# Every scenario in scenarios/ must meet its own `expect` lines.
file(GLOB SG_SCENARIOS ${CMAKE_SOURCE_DIR}/scenarios/*.scn)
foreach(scn ${SG_SCENARIOS})
  get_filename_component(stem ${scn} NAME_WE)
  add_test(NAME scenario_${stem} COMMAND sg-sim ${scn} --fast --quiet)
  # Recorded link bytes + operator inputs must reproduce identical decisions.
  add_test(NAME replay_${stem} COMMAND ${CMAKE_SOURCE_DIR}/scripts/replay_check.sh ${CMAKE_BINARY_DIR} ${scn})
endforeach()

# Predictive envelope must beat the reactive baseline on ground-truth
# overspeed wherever the scenario contains ice, without losing more than 40 %
# of its mobility.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME policy_ab COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/eval_policies.py
           $<TARGET_FILE:sg-sim> ${CMAKE_SOURCE_DIR}/scenarios --check)
endif()
