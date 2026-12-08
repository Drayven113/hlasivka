add_library(hlas_core STATIC
  src/version.cpp
  src/dsp/biquad.cpp src/dsp/gate.cpp src/dsp/compressor.cpp src/dsp/limiter.cpp
  src/dsp/deesser.cpp src/dsp/deplosive.cpp src/dsp/parametric_eq.cpp src/dsp/saturation.cpp
  src/dsp/spectral_noise_reducer.cpp src/dsp/denoiser.cpp src/dsp/loudness_meter.cpp src/dsp/leveler.cpp
  src/analysis/pitch_detector.cpp src/analysis/spectrum.cpp src/fx/pitch_shifter.cpp src/fx/autotune.cpp src/fx/harmonizer.cpp
  src/fx/reverb.cpp src/fx/voice_fx.cpp src/fx/effects_rack.cpp
  src/voice_chain.cpp src/json.cpp src/profile_json.cpp src/calibration.cpp src/coach.cpp)
target_include_directories(hlas_core PUBLIC include)
target_link_libraries(hlas_core PUBLIC hlas_rnnoise hlas_ebur128 hlas_signalsmith)
if(MSVC)
  target_compile_options(hlas_core PRIVATE /W4 /utf-8)
else()
  target_compile_options(hlas_core PRIVATE -Wall -Wextra)
endif()
