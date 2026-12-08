// UI language for user-facing strings produced in C++ (Czech or English). Set once by the app; read anywhere.
#pragma once
#include <atomic>

namespace hlas {
inline std::atomic<bool> gEnglish{false};
inline const char* L(const char* cs, const char* en) { return gEnglish.load(std::memory_order_relaxed) ? en : cs; }
}  // namespace hlas
