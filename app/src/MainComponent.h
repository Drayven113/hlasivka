#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

// Hosts the web UI (ui/ embedded as BinaryData) in a WebBrowserComponent.
class MainComponent final : public juce::Component
{
public:
    MainComponent();
    void resized() override;

private:
    void handleCall (const juce::Array<juce::var>& args, juce::WebBrowserComponent::NativeFunctionCompletion done);

    std::unique_ptr<juce::WebBrowserComponent> web;
};
