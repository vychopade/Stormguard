// SPDX-License-Identifier: Apache-2.0
// Minimal self-contained test harness (no external dependency).
#pragma once

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace sgt {

struct Case {
  const char* name;
  std::function<void()> fn;
};
inline std::vector<Case>& registry() {
  static std::vector<Case> r;
  return r;
}
inline int& failures() {
  static int f = 0;
  return f;
}
struct Register {
  Register(const char* n, std::function<void()> f) { registry().push_back({n, std::move(f)}); }
};

inline int run_all(int argc, char** argv) {
  const std::string filter = argc > 1 ? argv[1] : "";
  int run = 0, failed_cases = 0;
  for (auto& c : registry()) {
    if (!filter.empty() && std::string(c.name).find(filter) == std::string::npos) continue;
    const int before = failures();
    c.fn();
    ++run;
    if (failures() != before) {
      ++failed_cases;
      std::printf("FAIL  %s\n", c.name);
    } else {
      std::printf("ok    %s\n", c.name);
    }
  }
  std::printf("\n%d test cases, %d failed, %d failed checks\n", run, failed_cases, failures());
  return failed_cases == 0 && run > 0 ? 0 : 1;
}

}  // namespace sgt

#define SG_CAT2(a, b) a##b
#define SG_CAT(a, b) SG_CAT2(a, b)
#define TEST(name)                                                         \
  static void SG_CAT(test_fn_, __LINE__)();                                \
  static ::sgt::Register SG_CAT(test_reg_, __LINE__)(name, SG_CAT(test_fn_, __LINE__)); \
  static void SG_CAT(test_fn_, __LINE__)()

#define CHECK(cond)                                                                 \
  do {                                                                              \
    if (!(cond)) {                                                                  \
      std::printf("  %s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond);        \
      ++::sgt::failures();                                                          \
    }                                                                               \
  } while (0)

#define CHECK_EQ(a, b)                                                              \
  do {                                                                              \
    const auto _va = (a);                                                           \
    const auto _vb = (b);                                                           \
    if (!(_va == _vb)) {                                                            \
      std::printf("  %s:%d: CHECK_EQ(%s, %s) failed: %s vs %s\n", __FILE__, __LINE__, #a, #b, \
                  std::to_string(_va).c_str(), std::to_string(_vb).c_str());        \
      ++::sgt::failures();                                                          \
    }                                                                               \
  } while (0)

#define CHECK_NEAR(a, b, tol)                                                       \
  do {                                                                              \
    const double _va = static_cast<double>(a);                                      \
    const double _vb = static_cast<double>(b);                                      \
    if (!(std::fabs(_va - _vb) <= (tol))) {                                         \
      std::printf("  %s:%d: CHECK_NEAR(%s, %s) failed: %g vs %g (tol %g)\n", __FILE__, __LINE__, \
                  #a, #b, _va, _vb, static_cast<double>(tol));                      \
      ++::sgt::failures();                                                          \
    }                                                                               \
  } while (0)
