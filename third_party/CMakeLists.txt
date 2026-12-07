# Vendored third-party libraries. Header-only libs use their own include dirs;
# their upstream CMakeLists are NOT used (they fetch from the network).

# RNNoise v0.1.1 (BSD)
add_library(hlas_rnnoise STATIC
  rnnoise/src/denoise.c rnnoise/src/rnn.c rnnoise/src/rnn_data.c
  rnnoise/src/pitch.c rnnoise/src/kiss_fft.c rnnoise/src/celt_lpc.c)
target_include_directories(hlas_rnnoise PUBLIC rnnoise/include PRIVATE rnnoise/src)
set_target_properties(hlas_rnnoise PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET default)
if(MSVC)
  target_compile_definitions(hlas_rnnoise PRIVATE _USE_MATH_DEFINES)
  target_compile_options(hlas_rnnoise PRIVATE /w)
else()
  target_compile_options(hlas_rnnoise PRIVATE -w)
endif()

# libebur128 (MIT)
if(WIN32)
  set(HLAS_EBUR128_ONCE ebur128/ebur128/once.windows.c)
else()
  set(HLAS_EBUR128_ONCE ebur128/ebur128/once.pthread.c)
endif()
add_library(hlas_ebur128 STATIC libebur128/ebur128/ebur128.c libebur128/${HLAS_EBUR128_ONCE})
target_include_directories(hlas_ebur128 PUBLIC libebur128/ebur128 PRIVATE libebur128/ebur128/queue)
set_target_properties(hlas_ebur128 PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_definitions(hlas_ebur128 PRIVATE _USE_MATH_DEFINES)
  target_compile_options(hlas_ebur128 PRIVATE /w)
else()
  target_compile_options(hlas_ebur128 PRIVATE -w)
  target_link_libraries(hlas_ebur128 PUBLIC m)
endif()

# signalsmith-stretch + signalsmith-linear (MIT, header-only)
add_library(hlas_signalsmith INTERFACE)
target_include_directories(hlas_signalsmith SYSTEM INTERFACE
  signalsmith-stretch/include signalsmith-linear/include)
