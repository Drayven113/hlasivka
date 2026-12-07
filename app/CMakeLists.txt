file(GLOB_RECURSE HLAS_UI_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/ui/*")
list(FILTER HLAS_UI_FILES EXCLUDE REGEX "\\.map$")

# Files are looked up by basename at runtime (BinaryData flattens directories), so UI file names must be unique.
juce_add_binary_data(HlasUi HEADER_NAME HlasUiData.h NAMESPACE HlasUiData SOURCES ${HLAS_UI_FILES})
set_target_properties(HlasUi PROPERTIES POSITION_INDEPENDENT_CODE ON)

juce_add_gui_app(Hlasivka
  PRODUCT_NAME "Hlasivka"
  COMPANY_NAME "Filip Odvody"
  VERSION ${PROJECT_VERSION}
  NEEDS_WEB_BROWSER TRUE
  NEEDS_WEBVIEW2 TRUE
  NEEDS_CURL FALSE)

target_sources(Hlasivka PRIVATE src/Main.cpp src/MainComponent.cpp src/MainComponent.h)

target_compile_definitions(Hlasivka PRIVATE
  JUCE_WEB_BROWSER=1
  JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
  JUCE_USE_CURL=0
  JUCE_ASIO=0
  JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:Hlasivka,JUCE_PRODUCT_NAME>"
  JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}"
  JUCE_STRICT_REFCOUNTEDPOINTER=1)

target_link_libraries(Hlasivka PRIVATE
  HlasUi hlas_core
  juce::juce_gui_extra juce::juce_audio_utils juce::juce_audio_devices
  juce::juce_audio_formats juce::juce_dsp
  juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
