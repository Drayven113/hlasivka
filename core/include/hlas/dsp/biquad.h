// RBJ cookbook biquad, transposed direct form II (double precision state: stable for low-frequency HPFs).
#pragma once

namespace hlas {

class Biquad {
 public:
  void prepare(double sampleRate, int maxBlock);
  void reset() { z1_ = z2_ = 0.0; }
  void process(float* data, int n);
  float processSample(float x) {
    const double in = x;
    const double y = b0_ * in + z1_;
    z1_ = b1_ * in - a1_ * y + z2_;
    z2_ = b2_ * in - a2_ * y;
    return static_cast<float>(y);
  }

  // Coefficient setters (call prepare() first so the sample rate is known). Cheap, allocation free.
  void setLowpass(double f, double q);
  void setHighpass(double f, double q);
  void setBandpass(double f, double q);  // constant 0 dB peak gain
  void setPeaking(double f, double gainDb, double q);
  void setLowShelf(double f, double gainDb, double q);
  void setHighShelf(double f, double gainDb, double q);
  void setNotch(double f, double q);
  void setPassthrough() { b0_ = 1.0; b1_ = b2_ = a1_ = a2_ = 0.0; }

  double magnitudeDb(double freq) const;

 private:
  void set(double b0, double b1, double b2, double a0, double a1, double a2);
  double sr_ = 48000.0;
  double b0_ = 1.0, b1_ = 0.0, b2_ = 0.0, a1_ = 0.0, a2_ = 0.0;
  double z1_ = 0.0, z2_ = 0.0;
};

}  // namespace hlas
