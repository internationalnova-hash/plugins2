#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>
#include <limits>

namespace
{
    constexpr auto pitchId = "pitch";
    constexpr auto morphId = "morph";
    constexpr auto textureId = "texture";
    constexpr auto formId = "form";
    constexpr auto airId = "air";
    constexpr auto blendId = "blend";
    constexpr auto modeId = "voice_mode";

    float clampUnit (float value) noexcept
    {
        return juce::jlimit (0.0f, 1.0f, value);
    }
}

NovaVoiceAudioProcessor::NovaVoiceAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
#else
    :
#endif
      apvts (*this, nullptr, juce::Identifier ("NovaVoice"), createParameterLayout())
{

    for (auto& bucket : inputSpectrum)
        bucket.store (0.0f);

    for (auto& bucket : problemSpectrum)
        bucket.store (0.0f);

    for (auto& bucket : reductionSpectrum)
        bucket.store (0.0f);
}

NovaVoiceAudioProcessor::~NovaVoiceAudioProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout NovaVoiceAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { pitchId, 1 },
        "Pitch",
        juce::NormalisableRange<float> (-12.0f, 12.0f, 0.01f),
        0.0f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [] (float value, int)
        {
            const int semitones = juce::roundToInt (value);
            if (semitones > 0)
                return "+" + juce::String (semitones) + " st";
            return juce::String (semitones) + " st";
        }));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { morphId, 1 },
        "Morph",
        juce::NormalisableRange<float> (0.0f, 10.0f, 0.01f),
        5.0f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [] (float value, int) { return juce::String (juce::roundToInt (value * 10.0f)) + " %"; }));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { textureId, 1 },
        "Texture",
        juce::NormalisableRange<float> (0.0f, 10.0f, 0.01f),
        4.0f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [] (float value, int) { return juce::String (juce::roundToInt (value * 10.0f)) + " %"; }));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { formId, 1 },
        "Form",
        juce::NormalisableRange<float> (0.0f, 10.0f, 0.01f),
        5.5f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [] (float value, int) { return juce::String (juce::roundToInt (value * 10.0f)) + " %"; }));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { airId, 1 },
        "Air",
        juce::NormalisableRange<float> (0.0f, 10.0f, 0.01f),
        5.0f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [] (float value, int) { return juce::String (juce::roundToInt (value * 10.0f)) + " %"; }));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { blendId, 1 },
        "Blend",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
        55.0f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [] (float value, int) { return juce::String (juce::roundToInt (value)) + " %"; }));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { modeId, 1 },
        "Voice Mode",
        juce::StringArray { "Clean", "Digital", "Hybrid", "Extreme", "Robot" },
        2));

    return layout;
}

const juce::String NovaVoiceAudioProcessor::getName() const { return JucePlugin_Name; }
bool NovaVoiceAudioProcessor::acceptsMidi() const  { return false; }
bool NovaVoiceAudioProcessor::producesMidi() const { return false; }
bool NovaVoiceAudioProcessor::isMidiEffect() const { return false; }
double NovaVoiceAudioProcessor::getTailLengthSeconds() const { return 0.20; }
int NovaVoiceAudioProcessor::getNumPrograms() { return 1; }
int NovaVoiceAudioProcessor::getCurrentProgram() { return 0; }
void NovaVoiceAudioProcessor::setCurrentProgram (int index) { juce::ignoreUnused (index); }
const juce::String NovaVoiceAudioProcessor::getProgramName (int index) { juce::ignoreUnused (index); return {}; }
void NovaVoiceAudioProcessor::changeProgramName (int index, const juce::String& newName) { juce::ignoreUnused (index, newName); }

void NovaVoiceAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    dryBuffer.setSize (juce::jmax (2, getTotalNumOutputChannels()), samplesPerBlock);

    analyzerFifoIndex = 0;
    nextFFTBlockReady = false;
    std::fill (analyzerFifo.begin(), analyzerFifo.end(), 0.0f);
    std::fill (fftData.begin(), fftData.end(), 0.0f);

    juce::dsp::ProcessSpec spec { sampleRate, static_cast<juce::uint32> (samplesPerBlock), 1 };

    // Each formant filter gets its own coefficient object once; later updates write into it in place.
    for (size_t i = 0; i < formantFiltersLeft.size(); ++i)
    {
        formantFiltersLeft[i].coefficients  = juce::dsp::IIR::Coefficients<float>::makePeakFilter (sampleRate, 1000.0f, 1.0f, 1.0f);
        formantFiltersRight[i].coefficients = formantFiltersLeft[i].coefficients;
        formantFiltersLeft[i].prepare (spec);
        formantFiltersRight[i].prepare (spec);
    }
    lastFormSigned = -100.0f;
    lastFormRange = -1.0f;

    pitchDelaySize = juce::jmax (4096, juce::nextPowerOfTwo (static_cast<int> (sampleRate * 0.10)));
    pitchDelayLeft.assign (static_cast<size_t> (pitchDelaySize), 0.0f);
    pitchDelayRight.assign (static_cast<size_t> (pitchDelaySize), 0.0f);

    const auto combSize = static_cast<size_t> (sampleRate / 40.0) + 4;   // lowest robot pitch 40 Hz
    combLeft.assign (combSize, 0.0f);
    combRight.assign (combSize, 0.0f);

    for (auto* sv : { &morphSmoothed, &textureSmoothed, &airSmoothed, &formSmoothed, &blendSmoothed, &robotSmoothed })
        sv->reset (sampleRate, 0.025);
    levelGainSmoothed.reset (sampleRate, 0.08);
    levelGainSmoothed.setCurrentAndTargetValue (1.0f);
    levelInPow = levelWetPow = inPowAccum = wetPowAccum = 0.0f;
    levelCounter = 0;
    levelActive = false;

    resetVoiceState();
}

void NovaVoiceAudioProcessor::resetVoiceState()
{
    std::fill (pitchDelayLeft.begin(), pitchDelayLeft.end(), 0.0f);
    std::fill (pitchDelayRight.begin(), pitchDelayRight.end(), 0.0f);
    std::fill (combLeft.begin(), combLeft.end(), 0.0f);
    std::fill (combRight.begin(), combRight.end(), 0.0f);
    pitchWriteIndex = 0;
    pitchPhase = 0.0f;
    combWriteIndex = 0;
    robotPhase = 0.0f;
    modulationPhase = 0.0f;
    chState = {};
    for (size_t i = 0; i < formantFiltersLeft.size(); ++i)
    {
        formantFiltersLeft[i].reset();
        formantFiltersRight[i].reset();
    }
}

void NovaVoiceAudioProcessor::releaseResources() {}

#ifndef JucePlugin_PreferredChannelConfigurations
bool NovaVoiceAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto input = layouts.getMainInputChannelSet();
    const auto output = layouts.getMainOutputChannelSet();

    if (output != juce::AudioChannelSet::mono() && output != juce::AudioChannelSet::stereo())
        return false;

    return input == output;
}
#endif

void NovaVoiceAudioProcessor::pushNextSampleIntoAnalyzer (float sample) noexcept
{
    if (analyzerFifoIndex == fftSize)
        return;

    analyzerFifo[analyzerFifoIndex++] = sample;

    if (analyzerFifoIndex == fftSize)
    {
        std::fill (fftData.begin(), fftData.end(), 0.0f);
        std::copy (analyzerFifo.begin(), analyzerFifo.end(), fftData.begin());
        nextFFTBlockReady = true;
        analyzerFifoIndex = 0;
    }
}

void NovaVoiceAudioProcessor::refreshAnalyzerData()
{
    if (! nextFFTBlockReady)
        return;

    nextFFTBlockReady = false;
    window.multiplyWithWindowingTable (fftData.data(), fftSize);
    fft.performFrequencyOnlyForwardTransform (fftData.data());

    const float depth = displayDepth.load();

    for (int b = 0; b < spectrumBins; ++b)
    {
        const auto startNorm = static_cast<float> (b) / static_cast<float> (spectrumBins);
        const auto endNorm = static_cast<float> (b + 1) / static_cast<float> (spectrumBins);

        const auto startBin = juce::jlimit (1, (fftSize / 2) - 2,
                                            static_cast<int> (std::pow (startNorm, 1.8f) * ((fftSize / 2) - 2)) + 1);
        const auto endBin = juce::jlimit (startBin + 1, (fftSize / 2) - 1,
                                          static_cast<int> (std::pow (endNorm, 1.8f) * ((fftSize / 2) - 1)) + 1);

        float peakValue = 0.0f;
        float localAvg = 0.0f;
        for (int bin = startBin; bin <= endBin; ++bin)
        {
            peakValue = juce::jmax (peakValue, fftData[(size_t) bin]);
            localAvg += fftData[(size_t) bin];
        }
        localAvg /= static_cast<float> ((endBin - startBin) + 1);

        const float inputNorm = clampUnit ((juce::Decibels::gainToDecibels (peakValue + 1.0e-5f) + 78.0f) / 78.0f);
        const float problemNorm = clampUnit ((peakValue - localAvg * 0.86f) * 7.0f) * (0.45f + depth * 0.75f);

        inputSpectrum[(size_t) b].store (inputNorm);
        problemSpectrum[(size_t) b].store (problemNorm);
        reductionSpectrum[(size_t) b].store (clampUnit (problemNorm * depth * 1.2f));
    }
}

void NovaVoiceAudioProcessor::updateFormantFilters (float formSigned, float formRange)
{
    if (std::abs (formSigned - lastFormSigned) < 1.0e-4f && formRange == lastFormRange)
        return;

    lastFormSigned = formSigned;
    lastFormRange = formRange;

    const float formAmt = std::abs (formSigned);
    const float formSign = formSigned >= 0.0f ? 1.0f : -1.0f;
    const float shift = std::pow (2.0f, formSign * juce::jmap (formAmt, 0.18f, 0.72f) * formRange);
    const float f1 = juce::jlimit (260.0f, 1800.0f, 520.0f * shift);
    const float f2 = juce::jlimit (900.0f, 3300.0f, 1420.0f * shift);
    const float f3 = juce::jlimit (1600.0f, 5200.0f, 2550.0f * shift);
    const float g1 = juce::Decibels::decibelsToGain (formAmt * 5.0f);
    const float g2 = juce::Decibels::decibelsToGain (formAmt * 6.0f);
    const float g3 = juce::Decibels::decibelsToGain (formAmt * 4.0f);

    using AC = juce::dsp::IIR::ArrayCoefficients<float>;
    *formantFiltersLeft[0].coefficients = AC::makePeakFilter (currentSampleRate, f1, 1.15f, g1);
    *formantFiltersLeft[1].coefficients = AC::makePeakFilter (currentSampleRate, f2, 1.05f, g2);
    *formantFiltersLeft[2].coefficients = AC::makePeakFilter (currentSampleRate, f3, 0.90f, g3);
    // Right filters share the same coefficient objects.
}

void NovaVoiceAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    if (licenseGate.blocks (buffer)) return;   // not activated: pass audio through
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const auto totalInputChannels = getTotalNumInputChannels();
    const auto totalOutputChannels = getTotalNumOutputChannels();

    for (auto channel = totalInputChannels; channel < totalOutputChannels; ++channel)
        buffer.clear (channel, 0, buffer.getNumSamples());

    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0)
        return;

    dryBuffer.setSize (buffer.getNumChannels(), numSamples, false, false, true);
    dryBuffer.makeCopyOf (buffer, true);

    // ── Read every control once per block ──
    const float pitch   = apvts.getRawParameterValue (pitchId)->load();
    const float morph   = apvts.getRawParameterValue (morphId)->load();
    const float texture = apvts.getRawParameterValue (textureId)->load();
    const float form    = apvts.getRawParameterValue (formId)->load();
    const float air     = apvts.getRawParameterValue (airId)->load();
    const float blend   = apvts.getRawParameterValue (blendId)->load();
    const int modeIndex = juce::jlimit (0, 4, juce::roundToInt (apvts.getRawParameterValue (modeId)->load()));

    // Every knob is centred on its default: at the default the stage is off, either side changes the voice.
    const float morphSignedTarget   = juce::jlimit (-1.0f, 1.0f, (morph - 5.0f) / 5.0f);
    const float textureSignedTarget = juce::jlimit (-1.0f, 1.0f, (texture - 4.0f) / 6.0f);
    const float formSignedTarget    = juce::jlimit (-1.0f, 1.0f, (form - 5.5f) / 4.5f);
    const float airSignedTarget     = juce::jlimit (-1.0f, 1.0f, (air - 5.0f) / 5.0f);

    // ── Voice Mode: how each knob behaves ──
    struct ModeVoice
    {
        float depth;      // overall intensity of morph / texture
        float edge;       // morph presence / synthetic edge
        float grit;       // texture: 0 = warm tape only, higher = folded grit
        float digital;    // texture: how early it turns to digital steps
        float formRange;  // how far Form moves the formants
        float air;        // air sparkle strength
        float motion;     // morph movement depth
    };
    static constexpr ModeVoice modes[] = {
        { 0.65f, 0.70f, 0.00f, 0.00f, 0.75f, 0.85f, 0.50f },   // Clean   - gentle, warm, polished
        { 1.00f, 1.30f, 0.70f, 1.00f, 1.00f, 1.25f, 1.10f },   // Digital - glossy, stepped, bright
        { 1.00f, 1.00f, 1.00f, 0.45f, 1.00f, 1.00f, 1.00f },   // Hybrid  - the original Nova Voice balance
        { 1.40f, 1.55f, 1.45f, 0.80f, 1.40f, 1.25f, 1.45f },   // Extreme - everything pushed further
        { 1.00f, 1.00f, 0.80f, 1.00f, 1.00f, 1.00f, 0.40f },   // Robot   - plus the robot voice below
    };
    const ModeVoice& mode = modes[modeIndex];
    const bool robotMode = modeIndex == 4;

    morphSmoothed.setTargetValue (morphSignedTarget);
    textureSmoothed.setTargetValue (textureSignedTarget);
    airSmoothed.setTargetValue (airSignedTarget);
    formSmoothed.setTargetValue (formSignedTarget);
    blendSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, blend / 100.0f));
    robotSmoothed.setTargetValue (robotMode ? 1.0f : 0.0f);

    updateFormantFilters (formSignedTarget, mode.formRange);

    const float sr = static_cast<float> (currentSampleRate);
    const auto onePole = [sr] (float hz) { return 1.0f - std::exp (-juce::MathConstants<float>::twoPi * hz / sr); };
    const float morphLowCoeff   = onePole (1150.0f);
    const float morphSmoothCoeff = onePole (5200.0f);
    const float textureLowCoeff = onePole (6800.0f);
    const float airLowCoeff     = onePole (4200.0f);
    const float dcCoeff         = 1.0f - juce::MathConstants<float>::twoPi * 8.0f / sr;   // 8 Hz DC blocker

    // Pitch shifter settings
    const bool pitchOn = std::abs (pitch) > 0.1f;
    const float pitchRatio = std::pow (2.0f, pitch / 12.0f);
    const int windowSamples = juce::jlimit (192, pitchDelaySize / 8, static_cast<int> (currentSampleRate * 0.018));
    const float pitchPhaseStep = (1.0f - pitchRatio) / static_cast<float> (windowSamples);
    const float baseDelay = static_cast<float> (windowSamples) * 1.25f;

    // Robot voice: ring modulator + metallic comb, pitch from Texture, intensity from Morph
    const float robotHz = juce::jmap (juce::jlimit (0.0f, 10.0f, texture), 0.0f, 10.0f, 55.0f, 150.0f);
    const float robotPhaseStep = juce::MathConstants<float>::twoPi * robotHz / sr;
    const int combDelay = juce::jlimit (8, static_cast<int> (combLeft.size()) - 2, juce::roundToInt (sr / robotHz));
    const float combFeedback = juce::jlimit (0.35f, 0.72f, 0.50f + 0.22f * morphSignedTarget);

    const auto* dryLeft = dryBuffer.getReadPointer (0);
    const auto* dryRight = dryBuffer.getNumChannels() > 1 ? dryBuffer.getReadPointer (1) : nullptr;
    auto* leftChannel = buffer.getWritePointer (0);
    auto* rightChannel = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

    const auto readHermite = [this] (const std::vector<float>& delay, float pos) noexcept -> float
    {
        const int base = static_cast<int> (pos);
        const float frac = pos - static_cast<float> (base);
        const int mask = pitchDelaySize - 1;   // power of two
        const float xm1 = delay[(size_t) ((base - 1) & mask)];
        const float x0  = delay[(size_t) (base & mask)];
        const float x1  = delay[(size_t) ((base + 1) & mask)];
        const float x2  = delay[(size_t) ((base + 2) & mask)];
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * frac + c2) * frac + c1) * frac + x0;
    };
    const auto wrap01 = [] (float v) noexcept { v -= std::floor (v); return v; };

    // Output protection: transparent below -1 dBFS, soft knee into a hard ceiling at 0 dBFS, NaN-safe.
    const auto protect = [] (float v) noexcept -> float
    {
        if (! std::isfinite (v)) return 0.0f;
        const float a = std::abs (v);
        if (a <= 0.89f) return v;
        const float soft = 0.89f + 0.11f * std::tanh ((a - 0.89f) / 0.11f);
        return std::copysign (juce::jmin (1.0f, soft), v);
    };

    float blockPeak = 0.0f;
    float depthAccum = 0.0f;

    for (int s = 0; s < numSamples; ++s)
    {
        const float morphSigned   = morphSmoothed.getNextValue();
        const float textureSigned = textureSmoothed.getNextValue();
        const float airSigned     = airSmoothed.getNextValue();
        const float formSigned    = formSmoothed.getNextValue();
        const float blendNorm     = blendSmoothed.getNextValue();
        const float robotMix      = robotSmoothed.getNextValue();
        const float levelGain     = levelGainSmoothed.getNextValue();

        // Tiny neutral window so a knob is fully off at its default.
        const float morphAmt   = juce::jlimit (0.0f, 1.0f, (std::abs (morphSigned) - 0.006f) / 0.994f);
        const float textureAmt = std::abs (textureSigned) > 0.01f ? std::abs (textureSigned) : 0.0f;
        const float formAmt    = std::abs (formSigned) > 0.01f ? std::abs (formSigned) : 0.0f;
        const float airAmt     = std::abs (airSigned) > 0.01f ? std::abs (airSigned) : 0.0f;
        const float morphDepth = juce::jmin (1.0f, morphAmt * mode.depth);
        const float textureDepth = juce::jmin (1.0f, textureAmt * mode.depth);

        // Morph movement LFO (used as a gain wobble, never added into the audio)
        float motionL = 0.0f, motionR = 0.0f;
        if (morphAmt > 0.0f)
        {
            modulationPhase += juce::MathConstants<float>::twoPi * (0.24f + 1.25f * morphAmt) / sr;
            if (modulationPhase >= juce::MathConstants<float>::twoPi * 100.0f)
                modulationPhase -= juce::MathConstants<float>::twoPi * 100.0f;
            const float a = std::sin (modulationPhase);
            const float b = std::sin (modulationPhase * 1.73f + 0.92f);
            motionL = (0.65f * a + 0.35f * b) * mode.motion;
            motionR = (-0.55f * a + 0.45f * b) * mode.motion;
        }

        // ── Pitch (shared delay write, two crossfaded grains) ──
        const float rawL = dryLeft[s];
        const float rawR = dryRight != nullptr ? dryRight[s] : rawL;
        pitchDelayLeft[(size_t) pitchWriteIndex] = rawL;
        pitchDelayRight[(size_t) pitchWriteIndex] = rawR;

        float inL = rawL, inR = rawR;
        if (pitchOn)
        {
            const float phaseA = pitchPhase;
            const float phaseB = wrap01 (phaseA + 0.5f);
            float readA = static_cast<float> (pitchWriteIndex) - (baseDelay + phaseA * static_cast<float> (windowSamples));
            float readB = static_cast<float> (pitchWriteIndex) - (baseDelay + phaseB * static_cast<float> (windowSamples));
            if (readA < 0.0f) readA += static_cast<float> (pitchDelaySize);
            if (readB < 0.0f) readB += static_cast<float> (pitchDelaySize);
            const float winA = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * phaseA);
            const float winB = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * phaseB);
            const float norm = 1.0f / juce::jmax (1.0e-5f, winA + winB);
            inL = (readHermite (pitchDelayLeft, readA) * winA + readHermite (pitchDelayLeft, readB) * winB) * norm;
            inR = (readHermite (pitchDelayRight, readA) * winA + readHermite (pitchDelayRight, readB) * winB) * norm;
            pitchPhase = wrap01 (phaseA + pitchPhaseStep);
        }
        else
        {
            pitchPhase = 0.0f;
        }
        pitchWriteIndex = (pitchWriteIndex + 1) & (pitchDelaySize - 1);

        const float stageIn[2] = { inL, inR };
        const float rawIn[2] = { rawL, rawR };
        const float motion[2] = { motionL, motionR };
        float out[2] {};

        for (int c = 0; c < 2; ++c)
        {
            auto& st = chState[(size_t) c];
            float wet = stageIn[c];

            // ── Form: move the formants (throat size) ──
            if (formAmt > 0.0f)
            {
                auto& f = c == 0 ? formantFiltersLeft : formantFiltersRight;
                float shaped = f[0].processSample (wet);
                shaped = f[1].processSample (shaped);
                shaped = f[2].processSample (shaped);
                const float bodyKeep = 0.54f * wet + 0.46f * stageIn[c];
                const float shifted = formSigned >= 0.0f ? (0.70f * shaped + 0.30f * bodyKeep)
                                                         : (0.86f * shaped + 0.14f * bodyKeep);
                const float formMix = juce::jlimit (0.0f, 1.0f, 0.24f + 0.68f * formAmt);
                const float formComp = 1.0f / (1.0f + 0.35f * formAmt * mode.formRange);
                wet = juce::jmap (formMix, wet, shifted * formComp);
            }
            else
            {
                // keep the filters' memory fresh so turning Form on does not click
                auto& f = c == 0 ? formantFiltersLeft : formantFiltersRight;
                f[0].processSample (wet); f[1].processSample (wet); f[2].processSample (wet);
            }

            // ── Morph: + forward synthetic edge, - rounder and smoother ──
            st.morphLow += morphLowCoeff * (wet - st.morphLow);
            st.morphSmooth += morphSmoothCoeff * (wet - st.morphSmooth);
            const float low = st.morphLow;
            const float high = wet - low;
            const float slope = wet - st.morphPrevIn;
            st.morphPrevIn = wet;

            if (morphAmt > 0.0f)
            {
                float shaped;
                if (morphSigned >= 0.0f)
                {
                    const float edgeGain = 1.0f + 1.85f * morphDepth * mode.edge * (1.0f + 0.25f * motion[c]);
                    const float lifted = low + high * edgeGain;
                    const float pushed = lifted + (0.18f + 0.30f * morphDepth) * mode.edge * slope;
                    const float cubicAmt = 0.08f + 0.22f * morphDepth;
                    const float lim = 1.0f / std::sqrt (3.0f * cubicAmt);
                    const float x = juce::jlimit (-lim, lim, pushed);
                    const float soft = x - cubicAmt * x * x * x;
                    const float cleanKeep = juce::jmap (morphDepth, 0.72f, 0.46f);
                    shaped = cleanKeep * lifted + (1.0f - cleanKeep) * soft;
                }
                else
                {
                    const float body = low * (1.02f + 0.12f * morphDepth);
                    // keep the body, gently soften the mids, roll off the harsh top
                    const float mids = (st.morphSmooth - low) * (0.92f - 0.25f * morphDepth);
                    const float rounded = (body + mids) * (1.0f + (0.02f + 0.05f * morphDepth) * motion[c]);
                    shaped = juce::jmap (juce::jlimit (0.0f, 1.0f, 0.44f + 0.46f * morphDepth), wet, rounded);
                }
                const float morphMix = juce::jlimit (0.0f, 1.0f, 0.28f + 0.72f * morphDepth);
                wet = juce::jmap (morphMix, wet, shaped / (1.0f + 0.12f * morphDepth));
            }

            // ── Texture: + warm → grit → digital, - softer ──
            st.textureLow += textureLowCoeff * (wet - st.textureLow);
            if (textureAmt > 0.0f)
            {
                float tex;
                if (textureSigned >= 0.0f)
                {
                    const float warm = std::tanh (wet * (1.0f + 1.8f * textureDepth));
                    const float grit = std::sin (juce::jlimit (-1.5f, 1.5f, wet * (1.0f + 4.6f * textureDepth * juce::jmax (0.3f, mode.grit))));
                    tex = juce::jmap (juce::jlimit (0.0f, 1.0f, textureDepth * 1.10f * mode.grit), warm, grit);
                    if (mode.digital > 0.0f)
                    {
                        const float steps = juce::jmap (textureDepth, 24.0f, 6.0f);
                        const float digital = std::round (tex * steps) / steps;
                        const float start = 0.75f - 0.40f * mode.digital;   // Digital mode steps in earlier
                        const float toDigital = juce::jlimit (0.0f, 1.0f, (textureDepth - start) * 2.0f) * mode.digital;
                        tex = juce::jmap (toDigital, tex, digital);
                    }
                }
                else
                {
                    tex = st.textureLow;
                }
                const float texMix = juce::jlimit (0.0f, 1.0f, 0.16f + 0.74f * textureDepth);
                wet = juce::jmap (texMix, wet, tex);
            }

            // ── Robot (Robot mode only): ring modulator + metallic comb ──
            if (robotMix > 0.0005f)
            {
                auto& comb = c == 0 ? combLeft : combRight;
                const int combSize = static_cast<int> (comb.size());
                int readIdx = combWriteIndex - combDelay;
                if (readIdx < 0) readIdx += combSize;
                const float resonant = wet + combFeedback * comb[(size_t) readIdx];
                comb[(size_t) combWriteIndex] = resonant;
                const float metallic = resonant * (1.0f - combFeedback);
                const float ring = wet * std::sin (robotPhase) * 1.41f;
                const float robotAmount = robotMix * juce::jlimit (0.0f, 1.0f, 0.70f + 0.30f * morphSigned);
                wet = juce::jmap (robotAmount, wet, 0.55f * ring + 0.45f * metallic * 1.6f);
            }

            // ── Air: + sparkle, - darker ──
            st.airLow += airLowCoeff * (wet - st.airLow);
            if (airAmt > 0.0f)
            {
                if (airSigned > 0.0f)
                {
                    const float band = wet - st.airLow;
                    const float excite = std::tanh (band * (1.6f + 5.0f * airAmt));
                    wet += excite * (0.10f + 0.30f * airAmt) * mode.air;
                }
                else
                {
                    const float darkHz = juce::jmap (airAmt, 14000.0f, 3200.0f);
                    st.darkLow += onePole (darkHz) * (wet - st.darkLow);
                    wet = juce::jmap (juce::jlimit (0.0f, 1.0f, 0.35f + 0.65f * airAmt), wet, st.darkLow);
                }
            }
            if (airSigned >= 0.0f || airAmt == 0.0f)
                st.darkLow = wet;

            // Level match: measure before, apply the (smoothed) gain that keeps wet as loud as the input
            inPowAccum += stageIn[c] * stageIn[c];
            wetPowAccum += wet * wet;
            wet *= levelGain;

            // DC blocker on what the effect added (leaves the untouched signal bit-exact)
            const float added = wet - stageIn[c];
            st.dcOut = added - st.dcIn + dcCoeff * st.dcOut;
            st.dcIn = added;
            wet = stageIn[c] + st.dcOut;

            // Equal-power dry / wet blend
            const float dryGain = std::cos (blendNorm * juce::MathConstants<float>::halfPi);
            const float wetGain = std::sin (blendNorm * juce::MathConstants<float>::halfPi);
            const float headroom = 1.0f / juce::jmax (1.0f, dryGain + wetGain);
            out[c] = (rawIn[c] * dryGain + wet * wetGain) * headroom;
        }

        if (robotMix > 0.0005f)
        {
            combWriteIndex = (combWriteIndex + 1) % static_cast<int> (combLeft.size());
            robotPhase += robotPhaseStep;
            if (robotPhase >= juce::MathConstants<float>::twoPi)
                robotPhase -= juce::MathConstants<float>::twoPi;
        }

        const bool untouched = ! pitchOn && morphAmt == 0.0f && textureAmt == 0.0f && formAmt == 0.0f
                               && airAmt == 0.0f && robotMix <= 0.0005f;
        float outL = untouched ? out[0] : protect (out[0]);
        float outR = untouched ? out[1] : protect (out[1]);
        if (! std::isfinite (outL)) outL = 0.0f;
        if (! std::isfinite (outR)) outR = 0.0f;

        leftChannel[s] = outL;
        if (rightChannel != nullptr)
            rightChannel[s] = outR;

        // Level match: every 64 samples, steer the gain towards input loudness (~300 ms memory).
        // Counted across blocks, so the result does not depend on the host's buffer size.
        levelActive = levelActive || ! untouched;
        if (++levelCounter >= 64)
        {
            const float k = 1.0f - std::exp (-64.0f / (0.30f * sr));
            levelInPow  += k * (inPowAccum  - levelInPow);
            levelWetPow += k * (wetPowAccum - levelWetPow);
            float target = 1.0f;
            if (levelActive && levelInPow > 1.0e-10f && levelWetPow > 1.0e-10f)
                target = juce::jlimit (0.125f, 2.0f, std::sqrt (levelInPow / levelWetPow));
            if (! std::isfinite (target)) target = 1.0f;
            levelGainSmoothed.setTargetValue (target);
            levelCounter = 0;
            inPowAccum = wetPowAccum = 0.0f;
            levelActive = false;
        }

        pushNextSampleIntoAnalyzer (0.5f * (rawL + rawR));
        blockPeak = juce::jmax (blockPeak, std::abs (outL), std::abs (outR));
        depthAccum += juce::jmax (juce::jmax (morphDepth, textureDepth), juce::jmax (formAmt, airAmt), robotMix);
    }

    // If anything ever went non-finite inside a filter, start clean next block instead of staying silent.
    for (const auto& st : chState)
        if (! std::isfinite (st.morphLow + st.morphSmooth + st.textureLow + st.airLow + st.darkLow + st.dcOut))
        {
            resetVoiceState();
            break;
        }

    displayDepth.store (depthAccum / static_cast<float> (numSamples));
    outputPeakLevel.store (blockPeak);
    refreshAnalyzerData();
}

bool NovaVoiceAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* NovaVoiceAudioProcessor::createEditor() { return new NovaVoiceAudioProcessorEditor (*this); }

void NovaVoiceAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    const auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void NovaVoiceAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NovaVoiceAudioProcessor();
}
