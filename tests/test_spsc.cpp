// SPDX-License-Identifier: Apache-2.0
#include <thread>

#include "../qnx/common/spsc_ring.hpp"
#include "test.hpp"

TEST("spsc: records round trip in order; full ring rejects without corrupting") {
  static sg::SpscRing<std::uint8_t, 64> r;
  const std::uint8_t hdr[4] = {1, 2, 3, 4};
  const std::uint8_t pay[20] = {9, 8, 7};
  CHECK(r.push_block(hdr, 4, 20, pay));
  CHECK(r.push_block(hdr, 4, 20, pay));
  CHECK(!r.push_block(hdr, 4, 20, pay));  // 3 * 25 > 64
  std::uint8_t h[4], p[255], n = 0;
  CHECK(r.pop_block(h, 4, n, p));
  CHECK_EQ(n, 20);
  CHECK_EQ(h[3], 4);
  CHECK_EQ(p[0], 9);
  CHECK(r.pop_block(h, 4, n, p));
  CHECK(!r.pop_block(h, 4, n, p));
}

TEST("spsc: concurrent producer/consumer preserves sequence") {
  static sg::SpscRing<std::uint8_t, 1024> r;
  constexpr int kCount = 100000;
  std::thread prod([] {
    for (int i = 0; i < kCount;) {
      const std::uint8_t h[4] = {static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(i >> 8),
                                 static_cast<std::uint8_t>(i >> 16), 0};
      const std::uint8_t len = static_cast<std::uint8_t>(i % 37);
      std::uint8_t p[64];
      for (int k = 0; k < len; ++k) p[k] = static_cast<std::uint8_t>(i + k);
      if (r.push_block(h, 4, len, p)) ++i;
    }
  });
  int expected = 0;
  bool ok = true;
  while (expected < kCount) {
    std::uint8_t h[4], p[255], n;
    if (!r.pop_block(h, 4, n, p)) continue;
    const int v = h[0] | (h[1] << 8) | (h[2] << 16);
    if (v != expected || n != expected % 37) ok = false;
    for (int k = 0; k < n; ++k)
      if (p[k] != static_cast<std::uint8_t>(expected + k)) ok = false;
    ++expected;
  }
  prod.join();
  CHECK(ok);
}
