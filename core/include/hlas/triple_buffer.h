// Lock-free single-producer / single-consumer triple buffer. write() on the UI thread, readLatest() on the
// audio thread. Neither allocates; the consumer copies into a caller-owned T.
#pragma once
#include <atomic>

namespace hlas {

template <class T>
class TripleBuffer {
 public:
  void write(const T& v) {
    buf_[w_] = v;
    w_ = mid_.exchange(w_ | kDirty, std::memory_order_acq_rel) & 3;
  }
  // Copies the newest value into `out` and returns true if something new was written since the last call.
  bool readLatest(T& out) {
    if (!(mid_.load(std::memory_order_acquire) & kDirty)) return false;
    r_ = mid_.exchange(r_, std::memory_order_acq_rel) & 3;
    out = buf_[r_];
    return true;
  }

 private:
  static constexpr int kDirty = 4;
  T buf_[3]{};
  int w_ = 0, r_ = 2;           // producer / consumer private slots
  std::atomic<int> mid_{1};     // shared slot index | dirty flag
};

}  // namespace hlas
