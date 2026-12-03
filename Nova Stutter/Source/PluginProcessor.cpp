#include "PluginProcessor.h"
#if ! NOVA_STUTTER_HARNESS
 #include "PluginEditor.h"
#endif

namespace
{
    struct Preset { const char* name; int mode, rate, repeats; float accel, gate, fade, pitch, pan; bool filter, phone, chorus, swell, tape; };
    const Preset kPresets[] = {
        { "Trap Roll · Pitch Up",     1, 3, 12, 0.7f, 0.70f, 0.4f,  5.0f, 0.6f, true,  false, false, false, false },
        { "Classic Stutter",          0, 1,  6, 0.0f, 0.65f, 0.3f,  0.0f, 0.3f, false, false, false, false, false },
        { "Phone Hook",               0, 3,  8, 0.2f, 0.60f, 0.5f,  0.0f, 0.0f, false, true,  false, false, false },
        { "Swell Into The Word",      0, 1,  6, 0.3f, 0.70f, 0.6f,  0.0f, 0.4f, false, false, true,  true,  false },
        { "Gate Chop",                2, 3, 16, 0.0f, 0.50f, 0.0f,  0.0f, 0.5f, false, false, false, false, false },
        { "Drill Drop",               0, 4,  9, 0.0f, 0.75f, 0.2f, -5.0f, 0.5f, false, false, true,  false, true  },
        { "Rising Tension",           1, 1, 16, 1.0f, 0.60f, 0.8f, 12.0f, 0.4f, true,  false, false, false, false },
        { "Wide Ad-lib",              0, 2,  6, 0.0f, 0.80f, 0.2f,  0.0f, 1.0f, false, false, true,  false, false },
    };
    constexpr int kNumPresets = (int) (sizeof (kPresets) / sizeof (kPresets[0]));
    float raw (const juce::AudioProcessorValueTreeState& s, const char* id) { return s.getRawParameterValue (id)->load(); }
    const char* kListen[] = { "mode", "rate", "repeats", "accel", "gate", "fadein", "pitch", "pan", "filter", "phone", "chorus", "swell", "tape", "output" };
}

struct NovaStutterAudioProcessor::Worker : juce::Thread
{
    explicit Worker (NovaStutterAudioProcessor& o) : juce::Thread ("Nova Stutter render"), owner (o) { startThread(); }
    ~Worker() override { signalThreadShouldExit(); wake.signal(); stopThread (4000); }
    void request() { pending.store (true); wake.signal(); }
    void run() override
    {
        while (! threadShouldExit())
        {
            wake.wait (500);
            if (threadShouldExit()) break;
            if (! pending.exchange (false)) continue;
            juce::Thread::sleep (30);
            pending.store (false);
            juce::AudioBuffer<float> cap; double rate; stutter::Word w;
            {
                const juce::ScopedLock sl (owner.captureLock);
                cap.makeCopyOf (owner.capture); rate = owner.captureRate; w = owner.selection;
            }
            if (cap.getNumSamples() == 0 || w.end <= w.start) continue;
            auto r = std::make_shared<stutter::Rendered> (stutter::render (cap, w, rate, owner.hostBpm.load(), owner.currentSettings()));
            { const juce::SpinLock::ScopedLockType sl (owner.renderLock); owner.rendered = std::move (r); }
            owner.renderVersion.fetch_add (1);
        }
    }
    NovaStutterAudioProcessor& owner;
    juce::WaitableEvent wake;
    std::atomic<bool> pending { false };
};

struct NovaStutterAudioProcessor::Poller : juce::Timer
{
    explicit Poller (NovaStutterAudioProcessor& o) : owner (o) { startTimerHz (20); }
    void timerCallback() override { owner.handleFinishedCapture(); }
    NovaStutterAudioProcessor& owner;
};

NovaStutterAudioProcessor::NovaStutterAudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (auto* id : kListen) apvts.addParameterListener (id, this);
    worker = std::make_unique<Worker> (*this);
    poller = std::make_unique<Poller> (*this);
}

NovaStutterAudioProcessor::~NovaStutterAudioProcessor() { poller.reset(); worker.reset(); }

juce::AudioProcessorValueTreeState::ParameterLayout NovaStutterAudioProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Mode", StringArray { "Stutter", "Roll", "Gate" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "rate", 1 }, "Rate", StringArray { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" }, 1));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "repeats", 1 }, "Repeats", 2, 32, 10));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "accel", 1 }, "Accel", NormalisableRange<float> (0.0f, 100.0f), 0.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "gate", 1 }, "Gate", NormalisableRange<float> (10.0f, 100.0f), 70.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "fadein", 1 }, "Fade In", NormalisableRange<float> (0.0f, 100.0f), 40.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "pitch", 1 }, "Pitch Ramp", NormalisableRange<float> (-12.0f, 12.0f, 1.0f), 0.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "pan", 1 }, "Pan", NormalisableRange<float> (0.0f, 100.0f), 30.0f));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "filter", 1 }, "Filter Rise", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "phone", 1 }, "Phone", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "chorus", 1 }, "Chorus", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "swell", 1 }, "Swell In", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "tape", 1 }, "Tape Stop", false));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24.0f, 6.0f), 0.0f));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "click", 1 }, "Preview Click", true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

stutter::Settings NovaStutterAudioProcessor::currentSettings() const
{
    stutter::Settings s;
    s.mode = (stutter::Mode) juce::jlimit (0, 2, (int) raw (apvts, "mode"));
    s.rate = (int) raw (apvts, "rate");
    s.repeats = (int) raw (apvts, "repeats");
    s.accel = raw (apvts, "accel") / 100.0f;
    s.gate = raw (apvts, "gate") / 100.0f;
    s.fadeIn = raw (apvts, "fadein") / 100.0f;
    s.pitch = raw (apvts, "pitch");
    s.pan = raw (apvts, "pan") / 100.0f;
    s.filterRise = raw (apvts, "filter") > 0.5f;
    s.phone = raw (apvts, "phone") > 0.5f;
    s.chorus = raw (apvts, "chorus") > 0.5f;
    s.swellIn = raw (apvts, "swell") > 0.5f;
    s.tapeStop = raw (apvts, "tape") > 0.5f;
    s.outputDb = raw (apvts, "output");
    return s;
}

void NovaStutterAudioProcessor::parameterChanged (const juce::String&, float) { requestRender(); }
void NovaStutterAudioProcessor::requestRender() { if (worker != nullptr) worker->request(); }
std::shared_ptr<const stutter::Rendered> NovaStutterAudioProcessor::getRendered() const { const juce::SpinLock::ScopedLockType sl (renderLock); return rendered; }

bool NovaStutterAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void NovaStutterAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    recBuf.setSize (2, (int) (sr * 14.0));
    preRoll.setSize (2, (int) (sr * 0.12));
    preRoll.clear(); preRollPos = 0;
}

void NovaStutterAudioProcessor::toggleCapture()
{
    const int st = captureState.load();
    if (st == idle) { previewOn = false; captureOn = false; captureState = armed; }
    else if (st == armed) captureState = idle;
    else { captureState = idle; captureFinished = true; }
}

void NovaStutterAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (licenseGate.blocks (buffer)) return;
    const int n = buffer.getNumSamples(), nCh = buffer.getNumChannels();
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm()) hostBpm.store (*bpm);

    // ── Capture: waits for sound, keeps a short pre-roll, records up to 4 bars ──
    const int st = captureState.load();
    if (st == armed || st == recording)
    {
        auto write = [&] (juce::AudioBuffer<float>& dst, int& pos, int start, int count, bool ring)
        {
            for (int i = 0; i < count; ++i)
            {
                for (int ch = 0; ch < 2; ++ch) dst.setSample (ch, pos, buffer.getSample (std::min (ch, nCh - 1), start + i));
                pos = ring ? (pos + 1) % dst.getNumSamples() : pos + 1;
                if (! ring && pos >= dst.getNumSamples()) return;
            }
        };
        if (st == armed)
        {
            int trigger = -1;
            for (int i = 0; i < n && trigger < 0; ++i)
                for (int ch = 0; ch < nCh; ++ch) if (std::abs (buffer.getSample (ch, i)) > 0.0056f) { trigger = i; break; }
            if (trigger < 0) write (preRoll, preRollPos, 0, n, true);
            else
            {
                write (preRoll, preRollPos, 0, trigger, true);
                recPos = 0;
                const int pr = preRoll.getNumSamples();
                for (int i = 0; i < pr; ++i) { const int idx = (preRollPos + i) % pr; for (int ch = 0; ch < 2; ++ch) recBuf.setSample (ch, recPos, preRoll.getSample (ch, idx)); ++recPos; }
                const double bar = 4.0 * 60.0 / juce::jlimit (40.0, 240.0, hostBpm.load());
                recLimit = std::min (recBuf.getNumSamples(), recPos + (int) (sr * std::min (12.0, bar * 4.0 + 0.5)));
                captureState = recording;
                write (recBuf, recPos, trigger, n - trigger, false);
            }
        }
        else
        {
            const int count = std::min (n, recLimit - recPos);
            if (count > 0) write (recBuf, recPos, 0, count, false);
            if (recPos >= recLimit) { captureState = idle; captureFinished = true; }
        }
    }

    if (raw (apvts, "bypass") > 0.5f) return;

    // ── Preview (with an optional click on every beat) / play the capture ──
    if (previewOn.load() || captureOn.load())
    {
        std::shared_ptr<const juce::AudioBuffer<float>> src;
        int lead = 0;
        if (previewOn.load()) { if (auto r = getRendered()) { src = std::shared_ptr<const juce::AudioBuffer<float>> (r, &r->audio); lead = r->leadIn; } }
        else { const juce::SpinLock::ScopedLockType sl (renderLock); src = captureForAudio; }
        if (src != nullptr && src->getNumSamples() > 0)
        {
            const int len = src->getNumSamples();
            const int count = std::min (n, len - playIndex);
            for (int ch = 0; ch < nCh; ++ch) if (count > 0) buffer.addFrom (ch, 0, *src, std::min (ch, src->getNumChannels() - 1), playIndex, count);
            if (previewOn.load() && raw (apvts, "click") > 0.5f)
            {
                const int beat = std::max (1, (int) (sr * 60.0 / juce::jlimit (40.0, 240.0, hostBpm.load())));
                for (int i = 0; i < count; ++i)
                {
                    const int pos = playIndex + i - lead;
                    if (pos < 0) continue;
                    const int inBeat = pos % beat;
                    if (inBeat < (int) (sr * 0.03))
                    {
                        const bool down = (pos / beat) % 4 == 0;
                        const float c = (down ? 0.32f : 0.2f) * std::exp (-(float) inBeat / (float) (sr * 0.006)) * (float) std::sin (2.0 * juce::MathConstants<double>::pi * (down ? 1600.0 : 1100.0) * inBeat / sr);
                        for (int ch = 0; ch < nCh; ++ch) buffer.addSample (ch, i, c);
                    }
                }
            }
            playIndex += std::max (0, count);
            playPos.store ((float) playIndex / (float) len);
            if (playIndex >= len) { previewOn = false; captureOn = false; playIndex = 0; playPos.store (0.0f); }
        }
        else { previewOn = false; captureOn = false; }
    }
    else playIndex = 0;

    for (int ch = 0; ch < nCh; ++ch) { float* d = buffer.getWritePointer (ch); for (int i = 0; i < n; ++i) d[i] = std::isfinite (d[i]) ? juce::jlimit (-1.0f, 1.0f, d[i]) : 0.0f; }
    outL.store (std::max (outL.load(), buffer.getMagnitude (0, 0, n)));
    outR.store (std::max (outR.load(), buffer.getMagnitude (std::min (1, nCh - 1), 0, n)));
}

void NovaStutterAudioProcessor::adoptCapture (juce::AudioBuffer<float>&& b, double rate)
{
    {
        const juce::ScopedLock sl (captureLock);
        capture = std::move (b);
        captureRate = rate;
        words = stutter::findWords (capture, captureRate);
        if (words.empty() && capture.getNumSamples() > 0) words.push_back ({ 0, std::min (capture.getNumSamples(), (int) (captureRate * 0.4)) });
        // Start on the loudest word (usually the one worth stuttering).
        int best = 0; float bestRms = -1.0f;
        for (int i = 0; i < (int) words.size(); ++i)
        {
            double s = 0; const auto& w = words[(size_t) i];
            for (int k = w.start; k < w.end; ++k) s += (double) capture.getSample (0, k) * capture.getSample (0, k);
            const float r = (float) std::sqrt (s / std::max (1, w.end - w.start));
            if (r > bestRms) { bestRms = r; best = i; }
        }
        selectedWord = words.empty() ? 0 : best;
        selection = words.empty() ? stutter::Word {} : words[(size_t) selectedWord];
    }
    { const juce::SpinLock::ScopedLockType sl (renderLock); captureForAudio = std::make_shared<juce::AudioBuffer<float>> (capture); }
    lastError = {};
    captureVersion.fetch_add (1);
    requestRender();
}

void NovaStutterAudioProcessor::finishCapture()
{
    if (recPos < (int) (sr * 0.1)) { lastError = "Nothing was captured. Play the vocal with the plugin on that track."; return; }
    juce::AudioBuffer<float> b (2, recPos);
    for (int ch = 0; ch < 2; ++ch) b.copyFrom (ch, 0, recBuf, ch, 0, recPos);
    adoptCapture (std::move (b), sr);
}

bool NovaStutterAudioProcessor::loadFile (const juce::File& f)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
    if (rd == nullptr) { lastError = "Couldn't read that file."; return false; }
    const int len = (int) std::min<juce::int64> (rd->lengthInSamples, (juce::int64) (rd->sampleRate * 14.0));
    juce::AudioBuffer<float> b (2, len);
    rd->read (&b, 0, len, 0, true, true);
    adoptCapture (std::move (b), rd->sampleRate);
    return true;
}

void NovaStutterAudioProcessor::selectWord (int i)
{
    {
        const juce::ScopedLock sl (captureLock);
        if (! juce::isPositiveAndBelow (i, (int) words.size())) return;
        selectedWord = i;
        selection = words[(size_t) i];
    }
    captureVersion.fetch_add (1);
    requestRender();
}

void NovaStutterAudioProcessor::setSelection (double a, double b)
{
    {
        const juce::ScopedLock sl (captureLock);
        const int n = capture.getNumSamples();
        if (n == 0) return;
        selection.start = juce::jlimit (0, n - 2, (int) (std::min (a, b) * n));
        selection.end = juce::jlimit (selection.start + (int) (captureRate * 0.03), n, (int) (std::max (a, b) * n));
    }
    captureVersion.fetch_add (1);
    requestRender();
}

int NovaStutterAudioProcessor::getNumPrograms() { return kNumPresets; }
const juce::String NovaStutterAudioProcessor::getProgramName (int i) { return juce::isPositiveAndBelow (i, kNumPresets) ? juce::String::fromUTF8 (kPresets[i].name) : juce::String(); }
void NovaStutterAudioProcessor::setCurrentProgram (int i)
{
    if (! juce::isPositiveAndBelow (i, kNumPresets)) return;
    currentProgram = i;
    const auto& p = kPresets[i];
    auto set = [this] (const char* id, float v) { if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
    set ("mode", (float) p.mode); set ("rate", (float) p.rate); set ("repeats", (float) p.repeats);
    set ("accel", p.accel * 100.0f); set ("gate", p.gate * 100.0f); set ("fadein", p.fade * 100.0f); set ("pitch", p.pitch); set ("pan", p.pan * 100.0f);
    set ("filter", p.filter ? 1.0f : 0.0f); set ("phone", p.phone ? 1.0f : 0.0f); set ("chorus", p.chorus ? 1.0f : 0.0f);
    set ("swell", p.swell ? 1.0f : 0.0f); set ("tape", p.tape ? 1.0f : 0.0f);
}

void NovaStutterAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram.load(), nullptr);
    const juce::ScopedLock sl (captureLock);
    if (capture.getNumSamples() > 0)
    {
        juce::MemoryBlock mb;
        {
            juce::FlacAudioFormat flac;
            auto* os = new juce::MemoryOutputStream (mb, false);
            std::unique_ptr<juce::AudioFormatWriter> w (flac.createWriterFor (os, captureRate, 2, 16, {}, 0));
            if (w != nullptr) w->writeFromAudioSampleBuffer (capture, 0, capture.getNumSamples()); else delete os;
        }
        state.setProperty ("capture", mb.toBase64Encoding(), nullptr);
        state.setProperty ("captureRate", captureRate, nullptr);
        state.setProperty ("selStart", selection.start, nullptr);
        state.setProperty ("selEnd", selection.end, nullptr);
        state.setProperty ("word", selectedWord, nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void NovaStutterAudioProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.isValid()) return;
    currentProgram = (int) state.getProperty ("program", 0);
    const auto cap = state.getProperty ("capture").toString();
    const double rate = (double) state.getProperty ("captureRate", 48000.0);
    const int s0 = (int) state.getProperty ("selStart", 0), s1 = (int) state.getProperty ("selEnd", 0), w = (int) state.getProperty ("word", 0);
    state.removeProperty ("capture", nullptr);
    apvts.replaceState (state);
    juce::MemoryBlock mb;
    if (cap.isNotEmpty() && mb.fromBase64Encoding (cap))
    {
        juce::FlacAudioFormat flac;
        std::unique_ptr<juce::AudioFormatReader> rd (flac.createReaderFor (new juce::MemoryInputStream (mb, true), true));
        if (rd != nullptr)
        {
            juce::AudioBuffer<float> b (2, (int) rd->lengthInSamples);
            rd->read (&b, 0, b.getNumSamples(), 0, true, true);
            adoptCapture (std::move (b), rate);
            const juce::ScopedLock sl (captureLock);
            if (s1 > s0 && s1 <= capture.getNumSamples()) { selection = { s0, s1 }; selectedWord = juce::jlimit (0, std::max (0, (int) words.size() - 1), w); }
        }
    }
    requestRender();
}

#if NOVA_STUTTER_HARNESS
juce::AudioProcessorEditor* NovaStutterAudioProcessor::createEditor() { return nullptr; }
#else
juce::AudioProcessorEditor* NovaStutterAudioProcessor::createEditor() { return new NovaStutterAudioProcessorEditor (*this); }
#endif
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NovaStutterAudioProcessor(); }
