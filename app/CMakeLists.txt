file(GLOB_RECURSE HLAS_UI_FILES CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/ui/*")
list(FILTER HLAS_UI_FILES EXCLUDE REGEX "\\.(map|txt)$")

# Files are looked up by basename at runtime (BinaryData flattens directories), so UI file names must be unique.
set(_hlas_seen "")
foreach(_f IN LISTS HLAS_UI_FILES)
    get_filename_component(_n "${_f}" NAME)
    if(_n IN_LIST _hlas_seen)
        message(FATAL_ERROR "Duplicate UI file name '${_n}' — names under ui/ must be unique (BinaryData is flat).")
    endif()
    list(APPEND _hlas_seen "${_n}")
endforeach()
juce_add_binary_data(HlasUi HEADER_NAME HlasUiData.h NAMESPACE HlasUiData SOURCES ${HLAS_UI_FILES})
# Built-in soundboard sounds (synthesized by tools/gen_sounds.py).
file(GLOB HLAS_SOUND_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/sounds/*.wav)
juce_add_binary_data(HlasSounds HEADER_NAME HlasSoundsData.h NAMESPACE HlasSoundsData SOURCES ${HLAS_SOUND_FILES})
set_target_properties(HlasUi PROPERTIES POSITION_INDEPENDENT_CODE ON)

juce_add_gui_app(Hlasivka
  PRODUCT_NAME "Hlasivka"
  COMPANY_NAME "Filip Odvody"
  BUNDLE_ID "cz.odvodyfilip.hlasivka"
  ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.png"
  VERSION ${PROJECT_VERSION}
  NEEDS_WEB_BROWSER TRUE
  NEEDS_WEBVIEW2 TRUE
  NEEDS_CURL FALSE)

target_sources(Hlasivka PRIVATE
  src/Main.cpp src/MainComponent.cpp src/MainComponent.h src/GlobalHotkeys.cpp src/GlobalHotkeys.h src/SecondaryInput.cpp src/SecondaryInput.h src/CableSetup.cpp src/CableSetup.h src/I18n.h
  src/AudioEngine.cpp src/AudioEngine.h src/SecondaryOutput.cpp src/SecondaryOutput.h
  src/Soundboard.cpp src/Soundboard.h src/Recorder.cpp src/Recorder.h
  src/Storage.cpp src/Storage.h src/Bridge.cpp src/Bridge.h src/SelfTest.cpp src/SelfTest.h)

target_compile_definitions(Hlasivka PRIVATE
  JUCE_WEB_BROWSER=1
  JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
  JUCE_USE_CURL=0
  JUCE_ASIO=0
  JUCE_MODAL_LOOPS_PERMITTED=1
  JUCE_USE_MP3AUDIOFORMAT=1
  JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:Hlasivka,JUCE_PRODUCT_NAME>"
  JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}"
  JUCE_STRICT_REFCOUNTEDPOINTER=1)

target_link_libraries(Hlasivka PRIVATE
  HlasUi HlasSounds hlas_core
  juce::juce_gui_extra juce::juce_audio_utils juce::juce_audio_devices
  juce::juce_audio_formats juce::juce_dsp
  juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

if(MSVC)
  target_compile_options(Hlasivka PRIVATE /utf-8)  # Czech string literals in the sources are UTF-8
endif()

# Headless self test (storage, soundboard, engine offline render, bridge). JUCE needs an X display on Linux.
if(HLAS_BUILD_TESTS)
  find_program(HLAS_XVFB_RUN xvfb-run)
  if(WIN32 OR APPLE)
    add_test(NAME hlas_app_selftest COMMAND Hlasivka --selftest)
  elseif(HLAS_XVFB_RUN)
    add_test(NAME hlas_app_selftest COMMAND ${HLAS_XVFB_RUN} -a $<TARGET_FILE:Hlasivka> --selftest)
  else()
    message(WARNING "xvfb-run not found: hlas_app_selftest not registered")
  endif()
endif()
