add_executable(hlas_tests test_main.cpp test_smoke.cpp)
target_link_libraries(hlas_tests PRIVATE hlas_core)
target_include_directories(hlas_tests PRIVATE .)
add_test(NAME hlas_tests COMMAND hlas_tests)
