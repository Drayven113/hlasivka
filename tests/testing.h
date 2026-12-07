// Tiny in-house test framework: TEST(name), CHECK(cond), CHECK_NEAR(a,b,tol).
#pragma once
#include <cmath>
#include <cstdio>
#include <vector>

namespace hlas_test {
struct Case { const char* name; void (*fn)(); };
inline std::vector<Case>& registry() { static std::vector<Case> r; return r; }
inline int& failures() { static int f = 0; return f; }
struct Registrar { Registrar(const char* n, void (*f)()) { registry().push_back({n, f}); } };
}

#define TEST(name) \
  static void test_##name(); \
  static hlas_test::Registrar reg_##name(#name, test_##name); \
  static void test_##name()

#define CHECK(cond) \
  do { if (!(cond)) { ++hlas_test::failures(); \
    std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

#define CHECK_NEAR(a, b, tol) \
  do { const double a_ = (a), b_ = (b), t_ = (tol); \
    if (!(std::fabs(a_ - b_) <= t_)) { ++hlas_test::failures(); \
      std::printf("  FAIL %s:%d: %s ~ %s (%g vs %g, tol %g)\n", __FILE__, __LINE__, #a, #b, a_, b_, t_); } } while (0)
