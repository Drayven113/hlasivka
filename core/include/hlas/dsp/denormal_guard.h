// RAII: flush-to-zero + denormals-are-zero for the scope (x86 SSE MXCSR); restores the previous state. No-op elsewhere.
#pragma once
#if defined(__SSE__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1)
#include <xmmintrin.h>
#define HLAS_HAVE_MXCSR 1
#endif

namespace hlas {

class DenormalGuard {
 public:
#ifdef HLAS_HAVE_MXCSR
  DenormalGuard() : prev_(_mm_getcsr()) { _mm_setcsr(prev_ | 0x8040u); }  // FTZ (bit 15) | DAZ (bit 6)
  ~DenormalGuard() { _mm_setcsr(prev_); }
 private:
  unsigned prev_;
#else
  DenormalGuard() = default;
#endif
  DenormalGuard(const DenormalGuard&) = delete;
  DenormalGuard& operator=(const DenormalGuard&) = delete;
};

}  // namespace hlas
