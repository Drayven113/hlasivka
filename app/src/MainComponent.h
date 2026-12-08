#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

#include "Bridge.h"

// Hosts the web UI (ui/ embedded as BinaryData) in a WebBrowserComponent and wires it to the Bridge.
class MainComponent final : public juce::Component
{
public:
    MainComponent();
    ~MainComponent() override;
    void resized() override;
    void parentHierarchyChanged() override;
    Bridge& getBridge() { return *bridge; }
    // Set by the window: handles the UI's "window.*" calls (own title bar, mini widget mode).
    std::function<juce::var (const juce::String&, const juce::var&)> windowCommand;

private:
    void handleCall (const juce::Array<juce::var>& args, juce::WebBrowserComponent::NativeFunctionCompletion done);

    std::unique_ptr<juce::WebBrowserComponent> web;
    std::unique_ptr<Bridge> bridge;
};
