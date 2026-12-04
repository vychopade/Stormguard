# Portable safety core: no OS dependencies. Built for the host, for QNX, and
# (protocol + mcu_safety only) for the RP2350 firmware.
add_library(sg_core STATIC
  src/types.cpp
  src/protocol.cpp
  src/signal.cpp
  src/estimator.cpp
  src/hazard.cpp
  src/supervisor.cpp
  src/controller.cpp
  src/envelope.cpp
  src/vehicle.cpp
  src/operator.cpp
  src/mcu_safety.cpp
  src/stats.cpp
  src/control_core.cpp
  src/telemetry.cpp
)
target_include_directories(sg_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(sg_core PRIVATE ${SG_WARNINGS})
