add_executable(hlas_tests test_main.cpp test_smoke.cpp
  test_dsp_filters.cpp test_dsp_dynamics.cpp test_dsp_fx.cpp test_dsp_spectral.cpp test_dsp_blocksize.cpp
  test_params.cpp test_chain.cpp test_pitch.cpp test_fx.cpp test_calibration.cpp test_coach.cpp)
find_package(Threads REQUIRED)
target_link_libraries(hlas_tests PRIVATE hlas_core Threads::Threads)
target_include_directories(hlas_tests PRIVATE .)
add_test(NAME hlas_tests COMMAND hlas_tests)
