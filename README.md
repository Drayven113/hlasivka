# Hlasivka

Windows voice-processing app: C++20 core (`core/`), JUCE 9 shell (`app/`), web UI in WebView2 (`ui/`).

Build (Linux or Windows):

    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j2 && ctest --test-dir build --output-on-failure

Use `-DFETCHCONTENT_SOURCE_DIR_JUCE=<path>` to reuse a local JUCE 9.0.7 checkout.

Windows: `JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING` needs the WebView2 NuGet package where JUCE looks for it:

    nuget install Microsoft.Web.WebView2 -OutputDirectory %USERPROFILE%\AppData\Local\PackageManagement\NuGet\Packages

`ui/juce/index.js` is JUCE's frontend library (copied from `juce_gui_extra/native/typescript/webview-interop/dist`), under the JUCE licence.
