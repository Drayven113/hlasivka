// EBU R128 / BS.1770 loudness (libebur128) for a single channel. Histogram mode keeps memory bounded so
// process() never allocates. process() only reads the audio.
#pragma once

namespace hlas {

class LoudnessMeter {
 public:
  LoudnessMeter() = default;
  ~LoudnessMeter();
  LoudnessMeter(const LoudnessMeter&) = delete;
  LoudnessMeter& operator=(const LoudnessMeter&) = delete;

  // dualMono=false: the single channel is measured as one channel (a 1 kHz sine at -20 dBFS = -23 LUFS).
  // dualMono=true: counted twice, i.e. the loudness of the mono signal played on both stereo channels (+3 LU).
  void prepare(double sampleRate, int maxBlock, bool dualMono = false);
  void reset();  // allocates (see .cpp): control thread only
  void process(float* data, int n);  // data is not modified

  double momentaryLufs() const;
  double shortTermLufs() const;
  double integratedLufs() const;
  double truePeakDb() const;  // dBTP since reset

 private:
  void* st_ = nullptr;  // ebur128_state* (opaque: its header typedefs an anonymous struct)
  double sr_ = 48000.0;
  bool dualMono_ = false;
};

}  // namespace hlas
