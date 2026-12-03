#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

NovaCleanV2AudioProcessor::NovaCleanV2AudioProcessor()
    : AudioProcessor (BusesProperties()
        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
}

NovaCleanV2AudioProcessor::~NovaCleanV2AudioProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout NovaCleanV2AudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterChoice> ("presetIndex", "Selected Preset",
        juce::StringArray {
            "Vocal Clean (Default)",
            "Mouth Clicks",
            "Heavy Vocal Clicks",
            "Soft Preserve",
            "Rap Transient Safe",
            "Crackle Repair",
            "Digital Glitch Fix",
            "Background Artifact Assist",
            "Aggressive Clean",
            "Emergency Repair"
        }, 0));

    layout.add (std::make_unique<juce::AudioParameterChoice> ("mode", "Mode",
        juce::StringArray { "Vocal", "Digital", "Crackle" }, 0));

    layout.add (std::make_unique<juce::AudioParameterFloat> ("clean", "Clean",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.01f), 62.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> ("preserve", "Preserve",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.01f), 72.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> ("mix", "Mix",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.01f), 100.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> ("outputGain", "Output Gain",
        juce::NormalisableRange<float> (-12.0f, 12.0f, 0.01f), -1.92f));

    layout.add (std::make_unique<juce::AudioParameterBool> ("bypass", "Bypass", false));
    layout.add (std::make_unique<juce::AudioParameterBool> ("lowLatency", "Low Latency", false));
    layout.add (std::make_unique<juce::AudioParameterBool> ("listenRemoved", "Listen Removed", false));
    layout.add (std::make_unique<juce::AudioParameterBool> ("advanced", "Advanced", true));

    layout.add (std::make_unique<juce::AudioParameterFloat> ("sensitivity", "Sensitivity",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.01f), 100.0f));
    layout.add (std::make_unique<juce::AudioParameterChoice> ("clickSize", "Click Size",
        juce::StringArray { "Micro", "Short", "Medium" }, 1));
    layout.add (std::make_unique<juce::AudioParameterChoice> ("freqFocus", "Frequency Focus",
        juce::StringArray { "High", "Mid", "Full" }, 2));

    layout.add (std::make_unique<juce::AudioParameterFloat> ("strength", "Strength",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.01f), 95.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> ("shape", "Shape",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.01f), 80.0f));
    layout.add (std::make_unique<juce::AudioParameterChoice> ("interpolation", "Interpolation",
        juce::StringArray { "Basic", "Smart" }, 1));

    layout.add (std::make_unique<juce::AudioParameterFloat> ("vocalProtect", "Vocal Protect",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.01f), 72.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> ("transientGuard", "Transient Guard",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.01f), 60.0f));

    layout.add (std::make_unique<juce::AudioParameterBool> ("hqMode", "HQ Mode", true));

    return layout;
}

const juce::String NovaCleanV2AudioProcessor::getName() const { return JucePlugin_Name; }
bool NovaCleanV2AudioProcessor::acceptsMidi() const { return false; }
bool NovaCleanV2AudioProcessor::producesMidi() const { return false; }
bool NovaCleanV2AudioProcessor::isMidiEffect() const { return false; }
double NovaCleanV2AudioProcessor::getTailLengthSeconds() const { return 0.0; }

int NovaCleanV2AudioProcessor::getNumPrograms() { return 1; }
int NovaCleanV2AudioProcessor::getCurrentProgram() { return 0; }
void NovaCleanV2AudioProcessor::setCurrentProgram (int) {}
const juce::String NovaCleanV2AudioProcessor::getProgramName (int) { return {}; }
void NovaCleanV2AudioProcessor::changeProgramName (int, const juce::String&) {}

void NovaCleanV2AudioProcessor::runNRFrame (NRChannel& ch, float cleanNorm, float preserveNorm)
{
    // 1. Build windowed frame from ring buffer
    std::vector<float> fftData (nrFftSize * 2, 0.0f);
    for (int i = 0; i < nrFftSize; ++i)
    {
        int idx = (ch.inputWritePos - nrFftSize + i + (int) ch.inputBuf.size()) % (int) ch.inputBuf.size();
        fftData[i] = ch.inputBuf[idx] * nrHannWindow[i];
    }

    // 2. Forward FFT (real-only, interleaved)
    nrFft->performRealOnlyForwardTransform (fftData.data(), true);

    // 3. Compute magnitude per bin
    std::vector<float> mag (nrBins);
    for (int k = 0; k < nrBins; ++k)
    {
        float re = fftData[k * 2], im = fftData[k * 2 + 1];
        mag[k] = std::sqrt (re * re + im * im);
    }

    // 4. Update noise floor (minimum statistics)
    ch.magHistory[ch.magHistoryIdx] = mag;
    ch.magHistoryIdx = (ch.magHistoryIdx + 1) % noiseMinFrames;

    std::vector<float> minMag (nrBins, 1e9f);
    for (int f = 0; f < noiseMinFrames; ++f)
        for (int k = 0; k < nrBins; ++k)
            minMag[k] = std::min (minMag[k], ch.magHistory[f][k]);

    // Bias compensation: the minimum of noiseMinFrames noisy magnitude
    // samples systematically UNDERESTIMATES the true average noise level
    // (a well-known property of minimum-statistics noise estimators - see
    // Martin 2001). Left uncorrected, the tracked "noise floor" sits far
    // below the real background noise, so the Wiener gain below never
    // drops much below unity and the plugin barely attenuates real noise
    // no matter how high Clean is set. This constant was calibrated
    // against FunctionalDiag.cpp's synthetic-noise measurement (Test 1)
    // to bring stationary background noise down by >15dB at Clean=100.
    constexpr float noiseFloorBiasCompensation = 6.0f;
    for (int k = 0; k < nrBins; ++k)
        minMag[k] *= noiseFloorBiasCompensation;

    if (! ch.noiseFloorInitialized)
    {
        ch.noiseFloor = minMag;
        ch.noiseFloorInitialized = true;
    }
    else
    {
        for (int k = 0; k < nrBins; ++k)
        {
            // Trust downward moves (a quieter gap = real noise-floor info)
            // quickly; be more cautious on upward moves so sustained loud
            // signal doesn't get mistaken for a rising noise floor - but
            // 0.995 (previous value) has a multi-second time constant and
            // never practically converges. 0.95 still keeps the intended
            // asymmetry while actually reaching the target in ~1-2s.
            float alpha = (minMag[k] < ch.noiseFloor[k]) ? 0.9f : 0.95f;
            ch.noiseFloor[k] = alpha * ch.noiseFloor[k] + (1.0f - alpha) * minMag[k];
        }
    }

    // 4b. Time-smooth the magnitude estimate before computing SNR. Raw
    // per-frame magnitude of stationary noise fluctuates wildly (Rayleigh-
    // distributed) and randomly spikes well above its own average from
    // frame to frame; comparing that noisy instantaneous value directly
    // against the noise floor meant real background noise was passing
    // through almost unattenuated most of the time regardless of the
    // Clean/Preserve settings. Smoothing first gives a stable signal
    // estimate, so real noise reliably reads as "at the floor" while a
    // genuine onset (vocal, transient) still shows a clear sustained rise.
    if (! ch.smoothedMagInitialized)
    {
        ch.smoothedMag = mag;
        ch.smoothedMagInitialized = true;
    }
    else
    {
        constexpr float smAlpha = 0.88f;
        for (int k = 0; k < nrBins; ++k)
            ch.smoothedMag[k] = smAlpha * ch.smoothedMag[k] + (1.0f - smAlpha) * mag[k];
    }

    // 5. Compute Wiener gain per bin and apply.
    // Clean sets how deep the reduction can go (up to -45dB at 100%);
    // Preserve tempers that depth to protect wanted detail (at 100%
    // Preserve, only ~35% of the max attenuation is applied). Defaults
    // (Clean=62, Preserve=72) land close to the old fixed -15.7dB floor,
    // but pushing Clean up / Preserve down now reaches real, clearly
    // audible reduction instead of capping out around -26dB.
    const float maxAttenDb = juce::jmap (cleanNorm, 0.0f, 1.0f, 0.0f, 45.0f);
    const float protectEase = juce::jmap (preserveNorm, 0.0f, 1.0f, 1.0f, 0.35f);
    const float minGain = juce::Decibels::decibelsToGain (-(maxAttenDb * protectEase));
    // Preserve also eases the over-subtraction margin: low Preserve digs
    // harder into anything near the noise floor (wider margin), high
    // Preserve is gentler, so its effect is clearly audible even for
    // content that never reaches the hard floor above.
    const float oversubtraction = juce::jmap (preserveNorm, 0.0f, 1.0f, 2.2f, 1.2f);
    for (int k = 0; k < nrBins; ++k)
    {
        float signal2 = ch.smoothedMag[k] * ch.smoothedMag[k];
        float noise2  = ch.noiseFloor[k] * ch.noiseFloor[k] * oversubtraction;
        float snr = juce::jmax (0.0f, (signal2 - noise2) / (noise2 + 1e-12f));
        float gain = juce::jmax (minGain, snr / (snr + 1.0f));
        fftData[k * 2]     *= gain;
        fftData[k * 2 + 1] *= gain;
    }

    // 6. Inverse FFT + overlap-add
    nrFft->performRealOnlyInverseTransform (fftData.data());
    float scale = (float) nrHopSize / ((float) nrFftSize * 0.5f);
    for (int i = 0; i < nrFftSize; ++i)
    {
        int idx = (ch.outputWritePos + i) % (int) ch.outputBuf.size();
        ch.outputBuf[idx] += fftData[i] * nrHannWindow[i] * scale;
    }
    ch.outputWritePos = (ch.outputWritePos + nrHopSize) % (int) ch.outputBuf.size();
}

void NovaCleanV2AudioProcessor::processNRChannel (NRChannel& ch, const float* in, float* out, int numSamples, float cleanNorm, float preserveNorm)
{
    for (int s = 0; s < numSamples; ++s)
    {
        ch.inputBuf[ch.inputWritePos] = in[s];
        ch.inputWritePos = (ch.inputWritePos + 1) % (int) ch.inputBuf.size();
        ch.samplesSinceHop++;
        if (ch.samplesSinceHop >= nrHopSize)
        {
            ch.samplesSinceHop = 0;
            runNRFrame (ch, cleanNorm, preserveNorm);
        }
        out[s] = ch.outputBuf[ch.outputReadPos];
        ch.outputBuf[ch.outputReadPos] = 0.0f;
        ch.outputReadPos = (ch.outputReadPos + 1) % (int) ch.outputBuf.size();
    }
}

void NovaCleanV2AudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    lookAheadSamples = juce::jmax (1, static_cast<int> (std::round (0.010 * currentSampleRate))); // 10 ms
    {
        // de-click lookahead: the largest the repair window can ever need, so the delay never moves with a knob
        const int papr = juce::jmax (4, static_cast<int> (std::round (0.002 * currentSampleRate)));
        const int repairMax = juce::jmax (2, static_cast<int> (std::round (papr * 1.3)));
        declickDelay = juce::jmax (juce::jmax (lookAheadSamples, 6), repairMax + papr + 2);
    }
    lowLatencyActive = apvts.getRawParameterValue ("lowLatency")->load() > 0.5f;
    setLatencySamples (currentLatency());
    for (auto* d : { &dryDelay, &nrSkipDelay }) for (auto& v : *d) v.assign (kDelayRing, 0.0f);
    dryDelayPos = nrSkipPos = 0;

    const float dt = 1.0f / static_cast<float> (juce::jmax (1.0, currentSampleRate));
    const float rc = 1.0f / (2.0f * juce::MathConstants<float>::pi * 8000.0f);
    detectHpAlpha = rc / (rc + dt);

    dryBuffer.setSize (2, samplesPerBlock);
    removedBuffer.setSize (2, samplesPerBlock);

    // STFT NR init
    nrFft = std::make_unique<juce::dsp::FFT> (nrFftOrder);
    nrHannWindow.resize (nrFftSize);
    for (int i = 0; i < nrFftSize; ++i)
        nrHannWindow[i] = 0.5f * (1.0f - std::cos (2.0f * juce::MathConstants<float>::pi * i / (nrFftSize - 1)));
    nrL.reset (nrFftSize, nrBins, noiseMinFrames);
    nrR.reset (nrFftSize, nrBins, noiseMinFrames);

    for (auto& s : channelStates)
        s = ChannelState{};

    mixSmoothed.reset (sampleRate, 0.08);
    outputGainSmoothed.reset (sampleRate, 0.06);
    bypassSmoothed.reset (sampleRate, 0.02);
    listenRemovedSmoothed.reset (sampleRate, 0.02);

    mixSmoothed.setCurrentAndTargetValue (1.0f);
    outputGainSmoothed.setCurrentAndTargetValue (1.0f);
    bypassSmoothed.setCurrentAndTargetValue (0.0f);
    listenRemovedSmoothed.setCurrentAndTargetValue (0.0f);
}

void NovaCleanV2AudioProcessor::releaseResources()
{
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool NovaCleanV2AudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
        && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;

    return true;
}
#endif

void NovaCleanV2AudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    hostBypass.feed (buffer);
    if (licenseGate.blocks (buffer)) return;   // not activated: pass audio through
    juce::ScopedNoDenormals noDenormals;

    const auto totalNumInputChannels = getTotalNumInputChannels();
    const auto totalNumOutputChannels = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, numSamples);

    if (dryBuffer.getNumSamples() < numSamples)
    {
        dryBuffer.setSize (2, numSamples, false, false, true);
        removedBuffer.setSize (2, numSamples, false, false, true);
    }

    const int channels = juce::jmin (2, totalNumInputChannels);
    for (int ch = 0; ch < channels; ++ch)
    {
        dryBuffer.copyFrom (ch, 0, buffer, ch, 0, numSamples);
        removedBuffer.clear (ch, 0, numSamples);
    }

    // Low Latency: de-click only (no spectral NR); the host is told the new latency.
    if (const bool ll = apvts.getRawParameterValue ("lowLatency")->load() > 0.5f; ll != lowLatencyActive)
    {
        lowLatencyActive = ll;
        setLatencySamples (currentLatency());
    }

    // Dry path delayed by exactly the wet path's latency, so Mix and Bypass line up with the processed audio.
    {
        const int lat = currentLatency();
        for (int i = 0; i < numSamples; ++i)
        {
            const int w = (dryDelayPos + i) & (kDelayRing - 1);
            const int rd = (w - lat + kDelayRing) & (kDelayRing - 1);
            for (int ch = 0; ch < channels; ++ch)
            {
                auto& ring = dryDelay[(size_t) ch];
                ring[(size_t) w] = dryBuffer.getSample (ch, i);
                dryBuffer.setSample (ch, i, ring[(size_t) rd]);
            }
        }
        dryDelayPos = (dryDelayPos + numSamples) & (kDelayRing - 1);
    }

    const auto mode = static_cast<Mode> (static_cast<int> (apvts.getRawParameterValue ("mode")->load()));
    const auto clickSize = static_cast<ClickSize> (static_cast<int> (apvts.getRawParameterValue ("clickSize")->load()));
    const auto freqFocus = static_cast<FrequencyFocus> (static_cast<int> (apvts.getRawParameterValue ("freqFocus")->load()));
    const float cleanNorm = juce::jlimit (0.0f, 1.0f, apvts.getRawParameterValue ("clean")->load() / 100.0f);
    const float preserveNorm = juce::jlimit (0.0f, 1.0f, apvts.getRawParameterValue ("preserve")->load() / 100.0f);
    const float strengthNorm = juce::jlimit (0.0f, 1.0f, apvts.getRawParameterValue ("strength")->load() / 100.0f);
    const float shapeNorm = juce::jlimit (0.0f, 1.0f, apvts.getRawParameterValue ("shape")->load() / 100.0f);
    const bool smartInterpolation = static_cast<int> (apvts.getRawParameterValue ("interpolation")->load()) == Smart;
    const float vocalProtectNorm = juce::jlimit (0.0f, 1.0f, apvts.getRawParameterValue ("vocalProtect")->load() / 100.0f);
    const float transientGuardNorm = juce::jlimit (0.0f, 1.0f, apvts.getRawParameterValue ("transientGuard")->load() / 100.0f);
    const float sensitivityNorm = juce::jlimit (0.0f, 1.0f, apvts.getRawParameterValue ("sensitivity")->load() / 100.0f);
    float paprThreshold = juce::jmap (sensitivityNorm, 0.0f, 1.0f, 7.0f, 2.4f);
    if (mode == Digital)
        paprThreshold *= 0.92f;
    else if (mode == Crackle)
        paprThreshold *= 0.86f;

    float hpThreshold = juce::jmap (sensitivityNorm, 0.0f, 1.0f, 0.028f, 0.006f);
    if (clickSize == Micro)
        hpThreshold *= 0.84f;
    else if (clickSize == Medium)
        hpThreshold *= 1.10f;

    const float freqScale = (freqFocus == High ? 0.9f : (freqFocus == Mid ? 1.0f : 1.15f));
    hpThreshold *= freqScale;

    // Vocal Protect: raises detection thresholds so sibilance/consonants
    // (which look click-like to the sidechain) are less likely to false-
    // trigger and get chewed up as if they were clicks.
    paprThreshold *= juce::jmap (vocalProtectNorm, 0.0f, 1.0f, 1.0f, 1.7f);
    hpThreshold *= juce::jmap (vocalProtectNorm, 0.0f, 1.0f, 1.0f, 1.5f);

    const int processingDelaySamples = juce::jmax (lookAheadSamples, 6);
    const int paprWindowSamples = juce::jmax (4, static_cast<int> (std::round (0.002 * currentSampleRate)));
    // Transient Guard: shortens the repair segment so a false-positive
    // near a real transient smears less of it.
    const int repairWindowSamples = juce::jmax (2, static_cast<int> (std::round (
        paprWindowSamples * juce::jmap (transientGuardNorm, 0.0f, 1.0f, 1.3f, 0.55f))));
    const int requiredFuture = declickDelay;   // fixed: reported latency must not move with Transient Guard
    jassert (requiredFuture >= repairWindowSamples + paprWindowSamples + 2);

    int removedEvents = 0;

    // --- NR stage: STFT spectral noise reduction before click repair (fixed nrFftSize delay) ---
    if (! lowLatencyActive)
    {
        juce::AudioBuffer<float> nrOut (channels, numSamples);
        nrOut.clear();
        if (channels >= 1)
            processNRChannel (nrL, buffer.getReadPointer (0), nrOut.getWritePointer (0), numSamples, cleanNorm, preserveNorm);
        if (channels >= 2)
            processNRChannel (nrR, buffer.getReadPointer (1), nrOut.getWritePointer (1), numSamples, cleanNorm, preserveNorm);

        // Clean at ~0: the plain input, delayed the same nrFftSize so the timing never changes with the knob
        for (int i = 0; i < numSamples; ++i)
        {
            const int w = (nrSkipPos + i) & (kDelayRing - 1);
            const int rd = (w - nrFftSize + kDelayRing) & (kDelayRing - 1);
            for (int ch = 0; ch < channels; ++ch)
            {
                auto& ring = nrSkipDelay[(size_t) ch];
                ring[(size_t) w] = buffer.getSample (ch, i);
                if (cleanNorm <= 0.01f) nrOut.setSample (ch, i, ring[(size_t) rd]);
            }
        }
        nrSkipPos = (nrSkipPos + numSamples) & (kDelayRing - 1);

        for (int ch = 0; ch < channels; ++ch)
            buffer.copyFrom (ch, 0, nrOut, ch, 0, numSamples);
    }
    // --- End NR stage ---

    for (int ch = 0; ch < channels; ++ch)
    {
        auto* x = buffer.getWritePointer (ch);
        auto* removed = removedBuffer.getWritePointer (ch);

        auto& state = channelStates[static_cast<size_t> (ch)];

        for (int i = 0; i < numSamples; ++i)
        {
            const float in = x[i];

            // Detection sidechain: 8 kHz high-pass plus slew gating to reject vocal motion.
            const float hp = detectHpAlpha * (state.hpPrevY + in - state.hpPrevX);
            state.hpPrevX = in;
            state.hpPrevY = hp;

            state.rawLookAhead.push_back (in);
            state.hpLookAhead.push_back (hp);

            float repairedOut = 0.0f;
            float removedOut = 0.0f;

            if (static_cast<int> (state.rawLookAhead.size()) > requiredFuture)
            {
                const float curr = state.rawLookAhead[0];
                const float hp0 = state.hpLookAhead[0];
                float surroundingAbsSum = 0.0f;
                int surroundingCount = 0;

                for (int n = 1; n <= paprWindowSamples; ++n)
                {
                    if (static_cast<int> (state.rawHistory.size()) >= n)
                    {
                        const auto historyIndex = state.rawHistory.size() - static_cast<size_t> (n);
                        surroundingAbsSum += std::abs (state.rawHistory[historyIndex]);
                        ++surroundingCount;
                    }

                    if (n < static_cast<int> (state.rawLookAhead.size()))
                    {
                        surroundingAbsSum += std::abs (state.rawLookAhead[static_cast<size_t> (n)]);
                        ++surroundingCount;
                    }
                }

                const float surroundingAvg = surroundingCount > 0
                    ? surroundingAbsSum / static_cast<float> (surroundingCount)
                    : std::abs (curr);

                const float papr = std::abs (curr) / juce::jmax (surroundingAvg, 1.0e-6f);
                const float hpSlew = std::abs (hp0 - state.prevHp1);
                const float slewFloor = juce::jmax (1.0e-5f, surroundingAvg * juce::jmap (cleanNorm, 0.0f, 1.0f, 1.65f, 1.15f));
                const bool detected = papr > paprThreshold
                    && std::abs (hp0) > hpThreshold
                    && hpSlew > slewFloor;

                if (detected && ! state.repairActive)
                {
                    state.repairActive = true;
                    state.repairTotal = repairWindowSamples;
                    state.repairIndex = 0;
                    const auto histSize = state.rawHistory.size();
                    state.repairP1 = histSize > 0 ? state.rawHistory[histSize - 1] : curr;
                    state.repairP0 = histSize > 1 ? state.rawHistory[histSize - 2] : state.repairP1;
                    const int rightAnchorIndex = juce::jmin (static_cast<int> (state.rawLookAhead.size()) - 1, state.repairTotal + 1);
                    state.repairP2 = state.rawLookAhead[static_cast<size_t> (rightAnchorIndex)];
                    const int farAnchorIndex = juce::jmin (static_cast<int> (state.rawLookAhead.size()) - 1, rightAnchorIndex + 1);
                    state.repairP3 = state.rawLookAhead[static_cast<size_t> (farAnchorIndex)];
                    ++removedEvents;
                }

                if (state.repairActive)
                {
                    const float rawT = static_cast<float> (state.repairIndex + 1)
                        / static_cast<float> (juce::jmax (1, state.repairTotal + 1));

                    // Shape: blends the crossfade curve from linear (SMOOTH)
                    // toward an eased S-curve (TRANSPARENT) - the eased curve
                    // is less audible as a "ramp" at the repair boundary.
                    const float smoothstepT = rawT * rawT * (3.0f - 2.0f * rawT);
                    const float t = rawT + (smoothstepT - rawT) * shapeNorm;

                    float interpolated;
                    if (smartInterpolation)
                    {
                        // Catmull-Rom cubic through P0..P3 - a smoother,
                        // more natural reconstruction across the gap than
                        // a straight line, especially for larger gaps.
                        const float t2 = t * t, t3 = t2 * t;
                        interpolated = 0.5f * ((2.0f * state.repairP1)
                            + (-state.repairP0 + state.repairP2) * t
                            + (2.0f * state.repairP0 - 5.0f * state.repairP1 + 4.0f * state.repairP2 - state.repairP3) * t2
                            + (-state.repairP0 + 3.0f * state.repairP1 - 3.0f * state.repairP2 + state.repairP3) * t3);
                    }
                    else
                    {
                        interpolated = state.repairP1 + (state.repairP2 - state.repairP1) * t;
                    }

                    // Strength: how much of the interpolated repair actually
                    // replaces the raw signal (100% = full replacement).
                    repairedOut = curr + (interpolated - curr) * strengthNorm;
                    removedOut = curr - repairedOut;

                    ++state.repairIndex;
                    if (state.repairIndex >= state.repairTotal)
                        state.repairActive = false;
                }
                else
                {
                    repairedOut = curr;
                    removedOut = 0.0f;
                }

                x[i] = repairedOut;
                removed[i] = removedOut;

                state.prevRaw2 = state.prevRaw1;
                state.prevRaw1 = curr;
                state.prevHp2 = state.prevHp1;
                state.prevHp1 = hp0;
                state.rawHistory.push_back (curr);
                while (static_cast<int> (state.rawHistory.size()) > processingDelaySamples + paprWindowSamples + repairWindowSamples + 4)
                    state.rawHistory.pop_front();

                state.rawLookAhead.pop_front();
                state.hpLookAhead.pop_front();
            }
            else
            {
                // Startup/pipeline fill: silence until the lookahead queue is primed (keeps the delay constant).
                x[i] = 0.0f;
                removed[i] = 0.0f;
            }
        }
    }

    const float mixNorm = juce::jlimit (0.0f, 1.0f, apvts.getRawParameterValue ("mix")->load() / 100.0f);
    const float gainDb = apvts.getRawParameterValue ("outputGain")->load();
    const bool bypass = apvts.getRawParameterValue ("bypass")->load() > 0.5f;
    const bool listenRemoved = apvts.getRawParameterValue ("listenRemoved")->load() > 0.5f;

    mixSmoothed.setTargetValue (mixNorm);
    outputGainSmoothed.setTargetValue (juce::Decibels::decibelsToGain (gainDb));
    bypassSmoothed.setTargetValue (bypass ? 1.0f : 0.0f);
    listenRemovedSmoothed.setTargetValue (listenRemoved ? 1.0f : 0.0f);

    float inPeakL = 0.0f, inPeakR = 0.0f;
    float outPeakL = 0.0f, outPeakR = 0.0f;
    float removedEnergy = 0.0f;

    for (int ch = 0; ch < channels; ++ch)
    {
        auto* x = buffer.getWritePointer (ch);
        auto* dry = dryBuffer.getReadPointer (ch);
        auto* removedAlg = removedBuffer.getReadPointer (ch);

        for (int i = 0; i < numSamples; ++i)
        {
            const float drySample = dry[i];
            const float wetSample = x[i];

            const float mixNow = mixSmoothed.getNextValue();
            const float gainNow = outputGainSmoothed.getNextValue();
            const float bypassNow = bypassSmoothed.getNextValue();
            const float listenNow = listenRemovedSmoothed.getNextValue();

            const float blended = drySample * (1.0f - mixNow) + wetSample * mixNow;
            const float normalOut = blended * gainNow;
            const float removedAlgSample = removedAlg[i];
            const float removedOut = removedAlgSample;
            const float modeOut = normalOut * (1.0f - listenNow) + removedOut * listenNow;
            const float finalOut = drySample * bypassNow + modeOut * (1.0f - bypassNow);

            x[i] = finalOut;

            if (ch == 0)
            {
                inPeakL = juce::jmax (inPeakL, std::abs (drySample));
                outPeakL = juce::jmax (outPeakL, std::abs (finalOut));
            }
            else
            {
                inPeakR = juce::jmax (inPeakR, std::abs (drySample));
                outPeakR = juce::jmax (outPeakR, std::abs (finalOut));
            }

            removedEnergy += removedAlgSample * removedAlgSample;
        }
    }

    inputMeterL.store (0.82f * inputMeterL.load() + 0.18f * inPeakL);
    inputMeterR.store (0.82f * inputMeterR.load() + 0.18f * inPeakR);
    outputMeterL.store (0.82f * outputMeterL.load() + 0.18f * outPeakL);
    outputMeterR.store (0.82f * outputMeterR.load() + 0.18f * outPeakR);

    const float removedNorm = juce::jlimit (0.0f, 1.0f, std::sqrt (removedEnergy / juce::jmax (1, numSamples * channels)) * 16.0f);
    removedAmountNorm.store (0.75f * removedAmountNorm.load() + 0.25f * removedNorm);
    clicksRemovedCount.store (removedEvents);
}

bool NovaCleanV2AudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* NovaCleanV2AudioProcessor::createEditor() { return new NovaCleanV2AudioProcessorEditor (*this); }

void NovaCleanV2AudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void NovaCleanV2AudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState.get() != nullptr && xmlState->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NovaCleanV2AudioProcessor();
}
