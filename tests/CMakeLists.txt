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
  test_devtext.cpp
  test_operator.cpp
  test_fuzz.cpp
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
# overspeed wherever the scenario contains ice, keeping at least 75 % of the
# reactive safe mobility (AC-13), with and without the optional IR sensor.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME policy_ab COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/eval_policies.py
           $<TARGET_FILE:sg-sim> ${CMAKE_SOURCE_DIR}/scenarios --check)
  # Headline numbers in the docs must match the test count and the A/B table.
  add_test(NAME docs_consistency COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_docs.py
           $<TARGET_FILE:sg_tests> ${CMAKE_SOURCE_DIR})
  # Hardware bring-up tools (sglog decoder, telemetry logger) against a sim recording.
  add_test(NAME hw_tools COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/hw/test_hw_tools.py
           $<TARGET_FILE:sg-sim> ${CMAKE_SOURCE_DIR})
  # Benchmark report arithmetic (scheduling CSVs) on a fixture.
  add_test(NAME bench_report COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/bench/test_report.py)
endif()
# Log parsing and CSV/JSON output of the on-target fault suite, on fixtures.
add_test(NAME bench_fault_lib COMMAND sh ${CMAKE_SOURCE_DIR}/scripts/bench/test_fault_lib.sh)
