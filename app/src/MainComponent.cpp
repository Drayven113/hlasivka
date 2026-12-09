#include "MainComponent.h"

#include "GlobalHotkeys.h"
#include "HlasUiData.h"

namespace
{
juce::String mimeFor (const juce::String& path)
{
    const auto ext = path.fromLastOccurrenceOf (".", false, false).toLowerCase();
    if (ext == "html") return "text/html";
    if (ext == "js" || ext == "mjs") return "text/javascript";
    if (ext == "css") return "text/css";
    if (ext == "json") return "application/json";
    if (ext == "svg") return "image/svg+xml";
    if (ext == "png") return "image/png";
    if (ext == "mp4") return "video/mp4";
    if (ext == "woff2") return "font/woff2";
    if (ext == "woff") return "font/woff";
    return "application/octet-stream";
}

std::optional<juce::WebBrowserComponent::Resource> provideResource (const juce::String& url)
{
    auto path = url.upToFirstOccurrenceOf ("?", false, false);
    if (path == "/" || path.isEmpty())
        path = "/index.html";

    const auto name = path.fromLastOccurrenceOf ("/", false, false);
    for (int i = 0; i < HlasUiData::namedResourceListSize; ++i)
    {
        if (name != HlasUiData::originalFilenames[i])
            continue;

        int size = 0;
        const auto* data = HlasUiData::getNamedResource (HlasUiData::namedResourceList[i], size);
        if (data == nullptr)
            break;

        const auto* bytes = reinterpret_cast<const std::byte*> (data);
        return juce::WebBrowserComponent::Resource { std::vector<std::byte> (bytes, bytes + size), mimeFor (name) };
    }
    return std::nullopt;
}
} // namespace

MainComponent::MainComponent()
{
    auto options = juce::WebBrowserComponent::Options{}
        .withNativeIntegrationEnabled()
        .withResourceProvider (provideResource)
        .withNativeFunction ("hlas", [this] (const juce::Array<juce::var>& args, auto done) { handleCall (args, std::move (done)); });

   #if JUCE_WINDOWS
    options = options
        .withBackend (juce::WebBrowserComponent::Options::Backend::webview2)
        .withWinWebView2Options (juce::WebBrowserComponent::Options::WinWebView2{}
            .withUserDataFolder (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                     .getChildFile ("Hlasivka").getChildFile ("WebView2")));
   #endif

    web = std::make_unique<juce::WebBrowserComponent> (options);
    addAndMakeVisible (*web);
    web->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());

    bridge = std::make_unique<Bridge> (Bridge::Options{});
    bridge->emit = [this] (const juce::String& event, const juce::var& payload)
    {
        web->emitEventIfBrowserIsVisible (juce::Identifier (event), payload);
    };

    setSize (1280, 800);
}

MainComponent::~MainComponent()
{
    bridge.reset();  // stops the engine before the web view goes away
}

void MainComponent::resized() { web->setBounds (getLocalBounds()); }

void MainComponent::parentHierarchyChanged()
{
    if (auto* peer = getPeer()) GlobalHotkeys::roundCorners (peer->getNativeHandle());
}

void MainComponent::handleCall (const juce::Array<juce::var>& args, juce::WebBrowserComponent::NativeFunctionCompletion done)
{
    const auto method = args.size() > 0 ? args[0].toString() : juce::String();
    const auto a = args.size() > 1 ? args[1] : juce::var();
    if (method.startsWith ("window.") && windowCommand) { done (windowCommand (method, a)); return; }
    bridge->call (method, a, [done = std::move (done)] (const juce::var& v) { done (v); });
}
