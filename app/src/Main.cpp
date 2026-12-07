#include <juce_gui_extra/juce_gui_extra.h>

#include "MainComponent.h"
#include "SelfTest.h"

class HlasivkaApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }

    void initialise (const juce::String& commandLine) override
    {
        if (commandLine.contains ("--selftest"))  // headless engine/storage/soundboard checks, used by ctest
        {
            setApplicationReturnValue (runSelfTest());
            quit();
            return;
        }
        window = std::make_unique<MainWindow> (getApplicationName());
    }
    void shutdown() override                       { window.reset(); }
    void systemRequestedQuit() override            { quit(); }

private:
    class MainWindow final : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (const juce::String& name)
            : DocumentWindow (name, juce::Colour (0xff140a18), DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent(), true);
            setResizable (true, true);
            setResizeLimits (1000, 680, 10000, 10000);
            centreWithSize (1280, 800);
            setVisible (true);
        }

        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (HlasivkaApplication)
