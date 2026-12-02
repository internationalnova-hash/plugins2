
#include "PluginEditor.h"
#include "BinaryData.h"
#include <juce_gui_extra/juce_gui_extra.h>
#include <cstring>
#include "NovaLicenseGate.h"

NovaConsoleAudioProcessorEditor::NovaConsoleAudioProcessorEditor (NovaConsoleAudioProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p)
{
    webView = std::make_unique<SinglePageBrowser> (createWebOptions (*this));

    modeAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("console_mode"), modeRelay, nullptr);
    qualityAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("quality"), qualityRelay, nullptr);
    oversamplingAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("oversampling"), oversamplingRelay, nullptr);

    inputAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("input"), inputRelay, nullptr);
    outputAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("output"), outputRelay, nullptr);

    preampOnAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("preamp_on"), preampOnRelay, nullptr);
    driveAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("drive"), driveRelay, nullptr);
    colorAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("color"), colorRelay, nullptr);
    trimAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("trim"), trimRelay, nullptr);

    filterOnAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("filter_on"), filterOnRelay, nullptr);
    hpfAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("hpf"), hpfRelay, nullptr);
    lpfAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("lpf"), lpfRelay, nullptr);
    hpfSlopeAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("hpf_slope"), hpfSlopeRelay, nullptr);
    lpfSlopeAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("lpf_slope"), lpfSlopeRelay, nullptr);
    eqOnAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("eq_on"), eqOnRelay, nullptr);

    lowModeAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("eq_low_mode"), lowModeRelay, nullptr);
    highModeAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("eq_high_mode"), highModeRelay, nullptr);
    airModeAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("eq_air_mode"), airModeRelay, nullptr);

    compOnAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("comp_on"), compOnRelay, nullptr);
    compThresholdAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("comp_threshold"), compThresholdRelay, nullptr);
    compRatioAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("comp_ratio"), compRatioRelay, nullptr);
    compAttackAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("comp_attack"), compAttackRelay, nullptr);
    compReleaseAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("comp_release"), compReleaseRelay, nullptr);
    compMixAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("comp_mix"), compMixRelay, nullptr);
    compMakeupAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("comp_makeup"), compMakeupRelay, nullptr);
    compPunchAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("comp_punch"), compPunchRelay, nullptr);

    gateOnAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("gate_on"), gateOnRelay, nullptr);
    gateThresholdAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("gate_threshold"), gateThresholdRelay, nullptr);
    gateAttackAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("gate_attack"), gateAttackRelay, nullptr);
    gateHoldAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("gate_hold"), gateHoldRelay, nullptr);
    gateReleaseAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("gate_release"), gateReleaseRelay, nullptr);
    gateRangeAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("gate_range"), gateRangeRelay, nullptr);
    gateSmoothAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("gate_smooth"), gateSmoothRelay, nullptr);

    analogOnAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("analog_on"), analogOnRelay, nullptr);
    analogHeatAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("analog_heat"), analogHeatRelay, nullptr);
    analogDepthAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("analog_depth"), analogDepthRelay, nullptr);
    analogWidthAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("analog_width"), analogWidthRelay, nullptr);
    analogDriftAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("analog_drift"), analogDriftRelay, nullptr);
    analogCrosstalkAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("analog_crosstalk"), analogCrosstalkRelay, nullptr);
    analogNoiseAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("analog_noise"), analogNoiseRelay, nullptr);

    smartGainAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("smart_gain"), smartGainRelay, nullptr);
    focusModeAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("focus_mode"), focusModeRelay, nullptr);
    mixAssistAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("mix_assist"), mixAssistRelay, nullptr);
    sidechainModeAttachment = std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter ("sidechain_mode"), sidechainModeRelay, nullptr);
    for (size_t i = 0; i < eqBandRelays.size(); ++i)
        eqBandAttachments.push_back (std::make_unique<juce::WebSliderParameterAttachment> (*processorRef.apvts.getParameter (eqBandIds[i]), *eqBandRelays[i], nullptr));

    // Compact British console channel (design 1120 x 680), scales with the window
    setResizable (true, true);
    setResizeLimits (784, 476, 1680, 1020);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio (1120.0 / 680.0);
    setSize (1120, 680);

    addAndMakeVisible (*webView);

    const auto cacheBustedUrl = juce::WebBrowserComponent::getResourceProviderRoot()
                              + "/index.html?editorWidth=" + juce::String (getWidth())
                              + "&editorHeight=" + juce::String (getHeight())
                              + "&v=" + juce::String (juce::Time::getCurrentTime().toMilliseconds());
    webView->goToURL (cacheBustedUrl);

    startTimerHz (30);

    NovaLicenseOverlay::attachTo (*this);   // unlock screen until activated
}

NovaConsoleAudioProcessorEditor::~NovaConsoleAudioProcessorEditor()
{
    stopTimer();
    // The web view notifies its parameter relays as it closes, and the relays are members
    // declared after it (so destroyed before it): close the web view first while they exist.
    removeChildComponent (webView.get());
    webView.reset();
}

void NovaConsoleAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour::fromRGB (10, 10, 12));
}

void NovaConsoleAudioProcessorEditor::resized()
{
    if (webView != nullptr)
        webView->setBounds (getLocalBounds());
}

void NovaConsoleAudioProcessorEditor::timerCallback()
{
    if (webView == nullptr || ! webView->isVisible())
        return;

    const auto inLevel = processorRef.getInputMeter();
    const auto outLevel = processorRef.getOutputMeter();
    const auto grLevel = processorRef.getGainReductionMeter();

    const auto meterJs = "if (window.updateMeters) { window.updateMeters(" + juce::String (inLevel, 4)
                       + "," + juce::String (outLevel, 4)
                       + "," + juce::String (grLevel, 4)
                       + "); }";

    webView->evaluateJavascript (meterJs);
}

juce::WebBrowserComponent::Options NovaConsoleAudioProcessorEditor::createWebOptions (NovaConsoleAudioProcessorEditor& editor)
{
    auto options = juce::WebBrowserComponent::Options {};

   #if JUCE_WINDOWS
    options = options.withBackend (juce::WebBrowserComponent::Options::Backend::webview2)
                     .withWinWebView2Options (
                         juce::WebBrowserComponent::Options::WinWebView2 {}
                             .withUserDataFolder (juce::File::getSpecialLocation (juce::File::tempDirectory)
                                 .getChildFile ("NovaConsole")));
   #endif

    options = options.withNativeIntegrationEnabled()
                     .withResourceProvider ([&editor] (const juce::String& url)
                     {
                         return editor.getResource (url);
                     })
                     .withOptionsFrom (editor.modeRelay)
                     .withOptionsFrom (editor.qualityRelay)
                     .withOptionsFrom (editor.oversamplingRelay)
                     .withOptionsFrom (editor.inputRelay)
                     .withOptionsFrom (editor.outputRelay)
                     .withOptionsFrom (editor.preampOnRelay)
                     .withOptionsFrom (editor.driveRelay)
                     .withOptionsFrom (editor.colorRelay)
                     .withOptionsFrom (editor.trimRelay)
                     .withOptionsFrom (editor.filterOnRelay)
                     .withOptionsFrom (editor.hpfRelay)
                     .withOptionsFrom (editor.lpfRelay)
                     .withOptionsFrom (editor.hpfSlopeRelay)
                     .withOptionsFrom (editor.lpfSlopeRelay)
                     .withOptionsFrom (editor.eqOnRelay)
                     .withOptionsFrom (editor.lowModeRelay)
                     .withOptionsFrom (editor.highModeRelay)
                     .withOptionsFrom (editor.airModeRelay)
                     .withOptionsFrom (editor.compOnRelay)
                     .withOptionsFrom (editor.compThresholdRelay)
                     .withOptionsFrom (editor.compRatioRelay)
                     .withOptionsFrom (editor.compAttackRelay)
                     .withOptionsFrom (editor.compReleaseRelay)
                     .withOptionsFrom (editor.compMixRelay)
                     .withOptionsFrom (editor.compMakeupRelay)
                     .withOptionsFrom (editor.compPunchRelay)
                     .withOptionsFrom (editor.gateOnRelay)
                     .withOptionsFrom (editor.gateThresholdRelay)
                     .withOptionsFrom (editor.gateAttackRelay)
                     .withOptionsFrom (editor.gateHoldRelay)
                     .withOptionsFrom (editor.gateReleaseRelay)
                     .withOptionsFrom (editor.gateRangeRelay)
                     .withOptionsFrom (editor.gateSmoothRelay)
                     .withOptionsFrom (editor.analogOnRelay)
                     .withOptionsFrom (editor.analogHeatRelay)
                     .withOptionsFrom (editor.analogDepthRelay)
                     .withOptionsFrom (editor.analogWidthRelay)
                     .withOptionsFrom (editor.analogDriftRelay)
                     .withOptionsFrom (editor.analogCrosstalkRelay)
                     .withOptionsFrom (editor.analogNoiseRelay)
                     .withOptionsFrom (editor.smartGainRelay)
                     .withOptionsFrom (editor.focusModeRelay)
                     .withOptionsFrom (editor.mixAssistRelay)
                     .withOptionsFrom (editor.sidechainModeRelay);
    for (auto& r : editor.eqBandRelays)
        options = options.withOptionsFrom (*r);

    return options;
}

std::optional<juce::WebBrowserComponent::Resource> NovaConsoleAudioProcessorEditor::getResource (const juce::String& url)
{
    auto makeResource = [] (const char* data, int size, const char* mime)
    {
        std::vector<std::byte> bytes (static_cast<size_t> (size));
        std::memcpy (bytes.data(), data, static_cast<size_t> (size));

        return juce::WebBrowserComponent::Resource {
            std::move (bytes),
            juce::String (mime)
        };
    };

    const auto lowerUrl = url.toLowerCase();

    if (lowerUrl.contains ("index.html"))
        return makeResource (nova_console::index_html,
                             nova_console::index_htmlSize,
                             "text/html");

    // console/<file>: the strip's knob, lamp, switch and VU images
    if (lowerUrl.contains ("/console/"))
    {
        const auto file = url.fromLastOccurrenceOf ("/", false, false).upToFirstOccurrenceOf ("?", false, false);
        for (int i = 0; i < nova_console::namedResourceListSize; ++i)
            if (juce::String (nova_console::originalFilenames[i]) == file)
            {
                int size = 0;
                if (auto* data = nova_console::getNamedResource (nova_console::namedResourceList[i], size))
                    return makeResource (data, size, file.endsWithIgnoreCase (".jpg") ? "image/jpeg" : "image/png");
            }
        return std::nullopt;
    }

    if (lowerUrl.contains ("faceplate.jpg"))
        return makeResource (nova_console::faceplate_jpg, nova_console::faceplate_jpgSize, "image/jpeg");

    if (lowerUrl.contains ("desk-knob-red.png"))
        return makeResource (nova_console::deskknobred_png, nova_console::deskknobred_pngSize, "image/png");

    if (lowerUrl.contains ("black-knob.png"))
        return makeResource (nova_console::blackknob_png, nova_console::blackknob_pngSize, "image/png");

    if (lowerUrl.contains ("vu-face.jpg"))
        return makeResource (nova_console::vuface_jpg, nova_console::vuface_jpgSize, "image/jpeg");

    auto resourcePath = url.fromFirstOccurrenceOf (juce::WebBrowserComponent::getResourceProviderRoot(), false, false);
    resourcePath = resourcePath.upToFirstOccurrenceOf ("?", false, false);

    if (resourcePath.isEmpty() || resourcePath == "/")
        resourcePath = "/index.html";

    if (! resourcePath.startsWithChar ('/'))
        resourcePath = "/" + resourcePath;

    const auto lowerPath = resourcePath.toLowerCase();

    if (lowerPath == "/index.html" || lowerPath.endsWith ("/index.html"))
        return makeResource (nova_console::index_html,
                             nova_console::index_htmlSize,
                             "text/html");

    return std::nullopt;
}
