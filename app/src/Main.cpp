#include <juce_gui_extra/juce_gui_extra.h>

#include "GlobalHotkeys.h"
#include "MainComponent.h"
#include "SelfTest.h"

namespace
{
// Tray icon drawn in code (four voice bars, the app mark) so no image asset is needed.
juce::Image makeTrayImage()
{
    juce::Image img (juce::Image::ARGB, 32, 32, true);
    juce::Graphics g (img);
    const float xs[] = { 3, 10, 17, 24 }, hs[] = { 10, 20, 28, 14 };
    const juce::Colour cs[] = { juce::Colour (0xffff7a1a), juce::Colour (0xffffffff), juce::Colour (0xff10b3a3), juce::Colour (0xff7c5cff) };
    for (int i = 0; i < 4; ++i)
    {
        g.setColour (cs[i]);
        g.fillRoundedRectangle (xs[i], 16.0f - hs[i] / 2, 5.0f, hs[i], 2.5f);
    }
    return img;
}
} // namespace

class HlasivkaApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override          { return false; }  // one engine owns the devices

    void initialise (const juce::String& commandLine) override
    {
        if (commandLine.contains ("--selftest"))  // headless engine/storage/soundboard checks, used by ctest
        {
            setApplicationReturnValue (runSelfTest());
            quit();
            return;
        }
        window = std::make_unique<MainWindow> (getApplicationName(), ! commandLine.contains ("--minimized"));
    }
    void anotherInstanceStarted (const juce::String&) override { if (window != nullptr) window->showAndFocus(); }
    void shutdown() override                       { window.reset(); }
    void systemRequestedQuit() override            { quit(); }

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
            m.addItem ("Otevřít Hlasivku", [this] { if (onOpen) onOpen(); });
            m.addItem ("Ztlumit / zapnout mikrofon", [this] { if (onAction) onAction ("mute"); });
            m.addItem ("Další profil", [this] { if (onAction) onAction ("nextProfile"); });
            m.addItem ("Uložit posledních 30 s", [this] { if (onAction) onAction ("replay"); });
            m.addSeparator();
            m.addItem ("Ukončit", [] { juce::JUCEApplication::getInstance()->systemRequestedQuit(); });
            m.showMenuAsync ({});
        }
    };

    class MainWindow final : public juce::DocumentWindow
    {
    public:
        MainWindow (const juce::String& name, bool visible)
            : DocumentWindow (name, juce::Colour (0xffedf0f5), DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            content = new MainComponent();
            setContentOwned (content, true);
            setResizable (true, true);
            setResizeLimits (1000, 680, 10000, 10000);
            centreWithSize (1280, 800);

            auto& bridge = content->getBridge();
            bridge.onSystemSettingsChanged = [this] { applySystem(); };
            applySystem();
            setVisible (visible || tray == nullptr);  // --minimized only makes sense with a tray icon
        }

        void showAndFocus() { setVisible (true); setMinimised (false); toFront (true); }

        void closeButtonPressed() override
        {
            if (tray != nullptr) setVisible (false);  // keep the engine (virtual mic) running
            else juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        void applySystem()
        {
            auto& bridge = content->getBridge();
            const auto& s = bridge.appSettings();
            if (s.trayOnClose && tray == nullptr)
            {
                tray = std::make_unique<Tray>();
                const auto img = makeTrayImage();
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
                    "Tyto zkratky nejdou zaregistrovat (používá je jiná aplikace nebo nejsou podporované): " + failed.joinIntoString (", "));
        }

        MainComponent* content = nullptr;
        std::unique_ptr<Tray> tray;
        GlobalHotkeys hotkeys;
    };

    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (HlasivkaApplication)
