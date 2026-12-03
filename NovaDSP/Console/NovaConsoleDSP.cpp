#include "NovaConsoleDSP.h"

#include <cmath>

namespace
{
    float dbToGain (float db) noexcept
    {
        return juce::Decibels::decibelsToGain (db);
    }

    float gainToDb (float gain) noexcept
    {
        return juce::Decibels::gainToDecibels (juce::jmax (gain, 1.0e-6f));
    }
}

// ── Static profile helpers ────────────────────────────────────────────────────
// Verbatim from Nova Console/Source/PluginProcessor.cpp :: profileForMode()

NovaConsoleDSP::ModeProfile NovaConsoleDSP::profileForMode (ConsoleMode mode) noexcept
{
    ModeProfile p {};

    switch (mode)
    {
        case ConsoleMode::clean:
            p.warmth = 0.09f; p.presence = 1.02f; p.eqWidth = 1.03f;
            p.upperMidAggression = 0.96f; p.airSmoothness = 1.04f; p.lowMidWeight = 0.95f;
            p.oddDrive = 0.45f; p.evenDrive = 0.34f; p.clipSoftness = 1.06f;
            p.transientPunch = 0.98f; p.transientRetention = 1.06f;
            p.stereoWidthBias = 1.02f; p.centerWeight = 0.98f; p.sideSoftness = 1.00f;
            p.crosstalkBias = 0.90f; p.outputTrim = 1.00f;
            break;

        case ConsoleMode::british:
            p.warmth = 0.30f; p.presence = 1.09f; p.eqWidth = 0.95f;
            p.upperMidAggression = 1.08f; p.airSmoothness = 0.96f; p.lowMidWeight = 0.98f;
            p.oddDrive = 0.70f; p.evenDrive = 0.40f; p.clipSoftness = 0.90f;
            p.transientPunch = 1.18f; p.transientRetention = 0.95f;
            p.stereoWidthBias = 0.98f; p.centerWeight = 1.04f; p.sideSoftness = 0.96f;
            p.crosstalkBias = 1.08f; p.outputTrim = 0.975f;
            break;

        case ConsoleMode::tubeTape:
            p.warmth = 0.39f; p.presence = 0.93f; p.eqWidth = 0.98f;
            p.upperMidAggression = 0.92f; p.airSmoothness = 1.10f; p.lowMidWeight = 1.08f;
            p.oddDrive = 0.46f; p.evenDrive = 0.76f; p.clipSoftness = 1.14f;
            p.transientPunch = 0.90f; p.transientRetention = 0.92f;
            p.stereoWidthBias = 0.99f; p.centerWeight = 1.01f; p.sideSoftness = 1.05f;
            p.crosstalkBias = 1.02f; p.outputTrim = 0.955f;
            break;

        case ConsoleMode::gold:
            p.warmth = 0.24f; p.presence = 1.06f; p.eqWidth = 0.97f;
            p.upperMidAggression = 1.00f; p.airSmoothness = 1.08f; p.lowMidWeight = 1.02f;
            p.oddDrive = 0.52f; p.evenDrive = 0.58f; p.clipSoftness = 1.10f;
            p.transientPunch = 1.00f; p.transientRetention = 0.98f;
            p.stereoWidthBias = 1.01f; p.centerWeight = 1.00f; p.sideSoftness = 1.03f;
            p.crosstalkBias = 0.98f; p.outputTrim = 0.97f;
            break;

        case ConsoleMode::modern:
            p.warmth = 0.14f; p.presence = 1.11f; p.eqWidth = 1.04f;
            p.upperMidAggression = 1.01f; p.airSmoothness = 1.03f; p.lowMidWeight = 0.97f;
            p.oddDrive = 0.48f; p.evenDrive = 0.44f; p.clipSoftness = 1.04f;
            p.transientPunch = 1.03f; p.transientRetention = 1.08f;
            p.stereoWidthBias = 1.06f; p.centerWeight = 0.97f; p.sideSoftness = 1.01f;
            p.crosstalkBias = 0.92f; p.outputTrim = 0.985f;
            break;
    }

    return p;
}

NovaConsoleDSP::ModeProfile NovaConsoleDSP::blendProfiles (const ModeProfile& a,
                                                            const ModeProfile& b,
                                                            float t) noexcept
{
    const float m = juce::jlimit (0.0f, 1.0f, t);
    ModeProfile p {};
    p.warmth             = juce::jmap (m, a.warmth,             b.warmth);
    p.presence           = juce::jmap (m, a.presence,           b.presence);
    p.eqWidth            = juce::jmap (m, a.eqWidth,            b.eqWidth);
    p.upperMidAggression = juce::jmap (m, a.upperMidAggression, b.upperMidAggression);
    p.airSmoothness      = juce::jmap (m, a.airSmoothness,      b.airSmoothness);
    p.lowMidWeight       = juce::jmap (m, a.lowMidWeight,       b.lowMidWeight);
    p.oddDrive           = juce::jmap (m, a.oddDrive,           b.oddDrive);
    p.evenDrive          = juce::jmap (m, a.evenDrive,          b.evenDrive);
    p.clipSoftness       = juce::jmap (m, a.clipSoftness,       b.clipSoftness);
    p.transientPunch     = juce::jmap (m, a.transientPunch,     b.transientPunch);
    p.transientRetention = juce::jmap (m, a.transientRetention, b.transientRetention);
    p.stereoWidthBias    = juce::jmap (m, a.stereoWidthBias,    b.stereoWidthBias);
    p.centerWeight       = juce::jmap (m, a.centerWeight,       b.centerWeight);
    p.sideSoftness       = juce::jmap (m, a.sideSoftness,       b.sideSoftness);
    p.crosstalkBias      = juce::jmap (m, a.crosstalkBias,      b.crosstalkBias);
    p.outputTrim         = juce::jmap (m, a.outputTrim,         b.outputTrim);
    return p;
}

// ── Preamp static helpers ─────────────────────────────────────────────────────

float NovaConsoleDSP::saturateSmooth (float x) noexcept
{
    return std::tanh (x);
}

float NovaConsoleDSP::applyColorTilt (float sample, float color) noexcept
{
    const float dark   = juce::jmap (color, 0.0f, 1.0f, 1.08f, 0.96f);
    const float bright = juce::jmap (color, 0.0f, 1.0f, 0.94f, 1.08f);
    return sample * (0.65f * dark + 0.35f * bright);
}

// ── Lifecycle ─────────────────────────────────────────────────────────────────

void NovaConsoleDSP::prepare (const juce::dsp::ProcessSpec& spec,
                               const NovaConsoleParameters& initial)
{
    currentSampleRate = juce::jmax (1.0, spec.sampleRate);
    params = initial;

    // Filters are per-channel mono processors inside a stereo buffer.
    juce::dsp::ProcessSpec monoSpec { spec.sampleRate, spec.maximumBlockSize, 1 };

    for (int ch = 0; ch < 2; ++ch)
    {
        hpf[ch].reset();
        lpf[ch].reset();

        hpf[ch].setType      (juce::dsp::StateVariableTPTFilterType::highpass);
        lpf[ch].setType      (juce::dsp::StateVariableTPTFilterType::lowpass);
        hpfStage2[ch].setType (juce::dsp::StateVariableTPTFilterType::highpass);
        hpfStage3[ch].setType (juce::dsp::StateVariableTPTFilterType::highpass);
        hpfStage4[ch].setType (juce::dsp::StateVariableTPTFilterType::highpass);
        lpfStage2[ch].setType (juce::dsp::StateVariableTPTFilterType::lowpass);
        lpfStage3[ch].setType (juce::dsp::StateVariableTPTFilterType::lowpass);
        lpfStage4[ch].setType (juce::dsp::StateVariableTPTFilterType::lowpass);

        hpf[ch].prepare      (monoSpec);
        lpf[ch].prepare      (monoSpec);
        hpfStage2[ch].prepare (monoSpec);
        hpfStage3[ch].prepare (monoSpec);
        hpfStage4[ch].prepare (monoSpec);
        lpfStage2[ch].prepare (monoSpec);
        lpfStage3[ch].prepare (monoSpec);
        lpfStage4[ch].prepare (monoSpec);

        lowShelf[ch].prepare   (monoSpec);
        lowMidPeak[ch].prepare (monoSpec);
        highMidPeak[ch].prepare (monoSpec);
        highShelf[ch].prepare  (monoSpec);
        airShelf[ch].prepare   (monoSpec);
    }

    const double sr = spec.sampleRate;

    // ── Smoother time constants (verbatim from prepareToPlay) ─────────────────
    hpfSmoothed.reset (sr, 0.050);
    lpfSmoothed.reset (sr, 0.050);
    lowSmoothed.reset         (sr, 0.035);
    lowFreqSmoothed.reset     (sr, 0.050);
    lowQSmoothed.reset        (sr, 0.015);
    lowMidSmoothed.reset      (sr, 0.035);
    lowMidFreqSmoothed.reset  (sr, 0.050);
    lowMidQSmoothed.reset     (sr, 0.015);
    highMidSmoothed.reset     (sr, 0.035);
    highMidFreqSmoothed.reset (sr, 0.050);
    highMidQSmoothed.reset    (sr, 0.015);
    highSmoothed.reset        (sr, 0.035);
    highFreqSmoothed.reset    (sr, 0.050);
    highQSmoothed.reset       (sr, 0.015);
    airSmoothed.reset         (sr, 0.035);
    airFreqSmoothed.reset     (sr, 0.050);
    airQSmoothed.reset        (sr, 0.015);

    driveSmoothed.reset (sr, 0.030);
    colorSmoothed.reset (sr, 0.030);
    trimSmoothed.reset  (sr, 0.030);

    inputSmoothed.reset  (sr, 0.030);
    outputSmoothed.reset (sr, 0.030);

    compThresholdSmoothed.reset (sr, 0.045);
    compRatioSmoothed.reset     (sr, 0.050);
    compAttackSmoothed.reset    (sr, 0.015);
    compReleaseSmoothed.reset   (sr, 0.045);
    compMixSmoothed.reset       (sr, 0.030);
    compMakeupSmoothed.reset    (sr, 0.030);
    compPunchSmoothed.reset     (sr, 0.030);

    gateThresholdSmoothed.reset (sr, 0.045);
    gateReleaseSmoothed.reset   (sr, 0.045);
    gateRangeSmoothed.reset     (sr, 0.045);
    gateAttackSmoothed.reset    (sr, 0.030);
    gateHoldSmoothed.reset      (sr, 0.030);

    heatSmoothed.reset      (sr, 0.050);
    depthSmoothed.reset     (sr, 0.050);
    widthSmoothed.reset     (sr, 0.050);
    driftSmoothed.reset     (sr, 0.080);
    noiseSmoothed.reset     (sr, 0.050);
    crosstalkSmoothed.reset (sr, 0.050);
    // Analog smoothers start from 0 — matching original prepareToPlay() which
    // does NOT call setCurrentAndTargetValue for these.

    mixAssistAmountSmoothed.reset (sr, 0.120);
    focusAmountSmoothed.reset     (sr, 0.100);

    smartGainCompDbSmoothed.reset (sr, 0.150);

    // ── Seed smoothers with initial parameter values ───────────────────────────
    // (NovaDSP v1.0.0 contract: prepare(spec, initial) eliminates first-block
    // ramp-from-zero artefact that existed in the original prepareToPlay.)
    hpfSmoothed.setCurrentAndTargetValue (initial.hpfHz);
    lpfSmoothed.setCurrentAndTargetValue (initial.lpfHz);
    lowSmoothed.setCurrentAndTargetValue         (initial.lowDb);
    lowFreqSmoothed.setCurrentAndTargetValue     (initial.lowFreqHz);
    lowQSmoothed.setCurrentAndTargetValue        (initial.lowQ);
    lowMidSmoothed.setCurrentAndTargetValue      (initial.lowMidDb);
    lowMidFreqSmoothed.setCurrentAndTargetValue  (initial.lowMidFreqHz);
    lowMidQSmoothed.setCurrentAndTargetValue     (initial.lowMidQ);
    highMidSmoothed.setCurrentAndTargetValue     (initial.highMidDb);
    highMidFreqSmoothed.setCurrentAndTargetValue (initial.highMidFreqHz);
    highMidQSmoothed.setCurrentAndTargetValue    (initial.highMidQ);
    highSmoothed.setCurrentAndTargetValue        (initial.highDb);
    highFreqSmoothed.setCurrentAndTargetValue    (initial.highFreqHz);
    highQSmoothed.setCurrentAndTargetValue       (initial.highQ);
    airSmoothed.setCurrentAndTargetValue         (initial.airDb);
    airFreqSmoothed.setCurrentAndTargetValue     (initial.airFreqHz);
    airQSmoothed.setCurrentAndTargetValue        (initial.airQ);

    driveSmoothed.setCurrentAndTargetValue (initial.drive / 100.0f);
    colorSmoothed.setCurrentAndTargetValue (initial.color / 100.0f);
    trimSmoothed.setCurrentAndTargetValue  (dbToGain (initial.trimDb));

    inputSmoothed.setCurrentAndTargetValue  (dbToGain (initial.inputDb));
    outputSmoothed.setCurrentAndTargetValue (dbToGain (initial.outputDb));

    compThresholdSmoothed.setCurrentAndTargetValue (initial.compThreshDb);
    compRatioSmoothed.setCurrentAndTargetValue     (initial.compRatio);
    compAttackSmoothed.setCurrentAndTargetValue    (initial.compAttackMs);
    compReleaseSmoothed.setCurrentAndTargetValue   (initial.compReleaseMs);
    compMixSmoothed.setCurrentAndTargetValue       (initial.compMix / 100.0f);
    compMakeupSmoothed.setCurrentAndTargetValue    (initial.compMakeupDb);
    compPunchSmoothed.setCurrentAndTargetValue     (initial.compPunch / 100.0f);

    gateThresholdSmoothed.setCurrentAndTargetValue (initial.gateThreshDb);
    gateReleaseSmoothed.setCurrentAndTargetValue   (initial.gateReleaseMs);
    gateRangeSmoothed.setCurrentAndTargetValue     (initial.gateRangeDb);
    gateAttackSmoothed.setCurrentAndTargetValue    (initial.gateAttackMs);
    gateHoldSmoothed.setCurrentAndTargetValue      (initial.gateHoldMs);

    mixAssistAmountSmoothed.setCurrentAndTargetValue (initial.mixAssist / 100.0f);
    focusAmountSmoothed.setCurrentAndTargetValue     (initial.focusMode ? 1.0f : 0.0f);

    smartGainCompDbSmoothed.setCurrentAndTargetValue (0.0f);

    // Analog Engine state reset
    driftHarmonicState     = { 0.0f, 0.0f };
    driftStereoState       = { 0.0f, 0.0f };
    driftContourState      = { 0.0f, 0.0f };
    driftFilterState       = 0.0f;
    analogPrevInput        = { 0.0f, 0.0f };
    analogToneMemory       = { 0.0f, 0.0f };
    crosstalkLowState      = { 0.0f, 0.0f };
    crosstalkHighState     = { 0.0f, 0.0f };
    crosstalkDelayBuffer   = {};
    crosstalkDelayWriteIndex = 0;
    assistDensityEnv       = 0.0f;
    rng.seed (0x5A17u);

    // ── Mode morph ────────────────────────────────────────────────────────────
    const int rawMode = juce::jlimit (0, 4, initial.mode);
    modeFrom = static_cast<ConsoleMode> (rawMode);
    modeTo   = modeFrom;
    modeMorph.reset (sr, 0.035);
    modeMorph.setCurrentAndTargetValue (1.0f);

    // ── Reset dirty-check cache (forces coefficient computation on first block) ─
    lastHpfHz = -1.0f;   lastLpfHz = -1.0f;
    lastLowDb = 999.0f;  lastLowMidDb = 999.0f;
    lastHighMidDb = 999.0f; lastHighDb = 999.0f; lastAirDb = 999.0f;
    lastLowFreq = -1.0f; lastLowMidFreq = -1.0f; lastHighMidFreq = -1.0f;
    lastHighFreq = -1.0f; lastAirFreq = -1.0f;
    lastLowQ = -1.0f; lastLowMidQ = -1.0f; lastHighMidQ = -1.0f;
    lastHighQ = -1.0f; lastAirQ = -1.0f;
    lastHpfSlope = -1; lastLpfSlope = -1;
    lastLowMode = -1; lastHighMode = -1; lastAirMode = -1;

    // ── Reset runtime state ───────────────────────────────────────────────────
    compressorDetector  = 0.0f;
    compressorGainState = 1.0f;
    compressorPunchMemory  = { 0.0f, 0.0f };
    compDetectorHpfState   = {};
    compDetectorLpfState   = {};
    gainReductionMeter.store (0.0f, std::memory_order_relaxed);

    preampPrevInput     = { 0.0f, 0.0f };
    gateEnv             = { 1.0f, 1.0f };
    gateHoldCounter     = { 0, 0 };
    gatePreviousEnv     = { 0.0f, 0.0f };
    gateDetectorHpfState = {};
    gateDetectorLpfState = {};

    mixAssistLowState        = { 0.0f, 0.0f };
    mixAssistPresenceLpState = { 0.0f, 0.0f };
    mixAssistHarshLpState    = { 0.0f, 0.0f };
    mixAssistHarshEnvState   = { 0.0f, 0.0f };

    smartGainPreRmsEnv  = 0.0f;
    smartGainPostRmsEnv = 0.0f;

    updateLinearStageCoefficients();
}

void NovaConsoleDSP::reset() noexcept
{
    for (int ch = 0; ch < 2; ++ch)
    {
        hpf[ch].reset();      lpf[ch].reset();
        hpfStage2[ch].reset(); hpfStage3[ch].reset(); hpfStage4[ch].reset();
        lpfStage2[ch].reset(); lpfStage3[ch].reset(); lpfStage4[ch].reset();
        lowShelf[ch].reset();  lowMidPeak[ch].reset();
        highMidPeak[ch].reset(); highShelf[ch].reset(); airShelf[ch].reset();
    }

    compressorDetector   = 0.0f;
    compressorGainState  = 1.0f;
    compressorPunchMemory  = { 0.0f, 0.0f };
    compDetectorHpfState   = {};
    compDetectorLpfState   = {};
    gainReductionMeter.store (0.0f, std::memory_order_relaxed);

    preampPrevInput      = { 0.0f, 0.0f };
    gateEnv              = { 1.0f, 1.0f };
    gateHoldCounter      = { 0, 0 };
    gatePreviousEnv      = { 0.0f, 0.0f };
    gateDetectorHpfState = {};
    gateDetectorLpfState = {};

    mixAssistLowState        = { 0.0f, 0.0f };
    mixAssistPresenceLpState = { 0.0f, 0.0f };
    mixAssistHarshLpState    = { 0.0f, 0.0f };
    mixAssistHarshEnvState   = { 0.0f, 0.0f };

    smartGainPreRmsEnv  = 0.0f;
    smartGainPostRmsEnv = 0.0f;

    driftHarmonicState     = { 0.0f, 0.0f };
    driftStereoState       = { 0.0f, 0.0f };
    driftContourState      = { 0.0f, 0.0f };
    driftFilterState       = 0.0f;
    analogPrevInput        = { 0.0f, 0.0f };
    analogToneMemory       = { 0.0f, 0.0f };
    crosstalkLowState      = { 0.0f, 0.0f };
    crosstalkHighState     = { 0.0f, 0.0f };
    crosstalkDelayBuffer   = {};
    crosstalkDelayWriteIndex = 0;
    assistDensityEnv       = 0.0f;
    rng.seed (0x5A17u);
}

void NovaConsoleDSP::setParameters (const NovaConsoleParameters& p) noexcept
{
    params = p;
}

// ── Process ───────────────────────────────────────────────────────────────────

void NovaConsoleDSP::process (juce::AudioBuffer<float>& buffer,
                               const juce::AudioBuffer<float>* sidechain) noexcept
{
    if (buffer.getNumSamples() == 0)
        return;

    // Mode morph — verbatim from processBlock()
    const auto requestedMode = static_cast<ConsoleMode> (
        juce::jlimit (0, 4, params.mode));

    if (requestedMode != modeTo)
    {
        modeFrom = modeTo;
        modeTo   = requestedMode;
        modeMorph.setCurrentAndTargetValue (0.0f);
        modeMorph.setTargetValue (1.0f);
    }

    const ModeProfile fromProfile   = profileForMode (modeFrom);
    const ModeProfile toProfile     = profileForMode (modeTo);
    const float       morphNow      = modeMorph.skip (buffer.getNumSamples());
    const ModeProfile activeProfile = blendProfiles (fromProfile, toProfile, morphNow);

    if (!modeMorph.isSmoothing())
        modeFrom = modeTo;

    updateLinearStageCoefficients();

    // osFactor — verbatim from processBlock()
    int osFactor = (params.oversampling == 2 ? 4 : (params.oversampling == 1 ? 2 : 1));
    if (params.quality == 0)
        osFactor = 1;

    // Sidechain routing
    const bool detectorSidechainEnabled = params.sidechainMode > 0;
    const bool sidechainExtRequested    = params.sidechainMode == 2;
    const bool sidechainExtActive = sidechainExtRequested
                                 && sidechain != nullptr
                                 && sidechain->getNumChannels() > 0;
    const juce::AudioBuffer<float>* detectorBuffer = sidechainExtActive ? sidechain : nullptr;

    // Input gain — per-sample smoother, verbatim from processBlock()
    // Also accumulates pre-process RMS for Smart Gain compensation.
    inputSmoothed.setTargetValue (dbToGain (params.inputDb));
    const int channels = juce::jmin (2, buffer.getNumChannels());
    float preProcessSqAccum = 0.0f;
    for (int ch = 0; ch < channels; ++ch)
    {
        auto* data = buffer.getWritePointer (ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            data[i] *= inputSmoothed.getNextValue();
            preProcessSqAccum += data[i] * data[i];
        }
    }
    const float preProcessRms = std::sqrt (
        preProcessSqAccum / juce::jmax (1, channels * buffer.getNumSamples()));

    if (params.preampOn)
        processPreamp (buffer, activeProfile, osFactor);

    if (params.filterOn)
        processFilters (buffer);

    if (params.eqOn)
        processEq (buffer, activeProfile);

    if (params.compOn)
        processCompressor (buffer, activeProfile, detectorBuffer, detectorSidechainEnabled, sidechainExtActive);
    else
        gainReductionMeter.store (0.92f * gainReductionMeter.load (std::memory_order_relaxed),
                                  std::memory_order_relaxed);

    if (params.gateOn)
        processGate (buffer, detectorBuffer, detectorSidechainEnabled, sidechainExtActive);

    // Compute Mix Assist / Focus amounts — used by both Analog Engine and
    // processMixAssistAndFocus, matching original processBlock() midpoint average.
    const float mixAssistTarget = params.mixAssist / 100.0f;
    const float focusTarget     = params.focusMode ? 1.0f : 0.0f;
    mixAssistAmountSmoothed.setTargetValue (mixAssistTarget);
    focusAmountSmoothed.setTargetValue     (focusTarget);
    const float mixAssistStart = mixAssistAmountSmoothed.getCurrentValue();
    const float focusStart     = focusAmountSmoothed.getCurrentValue();
    const float mixAssistEnd   = mixAssistAmountSmoothed.skip (buffer.getNumSamples());
    const float focusEnd       = focusAmountSmoothed.skip (buffer.getNumSamples());
    const float mixAssistAmt   = 0.5f * (mixAssistStart + mixAssistEnd);
    const float focusAmt       = 0.5f * (focusStart + focusEnd);

    // Analog Engine
    if (params.analogOn)
        processAnalogEngine (buffer, activeProfile, osFactor, mixAssistAmt, focusAmt);

    // Mix Assist / Focus — verbatim from processMixAssistAndFocus()
    processMixAssistAndFocus (buffer, mixAssistAmt, focusAmt);

    // modeTrim + clip + output gain — verbatim from processBlock()
    // Also accumulates post-process RMS for Smart Gain compensation.
    const float modeTrim = activeProfile.outputTrim;
    outputSmoothed.setTargetValue (dbToGain (params.outputDb));
    float postProcessSqAccum = 0.0f;
    for (int ch = 0; ch < channels; ++ch)
    {
        auto* data = buffer.getWritePointer (ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            data[i] = juce::jlimit (-1.35f, 1.35f, data[i] * modeTrim);
            data[i] *= outputSmoothed.getNextValue();
            postProcessSqAccum += data[i] * data[i];
        }
    }
    const float postProcessRms = std::sqrt (
        postProcessSqAccum / juce::jmax (1, channels * buffer.getNumSamples()));

    // Smart Gain compensation — verbatim from applySmartGainCompensation()
    applySmartGainCompensation (buffer, preProcessRms, postProcessRms, buffer.getNumSamples());
}

// ── Private DSP helpers ───────────────────────────────────────────────────────
// All logic is verbatim from Nova Console/Source/PluginProcessor.cpp with the
// only change being: apvts.getRawParameterValue(id)->load() → params.field

void NovaConsoleDSP::updateLinearStageCoefficients() noexcept
{
    hpfSmoothed.setTargetValue (params.hpfHz);
    lpfSmoothed.setTargetValue (params.lpfHz);

    const auto hpfHz = hpfSmoothed.getNextValue();
    const auto lpfHz = lpfSmoothed.getNextValue();

    lowSmoothed.setTargetValue         (params.lowDb);
    lowFreqSmoothed.setTargetValue     (params.lowFreqHz);
    lowQSmoothed.setTargetValue        (params.lowQ);
    lowMidSmoothed.setTargetValue      (params.lowMidDb);
    lowMidFreqSmoothed.setTargetValue  (params.lowMidFreqHz);
    lowMidQSmoothed.setTargetValue     (params.lowMidQ);
    highMidSmoothed.setTargetValue     (params.highMidDb);
    highMidFreqSmoothed.setTargetValue (params.highMidFreqHz);
    highMidQSmoothed.setTargetValue    (params.highMidQ);
    highSmoothed.setTargetValue        (params.highDb);
    highFreqSmoothed.setTargetValue    (params.highFreqHz);
    highQSmoothed.setTargetValue       (params.highQ);
    airSmoothed.setTargetValue         (params.airDb);
    airFreqSmoothed.setTargetValue     (params.airFreqHz);
    airQSmoothed.setTargetValue        (params.airQ);

    const auto lowDb       = lowSmoothed.getNextValue();
    const auto lowFreq     = lowFreqSmoothed.getNextValue();
    const auto lowQ        = lowQSmoothed.getNextValue();
    const auto lowMidDb    = lowMidSmoothed.getNextValue();
    const auto lowMidFreq  = lowMidFreqSmoothed.getNextValue();
    const auto lowMidQ     = lowMidQSmoothed.getNextValue();
    const auto highMidDb   = highMidSmoothed.getNextValue();
    const auto highMidFreq = highMidFreqSmoothed.getNextValue();
    const auto highMidQ    = highMidQSmoothed.getNextValue();
    const auto highDb      = highSmoothed.getNextValue();
    const auto highFreq    = highFreqSmoothed.getNextValue();
    const auto highQ       = highQSmoothed.getNextValue();
    const auto airDb       = airSmoothed.getNextValue();
    const auto airFreq     = airFreqSmoothed.getNextValue();
    const auto airQ        = airQSmoothed.getNextValue();

    const int hpfSlopeChoice = juce::jlimit (0, 2, params.hpfSlope);
    const int lpfSlopeChoice = juce::jlimit (0, 2, params.lpfSlope);
    const int lowModeChoice  = juce::jlimit (0, 1, params.lowMode);
    const int highModeChoice = juce::jlimit (0, 1, params.highMode);
    const int airModeChoice  = juce::jlimit (0, 1, params.airMode);

    const bool hpfChanged = std::abs (hpfHz - lastHpfHz) > 0.0001f;
    const bool lpfChanged = std::abs (lpfHz - lastLpfHz) > 0.0001f;
    const bool eqChanged  = std::abs (lowDb      - lastLowDb)      > 0.0001f
                         || std::abs (lowFreq     - lastLowFreq)    > 0.0001f
                         || std::abs (lowQ        - lastLowQ)       > 0.0001f
                         || std::abs (lowMidDb    - lastLowMidDb)   > 0.0001f
                         || std::abs (lowMidFreq  - lastLowMidFreq) > 0.0001f
                         || std::abs (lowMidQ     - lastLowMidQ)    > 0.0001f
                         || std::abs (highMidDb   - lastHighMidDb)  > 0.0001f
                         || std::abs (highMidFreq - lastHighMidFreq)> 0.0001f
                         || std::abs (highMidQ    - lastHighMidQ)   > 0.0001f
                         || std::abs (highDb      - lastHighDb)     > 0.0001f
                         || std::abs (highFreq    - lastHighFreq)   > 0.0001f
                         || std::abs (highQ       - lastHighQ)      > 0.0001f
                         || std::abs (airDb       - lastAirDb)      > 0.0001f
                         || std::abs (airFreq     - lastAirFreq)    > 0.0001f
                         || std::abs (airQ        - lastAirQ)       > 0.0001f;
    const bool modeChanged = lowModeChoice  != lastLowMode
                          || highModeChoice != lastHighMode
                          || airModeChoice  != lastAirMode
                          || hpfSlopeChoice != lastHpfSlope
                          || lpfSlopeChoice != lastLpfSlope;

    if (!hpfChanged && !lpfChanged && !eqChanged && !modeChanged)
        return;

    for (int ch = 0; ch < 2; ++ch)
    {
        if (hpfChanged)
        {
            hpf[ch].setCutoffFrequency      (hpfHz);
            hpfStage2[ch].setCutoffFrequency (hpfHz);
            hpfStage3[ch].setCutoffFrequency (hpfHz);
            hpfStage4[ch].setCutoffFrequency (hpfHz);
        }

        if (lpfChanged)
        {
            lpf[ch].setCutoffFrequency      (lpfHz);
            lpfStage2[ch].setCutoffFrequency (lpfHz);
            lpfStage3[ch].setCutoffFrequency (lpfHz);
            lpfStage4[ch].setCutoffFrequency (lpfHz);
        }
    }

    if (eqChanged || modeChanged)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            if (lowModeChoice == 0)
                lowShelf[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makeLowShelf (
                    currentSampleRate, lowFreq, lowQ, dbToGain (lowDb));
            else
                lowShelf[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (
                    currentSampleRate, lowFreq, lowQ, dbToGain (lowDb));

            lowMidPeak[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (
                currentSampleRate, lowMidFreq, lowMidQ, dbToGain (lowMidDb));

            highMidPeak[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (
                currentSampleRate, highMidFreq, highMidQ, dbToGain (highMidDb));

            if (highModeChoice == 0)
                highShelf[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makeHighShelf (
                    currentSampleRate, highFreq, highQ, dbToGain (highDb));
            else
                highShelf[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (
                    currentSampleRate, highFreq, highQ, dbToGain (highDb));

            if (airModeChoice == 0)
                airShelf[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makeHighShelf (
                    currentSampleRate, airFreq, airQ, dbToGain (airDb));
            else
                airShelf[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (
                    currentSampleRate, airFreq, airQ, dbToGain (airDb));
        }
    }

    lastHpfHz       = hpfHz;      lastLpfHz       = lpfHz;
    lastLowDb       = lowDb;      lastLowMidDb    = lowMidDb;
    lastHighMidDb   = highMidDb;  lastHighDb      = highDb;    lastAirDb       = airDb;
    lastLowFreq     = lowFreq;    lastLowMidFreq  = lowMidFreq;
    lastHighMidFreq = highMidFreq; lastHighFreq   = highFreq;  lastAirFreq     = airFreq;
    lastLowQ        = lowQ;       lastLowMidQ     = lowMidQ;
    lastHighMidQ    = highMidQ;   lastHighQ       = highQ;     lastAirQ        = airQ;
    lastHpfSlope    = hpfSlopeChoice; lastLpfSlope = lpfSlopeChoice;
    lastLowMode     = lowModeChoice;  lastHighMode = highModeChoice;
    lastAirMode     = airModeChoice;
}

void NovaConsoleDSP::processFilters (juce::AudioBuffer<float>& buffer) noexcept
{
    const int hpfStages = params.hpfSlope == 0 ? 1 : (params.hpfSlope == 1 ? 2 : 4);
    const int lpfStages = params.lpfSlope == 0 ? 1 : (params.lpfSlope == 1 ? 2 : 4);
    const int channels  = juce::jmin (2, buffer.getNumChannels());
    const int n         = buffer.getNumSamples();

    // End stops: HPF at its lowest (20 Hz) and LPF at its highest (20 kHz) take the filter
    // out of circuit instead of leaving a 20 kHz roll-off on every session by default.
    const float hpfTarget = params.hpfHz <= 20.5f    ? 1.0f : 0.0f;
    const float lpfTarget = params.lpfHz >= 19950.0f ? 1.0f : 0.0f;
    const float step      = (float) (1.0 / (0.02 * juce::jmax (1.0, currentSampleRate)));
    const float hpfStart = hpfOutMix, lpfStart = lpfOutMix;
    float hpfMix = hpfStart, lpfMix = lpfStart;

    for (int ch = 0; ch < channels; ++ch)
    {
        auto* data = buffer.getWritePointer (ch);
        hpfMix = hpfStart; lpfMix = lpfStart;
        for (int i = 0; i < n; ++i)
        {
            hpfMix += juce::jlimit (-step, step, hpfTarget - hpfMix);
            lpfMix += juce::jlimit (-step, step, lpfTarget - lpfMix);

            const float dry = data[i];
            float s = hpf[ch].processSample (0, dry);   // filters keep running so turning back in is seamless
            if (hpfStages >= 2) s = hpfStage2[ch].processSample (0, s);
            if (hpfStages >= 3) s = hpfStage3[ch].processSample (0, s);
            if (hpfStages >= 4) s = hpfStage4[ch].processSample (0, s);
            s = s + (dry - s) * hpfMix;

            const float mid = s;
            s = lpf[ch].processSample (0, mid);
            if (lpfStages >= 2) s = lpfStage2[ch].processSample (0, s);
            if (lpfStages >= 3) s = lpfStage3[ch].processSample (0, s);
            if (lpfStages >= 4) s = lpfStage4[ch].processSample (0, s);
            s = s + (mid - s) * lpfMix;
            data[i] = s;
        }
    }
    hpfOutMix = hpfMix; lpfOutMix = lpfMix;
}

void NovaConsoleDSP::processEq (juce::AudioBuffer<float>& buffer,
                                 const ModeProfile& profile) noexcept
{
    const float presence    = profile.presence;
    const float width       = profile.eqWidth;
    const float upperMidAgg = profile.upperMidAggression;
    const float airSmooth   = profile.airSmoothness;
    const float lowMidWt    = profile.lowMidWeight;

    const int channels = juce::jmin (2, buffer.getNumChannels());
    for (int ch = 0; ch < channels; ++ch)
    {
        auto* data = buffer.getWritePointer (ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            float x = data[i];
            x = lowShelf[ch].processSample   (x);
            x = lowMidPeak[ch].processSample  (x * lowMidWt);
            x = highMidPeak[ch].processSample (x * presence * upperMidAgg);
            x = highShelf[ch].processSample   (x * width);
            x = airShelf[ch].processSample    (x * airSmooth);
            data[i] = x;
        }
    }
}

void NovaConsoleDSP::processPreamp (juce::AudioBuffer<float>& buffer,
                                     const ModeProfile& profile,
                                     int osFactor) noexcept
{
    const float driveNorm = params.drive / 100.0f;
    const float colorNorm = params.color / 100.0f;
    const float trimDb    = params.trimDb;

    const float warmth   = profile.warmth;
    const float osRelief = juce::jmap (static_cast<float> (osFactor), 1.0f, 4.0f, 0.0f, 0.16f);

    driveSmoothed.setTargetValue (driveNorm);
    colorSmoothed.setTargetValue (colorNorm);
    trimSmoothed.setTargetValue  (dbToGain (trimDb));

    const int channels = juce::jmin (2, buffer.getNumChannels());
    for (int ch = 0; ch < channels; ++ch)
    {
        auto* channelData = buffer.getWritePointer (ch);
        float previousIn = preampPrevInput[static_cast<size_t> (ch)];

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float driveNow = driveSmoothed.getNextValue();
            const float colorNow = colorSmoothed.getNextValue();
            const float trimNow  = trimSmoothed.getNextValue();

            const float stageGain  = 1.0f + driveNow * (3.2f + 1.2f * warmth - osRelief);
            const float asym       = 0.025f + 0.08f * driveNow + 0.05f * profile.oddDrive;
            const float clipDrive  = juce::jlimit (0.85f, 1.2f, 1.0f / profile.clipSoftness);
            const float oddW       = 0.55f + 0.45f * profile.oddDrive;
            const float evenW      = 0.35f + 0.55f * profile.evenDrive;
            const float satNorm    = 1.0f / juce::jmax (0.35f, oddW + evenW);
            // Drive colours, it does not boost: divide out the stage's small-signal slope
            // (stageGain * odd-path slope at rest; the even path has zero slope), so quiet
            // material passes at unity and Drive adds harmonics/compression, like a console
            // channel whose gain and trim are linked.
            const float sechO      = 1.0f / std::cosh (asym * clipDrive);
            const float sechE      = 1.0f / std::cosh (asym * 0.92f * clipDrive);
            const float slope      = stageGain * clipDrive * (oddW * sechO * sechO + evenW * 0.92f * sechE * sechE) * satNorm;
            const float makeup     = 1.0f / juce::jmax (1.0e-3f, slope);

            const float input = channelData[i] * stageGain;
            float x = 0.0f;

            for (int os = 0; os < osFactor; ++os)
            {
                const float t      = static_cast<float> (os + 1) / static_cast<float> (osFactor);
                const float interp = previousIn + (input - previousIn) * t;
                const float oddSat = saturateSmooth ((interp + asym) * clipDrive)
                                   - saturateSmooth (asym * clipDrive);
                const float evenSat = 0.5f * (saturateSmooth ((interp + asym) * 0.92f * clipDrive)
                                            + saturateSmooth ((interp - asym) * 0.92f * clipDrive));
                const float mixedSat = (oddSat * oddW + evenSat * evenW) * satNorm;
                x += mixedSat;
            }

            x /= static_cast<float> (osFactor);
            x = applyColorTilt (x, colorNow);
            x = x * makeup * (0.985f + 0.03f * profile.transientRetention);
            x = x * trimNow;
            channelData[i] = juce::jlimit (-1.2f, 1.2f, x);
            previousIn = input;
        }

        preampPrevInput[static_cast<size_t> (ch)] = previousIn;
    }
}

void NovaConsoleDSP::processCompressor (juce::AudioBuffer<float>& buffer,
                                         const ModeProfile& profile,
                                         const juce::AudioBuffer<float>* detectorBuffer,
                                         bool detectorSidechainEnabled,
                                         bool useExternalDetector) noexcept
{
    compThresholdSmoothed.setTargetValue (params.compThreshDb);
    compRatioSmoothed.setTargetValue     (params.compRatio);
    compAttackSmoothed.setTargetValue    (params.compAttackMs);
    compReleaseSmoothed.setTargetValue   (params.compReleaseMs);
    compMixSmoothed.setTargetValue       (params.compMix / 100.0f);
    compMakeupSmoothed.setTargetValue    (params.compMakeupDb);
    compPunchSmoothed.setTargetValue     (params.compPunch / 100.0f);

    const float modePunch     = profile.transientPunch;
    const float modeRetention = profile.transientRetention;
    // quality: 0=eco, 1=mix, 2=master
    const float qualityTightness = (params.quality == 2 ? 1.03f : (params.quality == 0 ? 0.92f : 1.0f));
    const float sr = static_cast<float> (currentSampleRate);

    float maxReduction = 0.0f;

    const int channels = juce::jmin (2, buffer.getNumChannels());
    if (channels == 0)
        return;

    auto* left  = buffer.getWritePointer (0);
    auto* right = channels > 1 ? buffer.getWritePointer (1) : nullptr;

    const bool externalAvailable = useExternalDetector
                                && detectorBuffer != nullptr
                                && detectorBuffer->getNumChannels() > 0;
    const auto* detLeft  = externalAvailable ? detectorBuffer->getReadPointer (0) : left;
    const auto* detRight = externalAvailable
        ? detectorBuffer->getReadPointer (detectorBuffer->getNumChannels() > 1 ? 1 : 0)
        : (right != nullptr ? right : left);

    const int hpfSlopeChoice = juce::jlimit (0, 2, params.hpfSlope);
    const int lpfSlopeChoice = juce::jlimit (0, 2, params.lpfSlope);
    const int hpfStages = hpfSlopeChoice == 0 ? 1 : (hpfSlopeChoice == 1 ? 2 : 4);
    const int lpfStages = lpfSlopeChoice == 0 ? 1 : (lpfSlopeChoice == 1 ? 2 : 4);
    const float detectorHpfCoeff = juce::jlimit (0.0001f, 0.999f,
        1.0f - std::exp (-juce::MathConstants<float>::twoPi * params.hpfHz / sr));
    const float detectorLpfCoeff = juce::jlimit (0.0001f, 0.999f,
        1.0f - std::exp (-juce::MathConstants<float>::twoPi * params.lpfHz / sr));

    const float kneeDb = 4.0f;

    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        const float thresholdDb = compThresholdSmoothed.getNextValue();
        const float ratio       = compRatioSmoothed.getNextValue();
        const float attackMs    = compAttackSmoothed.getNextValue();
        const float releaseMs   = compReleaseSmoothed.getNextValue();
        const float compMix     = compMixSmoothed.getNextValue();
        const float makeup      = compMakeupSmoothed.getNextValue();
        const float punch       = compPunchSmoothed.getNextValue();

        const float shapedAttackMs = juce::jmax (0.6f, attackMs * 0.78f * (2.0f - modeRetention));
        const float attackCoeff    = std::exp (-1.0f / (0.001f * shapedAttackMs * sr));

        const float dryL = left[i];
        const float dryR = right != nullptr ? right[i] : dryL;

        compressorPunchMemory[0] = 0.92f * compressorPunchMemory[0] + 0.08f * dryL;
        compressorPunchMemory[1] = 0.92f * compressorPunchMemory[1] + 0.08f * dryR;

        const float transL = dryL - compressorPunchMemory[0];
        const float transR = dryR - compressorPunchMemory[1];

        const float drivenL = dryL + transL * punch * 0.45f * modePunch;
        const float drivenR = dryR + transR * punch * 0.45f * modePunch;

        float detectorL = externalAvailable ? detLeft[i]  : drivenL;
        float detectorR = externalAvailable ? detRight[i] : drivenR;

        if (detectorSidechainEnabled)
        {
            for (int stage = 0; stage < hpfStages; ++stage)
            {
                auto& hpStateL = compDetectorHpfState[static_cast<size_t> (stage)][0];
                auto& hpStateR = compDetectorHpfState[static_cast<size_t> (stage)][1];
                hpStateL += detectorHpfCoeff * (detectorL - hpStateL);
                hpStateR += detectorHpfCoeff * (detectorR - hpStateR);
                detectorL -= hpStateL;
                detectorR -= hpStateR;
            }
            for (int stage = 0; stage < lpfStages; ++stage)
            {
                auto& lpStateL = compDetectorLpfState[static_cast<size_t> (stage)][0];
                auto& lpStateR = compDetectorLpfState[static_cast<size_t> (stage)][1];
                lpStateL += detectorLpfCoeff * (detectorL - lpStateL);
                lpStateR += detectorLpfCoeff * (detectorR - lpStateR);
                detectorL = lpStateL;
                detectorR = lpStateR;
            }
        }

        const float absL = std::abs (detectorL);
        const float absR = std::abs (detectorR);
        const float peak = juce::jmax (absL, absR);
        const float rms  = std::sqrt ((detectorL * detectorL + detectorR * detectorR) * 0.5f);
        const float detector = 0.66f * rms + 0.34f * peak;

        const float crest = peak / juce::jmax (rms, 1.0e-5f);
        const float autoReleaseMs = juce::jlimit (35.0f, 450.0f,
            releaseMs * juce::jmap (juce::jlimit (1.0f, 6.0f, crest), 1.0f, 6.0f, 1.18f, 0.44f));
        const float releaseBlendMs = 0.45f * releaseMs + 0.55f * autoReleaseMs;
        const float releaseCoeff   = std::exp (-1.0f / (0.001f * releaseBlendMs * sr));

        if (detector > compressorDetector)
            compressorDetector = attackCoeff  * compressorDetector + (1.0f - attackCoeff)  * detector;
        else
            compressorDetector = releaseCoeff * compressorDetector + (1.0f - releaseCoeff) * detector;

        const float envDb = gainToDb (compressorDetector);
        const float x     = envDb - thresholdDb;

        float overDb = 0.0f;
        if (x > -kneeDb * 0.5f)
        {
            if (x < kneeDb * 0.5f)
            {
                const float k = x + kneeDb * 0.5f;
                overDb = (k * k) / (2.0f * kneeDb);
            }
            else
            {
                overDb = x;
            }
        }

        const float compressedDb = overDb - (overDb / juce::jmax (ratio, 1.0f));
        const float targetGain   = dbToGain (-compressedDb * qualityTightness);

        const float gainReleaseCoeff = std::exp (-1.0f / (0.001f * releaseBlendMs * 1.2f * sr));
        const float gainAttackCoeff  = std::exp (-1.0f / (0.001f * juce::jmax (0.25f, attackMs * 0.45f) * sr));

        if (targetGain < compressorGainState)
            compressorGainState = gainAttackCoeff  * compressorGainState + (1.0f - gainAttackCoeff)  * targetGain;
        else
            compressorGainState = gainReleaseCoeff * compressorGainState + (1.0f - gainReleaseCoeff) * targetGain;

        maxReduction = juce::jmax (maxReduction, -gainToDb (juce::jmax (compressorGainState, 1.0e-5f)));

        const float thickBlend  = 0.012f + 0.01f * profile.evenDrive;
        const float thickenedL  = (1.0f - thickBlend) * drivenL
                                + thickBlend * saturateSmooth (drivenL * (1.25f + 0.25f * profile.oddDrive));
        const float thickenedR  = (1.0f - thickBlend) * drivenR
                                + thickBlend * saturateSmooth (drivenR * (1.25f + 0.25f * profile.oddDrive));

        const float wetL = thickenedL * compressorGainState * dbToGain (makeup);
        const float wetR = thickenedR * compressorGainState * dbToGain (makeup);

        left[i] = dryL * (1.0f - compMix) + wetL * compMix;
        if (right != nullptr)
            right[i] = dryR * (1.0f - compMix) + wetR * compMix;
    }

    gainReductionMeter.store (0.84f * gainReductionMeter.load (std::memory_order_relaxed)
                              + 0.16f * juce::jlimit (0.0f, 1.0f, maxReduction / 18.0f),
                              std::memory_order_relaxed);
}

void NovaConsoleDSP::processGate (juce::AudioBuffer<float>& buffer,
                                   const juce::AudioBuffer<float>* detectorBuffer,
                                   bool detectorSidechainEnabled,
                                   bool useExternalDetector) noexcept
{
    gateThresholdSmoothed.setTargetValue (params.gateThreshDb);
    gateReleaseSmoothed.setTargetValue   (params.gateReleaseMs);
    gateRangeSmoothed.setTargetValue     (params.gateRangeDb);
    gateAttackSmoothed.setTargetValue    (params.gateAttackMs);
    gateHoldSmoothed.setTargetValue      (params.gateHoldMs);

    const bool  expandMode = params.gateSmooth;
    const float sr = static_cast<float> (currentSampleRate);
    const auto  mode = static_cast<ConsoleMode> (juce::jlimit (0, 4, params.mode));

    float modeExpandSoftness = 1.0f, modeGateTightness = 1.0f;
    switch (mode)
    {
        case ConsoleMode::clean:    modeExpandSoftness = 1.12f; modeGateTightness = 0.92f; break;
        case ConsoleMode::british:  modeExpandSoftness = 0.96f; modeGateTightness = 1.10f; break;
        case ConsoleMode::tubeTape: modeExpandSoftness = 1.20f; modeGateTightness = 0.88f; break;
        case ConsoleMode::gold:     modeExpandSoftness = 1.15f; modeGateTightness = 0.95f; break;
        case ConsoleMode::modern:   modeExpandSoftness = 1.04f; modeGateTightness = 1.02f; break;
    }

    const bool externalAvailable = useExternalDetector
                                 && detectorBuffer != nullptr
                                 && detectorBuffer->getNumChannels() > 0;
    const auto* detLeft  = externalAvailable ? detectorBuffer->getReadPointer (0) : nullptr;
    const auto* detRight = externalAvailable
        ? detectorBuffer->getReadPointer (detectorBuffer->getNumChannels() > 1 ? 1 : 0)
        : nullptr;

    const int hpfStages = params.hpfSlope == 0 ? 1 : (params.hpfSlope == 1 ? 2 : 4);
    const int lpfStages = params.lpfSlope == 0 ? 1 : (params.lpfSlope == 1 ? 2 : 4);
    const float detectorHpfCoeff = juce::jlimit (0.0001f, 0.999f,
        1.0f - std::exp (-juce::MathConstants<float>::twoPi * params.hpfHz / sr));
    const float detectorLpfCoeff = juce::jlimit (0.0001f, 0.999f,
        1.0f - std::exp (-juce::MathConstants<float>::twoPi * params.lpfHz / sr));

    const int channels = juce::jmin (2, buffer.getNumChannels());
    for (int ch = 0; ch < channels; ++ch)
    {
        auto* data = buffer.getWritePointer (ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float thresholdDb = gateThresholdSmoothed.getNextValue();
            const float releaseMs   = gateReleaseSmoothed.getNextValue();
            const float rangeDb     = gateRangeSmoothed.getNextValue();
            const float attackMs    = gateAttackSmoothed.getNextValue();
            const float holdMs      = gateHoldSmoothed.getNextValue();

            const float maxAttenDb   = juce::jmax (3.0f, -rangeDb);
            const float userAttackMs = juce::jmax (0.1f, attackMs);
            const float userReleaseMs= juce::jmax (8.0f, releaseMs);

            const float effAttackMs = expandMode
                ? userAttackMs  * (1.35f * modeExpandSoftness)
                : userAttackMs  * (0.68f / juce::jmax (0.75f, modeGateTightness));
            const float effReleaseMs = expandMode
                ? userReleaseMs * (1.45f * modeExpandSoftness)
                : userReleaseMs * (0.72f / juce::jmax (0.75f, modeGateTightness));

            const float releaseCoeff  = std::exp (-1.0f / (0.001f * effReleaseMs * sr));
            const float attackCoeff   = std::exp (-1.0f / (0.001f * effAttackMs * sr));
            const int32_t holdSamples = static_cast<int32_t> ((holdMs * sr) / 1000.0f);
            const float hysteresisDb  = expandMode
                ? (4.2f * modeExpandSoftness)
                : (2.0f / juce::jmax (0.75f, modeGateTightness));

            const float x = data[i];
            float detectorSample = x;

            if (detectorSidechainEnabled)
            {
                if (externalAvailable)
                    detectorSample = 0.5f * (detLeft[i] + detRight[i]);
                for (int stage = 0; stage < hpfStages; ++stage)
                {
                    auto& hpState = gateDetectorHpfState[static_cast<size_t> (stage)]
                                                        [static_cast<size_t> (ch)];
                    hpState += detectorHpfCoeff * (detectorSample - hpState);
                    detectorSample -= hpState;
                }
                for (int stage = 0; stage < lpfStages; ++stage)
                {
                    auto& lpState = gateDetectorLpfState[static_cast<size_t> (stage)]
                                                        [static_cast<size_t> (ch)];
                    lpState += detectorLpfCoeff * (detectorSample - lpState);
                    detectorSample = lpState;
                }
            }

            const float level   = std::abs (detectorSample);
            const float levelDb = gainToDb (level);

            const bool aboveOpenThreshold  = levelDb > (thresholdDb + hysteresisDb);
            const bool belowCloseThreshold = levelDb < (thresholdDb - hysteresisDb);

            float target = 1.0f;
            if (expandMode)
            {
                const float ratio       = juce::jlimit (2.0f, 6.0f, 2.0f + (maxAttenDb - 3.0f) * (4.0f / 33.0f));
                const float kneeDb      = 8.0f * modeExpandSoftness;
                const float belowDb     = juce::jmax (0.0f, thresholdDb - levelDb);
                const float expansionDb = -juce::jmin (maxAttenDb, belowDb * (1.0f - 1.0f / ratio));
                const float blend       = juce::jlimit (0.0f, 1.0f, belowDb / juce::jmax (1.0f, kneeDb));
                const float blendShaped = blend * blend * (3.0f - 2.0f * blend);
                target = dbToGain (expansionDb * blendShaped);
            }
            else
            {
                const float kneeDb      = 2.0f / juce::jmax (0.75f, modeGateTightness);
                const float closeSpanDb = juce::jmax (4.0f, 10.0f / juce::jmax (0.75f, modeGateTightness));
                const float close       = juce::jlimit (0.0f, 1.0f, (thresholdDb - levelDb + kneeDb) / closeSpanDb);
                const float curve       = std::pow (close, 1.6f * modeGateTightness);
                target = dbToGain (-juce::jmin (maxAttenDb, maxAttenDb * curve));
            }

            if (aboveOpenThreshold)
            {
                gateHoldCounter[static_cast<size_t> (ch)] = holdSamples;
                target = 1.0f;
            }
            else if (!belowCloseThreshold || gateHoldCounter[static_cast<size_t> (ch)] > 0)
            {
                if (gateHoldCounter[static_cast<size_t> (ch)] > 0)
                    gateHoldCounter[static_cast<size_t> (ch)]--;
                target = 1.0f;
            }

            float& gateEnvRef = gateEnv[static_cast<size_t> (ch)];
            gateEnvRef = (target > gateEnvRef)
                ? attackCoeff  * gateEnvRef + (1.0f - attackCoeff)  * target
                : releaseCoeff * gateEnvRef + (1.0f - releaseCoeff) * target;
            data[i] = x * gateEnvRef;
        }
    }
}

// ── Mix Assist / Focus ────────────────────────────────────────────────────────
// Verbatim from Nova Console/Source/PluginProcessor.cpp :: processMixAssistAndFocus()

void NovaConsoleDSP::processMixAssistAndFocus (juce::AudioBuffer<float>& buffer,
                                               float mixAssistAmount,
                                               float focusAmount) noexcept
{
    mixAssistAmount = juce::jlimit (0.0f, 1.0f, mixAssistAmount);
    focusAmount     = juce::jlimit (0.0f, 1.0f, focusAmount);

    if (mixAssistAmount <= 0.0001f && focusAmount <= 0.0001f)
        return;

    const int channels = juce::jmin (2, buffer.getNumChannels());
    if (channels == 0 || currentSampleRate <= 1000.0)
        return;

    const float sr = static_cast<float> (currentSampleRate);
    const auto onePoleCoeff = [sr] (float hz)
    {
        const float omega = juce::MathConstants<float>::twoPi * hz / sr;
        return juce::jlimit (0.0001f, 0.999f, 1.0f - std::exp (-omega));
    };

    const float lowCoeff     = onePoleCoeff (120.0f);
    const float presenceCoeff = onePoleCoeff (2200.0f);
    const float harshCoeff   = onePoleCoeff (5000.0f);
    const float harshEnvCoeff = juce::jlimit (0.0005f, 0.2f,
                                              1.0f - std::exp (-1.0f / (sr * 0.05f)));

    if (channels == 1)
    {
        auto* mono = buffer.getWritePointer (0);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            float x = mono[i];
            auto& lowState    = mixAssistLowState[0];
            auto& presState   = mixAssistPresenceLpState[0];
            auto& harshLp     = mixAssistHarshLpState[0];
            auto& harshEnv    = mixAssistHarshEnvState[0];

            lowState  += lowCoeff     * (x - lowState);
            presState += presenceCoeff * (x - presState);
            harshLp   += harshCoeff   * (x - harshLp);

            const float lowSense    = std::abs (lowState);
            const float harshBand   = presState - harshLp;
            harshEnv += harshEnvCoeff * (std::abs (harshBand) - harshEnv);

            const float lowExcess   = juce::jlimit (0.0f, 1.0f, (lowSense  - 0.11f) / 0.32f);
            const float harshExcess = juce::jlimit (0.0f, 1.0f, (harshEnv  - 0.028f) / 0.20f);

            const float lowTrimDb   = juce::jmax (-1.5f, -1.5f * mixAssistAmount * lowExcess * lowExcess);
            const float harshTrimDb = juce::jmax (-1.0f, -1.0f * mixAssistAmount * harshExcess * harshExcess);
            const float tighten     = (mixAssistAmount * 0.06f + focusAmount * 0.09f) * lowExcess;

            x  = (x - lowState * tighten) * dbToGain (lowTrimDb + harshTrimDb);
            x += (x - presState) * (focusAmount * 0.09f);
            mono[i] = x;
        }
        return;
    }

    auto* left  = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (1);

    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        float processed[2] { left[i], right[i] };
        float lowExcessAccum = 0.0f;

        for (int ch = 0; ch < 2; ++ch)
        {
            float x = processed[ch];
            auto& lowState  = mixAssistLowState[static_cast<size_t> (ch)];
            auto& presState = mixAssistPresenceLpState[static_cast<size_t> (ch)];
            auto& harshLp   = mixAssistHarshLpState[static_cast<size_t> (ch)];
            auto& harshEnv  = mixAssistHarshEnvState[static_cast<size_t> (ch)];

            lowState  += lowCoeff      * (x - lowState);
            presState += presenceCoeff * (x - presState);
            harshLp   += harshCoeff    * (x - harshLp);

            const float lowSense    = std::abs (lowState);
            const float harshBand   = presState - harshLp;
            harshEnv += harshEnvCoeff * (std::abs (harshBand) - harshEnv);

            const float lowExcess   = juce::jlimit (0.0f, 1.0f, (lowSense  - 0.11f) / 0.32f);
            const float harshExcess = juce::jlimit (0.0f, 1.0f, (harshEnv  - 0.028f) / 0.20f);
            lowExcessAccum += lowExcess;

            const float lowTrimDb   = juce::jmax (-1.5f, -1.5f * mixAssistAmount * lowExcess * lowExcess);
            const float harshTrimDb = juce::jmax (-1.0f, -1.0f * mixAssistAmount * harshExcess * harshExcess);
            const float tighten     = (mixAssistAmount * 0.06f + focusAmount * 0.09f) * lowExcess;

            x  = (x - lowState * tighten) * dbToGain (lowTrimDb + harshTrimDb);
            x += (x - presState) * (focusAmount * 0.09f);
            processed[ch] = x;
        }

        float mid  = 0.5f * (processed[0] + processed[1]);
        float side = 0.5f * (processed[0] - processed[1]);
        const float widthFactor = juce::jlimit (0.88f, 1.0f,
                                                1.0f - 0.08f * focusAmount - 0.02f * mixAssistAmount);
        side *= widthFactor;

        const float lowTighten = juce::jlimit (0.0f, 1.0f, 0.5f * lowExcessAccum);
        mid -= lowTighten * focusAmount * 0.05f * mid;

        left[i]  = mid + side;
        right[i] = mid - side;
    }
}

// ── Smart Gain ────────────────────────────────────────────────────────────────
// Verbatim from Nova Console/Source/PluginProcessor.cpp :: applySmartGainCompensation()

void NovaConsoleDSP::applySmartGainCompensation (juce::AudioBuffer<float>& buffer,
                                                  float preProcessRms,
                                                  float postProcessRms,
                                                  int numSamples) noexcept
{
    if (numSamples <= 0 || currentSampleRate <= 1000.0)
        return;

    const float blockSeconds    = static_cast<float> (numSamples) / static_cast<float> (currentSampleRate);
    const float rmsWindowSeconds = 0.300f;
    const float envCoeff = juce::jlimit (0.0005f, 1.0f,
                                         1.0f - std::exp (-blockSeconds / rmsWindowSeconds));

    smartGainPreRmsEnv  += envCoeff * (preProcessRms  - smartGainPreRmsEnv);
    smartGainPostRmsEnv += envCoeff * (postProcessRms - smartGainPostRmsEnv);

    float targetCompDb = 0.0f;

    if (params.smartGain)
    {
        const float preDb  = gainToDb (smartGainPreRmsEnv  + 1.0e-7f);
        const float postDb = gainToDb (smartGainPostRmsEnv + 1.0e-7f);
        const float deltaDb = postDb - preDb;
        const float weightedComp    = -deltaDb * 0.68f;
        const float nonlinearWeight = 0.60f + 0.40f * std::tanh (std::abs (deltaDb) / 7.5f);
        targetCompDb = juce::jlimit (-6.0f, 6.0f, weightedComp * nonlinearWeight);
    }

    smartGainCompDbSmoothed.setTargetValue (targetCompDb);

    const int channels = juce::jmin (2, buffer.getNumChannels());
    for (int i = 0; i < numSamples; ++i)
    {
        const float gain = dbToGain (smartGainCompDbSmoothed.getNextValue());
        for (int ch = 0; ch < channels; ++ch)
            buffer.getWritePointer (ch)[i] *= gain;
    }
}

// ── Analog Engine ─────────────────────────────────────────────────────────────
// Verbatim from Nova Console/Source/PluginProcessor.cpp :: processAnalogEngine()
// Changes: apvts.getRawParameterValue(id)->load() → params.field
//          QualityMode enum replaced by params.quality int
//          ConsoleMode read from params.mode
//          mixAssistAmount / focusAmount passed in (precomputed in process())

void NovaConsoleDSP::processAnalogEngine (juce::AudioBuffer<float>& buffer,
                                           const ModeProfile& profile,
                                           int osFactor,
                                           float mixAssistAmount,
                                           float focusAmount) noexcept
{
    heatSmoothed.setTargetValue      (params.heat      / 100.0f);
    depthSmoothed.setTargetValue     (params.depth     / 100.0f);
    widthSmoothed.setTargetValue     (params.width     / 100.0f);
    driftSmoothed.setTargetValue     (params.drift     / 100.0f);
    noiseSmoothed.setTargetValue     (params.noise     / 100.0f);
    crosstalkSmoothed.setTargetValue (params.crosstalk / 100.0f);

    const float warmth = profile.warmth;
    // qualityScale: master=1.15, eco=0.85, mix=1.0
    const float qualityScale = (params.quality == 2) ? 1.15f : ((params.quality == 0) ? 0.85f : 1.0f);
    const float osScale = juce::jmap (static_cast<float> (osFactor), 1.0f, 4.0f, 1.0f, 0.88f);
    const float sr = static_cast<float> (currentSampleRate);

    float driftModeScale = 1.0f;
    switch (static_cast<ConsoleMode> (juce::jlimit (0, 4, params.mode)))
    {
        case ConsoleMode::clean:    driftModeScale = 0.55f; break;
        case ConsoleMode::british:  driftModeScale = 0.90f; break;
        case ConsoleMode::tubeTape: driftModeScale = 1.18f; break;
        case ConsoleMode::gold:     driftModeScale = 0.82f; break;
        case ConsoleMode::modern:   driftModeScale = 0.65f; break;
    }

    if (buffer.getNumChannels() < 2)
    {
        auto* data = buffer.getWritePointer (0);
        float previousIn = analogPrevInput[0];
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float inputSample = data[i];
            const float heatRaw  = heatSmoothed.getNextValue();
            const float driftRaw = driftSmoothed.getNextValue();
            const float noise    = noiseSmoothed.getNextValue();

            const float densityProbe = std::abs (data[i]);
            assistDensityEnv = 0.996f * assistDensityEnv + 0.004f * densityProbe;
            const float dense = juce::jlimit (0.0f, 1.0f, (assistDensityEnv - 0.10f) / 0.55f);
            const float assistRestrain = mixAssistAmount * (0.35f + 0.65f * dense);
            const float heat  = heatRaw  * (1.0f - 0.20f * assistRestrain - 0.12f * focusAmount);
            const float drift = driftRaw * driftModeScale * (1.0f - 0.16f * assistRestrain - 0.30f * focusAmount);

            driftHarmonicState[0] = juce::jlimit (-1.0f, 1.0f, 0.99925f * driftHarmonicState[0] + 0.0020f * randDist (rng));
            driftContourState[0]  = juce::jlimit (-1.0f, 1.0f, 0.99945f * driftContourState[0]  + 0.0012f * randDist (rng));
            driftFilterState      = juce::jlimit (-1.0f, 1.0f, 0.99965f * driftFilterState       + 0.0008f * randDist (rng));

            const float harmonicMotion = driftHarmonicState[0] * drift;
            const float contourMotion  = driftContourState[0]  * drift;
            const float contourTilt    = driftFilterState       * drift * 0.015f;

            const float clipDrive    = juce::jlimit (0.85f, 1.2f, 1.0f / profile.clipSoftness);
            const float clipDriveVar = clipDrive * (1.0f + contourMotion * 0.08f);
            const float oddW   = juce::jlimit (0.30f, 1.05f, 0.55f + 0.4f * profile.oddDrive + harmonicMotion * 0.06f);
            const float evenW  = juce::jlimit (0.22f, 1.05f, 0.35f + 0.5f * profile.evenDrive - harmonicMotion * 0.05f);
            const float satNorm = 1.0f / juce::jmax (0.35f, oddW + evenW);
            const float harmonicDrive = 1.0f + heat * (2.0f + warmth) * qualityScale * osScale + harmonicMotion * 0.12f;
            const float evenDriveVar  = 1.0f + heat * 1.6f - harmonicMotion * 0.08f;

            float x = 0.0f;
            for (int os = 0; os < osFactor; ++os)
            {
                const float t      = static_cast<float> (os + 1) / static_cast<float> (osFactor);
                const float interp = previousIn + (inputSample - previousIn) * t;
                const float odd  = saturateSmooth (interp * harmonicDrive * clipDriveVar);
                const float even = 0.5f * (saturateSmooth ((interp + 0.03f + contourTilt) * evenDriveVar * clipDriveVar)
                                         + saturateSmooth ((interp - 0.03f - contourTilt) * evenDriveVar * clipDriveVar));
                x += (odd * oddW + even * evenW) * satNorm;
            }

            // Heat colours, it does not boost: divide out the small-signal slope
            const float eArg  = (0.03f + contourTilt) * evenDriveVar * clipDriveVar;
            const float sechE = 1.0f / std::cosh (eArg);
            const float slope = (harmonicDrive * clipDriveVar * oddW + evenDriveVar * clipDriveVar * sechE * sechE * evenW) * satNorm;
            x /= static_cast<float> (osFactor) * juce::jmax (1.0e-3f, slope);
            const float toneMemoryCoeff = juce::jlimit (0.992f, 0.999f, 0.996f + contourTilt * 0.10f);
            analogToneMemory[0] = toneMemoryCoeff * analogToneMemory[0] + (1.0f - toneMemoryCoeff) * x;
            const float toneBlend = juce::jlimit (0.008f, 0.030f, 0.015f + contourMotion * 0.01f);
            x = (1.0f - toneBlend) * x + toneBlend * analogToneMemory[0];
            x += (noise * 0.0007f) * randDist (rng);
            data[i] = x;
            previousIn = inputSample;
        }

        analogPrevInput[0] = previousIn;
        return;
    }

    auto* left  = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (1);

    float previousL = analogPrevInput[0];
    float previousR = analogPrevInput[1];
    const float crosstalkLowCoeff  = juce::jlimit (0.0001f, 0.999f,
        1.0f - std::exp (-juce::MathConstants<float>::twoPi * 80.0f / sr));
    const float crosstalkHighCoeff = juce::jlimit (0.0001f, 0.999f,
        1.0f - std::exp (-juce::MathConstants<float>::twoPi * 10000.0f / sr));
    int delayWrite = crosstalkDelayWriteIndex;

    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        const float heatRaw      = heatSmoothed.getNextValue();
        const float depth        = depthSmoothed.getNextValue();
        const float widthRaw     = widthSmoothed.getNextValue();
        const float driftRaw     = driftSmoothed.getNextValue();
        const float noise        = noiseSmoothed.getNextValue();
        const float crosstalkRaw = crosstalkSmoothed.getNextValue();

        const float densityProbe = 0.5f * (std::abs (left[i]) + std::abs (right[i]));
        assistDensityEnv = 0.996f * assistDensityEnv + 0.004f * densityProbe;
        const float dense = juce::jlimit (0.0f, 1.0f, (assistDensityEnv - 0.10f) / 0.55f);
        const float assistRestrain = mixAssistAmount * (0.35f + 0.65f * dense);

        const float heat         = heatRaw      * (1.0f - 0.20f * assistRestrain - 0.12f * focusAmount);
        const float width        = widthRaw     * (1.0f - 0.14f * assistRestrain - 0.08f * focusAmount);
        const float drift        = driftRaw     * driftModeScale * (1.0f - 0.16f * assistRestrain - 0.30f * focusAmount);
        const float crosstalkAmt = crosstalkRaw * (1.0f - 0.10f * assistRestrain - 0.30f * focusAmount);

        driftHarmonicState[0] = juce::jlimit (-1.0f, 1.0f, 0.99930f * driftHarmonicState[0] + 0.0018f * randDist (rng));
        driftHarmonicState[1] = juce::jlimit (-1.0f, 1.0f, 0.99930f * driftHarmonicState[1] + 0.0018f * randDist (rng));
        driftStereoState[0]   = juce::jlimit (-1.0f, 1.0f, 0.99945f * driftStereoState[0]   + 0.0012f * randDist (rng));
        driftStereoState[1]   = juce::jlimit (-1.0f, 1.0f, 0.99945f * driftStereoState[1]   + 0.0012f * randDist (rng));
        driftContourState[0]  = juce::jlimit (-1.0f, 1.0f, 0.99955f * driftContourState[0]  + 0.0010f * randDist (rng));
        driftContourState[1]  = juce::jlimit (-1.0f, 1.0f, 0.99955f * driftContourState[1]  + 0.0010f * randDist (rng));
        driftFilterState      = juce::jlimit (-1.0f, 1.0f, 0.99970f * driftFilterState       + 0.0006f * randDist (rng));

        const float harmonicMotionL = driftHarmonicState[0] * drift;
        const float harmonicMotionR = driftHarmonicState[1] * drift;
        const float stereoMotion    = 0.5f * (driftStereoState[0] - driftStereoState[1]) * drift;
        const float contourMotion   = 0.5f * (driftContourState[0] + driftContourState[1]) * drift;
        const float contourTilt     = driftFilterState * drift * 0.02f;

        const float satDriveL = 1.0f + heat * (2.0f + warmth) * qualityScale * osScale + harmonicMotionL * 0.12f;
        const float satDriveR = 1.0f + heat * (2.0f + warmth) * qualityScale * osScale + harmonicMotionR * 0.12f;

        float l = 0.0f;
        float r = 0.0f;
        for (int os = 0; os < osFactor; ++os)
        {
            const float t      = static_cast<float> (os + 1) / static_cast<float> (osFactor);
            const float lInterp = previousL + (left[i]  - previousL) * t;
            const float rInterp = previousR + (right[i] - previousR) * t;
            l += saturateSmooth (lInterp * satDriveL);
            r += saturateSmooth (rInterp * satDriveR);
        }

        // Heat colours, it does not boost: tanh(g*x)/g keeps unity small-signal gain
        l /= static_cast<float> (osFactor) * juce::jmax (1.0e-3f, satDriveL);
        r /= static_cast<float> (osFactor) * juce::jmax (1.0e-3f, satDriveR);
        previousL = left[i];
        previousR = right[i];

        const float toneMemoryCoeff = juce::jlimit (0.992f, 0.999f, 0.996f + contourTilt * 0.08f);
        analogToneMemory[0] = toneMemoryCoeff * analogToneMemory[0] + (1.0f - toneMemoryCoeff) * l;
        analogToneMemory[1] = toneMemoryCoeff * analogToneMemory[1] + (1.0f - toneMemoryCoeff) * r;
        const float toneBlend = juce::jlimit (0.008f, 0.024f, 0.012f + contourMotion * 0.008f);
        l = (1.0f - toneBlend) * l + toneBlend * analogToneMemory[0];
        r = (1.0f - toneBlend) * r + toneBlend * analogToneMemory[1];

        float mid  = 0.5f * (l + r);
        float side = 0.5f * (l - r);

        mid  = mid * (1.0f + depth * 0.08f);
        mid += saturateSmooth (mid * (1.0f + 0.4f * heat)) * (0.015f + 0.02f * heat);
        const float stereoBias = width * profile.stereoWidthBias;
        side = side * juce::jlimit (0.84f, 1.28f, 0.92f + stereoBias * 0.32f);
        side *= juce::jlimit (0.94f, 1.06f, profile.sideSoftness * (1.0f + stereoMotion * 0.08f));
        mid  *= juce::jlimit (0.95f, 1.06f, profile.centerWeight * (1.0f - stereoMotion * 0.05f));
        mid  *= (1.0f - contourTilt * 0.35f);
        side *= (1.0f + contourTilt * 0.45f);
        float preOutL = mid + side;
        float preOutR = mid - side;

        crosstalkLowState[0]  += crosstalkLowCoeff  * (preOutL - crosstalkLowState[0]);
        crosstalkLowState[1]  += crosstalkLowCoeff  * (preOutR - crosstalkLowState[1]);
        const float hpL = preOutL - crosstalkLowState[0];
        const float hpR = preOutR - crosstalkLowState[1];
        crosstalkHighState[0] += crosstalkHighCoeff * (hpL - crosstalkHighState[0]);
        crosstalkHighState[1] += crosstalkHighCoeff * (hpR - crosstalkHighState[1]);

        const float delayMs      = juce::jmap (crosstalkAmt, 0.0f, 1.0f, 0.05f, 0.30f);
        const int   delaySamples = juce::jlimit (1, 30,
            static_cast<int> (std::round (0.001f * delayMs * sr)));
        const int   delayRead    = (delayWrite - delaySamples + 64) % 64;
        const float delayedL     = crosstalkDelayBuffer[0][static_cast<size_t> (delayRead)];
        const float delayedR     = crosstalkDelayBuffer[1][static_cast<size_t> (delayRead)];

        crosstalkDelayBuffer[0][static_cast<size_t> (delayWrite)] = crosstalkHighState[0];
        crosstalkDelayBuffer[1][static_cast<size_t> (delayWrite)] = crosstalkHighState[1];
        delayWrite = (delayWrite + 1) % 64;

        const float interaction = juce::jlimit (0.0f, 0.08f,
            crosstalkAmt * 0.08f * profile.crosstalkBias * (1.0f + 0.12f * std::abs (stereoMotion)));
        const float crosstalkL = interaction * (0.76f * delayedR + 0.24f * hpR);
        const float crosstalkR = interaction * (0.76f * delayedL + 0.24f * hpL);

        const float noiseAmt = noise * 0.0007f;
        const float n        = randDist (rng) * noiseAmt;

        left[i]  = preOutL + crosstalkL + n;
        right[i] = preOutR + crosstalkR - n;
    }

    analogPrevInput[0] = previousL;
    analogPrevInput[1] = previousR;
    crosstalkDelayWriteIndex = delayWrite;
}
