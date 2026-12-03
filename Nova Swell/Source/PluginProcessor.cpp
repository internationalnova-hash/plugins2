#include "PluginProcessor.h"
#if ! NOVA_SWELL_HARNESS
 #include "PluginEditor.h"
#endif

namespace
{
    struct Preset { const char* name; int mode, length, curve; float size, tone, width, gap, hit; int trem; float depth, duck; };
    const Preset kPresets[] = {
        { "Vocal · Hook Riser",      0, 2, 1, 0.72f,  0.10f, 1.20f, 40.0f,  -3.0f, 0, 0.6f, 0.2f },
        { "Vocal · Ghost Whisper",   0, 1, 0, 0.55f,  0.45f, 1.40f, 25.0f,  -6.0f, 0, 0.5f, 0.0f },
        { "Vocal · Chopped Swell",   0, 2, 1, 0.80f,  0.00f, 1.30f, 30.0f,  -3.0f, 2, 0.8f, 0.3f },
        { "Vocal · Big Ad-lib",      0, 3, 2, 0.95f, -0.10f, 1.50f, 60.0f,  -2.0f, 0, 0.6f, 0.4f },
        { "Instrument · Into the Drop", 1, 3, 2, 0.90f, -0.25f, 1.30f, 50.0f, -1.0f, 0, 0.6f, 0.5f },
        { "Instrument · Keys Lead-in",  1, 2, 0, 0.70f, -0.35f, 1.10f, 20.0f, -3.0f, 0, 0.6f, 0.0f },
        { "Instrument · Snare Suck",    1, 0, 2, 0.45f,  0.20f, 0.90f, 10.0f,  0.0f, 0, 0.6f, 0.0f },
        { "Instrument · Gated Riser",   1, 3, 1, 0.85f,  0.10f, 1.40f, 40.0f, -2.0f, 3, 0.9f, 0.2f },
    };
    constexpr int kNumPresets = (int) (sizeof (kPresets) / sizeof (kPresets[0]));

    float raw (const juce::AudioProcessorValueTreeState& s, const char* id) { return s.getRawParameterValue (id)->load(); }
}

// ── Background render worker ─────────────────────────────────────────────
struct NovaSwellAudioProcessor::Worker : juce::Thread
{
    explicit Worker (NovaSwellAudioProcessor& o) : juce::Thread ("Nova Swell render"), owner (o) { startThread(); }
    ~Worker() override { signalThreadShouldExit(); wake.signal(); stopThread (4000); }
    void request() { pending.store (true); wake.signal(); }
    void run() override
    {
        while (! threadShouldExit())
        {
            wake.wait (500);
            if (threadShouldExit()) break;
            if (! pending.exchange (false)) continue;
            juce::Thread::sleep (40);                      // let knob drags settle
            if (pending.exchange (false)) { /* newer request: render once with latest */ }
            juce::AudioBuffer<float> cap; double rate; int hit;
            {
                const juce::ScopedLock sl (owner.captureLock);
                cap.makeCopyOf (owner.capture); rate = owner.captureRate; hit = owner.hitSample.load();
            }
            if (cap.getNumSamples() == 0) continue;
            auto r = std::make_shared<swell::Rendered> (swell::render (cap, hit, rate, owner.hostBpm.load(), owner.currentSettings()));
            {
                const juce::SpinLock::ScopedLockType sl (owner.renderLock);
                owner.rendered = std::move (r);
            }
            owner.renderVersion.fetch_add (1);
        }
    }
    NovaSwellAudioProcessor& owner;
    juce::WaitableEvent wake;
    std::atomic<bool> pending { false };
};

// Polls for a finished capture on the message thread.
struct NovaSwellAudioProcessor::Poller : juce::Timer
{
    explicit Poller (NovaSwellAudioProcessor& o) : owner (o) { startTimerHz (20); }
    void timerCallback() override { owner.handleFinishedCapture(); }
    NovaSwellAudioProcessor& owner;
};

NovaSwellAudioProcessor::NovaSwellAudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (auto* id : { "mode", "length", "curve", "size", "tone", "width", "gap", "hit", "tremolo", "depth", "duck", "output" })
        apvts.addParameterListener (id, this);
    worker = std::make_unique<Worker> (*this);
    poller = std::make_unique<Poller> (*this);
}

NovaSwellAudioProcessor::~NovaSwellAudioProcessor()
{
    poller.reset();
    worker.reset();
}

juce::AudioProcessorValueTreeState::ParameterLayout NovaSwellAudioProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Mode", StringArray { "Vocal", "Instrument" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "length", 1 }, "Length", StringArray { "1/4 Bar", "1/2 Bar", "1 Bar", "2 Bars" }, 2));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "curve", 1 }, "Curve", StringArray { "Smooth", "Rise", "Slam" }, 1));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "size", 1 }, "Size", NormalisableRange<float> (0.0f, 100.0f), 72.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "tone", 1 }, "Tone", NormalisableRange<float> (-100.0f, 100.0f), 10.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "width", 1 }, "Width", NormalisableRange<float> (0.0f, 150.0f), 120.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "gap", 1 }, "Gap", NormalisableRange<float> (0.0f, 200.0f), 40.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "hit", 1 }, "The Hit", NormalisableRange<float> (-60.0f, 6.0f), -3.0f));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "tremolo", 1 }, "Tremolo", StringArray { "Off", "1/8", "1/16", "1/32", "1/8T" }, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "depth", 1 }, "Depth", NormalisableRange<float> (0.0f, 100.0f), 60.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "duck", 1 }, "Duck", NormalisableRange<float> (0.0f, 100.0f), 20.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24.0f, 6.0f), 0.0f));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

swell::Settings NovaSwellAudioProcessor::currentSettings() const
{
    swell::Settings s;
    s.mode = raw (apvts, "mode") > 0.5f ? swell::Mode::instrument : swell::Mode::vocal;
    s.length = (int) raw (apvts, "length");
    s.curve = (swell::Curve) juce::jlimit (0, 2, (int) raw (apvts, "curve"));
    s.size = raw (apvts, "size") / 100.0f;
    s.tone = raw (apvts, "tone") / 100.0f;
    s.width = raw (apvts, "width") / 100.0f;
    s.gapMs = raw (apvts, "gap");
    s.hitDb = raw (apvts, "hit");
    s.tremolo = (int) raw (apvts, "tremolo");
    s.depth = raw (apvts, "depth") / 100.0f;
    s.duck = raw (apvts, "duck") / 100.0f;
    s.outputDb = raw (apvts, "output");
    return s;
}

void NovaSwellAudioProcessor::parameterChanged (const juce::String&, float) { requestRender(); }
void NovaSwellAudioProcessor::requestRender() { if (worker != nullptr) worker->request(); }

std::shared_ptr<const swell::Rendered> NovaSwellAudioProcessor::getRendered() const
{
    const juce::SpinLock::ScopedLockType sl (renderLock);
    return rendered;
}

bool NovaSwellAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void NovaSwellAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    recBuf.setSize (2, (int) (sr * 14.0));
    preRoll.setSize (2, (int) (sr * 0.12));
    preRoll.clear();
    preRollPos = 0;
}

void NovaSwellAudioProcessor::toggleCapture()
{
    const int st = captureState.load();
    if (st == idle) { previewOn = false; captureOn = false; captureState = armed; }
    else if (st == armed) captureState = idle;
    else captureState = idle, captureFinished = true;       // stop early: keep what was recorded
}

void NovaSwellAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (licenseGate.blocks (buffer)) return;

    const int n = buffer.getNumSamples();
    const int nCh = buffer.getNumChannels();

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) hostBpm.store (*bpm);
            hostPlaying.store (pos->getIsPlaying());
        }

    // Input level (for the capture meter)
    float inPk = 0.0f;
    for (int ch = 0; ch < nCh; ++ch) inPk = std::max (inPk, buffer.getMagnitude (ch, 0, n));
    inLevel.store (std::max (inLevel.load(), inPk));

    // ── Capture ──
    const int st = captureState.load();
    if (st == armed || st == recording)
    {
        auto writeIn = [&] (juce::AudioBuffer<float>& dst, int& pos, int start, int count, bool ring)
        {
            for (int i = 0; i < count; ++i)
            {
                for (int ch = 0; ch < 2; ++ch)
                    dst.setSample (ch, pos, buffer.getSample (std::min (ch, nCh - 1), start + i));
                pos = ring ? (pos + 1) % dst.getNumSamples() : pos + 1;
                if (! ring && pos >= dst.getNumSamples()) return i + 1;
            }
            return count;
        };
        if (st == armed)
        {
            // Wait for sound (about -45 dBFS); keep a short pre-roll so the attack isn't cut.
            int trigger = -1;
            for (int i = 0; i < n && trigger < 0; ++i)
                for (int ch = 0; ch < nCh; ++ch)
                    if (std::abs (buffer.getSample (ch, i)) > 0.0056f) { trigger = i; break; }
            if (trigger < 0) writeIn (preRoll, preRollPos, 0, n, true);
            else
            {
                writeIn (preRoll, preRollPos, 0, trigger, true);
                recPos = 0;
                const int pr = preRoll.getNumSamples();
                for (int i = 0; i < pr; ++i)
                {
                    const int idx = (preRollPos + i) % pr;
                    for (int ch = 0; ch < 2; ++ch) recBuf.setSample (ch, recPos, preRoll.getSample (ch, idx));
                    ++recPos;
                }
                const double beat = 60.0 / juce::jlimit (40.0, 240.0, hostBpm.load());
                const double beats = swell::lengthBeats ((int) raw (apvts, "length"));
                recLimit = std::min (recBuf.getNumSamples(), recPos + (int) (sr * std::max (2.5, beats * beat + 2.0)));
                captureState = recording;
                writeIn (recBuf, recPos, trigger, n - trigger, false);
            }
        }
        else
        {
            const int count = std::min (n, recLimit - recPos);
            if (count > 0) writeIn (recBuf, recPos, 0, count, false);
            if (recPos >= recLimit) { captureState = idle; captureFinished = true; }
        }
    }

    if (raw (apvts, "bypass") > 0.5f) return;

    // ── Preview / play capture (added on top of the input) ──
    if (previewOn.load() || captureOn.load())
    {
        std::shared_ptr<const juce::AudioBuffer<float>> src;
        if (previewOn.load()) { if (auto r = getRendered()) src = std::shared_ptr<const juce::AudioBuffer<float>> (r, &r->audio); }
        else
        {
            const juce::SpinLock::ScopedLockType sl (renderLock);
            src = captureForAudio;
        }
        if (src != nullptr && src->getNumSamples() > 0)
        {
            const int len = src->getNumSamples();
            const int count = std::min (n, len - playIndex);
            for (int ch = 0; ch < nCh; ++ch)
                if (count > 0) buffer.addFrom (ch, 0, *src, std::min (ch, src->getNumChannels() - 1), playIndex, count);
            playIndex += std::max (0, count);
            playPos.store ((float) playIndex / (float) len);
            if (playIndex >= len) { previewOn = false; captureOn = false; playIndex = 0; playPos.store (0.0f); }
        }
        else { previewOn = false; captureOn = false; }
    }
    else playIndex = 0;

    for (int ch = 0; ch < nCh; ++ch)
    {
        float* d = buffer.getWritePointer (ch);
        for (int i = 0; i < n; ++i) d[i] = std::isfinite (d[i]) ? juce::jlimit (-1.0f, 1.0f, d[i]) : 0.0f;
    }
    outL.store (std::max (outL.load(), buffer.getMagnitude (0, 0, n)));
    outR.store (std::max (outR.load(), buffer.getMagnitude (std::min (1, nCh - 1), 0, n)));
}

void NovaSwellAudioProcessor::finishCapture()
{
    const int len = recPos;
    if (len < (int) (sr * 0.1)) { lastError = "Nothing was captured. Play the sound with the plugin on that track."; return; }
    {
        const juce::ScopedLock sl (captureLock);
        capture.setSize (2, len);
        for (int ch = 0; ch < 2; ++ch) capture.copyFrom (ch, 0, recBuf, ch, 0, len);
        captureRate = sr;
        hitSample = swell::findHit (capture, captureRate);
    }
    {
        const juce::SpinLock::ScopedLockType sl (renderLock);
        captureForAudio = std::make_shared<juce::AudioBuffer<float>> (capture);
    }
    lastError = {};
    captureVersion.fetch_add (1);
    requestRender();
}

bool NovaSwellAudioProcessor::loadFile (const juce::File& f)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
    if (rd == nullptr) { lastError = "Couldn't read that file."; return false; }
    const int len = (int) std::min<juce::int64> (rd->lengthInSamples, (juce::int64) (rd->sampleRate * 14.0));
    juce::AudioBuffer<float> b (2, len);
    rd->read (&b, 0, len, 0, true, true);
    {
        const juce::ScopedLock sl (captureLock);
        capture = std::move (b);
        captureRate = rd->sampleRate;
        hitSample = swell::findHit (capture, captureRate);
    }
    {
        const juce::SpinLock::ScopedLockType sl (renderLock);
        captureForAudio = std::make_shared<juce::AudioBuffer<float>> (capture);
    }
    lastError = {};
    captureVersion.fetch_add (1);
    requestRender();
    return true;
}

void NovaSwellAudioProcessor::setHitNormalised (double x)
{
    if (capture.getNumSamples() == 0) return;
    hitSample = juce::jlimit (0, capture.getNumSamples() - 1, (int) (x * capture.getNumSamples()));
    requestRender();
}

int NovaSwellAudioProcessor::getNumPrograms() { return kNumPresets; }
const juce::String NovaSwellAudioProcessor::getProgramName (int i) { return juce::isPositiveAndBelow (i, kNumPresets) ? juce::String::fromUTF8 (kPresets[i].name) : juce::String(); }

void NovaSwellAudioProcessor::setCurrentProgram (int i)
{
    if (! juce::isPositiveAndBelow (i, kNumPresets)) return;
    currentProgram = i;
    const auto& p = kPresets[i];
    auto set = [this] (const char* id, float v) { if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
    set ("mode", (float) p.mode); set ("length", (float) p.length); set ("curve", (float) p.curve);
    set ("size", p.size * 100.0f); set ("tone", p.tone * 100.0f); set ("width", p.width * 100.0f);
    set ("gap", p.gap); set ("hit", p.hit); set ("tremolo", (float) p.trem); set ("depth", p.depth * 100.0f); set ("duck", p.duck * 100.0f);
}

// The capture is saved with the project (16-bit FLAC inside the plugin state).
void NovaSwellAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram.load(), nullptr);
    if (capture.getNumSamples() > 0)
    {
        juce::MemoryBlock mb;
        {
            juce::FlacAudioFormat flac;
            auto* os = new juce::MemoryOutputStream (mb, false);
            std::unique_ptr<juce::AudioFormatWriter> writer (flac.createWriterFor (os, captureRate, 2, 16, {}, 0));
            if (writer != nullptr) writer->writeFromAudioSampleBuffer (capture, 0, capture.getNumSamples());
            else delete os;
        }
        state.setProperty ("capture", mb.toBase64Encoding(), nullptr);
        state.setProperty ("captureRate", captureRate, nullptr);
        state.setProperty ("hit", hitSample.load(), nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void NovaSwellAudioProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.isValid()) return;
    currentProgram = (int) state.getProperty ("program", 0);
    const auto cap = state.getProperty ("capture").toString();
    const double rate = (double) state.getProperty ("captureRate", 48000.0);
    const int hit = (int) state.getProperty ("hit", 0);
    state.removeProperty ("capture", nullptr);
    apvts.replaceState (state);
    if (cap.isNotEmpty())
    {
        juce::MemoryBlock mb;
        if (mb.fromBase64Encoding (cap))
        {
            juce::FlacAudioFormat flac;
            std::unique_ptr<juce::AudioFormatReader> rd (flac.createReaderFor (new juce::MemoryInputStream (mb, true), true));
            if (rd != nullptr)
            {
                juce::AudioBuffer<float> b (2, (int) rd->lengthInSamples);
                rd->read (&b, 0, b.getNumSamples(), 0, true, true);
                {
                    const juce::ScopedLock cl (captureLock);
                    capture = std::move (b);
                    captureRate = rate;
                    hitSample = juce::jlimit (0, std::max (0, capture.getNumSamples() - 1), hit);
                }
                const juce::SpinLock::ScopedLockType sl (renderLock);
                captureForAudio = std::make_shared<juce::AudioBuffer<float>> (capture);
            }
        }
        captureVersion.fetch_add (1);
    }
    requestRender();
}

#if NOVA_SWELL_HARNESS
juce::AudioProcessorEditor* NovaSwellAudioProcessor::createEditor() { return nullptr; }
#else
juce::AudioProcessorEditor* NovaSwellAudioProcessor::createEditor() { return new NovaSwellAudioProcessorEditor (*this); }
#endif

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NovaSwellAudioProcessor(); }
