#include "GlobalHotkeys.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <mmsystem.h>
 #pragma comment(lib, "winmm.lib")
#endif

namespace
{
constexpr unsigned kAlt = 0x0001, kCtrl = 0x0002, kShift = 0x0004;  // == MOD_ALT / MOD_CONTROL / MOD_SHIFT
} // namespace

bool GlobalHotkeys::parse (const juce::String& key, unsigned& modifiers, unsigned& vk)
{
    modifiers = 0; vk = 0;
    auto parts = juce::StringArray::fromTokens (key.trim(), "+", "");
    if (key.endsWith ("+ ") || key == " ") parts.add ("Space");  // "Ctrl+ " = Ctrl+Space from the UI
    parts.trim(); parts.removeEmptyStrings();
    if (parts.isEmpty()) return false;
    const auto main = parts[parts.size() - 1];
    for (int i = 0; i < parts.size() - 1; ++i)
    {
        const auto m = parts[i].toLowerCase();
        if (m == "ctrl") modifiers |= kCtrl;
        else if (m == "alt") modifiers |= kAlt;
        else if (m == "shift") modifiers |= kShift;
        else return false;
    }
    const auto up = main.toUpperCase();
    if (up.length() == 1 && ((up[0] >= 'A' && up[0] <= 'Z') || (up[0] >= '0' && up[0] <= '9'))) { vk = static_cast<unsigned> (up[0]); return true; }
    if (up.startsWithChar ('F') && up.length() <= 3 && up.substring (1).containsOnly ("0123456789"))
    {
        const int n = up.substring (1).getIntValue();
        if (n >= 1 && n <= 24) { vk = 0x70u + static_cast<unsigned> (n - 1); return true; }
        return false;
    }
    static const std::pair<const char*, unsigned> named[] = {
        { "SPACE", 0x20 }, { "ENTER", 0x0D }, { "TAB", 0x09 }, { "INSERT", 0x2D }, { "DELETE", 0x2E }, { "HOME", 0x24 },
        { "END", 0x23 }, { "PAGEUP", 0x21 }, { "PAGEDOWN", 0x22 }, { "ARROWUP", 0x26 }, { "ARROWDOWN", 0x28 },
        { "ARROWLEFT", 0x25 }, { "ARROWRIGHT", 0x27 }, { "PAUSE", 0x13 }, { "SCROLLLOCK", 0x91 },
    };
    for (auto& [n, code] : named)
        if (up == n) { vk = code; return true; }
    return false;
}

#if JUCE_WINDOWS

struct GlobalHotkeys::Impl : private juce::Timer
{
    HWND hwnd = nullptr;
    WNDPROC oldProc = nullptr;
    std::vector<juce::String> actions;  // index = hotkey id - 1
    std::function<void (const juce::String&)> onAction;
    std::function<void (bool)> onPtt;
    unsigned pttMods = 0, pttVk = 0;
    bool pttDown = false;

    Impl()
    {
        hwnd = CreateWindowExW (0, L"STATIC", L"HlasivkaHotkeys", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW (nullptr), nullptr);
        if (hwnd != nullptr)
        {
            SetWindowLongPtrW (hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR> (this));
            oldProc = reinterpret_cast<WNDPROC> (SetWindowLongPtrW (hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR> (&proc)));
        }
    }
    ~Impl() override
    {
        stopTimer();
        unregisterAll();
        if (hwnd != nullptr) DestroyWindow (hwnd);
    }

    static LRESULT CALLBACK proc (HWND h, UINT msg, WPARAM wp, LPARAM lp)
    {
        auto* self = reinterpret_cast<Impl*> (GetWindowLongPtrW (h, GWLP_USERDATA));
        if (msg == WM_HOTKEY && self != nullptr)
        {
            const auto idx = static_cast<size_t> (wp) - 1;
            if (idx < self->actions.size() && self->onAction) self->onAction (self->actions[idx]);
            return 0;
        }
        return self != nullptr && self->oldProc != nullptr ? CallWindowProcW (self->oldProc, h, msg, wp, lp) : DefWindowProcW (h, msg, wp, lp);
    }

    void unregisterAll()
    {
        for (size_t i = 0; i < actions.size(); ++i) UnregisterHotKey (hwnd, static_cast<int> (i + 1));
        actions.clear();
    }

    static bool keyDown (unsigned vk) { return (GetAsyncKeyState (static_cast<int> (vk)) & 0x8000) != 0; }

    void timerCallback() override  // push-to-talk: hold detection RegisterHotKey can't provide
    {
        const bool mods = (! (pttMods & kCtrl) || keyDown (VK_CONTROL)) && (! (pttMods & kAlt) || keyDown (VK_MENU))
                       && (! (pttMods & kShift) || keyDown (VK_SHIFT));
        const bool down = mods && keyDown (pttVk);
        if (down != pttDown) { pttDown = down; if (onPtt) onPtt (down); }
    }

    juce::StringArray apply (const std::vector<Binding>& b, const juce::String& ptt)
    {
        unregisterAll();
        juce::StringArray failed;
        for (auto& x : b)
        {
            unsigned mods = 0, vk = 0;
            if (x.key.isEmpty()) continue;
            if (! parse (x.key, mods, vk)) { failed.add (x.key); continue; }
            actions.push_back (x.action);
            if (hwnd == nullptr || ! RegisterHotKey (hwnd, static_cast<int> (actions.size()), mods | MOD_NOREPEAT, vk))
            {
                failed.add (x.key);
                actions.back() = {};  // keep ids aligned; an empty action is ignored
            }
        }
        stopTimer(); pttVk = 0;
        if (ptt.isNotEmpty())
        {
            if (parse (ptt, pttMods, pttVk)) startTimer (15);
            else failed.add (ptt);
        }
        return failed;
    }
};

void GlobalHotkeys::roundCorners (void* h)
{
    // DwmSetWindowAttribute(DWMWA_WINDOW_CORNER_PREFERENCE = 33, DWMWCP_ROUND = 2); loaded dynamically (Win11+ only).
    using Fn = HRESULT (WINAPI*) (HWND, DWORD, LPCVOID, DWORD);
    if (auto dwm = LoadLibraryW (L"dwmapi.dll"))
    {
        if (auto fn = (Fn) GetProcAddress (dwm, "DwmSetWindowAttribute"))
        {
            const int pref = 2;
            fn (GetAncestor ((HWND) h, GA_ROOT), 33, &pref, sizeof (pref));
        }
        FreeLibrary (dwm);
    }
}

void GlobalHotkeys::playWavAsync (const void* wav)
{
    PlaySoundW (static_cast<LPCWSTR> (wav), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

GlobalHotkeys::GlobalHotkeys() : impl (std::make_unique<Impl>()) {}
GlobalHotkeys::~GlobalHotkeys() = default;
bool GlobalHotkeys::supported() { return true; }
juce::StringArray GlobalHotkeys::apply (const std::vector<Binding>& b, const juce::String& ptt,
                                        std::function<void (const juce::String&)> onAction, std::function<void (bool)> onPtt)
{
    impl->onAction = [cb = std::move (onAction)] (const juce::String& a) { if (a.isNotEmpty() && cb) cb (a); };
    impl->onPtt = std::move (onPtt);
    return impl->apply (b, ptt);
}
void GlobalHotkeys::clear() { impl->apply ({}, {}); }

#else

struct GlobalHotkeys::Impl {};
void GlobalHotkeys::roundCorners (void*) {}
void GlobalHotkeys::playWavAsync (const void*) {}
GlobalHotkeys::GlobalHotkeys() = default;
GlobalHotkeys::~GlobalHotkeys() = default;
bool GlobalHotkeys::supported() { return false; }
juce::StringArray GlobalHotkeys::apply (const std::vector<Binding>&, const juce::String&,
                                        std::function<void (const juce::String&)>, std::function<void (bool)>) { return {}; }
void GlobalHotkeys::clear() {}

#endif
