#pragma once

#include <functional>
#include <memory>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

// System-wide hotkeys (Windows: RegisterHotKey on a message-only window; push-to-talk by polling the key state).
// Other platforms: a no-op that reports supported() == false.
class GlobalHotkeys
{
public:
    struct Binding { juce::String action, key; };  // key in UI format, e.g. "Ctrl+Shift+M", "F5", "K"

    GlobalHotkeys();
    ~GlobalHotkeys();

    static bool supported();
    // Replaces all registrations. Returns the keys that could not be registered (taken by another app or unparseable).
    juce::StringArray apply (const std::vector<Binding>& bindings, const juce::String& pttKey,
                             std::function<void (const juce::String& action)> onAction,
                             std::function<void (bool down)> onPtt);
    void clear();

    // Parses "Ctrl+Alt+Shift+X" into Windows modifier flags + virtual key. Exposed for the selftest. Returns false if invalid.
    static bool parse (const juce::String& key, unsigned& modifiers, unsigned& vk);

    // Window helpers for the frameless main window (Windows only; no-ops elsewhere).
    static void roundCorners (void* nativeHandle);     // Windows 11 rounded corners + shadow
    static void playWavAsync (const void* wavInMemory);  // plays a WAV that stays in memory (binary data) without blocking

    struct Impl;
private:
    std::unique_ptr<Impl> impl;
};
