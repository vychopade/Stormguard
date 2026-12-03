// SPDX-License-Identifier: Apache-2.0
// Single-producer/single-consumer byte ring used to hand raw link bytes from
// the real-time rx thread to the non-real-time recorder thread without locks
// or allocation. Records are [header bytes][len:u8][payload]. Portable C++17;
// unit-tested on the host (tests/test_spsc.cpp).
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace sg {

template <typename T, std::size_t N>
class SpscRing {
  static_assert((N & (N - 1)) == 0, "N must be a power of two");
  static_assert(sizeof(T) == 1, "byte ring");

 public:
  /// Pushes header + length byte + payload as one record. Returns false (and
  /// writes nothing) if there is not enough space.
  bool push_block(const std::uint8_t* hdr, std::size_t hdr_len, std::uint8_t len,
                  const std::uint8_t* payload) {
    const std::size_t need = hdr_len + 1 + len;
    const std::size_t head = head_.load(std::memory_order_relaxed);
    const std::size_t tail = tail_.load(std::memory_order_acquire);
    if (N - (head - tail) < need) return false;
    std::size_t h = head;
    for (std::size_t i = 0; i < hdr_len; ++i) buf_[h++ & (N - 1)] = hdr[i];
    buf_[h++ & (N - 1)] = len;
    for (std::size_t i = 0; i < len; ++i) buf_[h++ & (N - 1)] = payload[i];
    head_.store(h, std::memory_order_release);
    return true;
  }

  /// Pops one record. `payload` must hold 255 bytes.
  bool pop_block(std::uint8_t* hdr, std::size_t hdr_len, std::uint8_t& len, std::uint8_t* payload) {
    const std::size_t tail = tail_.load(std::memory_order_relaxed);
    const std::size_t head = head_.load(std::memory_order_acquire);
    if (head == tail) return false;
    std::size_t t = tail;
    for (std::size_t i = 0; i < hdr_len; ++i) hdr[i] = buf_[t++ & (N - 1)];
    len = buf_[t++ & (N - 1)];
    for (std::size_t i = 0; i < len; ++i) payload[i] = buf_[t++ & (N - 1)];
    tail_.store(t, std::memory_order_release);
    return true;
  }

 private:
  T buf_[N]{};
  alignas(64) std::atomic<std::size_t> head_{0};
  alignas(64) std::atomic<std::size_t> tail_{0};
};

}  // namespace sg
