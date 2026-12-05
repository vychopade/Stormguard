// SPDX-License-Identifier: Apache-2.0
// libFuzzer target: the COBS + CRC-16 frame decoder that reads every byte
// from the car's MCU and the roadside unit. Invariants: no crash or
// over-read (ASan), and a frame is only reported when its stats say so.
#include <cstddef>
#include <cstdint>
#include <cstdlib>

#include "stormguard/protocol.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  using namespace sg;
  proto::StreamDecoder dec;
  std::uint32_t ok = 0;
  for (std::size_t i = 0; i < size; ++i) {
    proto::Decoded d;
    if (dec.push(data[i], d)) ++ok;
  }
  if (dec.stats().frames_ok != ok) std::abort();
  return 0;
}
