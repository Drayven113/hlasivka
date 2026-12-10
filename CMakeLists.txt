cmake_minimum_required(VERSION 3.22)
project(Hlasivka VERSION 0.4.10 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# Sources are UTF-8 (Czech text); without this MSVC reads them as the ANSI code page and garbles every string.
if(MSVC)
  add_compile_options(/utf-8)
endif()

option(HLAS_BUILD_APP "Build the JUCE GUI app" ON)
option(HLAS_BUILD_TESTS "Build the core tests" ON)

add_subdirectory(third_party)
add_subdirectory(core)

if(HLAS_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(HLAS_BUILD_APP)
  include(FetchContent)
  FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW ON)
  FetchContent_MakeAvailable(JUCE)
  add_subdirectory(app)
endif()
