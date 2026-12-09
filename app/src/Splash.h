// Small borderless loading window: shown while the web UI loads, then the main window fades in.
// No title bar, no close button, no taskbar entry. Drawn natively so there is never a white web view or a blurry video frame.
#pragma once

#include <functional>

#include <juce_gui_basics/juce_gui_basics.h>

#include "GlobalHotkeys.h"
#include "HlasUiData.h"

class SplashWindow final : public juce::Component, private juce::Timer
{
public:
    std::function<void()> onDone;  // the UI is ready and the minimum time has passed

    explicit SplashWindow (bool withSound)
    {
        const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        const float scale = display != nullptr ? static_cast<float> (display->scale) : 1.0f;
        // Pre-scaled to the exact physical size (two steps), so the 512 px logo stays crisp on any display scale.
        const int px = juce::roundToInt (kLogo * scale);
        logo = juce::ImageCache::getFromMemory (HlasUiData::logo512_png, HlasUiData::logo512_pngSize)
                   .rescaled (256, 256, juce::Graphics::highResamplingQuality)
                   .rescaled (px, px, juce::Graphics::highResamplingQuality);
        wordmark = juce::Font (juce::FontOptions (juce::Typeface::createSystemTypefaceFor (HlasUiData::urbanist700_ttf, HlasUiData::urbanist700_ttfSize)).withHeight (36.0f));

        setOpaque (true);
        setSize (kW, kH);
        if (display != nullptr) setTopLeftPosition (display->userArea.getCentre() - juce::Point<int> (kW / 2, kH / 2));
        addToDesktop (0);  // plain popup: no title bar, no taskbar button
        setAlwaysOnTop (true);
        setVisible (true);
        if (auto* peer = getPeer()) GlobalHotkeys::roundCorners (peer->getNativeHandle());

        startMs = juce::Time::getMillisecondCounter();
        if (withSound) GlobalHotkeys::playWavAsync (HlasUiData::splashwhoosh_wav);
        startTimerHz (60);
    }

    void markReady() { ready = true; }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff4f8ff), 0.0f, 0.0f, juce::Colour (0xffd7e3fc), 0.0f, b.getBottom(), false));
        g.fillRect (b);
        g.setColour (juce::Colour (0xffc1d3fe));
        g.drawRect (b, 1.0f);

        g.drawImage (logo, juce::Rectangle<float> (b.getCentreX() - kLogo * 0.5f, 30.0f, (float) kLogo, (float) kLogo), juce::RectanglePlacement::stretchToFit);
        g.setColour (juce::Colour (0xff1d2747));
        g.setFont (wordmark);
        g.drawText ("Hlasivka", getLocalBounds().withTrimmedTop (156).withHeight (46), juce::Justification::centred);

        // A voice level meter as the progress sign: bars rise and fall in a wave, the middle is tallest.
        const float t = static_cast<float> (juce::Time::getMillisecondCounter() - startMs) * 0.001f;
        constexpr int n = 11;
        constexpr float bw = 6.0f, gap = 7.0f;
        const float x0 = b.getCentreX() - (n * bw + (n - 1) * gap) * 0.5f, cy = 240.0f;
        for (int i = 0; i < n; ++i)
        {
            const float env = 1.0f - 0.55f * std::abs (static_cast<float> (i - n / 2)) / static_cast<float> (n / 2);
            const float h = 6.0f + 34.0f * env * (0.5f + 0.5f * std::sin (t * 6.0f - static_cast<float> (i) * 0.6f));
            g.setColour (juce::Colour (0xff98b1ff).interpolatedWith (juce::Colour (0xff4660e6), static_cast<float> (i) / (n - 1)));
            g.fillRoundedRectangle (x0 + static_cast<float> (i) * (bw + gap), cy - h * 0.5f, bw, h, bw * 0.5f);
        }
    }

private:
    static constexpr int kW = 440, kH = 280, kLogo = 120;
    static constexpr juce::uint32 kMinMs = 1700, kMaxMs = 12000;  // long enough for the whoosh, never holds the app hostage

    void timerCallback() override
    {
        repaint();
        const auto el = juce::Time::getMillisecondCounter() - startMs;
        if (! done && ((ready && el >= kMinMs) || el >= kMaxMs))
        {
            done = true;
            if (onDone) onDone();
        }
    }

    juce::Image logo;
    juce::Font wordmark { juce::FontOptions() };
    juce::uint32 startMs = 0;
    bool ready = false, done = false;
};
