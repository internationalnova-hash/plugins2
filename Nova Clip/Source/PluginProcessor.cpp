#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

namespace
{
    constexpr auto driveId = "drive";
    constexpr auto shapeId = "clip_shape";
    constexpr auto toneId = "tone";
    constexpr auto punchId = "punch";
    constexpr auto ceilingId = "ceiling";
    constexpr auto mixId = "mix";

    constexpr auto modeId = "mode";
    constexpr auto oversamplingId = "oversampling";
    constexpr auto lowLatencyId = "low_latency";
    constexpr auto safeModeId = "safe_mode";
    constexpr auto linkLRId = "link_lr";

    inline float clampUnit (float value) noexcept
    {
        return juce::jlimit (0.0f, 1.0f, value);
    }

    inline float fastLerp (float a, float b, float t) noexcept
    {
        return a + (b - a) * t;
    }
}

NovaClipAudioProcessor::NovaClipAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
#else
    :
#endif
      apvts (*this, nullptr, juce::Identifier ("NovaClip"), createParameterLayout())
{
}

NovaClipAudioProcessor::~NovaClipAudioProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout NovaClipAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { driveId, 1 },
        "Drive",
        juce::NormalisableRange<float> (0.0f, 24.0f, 0.1f),
        6.0f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [] (float value, int) { return juce::String (value, 1) + " dB"; }));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { shapeId, 1 },
        "Clip Shape",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
        52.0f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [] (float value, int) { return juce::String (juce::roundToInt (value)) + " %"; }));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { toneId, 1 },
        "Tone",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
        50.0f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [] (float value, int) { return juce::String (juce::roundToInt (value)) + " %"; }));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { punchId, 1 },
        "Punch",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
        65.0f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [] (float value, int) { return juce::String (juce::roundToInt (value)) + " %"; }));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ceilingId, 1 },
        "Ceiling",
        juce::NormalisableRange<float> (-12.0f, 0.0f, 0.1f),
        -0.3f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [] (float value, int) { return juce::String (value, 1) + " dB"; }));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { mixId, 1 },
        "Mix",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
        100.0f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [] (float value, int) { return juce::String (juce::roundToInt (value)) + " %"; }));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { modeId, 1 },
        "Mode",
        juce::StringArray { "Smooth", "Punch", "Loud", "Hard" },
        0));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { oversamplingId, 1 },
        "Oversampling",
        juce::StringArray { "1x", "2x", "4x" },
        2));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { lowLatencyId, 1 },
        "Low Latency",
        false));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { safeModeId, 1 },
        "Safe Mode",
        true));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { linkLRId, 1 },
        "Link L/R",
        true));

    return layout;
}

const juce::String NovaClipAudioProcessor::getName() const { return JucePlugin_Name; }
bool NovaClipAudioProcessor::acceptsMidi() const { return false; }
bool NovaClipAudioProcessor::producesMidi() const { return false; }
bool NovaClipAudioProcessor::isMidiEffect() const { return false; }
double NovaClipAudioProcessor::getTailLengthSeconds() const { return 0.0; }
int NovaClipAudioProcessor::getNumPrograms() { return 1; }
int NovaClipAudioProcessor::getCurrentProgram() { return 0; }
void NovaClipAudioProcessor::setCurrentProgram (int) {}
const juce::String NovaClipAudioProcessor::getProgramName (int) { return {}; }
void NovaClipAudioProcessor::changeProgramName (int, const juce::String&) {}

void NovaClipAudioProcessor::resetDynamicsState() noexcept
{
    transientFastEnv = { 0.0f, 0.0f };
    transientSlowEnv = { 0.0f, 0.0f };
    toneLowpassState = { 0.0f, 0.0f };
    dryDelay.reset();
}

void NovaClipAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    dryBuffer.setSize (juce::jmax (2, getTotalNumOutputChannels()), samplesPerBlock);

    oversampler2x.reset();
    oversampler2x.initProcessing (static_cast<size_t> (samplesPerBlock));

    oversampler4x.reset();
    oversampler4x.initProcessing (static_cast<size_t> (samplesPerBlock));

    dryDelay.prepare ({ sampleRate, static_cast<juce::uint32> (samplesPerBlock), 2 });
    reportedLatency = -1;

    resetDynamicsState();
}

void NovaClipAudioProcessor::releaseResources() {}

#ifndef JucePlugin_PreferredChannelConfigurations
bool NovaClipAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto input = layouts.getMainInputChannelSet();
    const auto output = layouts.getMainOutputChannelSet();

    if (output != juce::AudioChannelSet::mono() && output != juce::AudioChannelSet::stereo())
        return false;

    return input == output;
}
#endif

void NovaClipAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    hostBypass.feed (buffer);
    if (licenseGate.blocks (buffer)) return;   // not activated: pass audio through
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const auto totalInputChannels = getTotalNumInputChannels();
    const auto totalOutputChannels = getTotalNumOutputChannels();

    for (auto channel = totalInputChannels; channel < totalOutputChannels; ++channel)
        buffer.clear (channel, 0, buffer.getNumSamples());

    const int samples = buffer.getNumSamples();
    if (samples == 0)
        return;

    dryBuffer.setSize (buffer.getNumChannels(), samples, false, false, true);
    dryBuffer.makeCopyOf (buffer, true);

    const float driveDb   = apvts.getRawParameterValue (driveId)->load();
    const float shapeNorm = apvts.getRawParameterValue (shapeId)->load() / 100.0f;
    const float toneNorm  = apvts.getRawParameterValue (toneId)->load() / 100.0f;
    const float punchNorm = apvts.getRawParameterValue (punchId)->load() / 100.0f;
    const float ceilingDb = apvts.getRawParameterValue (ceilingId)->load();
    const float mixNorm   = apvts.getRawParameterValue (mixId)->load() / 100.0f;
    const int mode        = juce::roundToInt (apvts.getRawParameterValue (modeId)->load());
    const int oversampling = juce::roundToInt (apvts.getRawParameterValue (oversamplingId)->load());
    const bool lowLatency = apvts.getRawParameterValue (lowLatencyId)->load() > 0.5f;
    const bool safeMode   = apvts.getRawParameterValue (safeModeId)->load() > 0.5f;
    const bool linkLR     = apvts.getRawParameterValue (linkLRId)->load() > 0.5f;

    const int channels = juce::jmin (2, buffer.getNumChannels());

    // ── Mode: how the clip behaves ──
    float shapeBias = 0.0f, driveAddDb = 0.0f, punchAdd = 0.0f;
    switch (mode)
    {
        case 0: shapeBias = -0.15f; break;                    // Smooth: rounder knee
        case 1: punchAdd = 0.30f; shapeBias = -0.05f; break;  // Punch: transients come through harder
        case 2: driveAddDb = 3.0f; shapeBias = 0.10f; break;  // Loud: hotter into a firmer knee
        case 3: shapeBias = 0.35f; break;                     // Hard: near-brickwall edge
        default: break;
    }

    const float shapeEff = clampUnit (shapeNorm + shapeBias);
    const float punchEff = clampUnit (punchNorm + punchAdd);
    // Knee exponent: 2.5 = soft and round, 20 = practically a hard clip. Every curve has
    // unity gain for quiet signals and never passes 1.0, so only peaks are touched.
    const float kneeP = 2.5f + 17.5f * std::pow (shapeEff, 1.4f);
    const float invKneeP = 1.0f / kneeP;
    const float driveGain = juce::Decibels::decibelsToGain (juce::jmin (safeMode ? 18.0f : 30.0f, driveDb + driveAddDb));
    const float toneSigned = (toneNorm * 2.0f) - 1.0f;
    const float ceilingGain = juce::Decibels::decibelsToGain (ceilingDb);

    const int factor = (! lowLatency && oversampling >= 2) ? 4 : ((! lowLatency && oversampling == 1) ? 2 : 1);
    const float rate = static_cast<float> (currentSampleRate * factor);

    // Latency: report it and delay the dry signal to match
    const int latency = factor == 4 ? juce::roundToInt (oversampler4x.getLatencyInSamples())
                      : factor == 2 ? juce::roundToInt (oversampler2x.getLatencyInSamples()) : 0;
    if (latency != reportedLatency)
    {
        reportedLatency = latency;
        setLatencySamples (latency);
        dryDelay.setDelay (static_cast<float> (latency));
    }

    const float fastAttack  = std::exp (-1.0f / (0.0004f * rate));
    const float fastRelease = std::exp (-1.0f / (0.004f * rate));
    const float slowAttack  = std::exp (-1.0f / (0.0045f * rate));
    const float slowRelease = std::exp (-1.0f / (0.045f * rate));
    const float toneCoeff   = std::exp (-juce::MathConstants<float>::twoPi * 1500.0f / rate);

    float reductionAccum = 0.0f, heatAccum = 0.0f;
    int reductionSamples = 0;

    auto clipBlock = [&] (juce::dsp::AudioBlock<float> block)
    {
        const int bc = juce::jmin (channels, static_cast<int> (block.getNumChannels()));
        const int bn = static_cast<int> (block.getNumSamples());

        for (int i = 0; i < bn; ++i)
        {
            // Transient detector (linked = one detector for both sides)
            float gate[2] { 0.0f, 0.0f };
            for (int d = 0; d < (linkLR ? 1 : bc); ++d)
            {
                float level = std::abs (block.getSample ((size_t) d, (size_t) i));
                if (linkLR && bc > 1)
                    level = juce::jmax (level, std::abs (block.getSample (1, (size_t) i)));
                auto& f = transientFastEnv[(size_t) d];
                auto& sl = transientSlowEnv[(size_t) d];
                f  = (level > f  ? fastAttack : fastRelease) * (f  - level) + level;
                sl = (level > sl ? slowAttack : slowRelease) * (sl - level) + level;
                gate[d] = clampUnit ((f - sl) / (sl + 0.02f) * (1.5f + 2.0f * punchEff));
            }
            if (linkLR) gate[1] = gate[0];

            for (int ch = 0; ch < bc; ++ch)
            {
                const float x = block.getSample ((size_t) ch, (size_t) i);

                // Tone: gentle linear tilt around 1.5 kHz (no effect at 50%)
                auto& lp = toneLowpassState[(size_t) ch];
                lp = toneCoeff * (lp - x) + x;
                const float tilted = x + (x - lp) * toneSigned * 0.5f;

                const float pushed = tilted * driveGain;
                const float a = std::abs (pushed);
                float clipped = pushed / std::pow (1.0f + std::pow (a, kneeP), invKneeP);

                // Punch: on transients, let some of the shaved peak back through (then hard-limit)
                clipped += (pushed - clipped) * (0.35f * punchEff * gate[ch]);
                clipped = juce::jlimit (-1.0f, 1.0f, clipped);

                const float shaved = a - std::abs (clipped);
                if (a > 1.0e-4f)
                {
                    reductionAccum += juce::Decibels::gainToDecibels ((a + 1.0e-6f) / (std::abs (clipped) + 1.0e-6f));
                    heatAccum += clampUnit (shaved * 2.3f);
                    ++reductionSamples;
                }

                block.setSample ((size_t) ch, (size_t) i, clipped);
            }
        }
    };

    juce::dsp::AudioBlock<float> baseBlock (buffer);
    auto activeBlock = baseBlock.getSubsetChannelBlock (0, (size_t) channels);
    if (factor == 2)
    {
        auto up = oversampler2x.processSamplesUp (activeBlock);
        clipBlock (up);
        oversampler2x.processSamplesDown (activeBlock);
    }
    else if (factor == 4)
    {
        auto up = oversampler4x.processSamplesUp (activeBlock);
        clipBlock (up);
        oversampler4x.processSamplesDown (activeBlock);
    }
    else
    {
        clipBlock (activeBlock);
    }

    float inputPeakLeft = 0.0f, inputPeakRight = 0.0f, outputPeakLeft = 0.0f, outputPeakRight = 0.0f;

    for (int i = 0; i < samples; ++i)
    {
        for (int ch = 0; ch < channels; ++ch)
        {
            const float dryNow = dryBuffer.getSample (ch, i);
            dryDelay.pushSample (ch, dryNow);
            const float dry = dryDelay.popSample (ch);
            const float wet = buffer.getSample (ch, i) * ceilingGain;
            float mixed = dry * (1.0f - mixNorm) + wet * mixNorm;

            // Safe mode: nothing leaves above the ceiling (downsampling can overshoot slightly)
            if (safeMode)
                mixed = juce::jlimit (-ceilingGain, ceilingGain, mixed);
            if (! std::isfinite (mixed))
                mixed = 0.0f;

            buffer.setSample (ch, i, mixed);

            if (ch == 0) { inputPeakLeft = juce::jmax (inputPeakLeft, std::abs (dryNow)); outputPeakLeft = juce::jmax (outputPeakLeft, std::abs (mixed)); }
            else         { inputPeakRight = juce::jmax (inputPeakRight, std::abs (dryNow)); outputPeakRight = juce::jmax (outputPeakRight, std::abs (mixed)); }
        }
    }

    if (! std::isfinite (transientFastEnv[0] + transientSlowEnv[0] + toneLowpassState[0] + toneLowpassState[1]))
        resetDynamicsState();

    if (channels < 2)
    {
        inputPeakRight = inputPeakLeft;
        outputPeakRight = outputPeakLeft;
    }

    inputPeakL.store (inputPeakLeft);
    inputPeakR.store (inputPeakRight);
    outputPeakL.store (outputPeakLeft);
    outputPeakR.store (outputPeakRight);
    clipReductionDb.store (reductionSamples > 0 ? reductionAccum / static_cast<float> (reductionSamples) : 0.0f);
    heatAmount.store (reductionSamples > 0 ? heatAccum / static_cast<float> (reductionSamples) : 0.0f);
}

bool NovaClipAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* NovaClipAudioProcessor::createEditor() { return new NovaClipAudioProcessorEditor (*this); }

void NovaClipAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void NovaClipAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));

    if (xmlState != nullptr)
        if (xmlState->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NovaClipAudioProcessor();
}
