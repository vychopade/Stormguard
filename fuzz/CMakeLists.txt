# libFuzzer targets (clang only): cmake -S . -B build-fuzz -DSG_FUZZ=ON -DCMAKE_CXX_COMPILER=clang++
# Run with scripts/fuzz.sh. The seeded fuzz tests in tests/test_fuzz.cpp run in every build.
foreach(t decoder command scenario devtext)
  add_executable(fuzz_${t} fuzz_${t}.cpp)
  target_link_options(fuzz_${t} PRIVATE -fsanitize=fuzzer)
endforeach()
target_link_libraries(fuzz_decoder PRIVATE sg_core)
target_link_libraries(fuzz_command PRIVATE sg_core)
target_link_libraries(fuzz_scenario PRIVATE sg_sim)
target_include_directories(fuzz_scenario PRIVATE ${PROJECT_SOURCE_DIR}/sim)
target_link_libraries(fuzz_devtext PRIVATE sg_runtime)
target_include_directories(fuzz_devtext PRIVATE ${PROJECT_SOURCE_DIR}/runtime)
