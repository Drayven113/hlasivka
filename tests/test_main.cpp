#include "testing.h"

int main() {
  for (const auto& c : hlas_test::registry()) {
    const int before = hlas_test::failures();
    c.fn();
    std::printf("[%s] %s\n", hlas_test::failures() == before ? " ok " : "FAIL", c.name);
  }
  std::printf("%zu tests, %d failed checks\n", hlas_test::registry().size(), hlas_test::failures());
  return hlas_test::failures() == 0 ? 0 : 1;
}
