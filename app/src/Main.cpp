#include <juce_gui_extra/juce_gui_extra.h>
#include "I18n.h"

#include "CableSetup.h"
#include "GlobalHotkeys.h"
#include "HlasUiData.h"
#include "MainComponent.h"
#include "SelfTest.h"
#include "Splash.h"
#include "Storage.h"

namespace
{
juce::Image appIcon() { return juce::ImageCache::getFromMemory (HlasUiData::icon64_png, HlasUiData::icon64_pngSize); }

bool isHelperRun()
{
    const auto args = juce::JUCEApplicationBase::getCommandLineParameters();
    return args.contains ("--selftest") || args.contains ("--cable-setup");
}

// Tray / popup menus in the app palette instead of JUCE's default grey.
struct MenuLook final : juce::LookAndFeel_V4
{
    MenuLook()
    {
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xfff7f9fe));
        setColour (juce::PopupMenu::textColourId, juce::Colour (0xff1d2747));
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xffccdbfd));
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colour (0xff1d2747));
    }
    juce::Font getPopupMenuFont() override { return juce::FontOptions (15.0f); }
    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
        g.setColour (juce::Colour (0xffd7e3fc));
        g.drawRect (0, 0, w, h);
    }
    void getIdealPopupMenuItemSize (const juce::String& text, bool sep, int standardHeight, int& w, int& h) override
    {
        LookAndFeel_V4::getIdealPopupMenuItemSize (text, sep, standardHeight, w, h);
        if (! sep) h = 34;
        w += 24;
    }
};
} // namespace

class HlasivkaApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override          { return isHelperRun(); }  // one engine owns the devices

    void initialise (const juce::String& commandLine) override
    {
        if (commandLine.contains ("--cable-setup"))  // elevated VB-CABLE helper, see CableSetup.h
        {
            auto args = getCommandLineParameterArray();
            args.removeString ("--cable-setup");
            setApplicationReturnValue (CableSetup::runElevatedHelper (args));
            quit();
            return;
        }
        juce::LookAndFeel::setDefaultLookAndFeel (&menuLook);
        if (commandLine.contains ("--selftest"))  // headless engine/storage/soundboard checks, used by ctest
        {
            setApplicationReturnValue (runSelfTest());
            quit();
            return;
        }
        std::unique_ptr<SplashWindow> splash;
        if (! commandLine.contains ("--minimized"))  // autostart goes straight to the tray: no loading window, no sound
        {
            splash = std::make_unique<SplashWindow> (Storage (Storage::defaultRoot()).loadSettings().startupSound);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);  // let it paint before the web view blocks the thread
        }
        window = std::make_unique<MainWindow> (getApplicationName(), ! commandLine.contains ("--minimized"), std::move (splash));
    }
    MenuLook menuLook;
    void anotherInstanceStarted (const juce::String&) override { if (window != nullptr) window->showAndFocus(); }
    void shutdown() override                       { window.reset(); }
    void systemRequestedQuit() override            { if (window == nullptr || ! window->askBeforeQuit()) quit(); }

private:
    class Tray final : public juce::SystemTrayIconComponent
    {
    public:
        std::function<void()> onOpen;
        std::function<void (const juce::String&)> onAction;
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu()) { if (onOpen) onOpen(); return; }
            juce::PopupMenu m;
            m.addItem (T ("Otevřít Hlasivku", "Open Hlasivka"), [this] { if (onOpen) onOpen(); });
            m.addItem (T ("Ztlumit / zapnout mikrofon", "Mute / unmute mic"), [this] { if (onAction) onAction ("mute"); });
            m.addItem (T ("Další profil", "Next scene"), [this] { if (onAction) onAction ("nextProfile"); });
            m.addItem (T ("Uložit posledních 30 s", "Save last 30 s"), [this] { if (onAction) onAction ("replay"); });
            m.addSeparator();
            m.addItem (T ("Ukončit", "Quit"), [] { juce::JUCEApplication::getInstance()->systemRequestedQuit(); });
            m.setLookAndFeel (&getLookAndFeel());
            m.showMenuAsync ({});
        }
    };

    class MainWindow final : public juce::DocumentWindow
    {
    public:
        MainWindow (const juce::String& name, bool visible, std::unique_ptr<SplashWindow> loading)
            : DocumentWindow (name, juce::Colour (0xffedf0f5), DocumentWindow::allButtons), splash (std::move (loading))
        {
            if (splash != nullptr)  // invisible (but loading) until the UI is ready, then it fades in over the loading window
            {
                setAlpha (0.0f);
                splash->onDone = [this] { reveal(); };
            }
            // Own title bar, drawn by the web UI (drag / min / max / close go through window.* calls).
            setUsingNativeTitleBar (false);
            setTitleBarHeight (0);
            setIcon (appIcon());
            content = new MainComponent();
            setContentOwned (content, true);
            setResizable (true, false);
            setResizeLimits (kMinW, kMinH, 10000, 10000);
            centreWithSize (1360, 860);
            content->windowCommand = [this] (const juce::String& cmd, const juce::var& a) { return command (cmd, a); };

            auto& bridge = content->getBridge();
            bridge.onSystemSettingsChanged = [this] { applySystem(); };
            applySystem();
            setVisible (visible || tray == nullptr);  // --minimized only makes sense with a tray icon
        }

        void reveal()
        {
            auto& anim = juce::Desktop::getInstance().getAnimator();
            anim.animateComponent (this, getBounds(), 1.0f, 240, false, 1.0, 1.0);
            anim.fadeOut (splash.get(), 240);
            toFront (true);
            juce::Timer::callAfterDelay (400, [safe = juce::Component::SafePointer<MainWindow> (this)] { if (safe != nullptr) safe->splash.reset(); });
        }

        // Unsaved scene edits: bring the window up and let the UI ask (save / discard / stay) instead of quitting at once.
        bool askBeforeQuit()
        {
            if (content == nullptr || ! content->getBridge().hasUnsavedChanges()) return false;
            showAndFocus();
            content->getBridge().emit ("confirmQuit", juce::var());
            return true;
        }

        void showAndFocus() { setVisible (true); setMinimised (false); toFront (true); }

        void closeButtonPressed() override
        {
            if (tray != nullptr) setVisible (false);  // keep the engine (virtual mic) running
            else juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

        juce::BorderSize<int> getBorderThickness() const override { return isFullScreen() || mini ? juce::BorderSize<int>() : juce::BorderSize<int> (3); }

    private:
        static constexpr int kMinW = 980, kMinH = 640;
        bool mini = false;
        juce::Rectangle<int> fullBounds;

        juce::var command (const juce::String& cmd, const juce::var& a)
        {
            if (cmd == "window.minimize") setMinimised (true);
            else if (cmd == "window.toggleMaximize") setFullScreen (! isFullScreen());
            else if (cmd == "window.close") closeButtonPressed();
            else if (cmd == "window.quitNow") juce::JUCEApplication::quit();  // the UI already asked about unsaved changes
            else if (cmd == "window.drag") startNativeDrag();
            else if (cmd == "window.ready") { if (splash != nullptr) splash->markReady(); }
            else if (cmd == "window.mini")
            {
                const bool on = (bool) a["on"];
                if (on && mini && a.hasProperty ("height"))  // the widget grows for its pop-up lists
                    setSize (getWidth(), juce::jlimit (64, 520, (int) a["height"]));
                else if (on != mini)
                {
                    mini = on;
                    if (mini)
                    {
                        if (isFullScreen()) setFullScreen (false);
                        fullBounds = getBounds();
                        setResizeLimits (420, 64, 1000, 520);
                        const auto area = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getBounds())->userArea;
                        setBounds (area.getRight() - 700, area.getY() + 24, 680, 84);
                    }
                    else
                    {
                        setResizeLimits (kMinW, kMinH, 10000, 10000);
                        setBounds (fullBounds);
                    }
                    setAlwaysOnTop (mini);
                    resized();
                }
            }
            auto* o = new juce::DynamicObject();
            o->setProperty ("ok", true); o->setProperty ("maximized", isFullScreen()); o->setProperty ("mini", mini);
            return juce::var (o);
        }

        // Own title bar drag: follow the mouse until the button is released (JUCE swallows WM_NCLBUTTONDOWN/HTCAPTION).
        struct Dragger final : juce::Timer
        {
            MainWindow& w;
            juce::Point<int> grab;
            explicit Dragger (MainWindow& win) : w (win) {}
            void begin()
            {
                if (w.isFullScreen()) w.setFullScreen (false);
                grab = juce::Desktop::getMousePosition() - w.getPosition();
                startTimerHz (120);
            }
            void timerCallback() override
            {
                if (! juce::ModifierKeys::getCurrentModifiersRealtime().isLeftButtonDown()) { stopTimer(); return; }
                w.setTopLeftPosition (juce::Desktop::getMousePosition() - grab);
            }
        } dragger { *this };

        void startNativeDrag() { dragger.begin(); }

        void applySystem()
        {
            auto& bridge = content->getBridge();
            const auto& s = bridge.appSettings();
            if (s.trayOnClose && tray == nullptr)
            {
                tray = std::make_unique<Tray>();
                const auto img = appIcon();
                tray->setIconImage (img, img);
                tray->setIconTooltip ("Hlasivka");
                tray->onOpen = [this] { showAndFocus(); };
                tray->onAction = [&bridge] (const juce::String& a) { bridge.runAction (a); };
            }
            else if (! s.trayOnClose) tray.reset();

            if (! s.globalHotkeys || ! GlobalHotkeys::supported()) { hotkeys.clear(); return; }
            std::vector<GlobalHotkeys::Binding> b;
            juce::String ptt;
            if (auto* d = s.hotkeys.getDynamicObject())
                for (auto& p : d->getProperties())
                {
                    if (p.name.toString() == "ptt") ptt = p.value.toString();
                    else b.push_back ({ p.name.toString(), p.value.toString() });
                }
            for (auto& pad : bridge.engine().soundboard().pads())
                if (pad.hotkey.isNotEmpty()) b.push_back ({ "pad:" + pad.id, pad.hotkey });
            const auto failed = hotkeys.apply (b, ptt,
                [&bridge] (const juce::String& a) { bridge.runAction (a); },
                [&bridge] (bool down) { bridge.setPttDown (down); });
            if (! failed.isEmpty())
                juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Hlasivka",
                    T ("Tyto zkratky nejdou zaregistrovat (používá je jiná aplikace nebo nejsou podporované): ", "These shortcuts can't be registered (used by another app or unsupported): ") + failed.joinIntoString (", "));
        }

        std::unique_ptr<SplashWindow> splash;
        MainComponent* content = nullptr;
        std::unique_ptr<Tray> tray;
        GlobalHotkeys hotkeys;
    };

    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (HlasivkaApplication)
