#include "PluginEditor.h"
#include "BinaryData.h"
#include "NovaLicenseGate.h"
#include <cstring>

using NativeArgs = const juce::Array<juce::var>&;
using Completion = juce::WebBrowserComponent::NativeFunctionCompletion;

static constexpr int kW = 1100, kH = 720;
static const char* kParamIds[] = { "mode", "rate", "repeats", "accel", "gate", "fadein", "pitch", "pan", "filter", "phone", "chorus", "swell", "tape", "output", "click" };

NovaStutterAudioProcessorEditor::NovaStutterAudioProcessorEditor (NovaStutterAudioProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p)
{
    webView = std::make_unique<SinglePageBrowser> (createWebOptions());
    addAndMakeVisible (*webView);
    webView->goToURL (juce::WebBrowserComponent::getResourceProviderRoot() + "index.html?v=" + juce::String (juce::Time::getCurrentTime().toMilliseconds()));

    setResizable (true, true);
    setResizeLimits (kW * 6 / 10, kH * 6 / 10, kW * 3 / 2, kH * 3 / 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) kW / kH);
    setSize (kW, kH);
    startTimerHz (30);
    NovaLicenseOverlay::attachTo (*this);
}

NovaStutterAudioProcessorEditor::~NovaStutterAudioProcessorEditor()
{
    stopTimer();
    processorRef.previewOn = false;
    processorRef.captureOn = false;
}

void NovaStutterAudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll (juce::Colour::fromRGB (3, 6, 14)); }
void NovaStutterAudioProcessorEditor::resized() { if (webView != nullptr) webView->setBounds (getLocalBounds()); }

static juce::String dbOrNull (float gain) { return gain > 1.0e-6f ? juce::String (juce::Decibels::gainToDecibels (gain), 1) : juce::String ("null"); }

void NovaStutterAudioProcessorEditor::timerCallback()
{
    if (webView == nullptr || ! webView->isVisible()) return;
    auto& p = processorRef;
    juce::String params;
    for (auto* id : kParamIds)
        params << (params.isEmpty() ? "" : ",") << "\"" << id << "\":" << juce::String (p.apvts.getRawParameterValue (id)->load(), 2);
    juce::String js;
    js << "if (window.novaStutterUpdate) window.novaStutterUpdate({"
       << "\"capture\":" << p.captureState.load()
       << ",\"renderVersion\":" << p.renderVersion.load()
       << ",\"captureVersion\":" << p.captureVersion.load()
       << ",\"hostBpm\":" << juce::String (p.hostBpm.load(), 2)
       << ",\"preview\":" << (p.previewOn.load() ? "true" : "false")
       << ",\"playCapture\":" << (p.captureOn.load() ? "true" : "false")
       << ",\"playPos\":" << juce::String (p.playPos.load(), 4)
       << ",\"outL\":" << dbOrNull (NovaStutterAudioProcessor::take (p.outL))
       << ",\"outR\":" << dbOrNull (NovaStutterAudioProcessor::take (p.outR))
       << ",\"program\":" << p.currentProgram.load()
       << ",\"bypass\":" << (p.apvts.getRawParameterValue ("bypass")->load() > 0.5f ? "true" : "false")
       << ",\"error\":" << juce::JSON::toString (p.lastError)
       << ",\"params\":{" << params << "}"
       << "});";
    webView->evaluateJavascript (js);
}

juce::var NovaStutterAudioProcessorEditor::buildState()
{
    auto& p = processorRef;
    auto* o = new juce::DynamicObject();
    juce::Array<juce::var> presets;
    for (int i = 0; i < p.getNumPrograms(); ++i) presets.add (p.getProgramName (i));
    o->setProperty ("presets", presets);
    o->setProperty ("program", p.currentProgram.load());
    auto* params = new juce::DynamicObject();
    for (auto* id : kParamIds) params->setProperty (id, p.apvts.getRawParameterValue (id)->load());
    o->setProperty ("params", juce::var (params));
    o->setProperty ("bypass", p.apvts.getRawParameterValue ("bypass")->load() > 0.5f);

    const juce::ScopedLock sl (p.captureLock);
    const int capLen = p.capture.getNumSamples();
    o->setProperty ("hasCapture", capLen > 0);
    if (capLen > 0)
    {
        juce::Array<juce::var> cp, ws;
        for (float v : stutter::peaks (p.capture, 0, capLen, 260)) cp.add (std::round (v * 1000.0f) / 1000.0f);
        o->setProperty ("capturePeaks", cp);
        o->setProperty ("captureSeconds", capLen / p.captureRate);
        for (const auto& w : p.words) { juce::Array<juce::var> a { (double) w.start / capLen, (double) w.end / capLen }; ws.add (a); }
        o->setProperty ("words", ws);
        o->setProperty ("selected", p.selectedWord);
        juce::Array<juce::var> sel { (double) p.selection.start / capLen, (double) p.selection.end / capLen };
        o->setProperty ("selection", sel);
        o->setProperty ("selectionSeconds", (p.selection.end - p.selection.start) / p.captureRate);
    }
    if (auto r = p.getRendered())
    {
        juce::Array<juce::var> steps;
        for (const auto& s : r->steps) { juce::Array<juce::var> a { s.start, s.length, s.gain, s.pitch, s.pan }; steps.add (a); }
        o->setProperty ("steps", steps);
        o->setProperty ("wordAt", r->wordAt);
        o->setProperty ("wordLength", r->wordLength);
        o->setProperty ("total", r->total);
        o->setProperty ("leadIn", r->leadIn / r->sampleRate);
        o->setProperty ("renderBpm", r->bpm);
        juce::Array<juce::var> pk;
        for (float v : stutter::peaks (r->audio, 0, r->audio.getNumSamples(), 120)) pk.add (std::round (v * 1000.0f) / 1000.0f);
        o->setProperty ("renderPeaks", pk);
    }
    return juce::var (o);
}

juce::var NovaStutterAudioProcessorEditor::exportAndDrag()
{
    auto* res = new juce::DynamicObject();
    auto r = processorRef.getRendered();
    if (r == nullptr || r->audio.getNumSamples() == 0) { res->setProperty ("error", "Capture a vocal first."); return juce::var (res); }

    juce::MemoryOutputStream fp;
    for (int ch = 0; ch < r->audio.getNumChannels(); ++ch)
        fp.write (r->audio.getReadPointer (ch), sizeof (float) * (size_t) std::min (r->audio.getNumSamples(), 48000));
    fp.writeInt (r->audio.getNumSamples());
    const auto hash = juce::String::toHexString (juce::String::fromUTF8 ((const char*) fp.getData(), (int) fp.getDataSize()).hashCode64()).getLastCharacters (5);

    static const char* modes[] { "Stutter", "Roll", "Gate" };
    const int mi = juce::jlimit (0, 2, (int) processorRef.apvts.getRawParameterValue ("mode")->load());
    const auto dir = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Nova Stutter");
    dir.createDirectory();
    const auto file = dir.getChildFile (juce::String ("Nova Stutter ") + modes[mi] + " " + juce::String (juce::roundToInt (r->bpm)) + "bpm"
                                        + (r->leadIn > 0 ? " (1 beat lead-in)" : "") + " " + hash + ".wav");
    if (! file.existsAsFile())
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (file.createOutputStream().release());
        if (os == nullptr) { res->setProperty ("error", "Couldn't write to " + dir.getFullPathName()); return juce::var (res); }
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), r->sampleRate, 2, 24, {}, 0));
        if (w == nullptr) { res->setProperty ("error", "Couldn't create the WAV file."); return juce::var (res); }
        os.release();
        w->writeFromAudioSampleBuffer (r->audio, 0, r->audio.getNumSamples());
    }
    const bool dragged = juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
    if (! dragged) file.revealToUser();
    res->setProperty ("dragged", dragged);
    res->setProperty ("name", file.getFileName());
    return juce::var (res);
}

juce::WebBrowserComponent::Options NovaStutterAudioProcessorEditor::createWebOptions()
{
    auto options = juce::WebBrowserComponent::Options {};
   #if JUCE_WINDOWS
    options = options.withBackend (juce::WebBrowserComponent::Options::Backend::webview2)
                     .withWinWebView2Options (juce::WebBrowserComponent::Options::WinWebView2 {}
                         .withUserDataFolder (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("NovaStutter")));
   #endif
    auto& proc = processorRef;
    options = options.withNativeIntegrationEnabled()
        .withResourceProvider ([this] (const juce::String& url) { return getResource (url); })
        .withNativeFunction ("getState", [this] (NativeArgs, Completion done) { done (buildState()); })
        .withNativeFunction ("setParam", [&proc] (NativeArgs a, Completion done)
        {
            if (a.size() >= 2)
                if (auto* prm = proc.apvts.getParameter (a[0].toString()))
                {
                    const auto phase = a.size() > 2 ? a[2].toString() : juce::String ("set");
                    const float norm = prm->convertTo0to1 ((float) (double) a[1]);
                    if (phase == "begin" || phase == "set") prm->beginChangeGesture();
                    if (phase != "end") prm->setValueNotifyingHost (norm);
                    if (phase == "end" || phase == "set") prm->endChangeGesture();
                }
            done ({});
        })
        .withNativeFunction ("setProgram", [this, &proc] (NativeArgs a, Completion done) { if (a.size() > 0) proc.setCurrentProgram ((int) a[0]); done (buildState()); })
        .withNativeFunction ("capture", [&proc] (NativeArgs, Completion done) { proc.toggleCapture(); done (proc.captureState.load()); })
        .withNativeFunction ("playCapture", [&proc] (NativeArgs a, Completion done) { proc.previewOn = false; proc.captureOn = a.size() > 0 && (bool) a[0]; done ({}); })
        .withNativeFunction ("preview", [&proc] (NativeArgs a, Completion done) { proc.captureOn = false; proc.previewOn = a.size() > 0 && (bool) a[0]; done ({}); })
        .withNativeFunction ("selectWord", [this, &proc] (NativeArgs a, Completion done) { if (a.size() > 0) proc.selectWord ((int) a[0]); done (buildState()); })
        .withNativeFunction ("setSelection", [&proc] (NativeArgs a, Completion done) { if (a.size() > 1) proc.setSelection ((double) a[0], (double) a[1]); done ({}); })
        .withNativeFunction ("bypass", [&proc] (NativeArgs a, Completion done)
        {
            if (auto* prm = proc.apvts.getParameter ("bypass")) prm->setValueNotifyingHost (a.size() > 0 && (bool) a[0] ? 1.0f : 0.0f);
            done ({});
        })
        .withNativeFunction ("loadFile", [this, &proc] (NativeArgs, Completion done)
        {
            chooser = std::make_unique<juce::FileChooser> ("Choose a vocal to stutter", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.mp3");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [&proc, done] (const juce::FileChooser& fc) { const auto f = fc.getResult(); done (f.existsAsFile() && proc.loadFile (f)); });
        })
        .withNativeFunction ("dropFile", [&proc] (NativeArgs a, Completion done)
        {
            juce::MemoryOutputStream bytes;
            if (a.size() < 2 || ! juce::Base64::convertFromBase64 (bytes, a[0].toString())) { done (false); return; }
            const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("NovaStutter_drops");
            dir.createDirectory();
            const auto f = dir.getChildFile (juce::File::createLegalFileName (a[1].toString()));
            done (f.replaceWithData (bytes.getData(), bytes.getDataSize()) && proc.loadFile (f));
        })
        .withNativeFunction ("drag", [this] (NativeArgs, Completion done) { done (exportAndDrag()); });
    return options;
}

std::optional<juce::WebBrowserComponent::Resource> NovaStutterAudioProcessorEditor::getResource (const juce::String& url)
{
    auto makeResource = [] (const char* data, int size, const char* mime)
    {
        std::vector<std::byte> bytes ((size_t) size);
        std::memcpy (bytes.data(), data, (size_t) size);
        return juce::WebBrowserComponent::Resource { std::move (bytes), juce::String (mime) };
    };
    const auto root = juce::WebBrowserComponent::getResourceProviderRoot();
    auto path = url.startsWith (root) ? url.substring (root.length()) : url;
    path = path.upToFirstOccurrenceOf ("?", false, false).toLowerCase();
    while (path.startsWith ("//")) path = path.substring (1);
    if (path.isEmpty() || path == "/") path = "/index.html";
    if (! path.startsWithChar ('/')) path = "/" + path;
    if (path.endsWith ("/js/juce/index.js")) return makeResource (nova_stutter_BinaryData::index_js2, nova_stutter_BinaryData::index_js2Size, "text/javascript");
    if (path.endsWith ("/js/juce/check_native_interop.js")) return makeResource (nova_stutter_BinaryData::check_native_interop_js, nova_stutter_BinaryData::check_native_interop_jsSize, "text/javascript");
    if (path.endsWith ("/js/index.js")) return makeResource (nova_stutter_BinaryData::index_js, nova_stutter_BinaryData::index_jsSize, "text/javascript");
    if (path.endsWith ("/n_logo.png")) return makeResource (nova_stutter_BinaryData::n_logo_png, nova_stutter_BinaryData::n_logo_pngSize, "image/png");
    if (path.endsWith ("/index.html")) return makeResource (nova_stutter_BinaryData::index_html, nova_stutter_BinaryData::index_htmlSize, "text/html");
    return std::nullopt;
}
