#pragma once

// Regression test — Phase 4D: + Compressor stage (audit-corrected, 125 scenarios).
//
// Verifies NovaConsoleDSP produces sample-identical output to the original
// Nova Console PluginProcessor algorithm for all currently extracted stages.
//
// Usage: NovaConsoleRegressionTest::runAll();   // asserts on failure
//
// OriginalState replicates the processBlock code from
// Nova Console/Source/PluginProcessor.cpp verbatim.  The only substitution
// is apvts.getRawParameterValue(id)->load() → params.field.
//
// Signal chain (Phase 4D, verbatim from processBlock):
//   Input gain → [preamp_on] Preamp → [filter_on] Filters → [eq_on] EQ →
//   [comp_on] Compressor → [gate_on] Gate →
//   modeTrim + clip(±1.35) → Output gain
//
// Both OriginalState and NovaConsoleDSP are seeded identically via
// prepare(spec, initialParams).  peakAbsDiff == 0.0f expected for all
// deterministic scenarios.

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <random>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include "NovaConsoleDSP.h"
#include "NovaConsoleParameters.h"
#include "../Testing/NovaDSPTestResult.h"
#include <vector>

class NovaConsoleRegressionTest
{
public:
    struct Result
    {
        float       peakAbsDiff = 0.0f;
        float       rmsAbsDiff  = 0.0f;
        bool        passed      = false;
        const char* scenario    = "";
        uint64_t    outputHash  = 0;   // FNV-1a 64-bit hash of engine output samples
    };

    // FNV-1a 64-bit hash of all samples in a buffer (channel-interleaved, float bits).
    static uint64_t hashBuffer (const juce::AudioBuffer<float>& buf) noexcept
    {
        uint64_t h = 14695981039346656037ULL;
        for (int ch = 0; ch < buf.getNumChannels(); ++ch)
        {
            const float* data = buf.getReadPointer (ch);
            for (int i = 0; i < buf.getNumSamples(); ++i)
            {
                uint32_t bits = 0;
                std::memcpy (&bits, &data[i], sizeof (bits));
                for (int b = 0; b < 4; ++b)
                {
                    h ^= static_cast<uint64_t> ((bits >> (8 * b)) & 0xFFu);
                    h *= 1099511628211ULL;
                }
            }
        }
        return h;
    }

    // ── Original algorithm reproduced verbatim ────────────────────────────────
    // Extracted from Nova Console/Source/PluginProcessor.cpp at Phase 4C time.
    struct OriginalState
    {
        // ── Filters ───────────────────────────────────────────────────────────
        juce::dsp::StateVariableTPTFilter<float> hpf[2];
        juce::dsp::StateVariableTPTFilter<float> lpf[2];
        juce::dsp::StateVariableTPTFilter<float> hpfStage2[2];
        juce::dsp::StateVariableTPTFilter<float> hpfStage3[2];
        juce::dsp::StateVariableTPTFilter<float> hpfStage4[2];
        juce::dsp::StateVariableTPTFilter<float> lpfStage2[2];
        juce::dsp::StateVariableTPTFilter<float> lpfStage3[2];
        juce::dsp::StateVariableTPTFilter<float> lpfStage4[2];

        // ── EQ ────────────────────────────────────────────────────────────────
        juce::dsp::IIR::Filter<float> lowShelf[2];
        juce::dsp::IIR::Filter<float> lowMidPeak[2];
        juce::dsp::IIR::Filter<float> highMidPeak[2];
        juce::dsp::IIR::Filter<float> highShelf[2];
        juce::dsp::IIR::Filter<float> airShelf[2];

        // ── Smoothers ─────────────────────────────────────────────────────────
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> hpfSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> lpfSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> lowSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> lowFreqSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> lowQSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> lowMidSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> lowMidFreqSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> lowMidQSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> highMidSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> highMidFreqSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> highMidQSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> highSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> highFreqSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> highQSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> airSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> airFreqSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> airQSmoothed;

        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> driveSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> colorSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> trimSmoothed;

        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> inputSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> outputSmoothed;

        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> compThresholdSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> compRatioSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> compAttackSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> compReleaseSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> compMixSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> compMakeupSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> compPunchSmoothed;

        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> gateThresholdSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> gateReleaseSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> gateRangeSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> gateAttackSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> gateHoldSmoothed;

        // ── Mode morph ────────────────────────────────────────────────────────
        enum class ConsoleMode : int { clean = 0, british, tubeTape, gold, modern };

        struct ModeProfile
        {
            float warmth=0.2f, presence=1.0f, eqWidth=1.0f, upperMidAggression=1.0f;
            float airSmoothness=1.0f, lowMidWeight=1.0f;
            float oddDrive=0.5f, evenDrive=0.5f, clipSoftness=1.0f;
            float transientPunch=1.0f, transientRetention=1.0f;
            float stereoWidthBias=1.0f, centerWeight=1.0f, sideSoftness=1.0f;
            float crosstalkBias=1.0f, outputTrim=1.0f;
        };

        ConsoleMode modeFrom = ConsoleMode::british;
        ConsoleMode modeTo   = ConsoleMode::british;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> modeMorph;

        // ── Dirty-check cache ─────────────────────────────────────────────────
        float lastHpfHz=-1.f, lastLpfHz=-1.f;
        float lastLowDb=999.f, lastLowMidDb=999.f, lastHighMidDb=999.f;
        float lastHighDb=999.f, lastAirDb=999.f;
        float lastLowFreq=-1.f, lastLowMidFreq=-1.f, lastHighMidFreq=-1.f;
        float lastHighFreq=-1.f, lastAirFreq=-1.f;
        float lastLowQ=-1.f, lastLowMidQ=-1.f, lastHighMidQ=-1.f;
        float lastHighQ=-1.f, lastAirQ=-1.f;
        int   lastHpfSlope=-1, lastLpfSlope=-1;
        int   lastLowMode=-1, lastHighMode=-1, lastAirMode=-1;

        // ── Compressor state ──────────────────────────────────────────────────
        float compressorDetector  = 0.0f;
        float compressorGainState = 1.0f;
        std::array<float, 2> compressorPunchMemory  { 0.0f, 0.0f };
        std::array<std::array<float, 2>, 4> compDetectorHpfState {};
        std::array<std::array<float, 2>, 4> compDetectorLpfState {};
        float gainReductionMeter = 0.0f; // non-atomic: single-threaded in tests

        // ── Preamp state ──────────────────────────────────────────────────────
        std::array<float, 2> preampPrevInput { 0.0f, 0.0f };

        // ── Gate state ────────────────────────────────────────────────────────
        std::array<float,   2> gateEnv          { 1.0f, 1.0f };
        std::array<int32_t, 2> gateHoldCounter  { 0, 0 };
        std::array<float,   2> gatePreviousEnv  { 0.0f, 0.0f }; // dead — preserved from original
        std::array<std::array<float, 2>, 4> gateDetectorHpfState {};
        std::array<std::array<float, 2>, 4> gateDetectorLpfState {};

        // ── Analog Engine state ───────────────────────────────────────────────
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> heatSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> depthSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> widthSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> driftSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> noiseSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> crosstalkSmoothed;
        std::array<float, 2> driftHarmonicState { 0.0f, 0.0f };
        std::array<float, 2> driftStereoState   { 0.0f, 0.0f };
        std::array<float, 2> driftContourState  { 0.0f, 0.0f };
        float driftFilterState = 0.0f;
        std::array<float, 2> analogPrevInput   { 0.0f, 0.0f };
        std::array<float, 2> analogToneMemory  { 0.0f, 0.0f };
        std::array<float, 2> crosstalkLowState  { 0.0f, 0.0f };
        std::array<float, 2> crosstalkHighState { 0.0f, 0.0f };
        std::array<std::array<float, 64>, 2> crosstalkDelayBuffer {};
        int   crosstalkDelayWriteIndex = 0;
        float assistDensityEnv = 0.0f;
        std::minstd_rand rng;
        std::uniform_real_distribution<float> randDist { -1.0f, 1.0f };

        // ── Smart Gain state ──────────────────────────────────────────────────
        float smartGainPreRmsEnv  = 0.0f;
        float smartGainPostRmsEnv = 0.0f;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smartGainCompDbSmoothed;

        // ── Mix Assist / Focus state ──────────────────────────────────────────
        std::array<float, 2> mixAssistLowState        { 0.0f, 0.0f };
        std::array<float, 2> mixAssistPresenceLpState { 0.0f, 0.0f };
        std::array<float, 2> mixAssistHarshLpState    { 0.0f, 0.0f };
        std::array<float, 2> mixAssistHarshEnvState   { 0.0f, 0.0f };
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> mixAssistAmountSmoothed;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> focusAmountSmoothed;

        double currentSampleRate = 44100.0;

        // ── Static helpers ────────────────────────────────────────────────────
        static float dbToGain (float db) noexcept
        {
            return juce::Decibels::decibelsToGain (db);
        }

        static float gainToDb (float gain) noexcept
        {
            return juce::Decibels::gainToDecibels (juce::jmax (gain, 1.0e-6f));
        }

        static float saturateSmooth (float x) noexcept
        {
            return std::tanh (x);
        }

        static float applyColorTilt (float sample, float color) noexcept
        {
            const float dark   = juce::jmap (color, 0.0f, 1.0f, 1.08f, 0.96f);
            const float bright = juce::jmap (color, 0.0f, 1.0f, 0.94f, 1.08f);
            return sample * (0.65f * dark + 0.35f * bright);
        }

        static ModeProfile profileForMode (ConsoleMode mode) noexcept
        {
            ModeProfile p {};
            switch (mode)
            {
                case ConsoleMode::clean:
                    p.warmth=0.09f; p.presence=1.02f; p.eqWidth=1.03f;
                    p.upperMidAggression=0.96f; p.airSmoothness=1.04f; p.lowMidWeight=0.95f;
                    p.oddDrive=0.45f; p.evenDrive=0.34f; p.clipSoftness=1.06f;
                    p.transientPunch=0.98f; p.transientRetention=1.06f;
                    p.stereoWidthBias=1.02f; p.centerWeight=0.98f; p.sideSoftness=1.00f;
                    p.crosstalkBias=0.90f; p.outputTrim=1.00f; break;
                case ConsoleMode::british:
                    p.warmth=0.30f; p.presence=1.09f; p.eqWidth=0.95f;
                    p.upperMidAggression=1.08f; p.airSmoothness=0.96f; p.lowMidWeight=0.98f;
                    p.oddDrive=0.70f; p.evenDrive=0.40f; p.clipSoftness=0.90f;
                    p.transientPunch=1.18f; p.transientRetention=0.95f;
                    p.stereoWidthBias=0.98f; p.centerWeight=1.04f; p.sideSoftness=0.96f;
                    p.crosstalkBias=1.08f; p.outputTrim=0.975f; break;
                case ConsoleMode::tubeTape:
                    p.warmth=0.39f; p.presence=0.93f; p.eqWidth=0.98f;
                    p.upperMidAggression=0.92f; p.airSmoothness=1.10f; p.lowMidWeight=1.08f;
                    p.oddDrive=0.46f; p.evenDrive=0.76f; p.clipSoftness=1.14f;
                    p.transientPunch=0.90f; p.transientRetention=0.92f;
                    p.stereoWidthBias=0.99f; p.centerWeight=1.01f; p.sideSoftness=1.05f;
                    p.crosstalkBias=1.02f; p.outputTrim=0.955f; break;
                case ConsoleMode::gold:
                    p.warmth=0.24f; p.presence=1.06f; p.eqWidth=0.97f;
                    p.upperMidAggression=1.00f; p.airSmoothness=1.08f; p.lowMidWeight=1.02f;
                    p.oddDrive=0.52f; p.evenDrive=0.58f; p.clipSoftness=1.10f;
                    p.transientPunch=1.00f; p.transientRetention=0.98f;
                    p.stereoWidthBias=1.01f; p.centerWeight=1.00f; p.sideSoftness=1.03f;
                    p.crosstalkBias=0.98f; p.outputTrim=0.97f; break;
                case ConsoleMode::modern:
                    p.warmth=0.14f; p.presence=1.11f; p.eqWidth=1.04f;
                    p.upperMidAggression=1.01f; p.airSmoothness=1.03f; p.lowMidWeight=0.97f;
                    p.oddDrive=0.48f; p.evenDrive=0.44f; p.clipSoftness=1.04f;
                    p.transientPunch=1.03f; p.transientRetention=1.08f;
                    p.stereoWidthBias=1.06f; p.centerWeight=0.97f; p.sideSoftness=1.01f;
                    p.crosstalkBias=0.92f; p.outputTrim=0.985f; break;
            }
            return p;
        }

        static ModeProfile blendProfiles (const ModeProfile& a, const ModeProfile& b, float t) noexcept
        {
            const float m = juce::jlimit (0.0f, 1.0f, t);
            ModeProfile p {};
            p.warmth=juce::jmap(m,a.warmth,b.warmth);
            p.presence=juce::jmap(m,a.presence,b.presence);
            p.eqWidth=juce::jmap(m,a.eqWidth,b.eqWidth);
            p.upperMidAggression=juce::jmap(m,a.upperMidAggression,b.upperMidAggression);
            p.airSmoothness=juce::jmap(m,a.airSmoothness,b.airSmoothness);
            p.lowMidWeight=juce::jmap(m,a.lowMidWeight,b.lowMidWeight);
            p.oddDrive=juce::jmap(m,a.oddDrive,b.oddDrive);
            p.evenDrive=juce::jmap(m,a.evenDrive,b.evenDrive);
            p.clipSoftness=juce::jmap(m,a.clipSoftness,b.clipSoftness);
            p.transientPunch=juce::jmap(m,a.transientPunch,b.transientPunch);
            p.transientRetention=juce::jmap(m,a.transientRetention,b.transientRetention);
            p.stereoWidthBias=juce::jmap(m,a.stereoWidthBias,b.stereoWidthBias);
            p.centerWeight=juce::jmap(m,a.centerWeight,b.centerWeight);
            p.sideSoftness=juce::jmap(m,a.sideSoftness,b.sideSoftness);
            p.crosstalkBias=juce::jmap(m,a.crosstalkBias,b.crosstalkBias);
            p.outputTrim=juce::jmap(m,a.outputTrim,b.outputTrim);
            return p;
        }

        // ── Lifecycle ─────────────────────────────────────────────────────────
        double refSampleRate = 44100.0;
        void prepare (double sampleRate, int samplesPerBlock, const NovaConsoleParameters& init)
        {
            refSampleRate = sampleRate; refHpfOutMix = 1.0f; refLpfOutMix = 1.0f;
            currentSampleRate = juce::jmax (1.0, sampleRate);
            juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32)samplesPerBlock, 1 };

            for (int ch = 0; ch < 2; ++ch)
            {
                hpf[ch].reset(); lpf[ch].reset();
                hpf[ch].setType       (juce::dsp::StateVariableTPTFilterType::highpass);
                lpf[ch].setType       (juce::dsp::StateVariableTPTFilterType::lowpass);
                hpfStage2[ch].setType (juce::dsp::StateVariableTPTFilterType::highpass);
                hpfStage3[ch].setType (juce::dsp::StateVariableTPTFilterType::highpass);
                hpfStage4[ch].setType (juce::dsp::StateVariableTPTFilterType::highpass);
                lpfStage2[ch].setType (juce::dsp::StateVariableTPTFilterType::lowpass);
                lpfStage3[ch].setType (juce::dsp::StateVariableTPTFilterType::lowpass);
                lpfStage4[ch].setType (juce::dsp::StateVariableTPTFilterType::lowpass);
                hpf[ch].prepare (spec); lpf[ch].prepare (spec);
                hpfStage2[ch].prepare (spec); hpfStage3[ch].prepare (spec);
                hpfStage4[ch].prepare (spec);
                lpfStage2[ch].prepare (spec); lpfStage3[ch].prepare (spec);
                lpfStage4[ch].prepare (spec);
                lowShelf[ch].prepare (spec); lowMidPeak[ch].prepare (spec);
                highMidPeak[ch].prepare (spec); highShelf[ch].prepare (spec);
                airShelf[ch].prepare (spec);
            }

            hpfSmoothed.reset (sampleRate, 0.050);
            lpfSmoothed.reset (sampleRate, 0.050);
            lowSmoothed.reset         (sampleRate, 0.035);
            lowFreqSmoothed.reset     (sampleRate, 0.050);
            lowQSmoothed.reset        (sampleRate, 0.015);
            lowMidSmoothed.reset      (sampleRate, 0.035);
            lowMidFreqSmoothed.reset  (sampleRate, 0.050);
            lowMidQSmoothed.reset     (sampleRate, 0.015);
            highMidSmoothed.reset     (sampleRate, 0.035);
            highMidFreqSmoothed.reset (sampleRate, 0.050);
            highMidQSmoothed.reset    (sampleRate, 0.015);
            highSmoothed.reset        (sampleRate, 0.035);
            highFreqSmoothed.reset    (sampleRate, 0.050);
            highQSmoothed.reset       (sampleRate, 0.015);
            airSmoothed.reset         (sampleRate, 0.035);
            airFreqSmoothed.reset     (sampleRate, 0.050);
            airQSmoothed.reset        (sampleRate, 0.015);

            driveSmoothed.reset (sampleRate, 0.030);
            colorSmoothed.reset (sampleRate, 0.030);
            trimSmoothed.reset  (sampleRate, 0.030);

            inputSmoothed.reset  (sampleRate, 0.030);
            outputSmoothed.reset (sampleRate, 0.030);

            compThresholdSmoothed.reset (sampleRate, 0.045);
            compRatioSmoothed.reset     (sampleRate, 0.050);
            compAttackSmoothed.reset    (sampleRate, 0.015);
            compReleaseSmoothed.reset   (sampleRate, 0.045);
            compMixSmoothed.reset       (sampleRate, 0.030);
            compMakeupSmoothed.reset    (sampleRate, 0.030);
            compPunchSmoothed.reset     (sampleRate, 0.030);

            gateThresholdSmoothed.reset (sampleRate, 0.045);
            gateReleaseSmoothed.reset   (sampleRate, 0.045);
            gateRangeSmoothed.reset     (sampleRate, 0.045);
            gateAttackSmoothed.reset    (sampleRate, 0.030);
            gateHoldSmoothed.reset      (sampleRate, 0.030);

            hpfSmoothed.setCurrentAndTargetValue (init.hpfHz);
            lpfSmoothed.setCurrentAndTargetValue (init.lpfHz);
            lowSmoothed.setCurrentAndTargetValue         (init.lowDb);
            lowFreqSmoothed.setCurrentAndTargetValue     (init.lowFreqHz);
            lowQSmoothed.setCurrentAndTargetValue        (init.lowQ);
            lowMidSmoothed.setCurrentAndTargetValue      (init.lowMidDb);
            lowMidFreqSmoothed.setCurrentAndTargetValue  (init.lowMidFreqHz);
            lowMidQSmoothed.setCurrentAndTargetValue     (init.lowMidQ);
            highMidSmoothed.setCurrentAndTargetValue     (init.highMidDb);
            highMidFreqSmoothed.setCurrentAndTargetValue (init.highMidFreqHz);
            highMidQSmoothed.setCurrentAndTargetValue    (init.highMidQ);
            highSmoothed.setCurrentAndTargetValue        (init.highDb);
            highFreqSmoothed.setCurrentAndTargetValue    (init.highFreqHz);
            highQSmoothed.setCurrentAndTargetValue       (init.highQ);
            airSmoothed.setCurrentAndTargetValue         (init.airDb);
            airFreqSmoothed.setCurrentAndTargetValue     (init.airFreqHz);
            airQSmoothed.setCurrentAndTargetValue        (init.airQ);

            driveSmoothed.setCurrentAndTargetValue (init.drive / 100.0f);
            colorSmoothed.setCurrentAndTargetValue (init.color / 100.0f);
            trimSmoothed.setCurrentAndTargetValue  (dbToGain (init.trimDb));

            inputSmoothed.setCurrentAndTargetValue  (dbToGain (init.inputDb));
            outputSmoothed.setCurrentAndTargetValue (dbToGain (init.outputDb));

            compThresholdSmoothed.setCurrentAndTargetValue (init.compThreshDb);
            compRatioSmoothed.setCurrentAndTargetValue     (init.compRatio);
            compAttackSmoothed.setCurrentAndTargetValue    (init.compAttackMs);
            compReleaseSmoothed.setCurrentAndTargetValue   (init.compReleaseMs);
            compMixSmoothed.setCurrentAndTargetValue       (init.compMix / 100.0f);
            compMakeupSmoothed.setCurrentAndTargetValue    (init.compMakeupDb);
            compPunchSmoothed.setCurrentAndTargetValue     (init.compPunch / 100.0f);

            gateThresholdSmoothed.setCurrentAndTargetValue (init.gateThreshDb);
            gateReleaseSmoothed.setCurrentAndTargetValue   (init.gateReleaseMs);
            gateRangeSmoothed.setCurrentAndTargetValue     (init.gateRangeDb);
            gateAttackSmoothed.setCurrentAndTargetValue    (init.gateAttackMs);
            gateHoldSmoothed.setCurrentAndTargetValue      (init.gateHoldMs);

            heatSmoothed.reset      (sampleRate, 0.050);
            depthSmoothed.reset     (sampleRate, 0.050);
            widthSmoothed.reset     (sampleRate, 0.050);
            driftSmoothed.reset     (sampleRate, 0.080);
            noiseSmoothed.reset     (sampleRate, 0.050);
            crosstalkSmoothed.reset (sampleRate, 0.050);
            // Analog smoothers start from 0, matching original prepareToPlay()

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

            smartGainCompDbSmoothed.reset (sampleRate, 0.150);
            smartGainCompDbSmoothed.setCurrentAndTargetValue (0.0f);
            smartGainPreRmsEnv  = 0.0f;
            smartGainPostRmsEnv = 0.0f;

            mixAssistAmountSmoothed.reset (sampleRate, 0.120);
            focusAmountSmoothed.reset     (sampleRate, 0.100);
            mixAssistAmountSmoothed.setCurrentAndTargetValue (init.mixAssist / 100.0f);
            focusAmountSmoothed.setCurrentAndTargetValue     (init.focusMode ? 1.0f : 0.0f);

            const int rawMode = juce::jlimit (0, 4, init.mode);
            modeFrom = static_cast<ConsoleMode> (rawMode);
            modeTo   = modeFrom;
            modeMorph.reset (sampleRate, 0.035);
            modeMorph.setCurrentAndTargetValue (1.0f);

            lastHpfHz=-1.f; lastLpfHz=-1.f;
            lastLowDb=999.f; lastLowMidDb=999.f; lastHighMidDb=999.f;
            lastHighDb=999.f; lastAirDb=999.f;
            lastLowFreq=-1.f; lastLowMidFreq=-1.f; lastHighMidFreq=-1.f;
            lastHighFreq=-1.f; lastAirFreq=-1.f;
            lastLowQ=-1.f; lastLowMidQ=-1.f; lastHighMidQ=-1.f;
            lastHighQ=-1.f; lastAirQ=-1.f;
            lastHpfSlope=-1; lastLpfSlope=-1;
            lastLowMode=-1; lastHighMode=-1; lastAirMode=-1;

            compressorDetector   = 0.0f;
            compressorGainState  = 1.0f;
            compressorPunchMemory  = { 0.0f, 0.0f };
            compDetectorHpfState   = {};
            compDetectorLpfState   = {};
            gainReductionMeter     = 0.0f;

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

            updateCoefficients (init);
        }

        void updateCoefficients (const NovaConsoleParameters& p)
        {
            hpfSmoothed.setTargetValue (p.hpfHz);
            lpfSmoothed.setTargetValue (p.lpfHz);
            const auto hpfHz = hpfSmoothed.getNextValue();
            const auto lpfHz = lpfSmoothed.getNextValue();

            lowSmoothed.setTargetValue         (p.lowDb);
            lowFreqSmoothed.setTargetValue     (p.lowFreqHz);
            lowQSmoothed.setTargetValue        (p.lowQ);
            lowMidSmoothed.setTargetValue      (p.lowMidDb);
            lowMidFreqSmoothed.setTargetValue  (p.lowMidFreqHz);
            lowMidQSmoothed.setTargetValue     (p.lowMidQ);
            highMidSmoothed.setTargetValue     (p.highMidDb);
            highMidFreqSmoothed.setTargetValue (p.highMidFreqHz);
            highMidQSmoothed.setTargetValue    (p.highMidQ);
            highSmoothed.setTargetValue        (p.highDb);
            highFreqSmoothed.setTargetValue    (p.highFreqHz);
            highQSmoothed.setTargetValue       (p.highQ);
            airSmoothed.setTargetValue         (p.airDb);
            airFreqSmoothed.setTargetValue     (p.airFreqHz);
            airQSmoothed.setTargetValue        (p.airQ);

            const auto lowDb      = lowSmoothed.getNextValue();
            const auto lowFreq    = lowFreqSmoothed.getNextValue();
            const auto lowQ_      = lowQSmoothed.getNextValue();
            const auto lowMidDb   = lowMidSmoothed.getNextValue();
            const auto lowMidFreq = lowMidFreqSmoothed.getNextValue();
            const auto lowMidQ_   = lowMidQSmoothed.getNextValue();
            const auto highMidDb  = highMidSmoothed.getNextValue();
            const auto highMidFreq= highMidFreqSmoothed.getNextValue();
            const auto highMidQ_  = highMidQSmoothed.getNextValue();
            const auto highDb     = highSmoothed.getNextValue();
            const auto highFreq   = highFreqSmoothed.getNextValue();
            const auto highQ_     = highQSmoothed.getNextValue();
            const auto airDb      = airSmoothed.getNextValue();
            const auto airFreq    = airFreqSmoothed.getNextValue();
            const auto airQ_      = airQSmoothed.getNextValue();

            const int hpfSl = juce::jlimit (0, 2, p.hpfSlope);
            const int lpfSl = juce::jlimit (0, 2, p.lpfSlope);
            const int loMd  = juce::jlimit (0, 1, p.lowMode);
            const int hiMd  = juce::jlimit (0, 1, p.highMode);
            const int airMd = juce::jlimit (0, 1, p.airMode);

            const bool hpfCh = std::abs (hpfHz - lastHpfHz) > 0.0001f;
            const bool lpfCh = std::abs (lpfHz - lastLpfHz) > 0.0001f;
            const bool eqCh  = std::abs (lowDb      - lastLowDb)      > 0.0001f
                            || std::abs (lowFreq     - lastLowFreq)    > 0.0001f
                            || std::abs (lowQ_       - lastLowQ)       > 0.0001f
                            || std::abs (lowMidDb    - lastLowMidDb)   > 0.0001f
                            || std::abs (lowMidFreq  - lastLowMidFreq) > 0.0001f
                            || std::abs (lowMidQ_    - lastLowMidQ)    > 0.0001f
                            || std::abs (highMidDb   - lastHighMidDb)  > 0.0001f
                            || std::abs (highMidFreq - lastHighMidFreq)> 0.0001f
                            || std::abs (highMidQ_   - lastHighMidQ)   > 0.0001f
                            || std::abs (highDb      - lastHighDb)     > 0.0001f
                            || std::abs (highFreq    - lastHighFreq)   > 0.0001f
                            || std::abs (highQ_      - lastHighQ)      > 0.0001f
                            || std::abs (airDb       - lastAirDb)      > 0.0001f
                            || std::abs (airFreq     - lastAirFreq)    > 0.0001f
                            || std::abs (airQ_       - lastAirQ)       > 0.0001f;
            const bool mdCh  = loMd != lastLowMode || hiMd != lastHighMode
                            || airMd != lastAirMode
                            || hpfSl != lastHpfSlope || lpfSl != lastLpfSlope;

            if (!hpfCh && !lpfCh && !eqCh && !mdCh) return;

            for (int ch = 0; ch < 2; ++ch)
            {
                if (hpfCh)
                {
                    hpf[ch].setCutoffFrequency (hpfHz); hpfStage2[ch].setCutoffFrequency (hpfHz);
                    hpfStage3[ch].setCutoffFrequency (hpfHz); hpfStage4[ch].setCutoffFrequency (hpfHz);
                }
                if (lpfCh)
                {
                    lpf[ch].setCutoffFrequency (lpfHz); lpfStage2[ch].setCutoffFrequency (lpfHz);
                    lpfStage3[ch].setCutoffFrequency (lpfHz); lpfStage4[ch].setCutoffFrequency (lpfHz);
                }
            }

            if (eqCh || mdCh)
            {
                for (int ch = 0; ch < 2; ++ch)
                {
                    lowShelf[ch].coefficients = loMd == 0
                        ? juce::dsp::IIR::Coefficients<float>::makeLowShelf  (currentSampleRate, lowFreq, lowQ_, dbToGain (lowDb))
                        : juce::dsp::IIR::Coefficients<float>::makePeakFilter (currentSampleRate, lowFreq, lowQ_, dbToGain (lowDb));

                    lowMidPeak[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (
                        currentSampleRate, lowMidFreq, lowMidQ_, dbToGain (lowMidDb));
                    highMidPeak[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (
                        currentSampleRate, highMidFreq, highMidQ_, dbToGain (highMidDb));

                    highShelf[ch].coefficients = hiMd == 0
                        ? juce::dsp::IIR::Coefficients<float>::makeHighShelf (currentSampleRate, highFreq, highQ_, dbToGain (highDb))
                        : juce::dsp::IIR::Coefficients<float>::makePeakFilter (currentSampleRate, highFreq, highQ_, dbToGain (highDb));

                    airShelf[ch].coefficients = airMd == 0
                        ? juce::dsp::IIR::Coefficients<float>::makeHighShelf (currentSampleRate, airFreq, airQ_, dbToGain (airDb))
                        : juce::dsp::IIR::Coefficients<float>::makePeakFilter (currentSampleRate, airFreq, airQ_, dbToGain (airDb));
                }
            }

            lastHpfHz=hpfHz; lastLpfHz=lpfHz;
            lastLowDb=lowDb; lastLowMidDb=lowMidDb; lastHighMidDb=highMidDb;
            lastHighDb=highDb; lastAirDb=airDb;
            lastLowFreq=lowFreq; lastLowMidFreq=lowMidFreq; lastHighMidFreq=highMidFreq;
            lastHighFreq=highFreq; lastAirFreq=airFreq;
            lastLowQ=lowQ_; lastLowMidQ=lowMidQ_; lastHighMidQ=highMidQ_;
            lastHighQ=highQ_; lastAirQ=airQ_;
            lastHpfSlope=hpfSl; lastLpfSlope=lpfSl;
            lastLowMode=loMd; lastHighMode=hiMd; lastAirMode=airMd;
        }

        // 2026-12-02 intentional change, mirrored from NovaConsoleDSP::processFilters: the HPF
        // at its lowest (20 Hz) and the LPF at its highest (20 kHz) are out of circuit (a ~20 ms
        // crossfade), instead of the original's 20 kHz roll-off on every default session.
        float refHpfOutMix = 1.0f, refLpfOutMix = 1.0f;
        void processFilters (juce::AudioBuffer<float>& buf, const NovaConsoleParameters& p)
        {
            const int hpfStages = p.hpfSlope == 0 ? 1 : (p.hpfSlope == 1 ? 2 : 4);
            const int lpfStages = p.lpfSlope == 0 ? 1 : (p.lpfSlope == 1 ? 2 : 4);
            const int channels  = juce::jmin (2, buf.getNumChannels());
            const int n         = buf.getNumSamples();
            const float hpfTarget = p.hpfHz <= 20.5f    ? 1.0f : 0.0f;
            const float lpfTarget = p.lpfHz >= 19950.0f ? 1.0f : 0.0f;
            const float step      = (float) (1.0 / (0.02 * juce::jmax (1.0, refSampleRate)));
            const float hpfStart = refHpfOutMix, lpfStart = refLpfOutMix;
            float hpfMix = hpfStart, lpfMix = lpfStart;
            for (int ch = 0; ch < channels; ++ch)
            {
                auto* data = buf.getWritePointer (ch);
                hpfMix = hpfStart; lpfMix = lpfStart;
                for (int i = 0; i < n; ++i)
                {
                    hpfMix += juce::jlimit (-step, step, hpfTarget - hpfMix);
                    lpfMix += juce::jlimit (-step, step, lpfTarget - lpfMix);
                    const float dry = data[i];
                    float s = hpf[ch].processSample (0, dry);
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
            refHpfOutMix = hpfMix; refLpfOutMix = lpfMix;
        }

        void processEq (juce::AudioBuffer<float>& buf, const ModeProfile& profile)
        {
            const float presence    = profile.presence;
            const float width       = profile.eqWidth;
            const float upperMidAgg = profile.upperMidAggression;
            const float airSmooth   = profile.airSmoothness;
            const float lowMidWt    = profile.lowMidWeight;

            const int channels = juce::jmin (2, buf.getNumChannels());
            for (int ch = 0; ch < channels; ++ch)
            {
                auto* data = buf.getWritePointer (ch);
                for (int i = 0; i < buf.getNumSamples(); ++i)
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

        void processPreamp (juce::AudioBuffer<float>& buf,
                            const NovaConsoleParameters& p,
                            const ModeProfile& profile,
                            int osFactor)
        {
            const float driveNorm = p.drive / 100.0f;
            const float colorNorm = p.color / 100.0f;
            const float trimDb    = p.trimDb;

            const float warmth   = profile.warmth;
            const float osRelief = juce::jmap (static_cast<float> (osFactor), 1.0f, 4.0f, 0.0f, 0.16f);

            driveSmoothed.setTargetValue (driveNorm);
            colorSmoothed.setTargetValue (colorNorm);
            trimSmoothed.setTargetValue  (dbToGain (trimDb));

            const int channels = juce::jmin (2, buf.getNumChannels());
            for (int ch = 0; ch < channels; ++ch)
            {
                auto* channelData = buf.getWritePointer (ch);
                float previousIn = preampPrevInput[static_cast<size_t> (ch)];

                for (int i = 0; i < buf.getNumSamples(); ++i)
                {
                    const float driveNow = driveSmoothed.getNextValue();
                    const float colorNow = colorSmoothed.getNextValue();
                    const float trimNow  = trimSmoothed.getNextValue();

                    const float stageGain = 1.0f + driveNow * (3.2f + 1.2f * warmth - osRelief);
                    const float asym      = 0.025f + 0.08f * driveNow + 0.05f * profile.oddDrive;
                    const float clipDrive = juce::jlimit (0.85f, 1.2f, 1.0f / profile.clipSoftness);
                    const float oddW      = 0.55f + 0.45f * profile.oddDrive;
                    const float evenW     = 0.35f + 0.55f * profile.evenDrive;
                    const float satNorm   = 1.0f / juce::jmax (0.35f, oddW + evenW);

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
                    x = x * (0.985f + 0.03f * profile.transientRetention);
                    x = x * trimNow;
                    channelData[i] = juce::jlimit (-1.2f, 1.2f, x);
                    previousIn = input;
                }

                preampPrevInput[static_cast<size_t> (ch)] = previousIn;
            }
        }

        void processCompressor (juce::AudioBuffer<float>& buf,
                               const NovaConsoleParameters& p,
                               const ModeProfile& profile,
                               const juce::AudioBuffer<float>* sidechain = nullptr)
        {
            compThresholdSmoothed.setTargetValue (p.compThreshDb);
            compRatioSmoothed.setTargetValue     (p.compRatio);
            compAttackSmoothed.setTargetValue    (p.compAttackMs);
            compReleaseSmoothed.setTargetValue   (p.compReleaseMs);
            compMixSmoothed.setTargetValue       (p.compMix / 100.0f);
            compMakeupSmoothed.setTargetValue    (p.compMakeupDb);
            compPunchSmoothed.setTargetValue     (p.compPunch / 100.0f);

            const float modePunch     = profile.transientPunch;
            const float modeRetention = profile.transientRetention;
            const float qualityTightness = (p.quality == 2 ? 1.03f : (p.quality == 0 ? 0.92f : 1.0f));
            const float sr = static_cast<float> (currentSampleRate);

            float maxReduction = 0.0f;

            const int channels = juce::jmin (2, buf.getNumChannels());
            if (channels == 0) return;

            auto* left  = buf.getWritePointer (0);
            auto* right = channels > 1 ? buf.getWritePointer (1) : nullptr;

            // External sidechain: use supplied buffer when sidechainMode==2 and buffer available
            const bool useExternalDetector = (p.sidechainMode == 2)
                                          && (sidechain != nullptr)
                                          && (sidechain->getNumChannels() > 0);
            const auto* extDetLeft  = useExternalDetector ? sidechain->getReadPointer (0) : nullptr;
            const auto* extDetRight = useExternalDetector
                ? sidechain->getReadPointer (sidechain->getNumChannels() > 1 ? 1 : 0)
                : nullptr;

            const int hpfSlopeChoice = juce::jlimit (0, 2, p.hpfSlope);
            const int lpfSlopeChoice = juce::jlimit (0, 2, p.lpfSlope);
            const int hpfStages = hpfSlopeChoice == 0 ? 1 : (hpfSlopeChoice == 1 ? 2 : 4);
            const int lpfStages = lpfSlopeChoice == 0 ? 1 : (lpfSlopeChoice == 1 ? 2 : 4);
            const float detectorHpfCoeff = juce::jlimit (0.0001f, 0.999f,
                1.0f - std::exp (-juce::MathConstants<float>::twoPi * p.hpfHz / sr));
            const float detectorLpfCoeff = juce::jlimit (0.0001f, 0.999f,
                1.0f - std::exp (-juce::MathConstants<float>::twoPi * p.lpfHz / sr));

            const float kneeDb = 4.0f;

            for (int i = 0; i < buf.getNumSamples(); ++i)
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

                float detectorL = useExternalDetector ? extDetLeft[i]  : drivenL;
                float detectorR = useExternalDetector ? extDetRight[i] : drivenR;

                if (p.sidechainMode > 0)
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

                const float thickBlend = 0.012f + 0.01f * profile.evenDrive;
                const float thickenedL = (1.0f - thickBlend) * drivenL
                                       + thickBlend * saturateSmooth (drivenL * (1.25f + 0.25f * profile.oddDrive));
                const float thickenedR = (1.0f - thickBlend) * drivenR
                                       + thickBlend * saturateSmooth (drivenR * (1.25f + 0.25f * profile.oddDrive));

                const float wetL = thickenedL * compressorGainState * dbToGain (makeup);
                const float wetR = thickenedR * compressorGainState * dbToGain (makeup);

                left[i] = dryL * (1.0f - compMix) + wetL * compMix;
                if (right != nullptr)
                    right[i] = dryR * (1.0f - compMix) + wetR * compMix;
            }

            gainReductionMeter = 0.84f * gainReductionMeter
                               + 0.16f * juce::jlimit (0.0f, 1.0f, maxReduction / 18.0f);
        }

        void processGate (juce::AudioBuffer<float>& buf, const NovaConsoleParameters& p)
        {
            gateThresholdSmoothed.setTargetValue (p.gateThreshDb);
            gateReleaseSmoothed.setTargetValue   (p.gateReleaseMs);
            gateRangeSmoothed.setTargetValue     (p.gateRangeDb);
            gateAttackSmoothed.setTargetValue    (p.gateAttackMs);
            gateHoldSmoothed.setTargetValue      (p.gateHoldMs);

            const bool  expandMode = p.gateSmooth;
            const float sr = static_cast<float> (currentSampleRate);
            const auto  mode = static_cast<ConsoleMode> (juce::jlimit (0, 4, p.mode));

            float modeExpandSoftness = 1.0f, modeGateTightness = 1.0f;
            switch (mode)
            {
                case ConsoleMode::clean:    modeExpandSoftness=1.12f; modeGateTightness=0.92f; break;
                case ConsoleMode::british:  modeExpandSoftness=0.96f; modeGateTightness=1.10f; break;
                case ConsoleMode::tubeTape: modeExpandSoftness=1.20f; modeGateTightness=0.88f; break;
                case ConsoleMode::gold:     modeExpandSoftness=1.15f; modeGateTightness=0.95f; break;
                case ConsoleMode::modern:   modeExpandSoftness=1.04f; modeGateTightness=1.02f; break;
            }

            const int hpfStages = p.hpfSlope == 0 ? 1 : (p.hpfSlope == 1 ? 2 : 4);
            const int lpfStages = p.lpfSlope == 0 ? 1 : (p.lpfSlope == 1 ? 2 : 4);
            const float detectorHpfCoeff = juce::jlimit (0.0001f, 0.999f,
                1.0f - std::exp (-juce::MathConstants<float>::twoPi * p.hpfHz / sr));
            const float detectorLpfCoeff = juce::jlimit (0.0001f, 0.999f,
                1.0f - std::exp (-juce::MathConstants<float>::twoPi * p.lpfHz / sr));

            const int channels = juce::jmin (2, buf.getNumChannels());
            for (int ch = 0; ch < channels; ++ch)
            {
                auto* data = buf.getWritePointer (ch);
                for (int i = 0; i < buf.getNumSamples(); ++i)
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

                    // Detector sidechain filter (internal signal, no external sidechain in tests)
                    if (p.sidechainMode > 0)
                    {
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

        // ── Analog Engine — verbatim from processAnalogEngine() ──────────────────
        void processAnalogEngine (juce::AudioBuffer<float>& buf,
                                   const NovaConsoleParameters& p,
                                   const ModeProfile& profile, int osFactor,
                                   float mixAssistAmount, float focusAmount)
        {
            heatSmoothed.setTargetValue      (p.heat      / 100.0f);
            depthSmoothed.setTargetValue     (p.depth     / 100.0f);
            widthSmoothed.setTargetValue     (p.width     / 100.0f);
            driftSmoothed.setTargetValue     (p.drift     / 100.0f);
            noiseSmoothed.setTargetValue     (p.noise     / 100.0f);
            crosstalkSmoothed.setTargetValue (p.crosstalk / 100.0f);

            const float warmth = profile.warmth;
            const float qualityScale = (p.quality == 2) ? 1.15f
                                     : (p.quality == 0) ? 0.85f : 1.0f;
            const float osScale = juce::jmap (static_cast<float> (osFactor), 1.0f, 4.0f, 1.0f, 0.88f);
            const float sr = static_cast<float> (currentSampleRate);

            float driftModeScale = 1.0f;
            switch (static_cast<ConsoleMode> (juce::jlimit (0, 4, p.mode)))
            {
                case ConsoleMode::clean:    driftModeScale = 0.55f; break;
                case ConsoleMode::british:  driftModeScale = 0.90f; break;
                case ConsoleMode::tubeTape: driftModeScale = 1.18f; break;
                case ConsoleMode::gold:     driftModeScale = 0.82f; break;
                case ConsoleMode::modern:   driftModeScale = 0.65f; break;
            }

            if (buf.getNumChannels() < 2)
            {
                auto* data = buf.getWritePointer (0);
                float previousIn = analogPrevInput[0];
                for (int i = 0; i < buf.getNumSamples(); ++i)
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
                    const float oddW         = juce::jlimit (0.30f, 1.05f, 0.55f + 0.4f * profile.oddDrive + harmonicMotion * 0.06f);
                    const float evenW        = juce::jlimit (0.22f, 1.05f, 0.35f + 0.5f * profile.evenDrive - harmonicMotion * 0.05f);
                    const float satNorm      = 1.0f / juce::jmax (0.35f, oddW + evenW);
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

                    x /= static_cast<float> (osFactor);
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

            auto* left  = buf.getWritePointer (0);
            auto* right = buf.getWritePointer (1);
            float previousL = analogPrevInput[0];
            float previousR = analogPrevInput[1];
            const float crosstalkLowCoeff  = juce::jlimit (0.0001f, 0.999f,
                1.0f - std::exp (-juce::MathConstants<float>::twoPi * 80.0f / sr));
            const float crosstalkHighCoeff = juce::jlimit (0.0001f, 0.999f,
                1.0f - std::exp (-juce::MathConstants<float>::twoPi * 10000.0f / sr));
            int delayWrite = crosstalkDelayWriteIndex;

            for (int i = 0; i < buf.getNumSamples(); ++i)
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

                float l = 0.0f, r = 0.0f;
                for (int os = 0; os < osFactor; ++os)
                {
                    const float t       = static_cast<float> (os + 1) / static_cast<float> (osFactor);
                    const float lInterp = previousL + (left[i]  - previousL) * t;
                    const float rInterp = previousR + (right[i] - previousR) * t;
                    l += saturateSmooth (lInterp * satDriveL);
                    r += saturateSmooth (rInterp * satDriveR);
                }
                l /= static_cast<float> (osFactor);
                r /= static_cast<float> (osFactor);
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

        // ── Mix Assist / Focus — verbatim from processMixAssistAndFocus() ───────
        void processMixAssistAndFocus (juce::AudioBuffer<float>& buf,
                                       float mixAssistAmount, float focusAmount)
        {
            mixAssistAmount = juce::jlimit (0.0f, 1.0f, mixAssistAmount);
            focusAmount     = juce::jlimit (0.0f, 1.0f, focusAmount);
            if (mixAssistAmount <= 0.0001f && focusAmount <= 0.0001f) return;

            const int channels = juce::jmin (2, buf.getNumChannels());
            if (channels == 0 || currentSampleRate <= 1000.0) return;

            const float sr = static_cast<float> (currentSampleRate);
            const auto onePoleCoeff = [sr] (float hz)
            {
                const float omega = juce::MathConstants<float>::twoPi * hz / sr;
                return juce::jlimit (0.0001f, 0.999f, 1.0f - std::exp (-omega));
            };
            const float lowCoeff      = onePoleCoeff (120.0f);
            const float presenceCoeff = onePoleCoeff (2200.0f);
            const float harshCoeff    = onePoleCoeff (5000.0f);
            const float harshEnvCoeff = juce::jlimit (0.0005f, 0.2f,
                                                      1.0f - std::exp (-1.0f / (sr * 0.05f)));

            if (channels == 1)
            {
                auto* mono = buf.getWritePointer (0);
                for (int i = 0; i < buf.getNumSamples(); ++i)
                {
                    float x = mono[i];
                    auto& lowState  = mixAssistLowState[0];
                    auto& presState = mixAssistPresenceLpState[0];
                    auto& harshLp   = mixAssistHarshLpState[0];
                    auto& harshEnv  = mixAssistHarshEnvState[0];

                    lowState  += lowCoeff      * (x - lowState);
                    presState += presenceCoeff * (x - presState);
                    harshLp   += harshCoeff    * (x - harshLp);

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

            auto* left  = buf.getWritePointer (0);
            auto* right = buf.getWritePointer (1);
            for (int i = 0; i < buf.getNumSamples(); ++i)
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

        // ── Main process — verbatim signal chain from processBlock() ──────────
        void process (juce::AudioBuffer<float>& buf, const NovaConsoleParameters& p,
                      const juce::AudioBuffer<float>* sidechain = nullptr)
        {
            if (buf.getNumSamples() == 0) return;

            const auto reqMode = static_cast<ConsoleMode> (juce::jlimit (0, 4, p.mode));
            if (reqMode != modeTo)
            {
                modeFrom = modeTo; modeTo = reqMode;
                modeMorph.setCurrentAndTargetValue (0.0f);
                modeMorph.setTargetValue (1.0f);
            }

            const ModeProfile fromP  = profileForMode (modeFrom);
            const ModeProfile toP    = profileForMode (modeTo);
            const float       morph  = modeMorph.skip (buf.getNumSamples());
            const ModeProfile active = blendProfiles (fromP, toP, morph);

            if (!modeMorph.isSmoothing()) modeFrom = modeTo;

            updateCoefficients (p);

            // osFactor
            int osFactor = (p.oversampling == 2 ? 4 : (p.oversampling == 1 ? 2 : 1));
            if (p.quality == 0) osFactor = 1;

            // Input gain + pre-RMS accumulation
            inputSmoothed.setTargetValue (dbToGain (p.inputDb));
            const int channels = juce::jmin (2, buf.getNumChannels());
            float preProcessSqAccum = 0.0f;
            for (int ch = 0; ch < channels; ++ch)
            {
                auto* data = buf.getWritePointer (ch);
                for (int i = 0; i < buf.getNumSamples(); ++i)
                {
                    data[i] *= inputSmoothed.getNextValue();
                    preProcessSqAccum += data[i] * data[i];
                }
            }
            const float preProcessRms = std::sqrt (
                preProcessSqAccum / juce::jmax (1, channels * buf.getNumSamples()));

            if (p.preampOn)  processPreamp (buf, p, active, osFactor);
            if (p.filterOn)  processFilters (buf, p);
            if (p.eqOn)      processEq (buf, active);
            if (p.compOn)    processCompressor (buf, p, active, sidechain);
            else             gainReductionMeter = 0.92f * gainReductionMeter;
            if (p.gateOn)    processGate (buf, p);

            // Compute Mix Assist / Focus amounts (used by Analog Engine and processMixAssistAndFocus)
            const float mixAssistTarget = p.mixAssist / 100.0f;
            const float focusTarget     = p.focusMode ? 1.0f : 0.0f;
            mixAssistAmountSmoothed.setTargetValue (mixAssistTarget);
            focusAmountSmoothed.setTargetValue     (focusTarget);
            const float mixAssistStart = mixAssistAmountSmoothed.getCurrentValue();
            const float focusStart     = focusAmountSmoothed.getCurrentValue();
            const float mixAssistEnd   = mixAssistAmountSmoothed.skip (buf.getNumSamples());
            const float focusEnd       = focusAmountSmoothed.skip (buf.getNumSamples());
            const float mixAssistAmt   = 0.5f * (mixAssistStart + mixAssistEnd);
            const float focusAmt       = 0.5f * (focusStart + focusEnd);

            // Analog Engine (before Mix Assist, matching original processBlock order)
            if (p.analogOn)  processAnalogEngine (buf, p, active, osFactor, mixAssistAmt, focusAmt);

            // Mix Assist / Focus
            processMixAssistAndFocus (buf, mixAssistAmt, focusAmt);

            // modeTrim + clip + output gain + post-RMS accumulation
            const float modeTrim = active.outputTrim;
            outputSmoothed.setTargetValue (dbToGain (p.outputDb));
            float postProcessSqAccum = 0.0f;
            for (int ch = 0; ch < channels; ++ch)
            {
                auto* data = buf.getWritePointer (ch);
                for (int i = 0; i < buf.getNumSamples(); ++i)
                {
                    data[i] = juce::jlimit (-1.35f, 1.35f, data[i] * modeTrim);
                    data[i] *= outputSmoothed.getNextValue();
                    postProcessSqAccum += data[i] * data[i];
                }
            }
            const float postProcessRms = std::sqrt (
                postProcessSqAccum / juce::jmax (1, channels * buf.getNumSamples()));

            // Smart Gain compensation
            applySmartGainCompensation (buf, preProcessRms, postProcessRms, buf.getNumSamples(), p);
        }

        void applySmartGainCompensation (juce::AudioBuffer<float>& buf,
                                          float preProcessRms, float postProcessRms,
                                          int numSamples,
                                          const NovaConsoleParameters& p)
        {
            if (numSamples <= 0 || currentSampleRate <= 1000.0) return;
            const float blockSeconds     = static_cast<float> (numSamples) / static_cast<float> (currentSampleRate);
            const float rmsWindowSeconds = 0.300f;
            const float envCoeff = juce::jlimit (0.0005f, 1.0f,
                                                 1.0f - std::exp (-blockSeconds / rmsWindowSeconds));
            smartGainPreRmsEnv  += envCoeff * (preProcessRms  - smartGainPreRmsEnv);
            smartGainPostRmsEnv += envCoeff * (postProcessRms - smartGainPostRmsEnv);

            float targetCompDb = 0.0f;
            if (p.smartGain)
            {
                const float preDb  = gainToDb (smartGainPreRmsEnv  + 1.0e-7f);
                const float postDb = gainToDb (smartGainPostRmsEnv + 1.0e-7f);
                const float deltaDb = postDb - preDb;
                const float weightedComp    = -deltaDb * 0.68f;
                const float nonlinearWeight = 0.60f + 0.40f * std::tanh (std::abs (deltaDb) / 7.5f);
                targetCompDb = juce::jlimit (-6.0f, 6.0f, weightedComp * nonlinearWeight);
            }
            smartGainCompDbSmoothed.setTargetValue (targetCompDb);
            const int channels = juce::jmin (2, buf.getNumChannels());
            for (int i = 0; i < numSamples; ++i)
            {
                const float gain = dbToGain (smartGainCompDbSmoothed.getNextValue());
                for (int ch = 0; ch < channels; ++ch)
                    buf.getWritePointer (ch)[i] *= gain;
            }
        }
    };

    // ── Scenario runner ───────────────────────────────────────────────────────

    static Result runScenario (const char* name,
                               double sampleRate,
                               int blockSize,
                               int numBlocks,
                               const NovaConsoleParameters& params,
                               juce::AudioBuffer<float>& signal)
    {
        juce::AudioBuffer<float> bufOrig (signal.getNumChannels(), signal.getNumSamples());
        juce::AudioBuffer<float> bufEng  (signal.getNumChannels(), signal.getNumSamples());

        for (int ch = 0; ch < signal.getNumChannels(); ++ch)
        {
            std::memcpy (bufOrig.getWritePointer (ch), signal.getReadPointer (ch),
                         (size_t) signal.getNumSamples() * sizeof (float));
            std::memcpy (bufEng.getWritePointer (ch), signal.getReadPointer (ch),
                         (size_t) signal.getNumSamples() * sizeof (float));
        }

        OriginalState orig;
        orig.prepare (sampleRate, blockSize, params);

        for (int block = 0; block < numBlocks; ++block)
        {
            const int offset = block * blockSize;
            const int nSamps = juce::jmin (blockSize, signal.getNumSamples() - offset);
            if (nSamps <= 0) break;
            juce::AudioBuffer<float> slice (bufOrig.getArrayOfWritePointers(),
                                            bufOrig.getNumChannels(), offset, nSamps);
            orig.process (slice, params);
        }

        NovaConsoleDSP engine;
        juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) blockSize,
                                      (juce::uint32) signal.getNumChannels() };
        engine.prepare (spec, params);
        engine.setParameters (params);

        for (int block = 0; block < numBlocks; ++block)
        {
            const int offset = block * blockSize;
            const int nSamps = juce::jmin (blockSize, signal.getNumSamples() - offset);
            if (nSamps <= 0) break;
            juce::AudioBuffer<float> slice (bufEng.getArrayOfWritePointers(),
                                            bufEng.getNumChannels(), offset, nSamps);
            engine.setParameters (params);
            engine.process (slice);
        }

        Result r;
        r.scenario = name;
        float peakDiff = 0.0f, rmsSq = 0.0f;
        int totalSamples = 0;

        for (int ch = 0; ch < signal.getNumChannels(); ++ch)
        {
            const float* a = bufOrig.getReadPointer (ch);
            const float* b = bufEng.getReadPointer (ch);
            for (int i = 0; i < signal.getNumSamples(); ++i)
            {
                const float d = std::abs (a[i] - b[i]);
                peakDiff = juce::jmax (peakDiff, d);
                rmsSq   += d * d;
            }
            totalSamples += signal.getNumSamples();
        }

        r.peakAbsDiff = peakDiff;
        r.rmsAbsDiff  = totalSamples > 0 ? std::sqrt (rmsSq / (float) totalSamples) : 0.0f;
        r.passed      = (r.peakAbsDiff == 0.0f);
        r.outputHash  = hashBuffer (bufEng);
        return r;
    }

    // Overload: supplies an identical sidechain buffer to both reference and engine paths.
    // Use sidechainMode=2 (External) in params to activate the external detector path.
    static Result runScenarioWithSidechain (const char* name,
                                            double sampleRate,
                                            int blockSize,
                                            int numBlocks,
                                            const NovaConsoleParameters& params,
                                            juce::AudioBuffer<float>& signal,
                                            juce::AudioBuffer<float>& sidechainSignal)
    {
        juce::AudioBuffer<float> bufOrig (signal.getNumChannels(), signal.getNumSamples());
        juce::AudioBuffer<float> bufEng  (signal.getNumChannels(), signal.getNumSamples());
        juce::AudioBuffer<float> scOrig  (sidechainSignal.getNumChannels(), sidechainSignal.getNumSamples());
        juce::AudioBuffer<float> scEng   (sidechainSignal.getNumChannels(), sidechainSignal.getNumSamples());

        for (int ch = 0; ch < signal.getNumChannels(); ++ch)
        {
            std::memcpy (bufOrig.getWritePointer (ch), signal.getReadPointer (ch),
                         (size_t) signal.getNumSamples() * sizeof (float));
            std::memcpy (bufEng.getWritePointer (ch), signal.getReadPointer (ch),
                         (size_t) signal.getNumSamples() * sizeof (float));
        }
        for (int ch = 0; ch < sidechainSignal.getNumChannels(); ++ch)
        {
            std::memcpy (scOrig.getWritePointer (ch), sidechainSignal.getReadPointer (ch),
                         (size_t) sidechainSignal.getNumSamples() * sizeof (float));
            std::memcpy (scEng.getWritePointer (ch), sidechainSignal.getReadPointer (ch),
                         (size_t) sidechainSignal.getNumSamples() * sizeof (float));
        }

        OriginalState orig;
        orig.prepare (sampleRate, blockSize, params);

        for (int block = 0; block < numBlocks; ++block)
        {
            const int offset = block * blockSize;
            const int nSamps = juce::jmin (blockSize, signal.getNumSamples() - offset);
            if (nSamps <= 0) break;
            juce::AudioBuffer<float> sliceMain (bufOrig.getArrayOfWritePointers(),
                                                bufOrig.getNumChannels(), offset, nSamps);
            juce::AudioBuffer<float> sliceSC   (scOrig.getArrayOfWritePointers(),
                                                scOrig.getNumChannels(), offset, nSamps);
            orig.process (sliceMain, params, &sliceSC);
        }

        NovaConsoleDSP engine;
        juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) blockSize,
                                      (juce::uint32) signal.getNumChannels() };
        engine.prepare (spec, params);
        engine.setParameters (params);

        for (int block = 0; block < numBlocks; ++block)
        {
            const int offset = block * blockSize;
            const int nSamps = juce::jmin (blockSize, signal.getNumSamples() - offset);
            if (nSamps <= 0) break;
            juce::AudioBuffer<float> sliceMain (bufEng.getArrayOfWritePointers(),
                                                bufEng.getNumChannels(), offset, nSamps);
            juce::AudioBuffer<float> sliceSC   (scEng.getArrayOfWritePointers(),
                                                scEng.getNumChannels(), offset, nSamps);
            engine.setParameters (params);
            engine.process (sliceMain, &sliceSC);
        }

        Result r;
        r.scenario = name;
        float peakDiff = 0.0f, rmsSq = 0.0f;
        int totalSamplesR = 0;

        for (int ch = 0; ch < signal.getNumChannels(); ++ch)
        {
            const float* a = bufOrig.getReadPointer (ch);
            const float* b = bufEng.getReadPointer (ch);
            for (int i = 0; i < signal.getNumSamples(); ++i)
            {
                const float d = std::abs (a[i] - b[i]);
                peakDiff  = juce::jmax (peakDiff, d);
                rmsSq    += d * d;
            }
            totalSamplesR += signal.getNumSamples();
        }

        r.peakAbsDiff = peakDiff;
        r.rmsAbsDiff  = totalSamplesR > 0 ? std::sqrt (rmsSq / (float) totalSamplesR) : 0.0f;
        r.passed      = (r.peakAbsDiff == 0.0f);
        r.outputHash  = hashBuffer (bufEng);
        return r;
    }

    // ── Signal generators ─────────────────────────────────────────────────────

    static juce::AudioBuffer<float> makeSilence (int channels, int numSamples)
    {
        juce::AudioBuffer<float> buf (channels, numSamples);
        buf.clear();
        return buf;
    }

    static juce::AudioBuffer<float> makeImpulse (int channels, int numSamples)
    {
        juce::AudioBuffer<float> buf (channels, numSamples);
        buf.clear();
        for (int ch = 0; ch < channels; ++ch)
            buf.getWritePointer (ch)[0] = 1.0f;
        return buf;
    }

    static juce::AudioBuffer<float> makeSine (int channels, int numSamples,
                                              double sampleRate, double freqHz,
                                              float amplitude = 0.5f)
    {
        juce::AudioBuffer<float> buf (channels, numSamples);
        for (int ch = 0; ch < channels; ++ch)
        {
            auto* data = buf.getWritePointer (ch);
            for (int i = 0; i < numSamples; ++i)
                data[i] = amplitude * std::sin (juce::MathConstants<double>::twoPi * freqHz * i / sampleRate);
        }
        return buf;
    }

    static juce::AudioBuffer<float> makeNoise (int channels, int numSamples, float amplitude = 0.5f)
    {
        juce::AudioBuffer<float> buf (channels, numSamples);
        uint32_t state = 0xDEADBEEFu;
        for (int ch = 0; ch < channels; ++ch)
        {
            auto* data = buf.getWritePointer (ch);
            for (int i = 0; i < numSamples; ++i)
            {
                state ^= state << 13; state ^= state >> 17; state ^= state << 5;
                data[i] = amplitude * (static_cast<float> (state & 0xFFFFu) / 32767.5f - 1.0f);
            }
        }
        return buf;
    }

    // ── Full scenario matrix ──────────────────────────────────────────────────

    // runAllResults() — non-asserting: runs all 125 scenarios, returns results.
    // runAll()        — asserting wrapper: calls runAllResults(), asserts on any failure.
    static std::vector<NovaDSPTestResult> runAllResults()
    {
        std::vector<NovaDSPTestResult> out;
        const int totalSamples = 4096;

        auto check = [&] (Result r) -> Result
        {
            NovaDSPTestResult res;
            res.suite       = "NovaConsole";
            res.scenario    = r.scenario;
            res.passed      = r.passed;
            res.peakAbsDiff = r.peakAbsDiff;
            res.rmsAbsDiff  = r.rmsAbsDiff;
            res.outputHash  = r.outputHash;
            out.push_back (res);
            return r;
        };

        // ════════════════════════════════════════════════════════════════════
        // Phase 4B scenarios (30): verified to still pass with full chain.
        // All use default preampOn=true; eqOn/filterOn per scenario.
        // ════════════════════════════════════════════════════════════════════

        // ── 1. Passthrough — both stages off, preamp on default ───────────────
        {
            NovaConsoleParameters p;
            p.filterOn = false; p.eqOn = false;
            auto sig = makeSine (2, totalSamples, 44100.0, 1000.0);
            check (runScenario ("passthrough-stereo-both-off", 44100.0, 512, 8, p, sig));
        }

        // ── 2. Silence → filters on at default ───────────────────────────────
        {
            NovaConsoleParameters p;
            p.filterOn = true; p.eqOn = false;
            auto sig = makeSilence (2, totalSamples);
            check (runScenario ("filter-silence-default", 44100.0, 512, 8, p, sig));
        }

        // ── 3. Sine 1 kHz → filter at factory defaults ────────────────────────
        {
            NovaConsoleParameters p;
            p.filterOn = true; p.eqOn = false;
            auto sig = makeSine (2, totalSamples, 44100.0, 1000.0);
            check (runScenario ("filter-default-1khz", 44100.0, 512, 8, p, sig));
        }

        // ── 4–6. HPF 500 Hz, sine 100 Hz — all three slopes ──────────────────
        for (int slope = 0; slope < 3; ++slope)
        {
            const char* names[] = { "hpf-500hz-slope12-100hz",
                                    "hpf-500hz-slope24-100hz",
                                    "hpf-500hz-slope48-100hz" };
            NovaConsoleParameters p;
            p.filterOn = true; p.eqOn = false;
            p.hpfHz = 500.0f; p.hpfSlope = slope;
            auto sig = makeSine (2, totalSamples, 44100.0, 100.0);
            check (runScenario (names[slope], 44100.0, 512, 8, p, sig));
        }

        // ── 7–8. LPF 2 kHz, sine 5 kHz — slopes 12 and 48 ───────────────────
        {
            NovaConsoleParameters p; p.filterOn = true; p.eqOn = false;
            p.lpfHz = 2000.0f; p.lpfSlope = 0;
            auto sig = makeSine (2, totalSamples, 44100.0, 5000.0);
            check (runScenario ("lpf-2khz-slope12-5khz", 44100.0, 512, 8, p, sig));
        }
        {
            NovaConsoleParameters p; p.filterOn = true; p.eqOn = false;
            p.lpfHz = 2000.0f; p.lpfSlope = 2;
            auto sig = makeSine (2, totalSamples, 44100.0, 5000.0);
            check (runScenario ("lpf-2khz-slope48-5khz", 44100.0, 512, 8, p, sig));
        }

        // ── 9. EQ only — silence in ───────────────────────────────────────────
        {
            NovaConsoleParameters p; p.filterOn = false; p.eqOn = true;
            auto sig = makeSilence (2, totalSamples);
            check (runScenario ("eq-silence", 44100.0, 512, 8, p, sig));
        }

        // ── 10–11. EQ low shelf boost / cut ──────────────────────────────────
        {
            NovaConsoleParameters p; p.filterOn = false; p.eqOn = true;
            p.lowDb = 6.0f;
            auto sig = makeSine (2, totalSamples, 44100.0, 90.0);
            check (runScenario ("eq-low-shelf-boost6", 44100.0, 512, 8, p, sig));
        }
        {
            NovaConsoleParameters p; p.filterOn = false; p.eqOn = true;
            p.lowDb = -6.0f;
            auto sig = makeSine (2, totalSamples, 44100.0, 90.0);
            check (runScenario ("eq-low-shelf-cut6", 44100.0, 512, 8, p, sig));
        }

        // ── 12. EQ high shelf boost ───────────────────────────────────────────
        {
            NovaConsoleParameters p; p.filterOn = false; p.eqOn = true;
            p.highDb = 6.0f;
            auto sig = makeSine (2, totalSamples, 44100.0, 10000.0);
            check (runScenario ("eq-high-shelf-boost6", 44100.0, 512, 8, p, sig));
        }

        // ── 13. EQ air shelf boost ────────────────────────────────────────────
        {
            NovaConsoleParameters p; p.filterOn = false; p.eqOn = true;
            p.airDb = 6.0f;
            auto sig = makeSine (2, totalSamples, 44100.0, 14500.0);
            check (runScenario ("eq-air-shelf-boost6", 44100.0, 512, 8, p, sig));
        }

        // ── 14. EQ all bands at maximum ───────────────────────────────────────
        {
            NovaConsoleParameters p; p.filterOn = false; p.eqOn = true;
            p.lowDb=12.0f; p.lowMidDb=12.0f; p.highMidDb=12.0f; p.highDb=12.0f; p.airDb=8.0f;
            auto sig = makeNoise (2, totalSamples);
            check (runScenario ("eq-all-bands-max", 44100.0, 512, 8, p, sig));
        }

        // ── 15. EQ all bands at minimum ───────────────────────────────────────
        {
            NovaConsoleParameters p; p.filterOn = false; p.eqOn = true;
            p.lowDb=-12.0f; p.lowMidDb=-12.0f; p.highMidDb=-12.0f; p.highDb=-12.0f; p.airDb=-8.0f;
            auto sig = makeNoise (2, totalSamples);
            check (runScenario ("eq-all-bands-min", 44100.0, 512, 8, p, sig));
        }

        // ── 16. Low band bell mode ────────────────────────────────────────────
        {
            NovaConsoleParameters p; p.filterOn = false; p.eqOn = true;
            p.lowDb = 6.0f; p.lowMode = 1;
            auto sig = makeSine (2, totalSamples, 44100.0, 90.0);
            check (runScenario ("eq-low-bell-boost6", 44100.0, 512, 8, p, sig));
        }

        // ── 17. High band bell mode ───────────────────────────────────────────
        {
            NovaConsoleParameters p; p.filterOn = false; p.eqOn = true;
            p.highDb = 6.0f; p.highMode = 1;
            auto sig = makeSine (2, totalSamples, 44100.0, 7600.0);
            check (runScenario ("eq-high-bell-boost6", 44100.0, 512, 8, p, sig));
        }

        // ── 18. Air band bell mode ────────────────────────────────────────────
        {
            NovaConsoleParameters p; p.filterOn = false; p.eqOn = true;
            p.airDb = 6.0f; p.airMode = 1;
            auto sig = makeSine (2, totalSamples, 44100.0, 14500.0);
            check (runScenario ("eq-air-bell-boost6", 44100.0, 512, 8, p, sig));
        }

        // ── 19–23. Mode-specific EQ — each of the five modes ─────────────────
        {
            const char* modeNames[] = { "mode-clean", "mode-british", "mode-tubetape",
                                        "mode-gold",  "mode-modern" };
            for (int m = 0; m < 5; ++m)
            {
                NovaConsoleParameters p; p.filterOn = false; p.eqOn = true;
                p.mode = m;
                p.lowDb = 3.0f; p.highDb = 3.0f;
                auto sig = makeNoise (2, totalSamples);
                check (runScenario (modeNames[m], 44100.0, 512, 8, p, sig));
            }
        }

        // ── 24. Mode switch mid-stream (morph blend) ──────────────────────────
        {
            NovaConsoleParameters pA; pA.filterOn = false; pA.eqOn = true; pA.mode = 1;
            NovaConsoleParameters pB = pA; pB.mode = 3;

            juce::AudioBuffer<float> sigA = makeNoise (2, totalSamples);
            juce::AudioBuffer<float> sigB (2, totalSamples);
            for (int ch = 0; ch < 2; ++ch)
                std::memcpy (sigB.getWritePointer (ch), sigA.getReadPointer (ch),
                             (size_t) totalSamples * sizeof (float));

            OriginalState orig; orig.prepare (44100.0, 512, pA);
            for (int block = 0; block < 4; ++block)
            {
                juce::AudioBuffer<float> sl (sigA.getArrayOfWritePointers(), 2, block*512, 512);
                orig.process (sl, pA);
            }
            for (int block = 4; block < 8; ++block)
            {
                juce::AudioBuffer<float> sl (sigA.getArrayOfWritePointers(), 2, block*512, 512);
                orig.process (sl, pB);
            }

            NovaConsoleDSP eng;
            juce::dsp::ProcessSpec spec { 44100.0, 512, 2 };
            eng.prepare (spec, pA);
            for (int block = 0; block < 4; ++block)
            {
                eng.setParameters (pA);
                juce::AudioBuffer<float> sl (sigB.getArrayOfWritePointers(), 2, block*512, 512);
                eng.process (sl);
            }
            for (int block = 4; block < 8; ++block)
            {
                eng.setParameters (pB);
                juce::AudioBuffer<float> sl (sigB.getArrayOfWritePointers(), 2, block*512, 512);
                eng.process (sl);
            }

            Result r; r.scenario = "mode-switch-british-to-gold";
            float peak = 0.0f, rmsSq = 0.0f;
            for (int ch = 0; ch < 2; ++ch)
            {
                const float* a = sigA.getReadPointer (ch);
                const float* b = sigB.getReadPointer (ch);
                for (int i = 0; i < totalSamples; ++i)
                {
                    const float d = std::abs (a[i] - b[i]);
                    peak = juce::jmax (peak, d); rmsSq += d * d;
                }
            }
            r.peakAbsDiff = peak;
            r.rmsAbsDiff  = std::sqrt (rmsSq / (float)(totalSamples * 2));
            r.passed      = (r.peakAbsDiff == 0.0f);
            r.outputHash  = hashBuffer (sigB);
            check (r);
        }

        // ── 25. Filter + EQ together — full chain ─────────────────────────────
        {
            NovaConsoleParameters p; p.filterOn = true; p.eqOn = true;
            p.hpfHz = 80.0f; p.hpfSlope = 1;
            p.lowDb = 3.0f; p.highMidDb = -2.0f; p.airDb = 4.0f;
            auto sig = makeNoise (2, totalSamples);
            check (runScenario ("filter-eq-full-chain", 44100.0, 512, 8, p, sig));
        }

        // ── 26. Different block sizes ─────────────────────────────────────────
        {
            NovaConsoleParameters p; p.filterOn = true; p.eqOn = true;
            p.hpfHz = 100.0f; p.lowDb = 2.0f;
            const int blockSizes[] = { 64, 128, 1024, 2048 };
            const char* names[] = { "blocksize-64", "blocksize-128",
                                    "blocksize-1024", "blocksize-2048" };
            for (int bi = 0; bi < 4; ++bi)
            {
                const int bs = blockSizes[bi];
                const int blocks = totalSamples / bs;
                auto sig = makeNoise (2, blocks * bs);
                check (runScenario (names[bi], 44100.0, bs, blocks, p, sig));
            }
        }

        // ── 27–28. Alternative sample rates ───────────────────────────────────
        {
            NovaConsoleParameters p; p.filterOn = true; p.eqOn = true;
            p.hpfHz = 80.0f; p.highDb = 3.0f;
            for (double sr : { 48000.0, 96000.0 })
            {
                auto sig = makeNoise (2, totalSamples);
                check (runScenario (sr == 48000.0 ? "sr-48000" : "sr-96000",
                                    sr, 512, 8, p, sig));
            }
        }

        // ── 29. Mono buffer ───────────────────────────────────────────────────
        {
            NovaConsoleParameters p; p.filterOn = true; p.eqOn = true;
            p.hpfHz = 80.0f; p.lowDb = 2.0f;
            auto sig = makeNoise (1, totalSamples);
            check (runScenario ("mono-filter-eq", 44100.0, 512, 8, p, sig));
        }

        // ── 30. Impulse — EQ only ─────────────────────────────────────────────
        {
            NovaConsoleParameters p; p.filterOn = false; p.eqOn = true;
            p.lowDb = 6.0f; p.highDb = -3.0f; p.airDb = 4.0f;
            auto sig = makeImpulse (2, totalSamples);
            check (runScenario ("impulse-eq", 44100.0, 512, 8, p, sig));
        }

        // ════════════════════════════════════════════════════════════════════
        // Phase 4C scenarios (50): Preamp + Gate
        // ════════════════════════════════════════════════════════════════════

        // ── Preamp: basic ─────────────────────────────────────────────────────

        // 31. Preamp only — silence
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            auto sig = makeSilence (2, totalSamples);
            check (runScenario ("preamp-silence", 44100.0, 512, 8, p, sig));
        }

        // 32. Preamp only — impulse, default drive
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            auto sig = makeImpulse (2, totalSamples);
            check (runScenario ("preamp-impulse-default-drive", 44100.0, 512, 8, p, sig));
        }

        // 33. Preamp off — verify passthrough (no saturation)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            auto sig = makeSine (2, totalSamples, 44100.0, 440.0);
            check (runScenario ("preamp-off-passthrough", 44100.0, 512, 8, p, sig));
        }

        // 34. Preamp drive minimum (drive=0)
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            p.drive = 0.0f;
            auto sig = makeSine (2, totalSamples, 44100.0, 440.0, 0.3f);
            check (runScenario ("preamp-drive-min", 44100.0, 512, 8, p, sig));
        }

        // 35. Preamp drive maximum (drive=100)
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            p.drive = 100.0f;
            auto sig = makeSine (2, totalSamples, 44100.0, 440.0, 0.3f);
            check (runScenario ("preamp-drive-max", 44100.0, 512, 8, p, sig));
        }

        // 36. Preamp drive midpoint (drive=50)
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            p.drive = 50.0f;
            auto sig = makeNoise (2, totalSamples, 0.4f);
            check (runScenario ("preamp-drive-50", 44100.0, 512, 8, p, sig));
        }

        // 37. Preamp color=0 (darkest)
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            p.drive = 40.0f; p.color = 0.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("preamp-color-min", 44100.0, 512, 8, p, sig));
        }

        // 38. Preamp color=100 (brightest)
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            p.drive = 40.0f; p.color = 100.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("preamp-color-max", 44100.0, 512, 8, p, sig));
        }

        // 39. Preamp trim +6 dB
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            p.trimDb = 6.0f;
            auto sig = makeSine (2, totalSamples, 44100.0, 440.0, 0.2f);
            check (runScenario ("preamp-trim-plus6", 44100.0, 512, 8, p, sig));
        }

        // 40. Preamp trim -6 dB
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            p.trimDb = -6.0f;
            auto sig = makeSine (2, totalSamples, 44100.0, 440.0, 0.2f);
            check (runScenario ("preamp-trim-minus6", 44100.0, 512, 8, p, sig));
        }

        // 41. Preamp oversampling x2
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            p.oversampling = 1; p.quality = 1;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("preamp-os-x2", 44100.0, 512, 8, p, sig));
        }

        // 42. Preamp oversampling x4
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            p.oversampling = 2; p.quality = 1;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("preamp-os-x4", 44100.0, 512, 8, p, sig));
        }

        // 43. Preamp quality=0 forces osFactor=1
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            p.oversampling = 2; p.quality = 0; // even with os=2, quality=0 resets to 1x
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("preamp-quality0-forces-os1", 44100.0, 512, 8, p, sig));
        }

        // 44–48. Preamp mode interaction — each of the five modes
        {
            const char* modeNames[] = {
                "preamp-mode-clean", "preamp-mode-british", "preamp-mode-tubetape",
                "preamp-mode-gold",  "preamp-mode-modern"
            };
            for (int m = 0; m < 5; ++m)
            {
                NovaConsoleParameters p;
                p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
                p.mode = m; p.drive = 55.0f;
                auto sig = makeNoise (2, totalSamples, 0.3f);
                check (runScenario (modeNames[m], 44100.0, 512, 8, p, sig));
            }
        }

        // 49. Preamp + Filter chain
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = true; p.eqOn = false; p.gateOn = false;
            p.drive = 45.0f; p.hpfHz = 80.0f; p.hpfSlope = 1;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("preamp-filter-chain", 44100.0, 512, 8, p, sig));
        }

        // 50. Preamp + EQ chain
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = true; p.gateOn = false;
            p.drive = 45.0f; p.lowDb = 3.0f; p.highDb = 2.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("preamp-eq-chain", 44100.0, 512, 8, p, sig));
        }

        // 51. Input gain +6 dB
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            p.inputDb = 6.0f;
            auto sig = makeSine (2, totalSamples, 44100.0, 440.0, 0.2f);
            check (runScenario ("input-gain-plus6", 44100.0, 512, 8, p, sig));
        }

        // 52. Output gain -6 dB
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            p.outputDb = -6.0f;
            auto sig = makeSine (2, totalSamples, 44100.0, 440.0, 0.3f);
            check (runScenario ("output-gain-minus6", 44100.0, 512, 8, p, sig));
        }

        // 53. Preamp mono
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            p.drive = 45.0f;
            auto sig = makeNoise (1, totalSamples, 0.3f);
            check (runScenario ("preamp-mono", 44100.0, 512, 8, p, sig));
        }

        // 54. Preamp SR 48000
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            p.drive = 45.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("preamp-sr-48000", 48000.0, 512, 8, p, sig));
        }

        // 55. Preamp SR 96000
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            p.drive = 45.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("preamp-sr-96000", 96000.0, 512, 8, p, sig));
        }

        // ── Gate: basic ───────────────────────────────────────────────────────

        // 56. Gate off — verify no effect
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = false;
            auto sig = makeSine (2, totalSamples, 44100.0, 440.0, 0.3f);
            check (runScenario ("gate-off-passthrough", 44100.0, 512, 8, p, sig));
        }

        // 57. Gate on — silence input (below threshold, gate closes fully)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = true;
            p.gateThreshDb = -30.0f; p.gateRangeDb = -60.0f; p.gateSmooth = false;
            auto sig = makeSilence (2, totalSamples);
            check (runScenario ("gate-silence-below-threshold", 44100.0, 512, 8, p, sig));
        }

        // 58. Gate on — loud sine, well above threshold (gate stays open)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = true;
            p.gateThreshDb = -42.0f; p.gateSmooth = false;
            auto sig = makeSine (2, totalSamples, 44100.0, 440.0, 0.5f);
            check (runScenario ("gate-loud-signal-above-threshold", 44100.0, 512, 8, p, sig));
        }

        // 59. Gate expand mode (gateSmooth=true) — noise input
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = true;
            p.gateSmooth = true; p.gateThreshDb = -30.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("gate-expand-mode-noise", 44100.0, 512, 8, p, sig));
        }

        // 60. Gate hard mode (gateSmooth=false) — noise input
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = true;
            p.gateSmooth = false; p.gateThreshDb = -30.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("gate-hard-mode-noise", 44100.0, 512, 8, p, sig));
        }

        // 61. Gate attack fast (1 ms)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = true;
            p.gateThreshDb = -30.0f; p.gateAttackMs = 1.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("gate-attack-fast-1ms", 44100.0, 512, 8, p, sig));
        }

        // 62. Gate attack slow (100 ms)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = true;
            p.gateThreshDb = -30.0f; p.gateAttackMs = 100.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("gate-attack-slow-100ms", 44100.0, 512, 8, p, sig));
        }

        // 63. Gate release fast (10 ms)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = true;
            p.gateThreshDb = -30.0f; p.gateReleaseMs = 10.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("gate-release-fast-10ms", 44100.0, 512, 8, p, sig));
        }

        // 64. Gate release slow (500 ms)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = true;
            p.gateThreshDb = -30.0f; p.gateReleaseMs = 500.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("gate-release-slow-500ms", 44100.0, 512, 8, p, sig));
        }

        // 65. Gate hold long (200 ms)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = true;
            p.gateThreshDb = -30.0f; p.gateHoldMs = 200.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("gate-hold-200ms", 44100.0, 512, 8, p, sig));
        }

        // 66. Gate range -6 dB (shallow)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = true;
            p.gateThreshDb = -30.0f; p.gateRangeDb = -6.0f; p.gateSmooth = false;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("gate-range-minus6db", 44100.0, 512, 8, p, sig));
        }

        // 67. Gate range -60 dB (deep)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = true;
            p.gateThreshDb = -30.0f; p.gateRangeDb = -60.0f; p.gateSmooth = false;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("gate-range-minus60db", 44100.0, 512, 8, p, sig));
        }

        // 68–72. Gate per-mode behavior
        {
            const char* modeNames[] = {
                "gate-mode-clean", "gate-mode-british", "gate-mode-tubetape",
                "gate-mode-gold",  "gate-mode-modern"
            };
            for (int m = 0; m < 5; ++m)
            {
                NovaConsoleParameters p;
                p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = true;
                p.mode = m; p.gateThreshDb = -30.0f; p.gateSmooth = true;
                auto sig = makeNoise (2, totalSamples, 0.3f);
                check (runScenario (modeNames[m], 44100.0, 512, 8, p, sig));
            }
        }

        // 73. Gate mono
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = true;
            p.gateThreshDb = -30.0f; p.gateSmooth = true;
            auto sig = makeNoise (1, totalSamples, 0.3f);
            check (runScenario ("gate-mono", 44100.0, 512, 8, p, sig));
        }

        // 74. Gate SR 48000
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = true;
            p.gateThreshDb = -30.0f; p.gateSmooth = true;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("gate-sr-48000", 48000.0, 512, 8, p, sig));
        }

        // 75. Gate SR 96000
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = true;
            p.gateThreshDb = -30.0f; p.gateSmooth = true;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("gate-sr-96000", 96000.0, 512, 8, p, sig));
        }

        // 76. Gate block size 64
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = true;
            p.gateThreshDb = -30.0f; p.gateSmooth = true;
            auto sig = makeNoise (2, 4096, 0.3f);
            check (runScenario ("gate-blocksize-64", 44100.0, 64, 64, p, sig));
        }

        // 77. Gate block size 2048
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false; p.gateOn = true;
            p.gateThreshDb = -30.0f; p.gateSmooth = true;
            auto sig = makeNoise (2, 4096, 0.3f);
            check (runScenario ("gate-blocksize-2048", 44100.0, 2048, 2, p, sig));
        }

        // 78. Gate + Filter chain (detector uses filter params)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = true; p.eqOn = false; p.gateOn = true;
            p.hpfHz = 100.0f; p.hpfSlope = 1; p.gateThreshDb = -30.0f; p.gateSmooth = false;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("gate-filter-chain", 44100.0, 512, 8, p, sig));
        }

        // ── Full chain: all stages together ───────────────────────────────────

        // 79. Full chain: Preamp + Filter + EQ + Gate, stereo, British mode
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = true; p.eqOn = true; p.gateOn = true;
            p.mode = 1; // british
            p.drive = 45.0f; p.color = 60.0f;
            p.hpfHz = 80.0f; p.hpfSlope = 1;
            p.lowDb = 2.0f; p.highDb = 2.0f;
            p.gateThreshDb = -40.0f; p.gateSmooth = true;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("full-chain-british-stereo", 44100.0, 512, 8, p, sig));
        }

        // 80. Full chain: all stages, tube tape mode, SR 48000
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = true; p.eqOn = true; p.gateOn = true;
            p.mode = 2; // tubeTape
            p.drive = 55.0f; p.oversampling = 1; p.quality = 1;
            p.hpfHz = 60.0f; p.lowDb = 3.0f; p.airDb = 2.0f;
            p.gateThreshDb = -35.0f; p.gateRangeDb = -24.0f; p.gateSmooth = false;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("full-chain-tubetape-48k", 48000.0, 512, 8, p, sig));
        }

        // ════════════════════════════════════════════════════════════════════
        // Phase 4D scenarios: Compressor
        // ════════════════════════════════════════════════════════════════════

        // ── Compressor: basic ─────────────────────────────────────────────────

        // 81. Comp off — no effect on output
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            auto sig = makeSine (2, totalSamples, 44100.0, 440.0, 0.3f);
            check (runScenario ("comp-off-passthrough", 44100.0, 512, 8, p, sig));
        }

        // 82. Comp on — silence (no gain reduction)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            auto sig = makeSilence (2, totalSamples);
            check (runScenario ("comp-silence", 44100.0, 512, 8, p, sig));
        }

        // 83. Comp on — impulse
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            auto sig = makeImpulse (2, totalSamples);
            check (runScenario ("comp-impulse-default", 44100.0, 512, 8, p, sig));
        }

        // 84. Comp on — sine, loud (strong compression)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.compRatio = 8.0f;
            auto sig = makeSine (2, totalSamples, 44100.0, 440.0, 0.5f);
            check (runScenario ("comp-sine-loud-high-ratio", 44100.0, 512, 8, p, sig));
        }

        // 85. Comp threshold APVTS minimum (-40 dB)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -40.0f;   // APVTS min = -40.0f
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-threshold-min", 44100.0, 512, 8, p, sig));
        }

        // 86. Comp threshold default (-16 dB)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            // compThreshDb default = -16.0f (from NovaConsoleParameters)
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-threshold-default", 44100.0, 512, 8, p, sig));
        }

        // 87. Comp threshold max (0 dB — above peak, no GR)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = 0.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-threshold-max", 44100.0, 512, 8, p, sig));
        }

        // 88. Comp ratio minimum (1:1)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.compRatio = 1.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-ratio-min-1to1", 44100.0, 512, 8, p, sig));
        }

        // 89. Comp ratio default (4:1)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f;
            // compRatio default = 4.0f
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-ratio-default-4to1", 44100.0, 512, 8, p, sig));
        }

        // 90. Comp ratio APVTS maximum (10:1)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.compRatio = 10.0f;  // APVTS max = 10.0f
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-ratio-max-10to1", 44100.0, 512, 8, p, sig));
        }

        // 91. Comp attack APVTS minimum (0.5 ms)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.compAttackMs = 0.5f;  // APVTS min = 0.5f
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-attack-min-0.5ms", 44100.0, 512, 8, p, sig));
        }

        // 92. Comp attack default (15 ms)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f;
            // compAttackMs default = 15.0f
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-attack-default-15ms", 44100.0, 512, 8, p, sig));
        }

        // 93. Comp attack APVTS maximum (60 ms)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.compAttackMs = 60.0f;  // APVTS max = 60.0f
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-attack-max-60ms", 44100.0, 512, 8, p, sig));
        }

        // 94. Comp release minimum (20 ms)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.compReleaseMs = 20.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-release-min-20ms", 44100.0, 512, 8, p, sig));
        }

        // 95. Comp release default (180 ms)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f;
            // compReleaseMs default = 180.0f
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-release-default-180ms", 44100.0, 512, 8, p, sig));
        }

        // 96. Comp release APVTS maximum (500 ms)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.compReleaseMs = 500.0f;  // APVTS max = 500.0f
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-release-max-500ms", 44100.0, 512, 8, p, sig));
        }

        // 97. Comp punch minimum (0)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.compPunch = 0.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-punch-min", 44100.0, 512, 8, p, sig));
        }

        // 98. Comp punch default (35)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f;
            // compPunch default = 35.0f
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-punch-default-35", 44100.0, 512, 8, p, sig));
        }

        // 99. Comp punch maximum (100)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.compPunch = 100.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-punch-max-100", 44100.0, 512, 8, p, sig));
        }

        // 100. Comp makeup APVTS minimum (0 dB — unity, no makeup applied)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.compMakeupDb = 0.0f;  // APVTS min = 0.0f
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-makeup-min-0db", 44100.0, 512, 8, p, sig));
        }

        // 101. Comp makeup APVTS maximum (+24 dB)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.compMakeupDb = 24.0f;  // APVTS max = 24.0f
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-makeup-max-24db", 44100.0, 512, 8, p, sig));
        }

        // 102. Parallel compression — mix 50%
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.compRatio = 8.0f; p.compMix = 50.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-parallel-mix-50pct", 44100.0, 512, 8, p, sig));
        }

        // 103. Parallel compression — mix 0% (dry only)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.compRatio = 8.0f; p.compMix = 0.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-parallel-mix-0pct", 44100.0, 512, 8, p, sig));
        }

        // 104. Sidechain off (sidechainMode=0) — detector reads driven signal directly
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.sidechainMode = 0;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-sidechain-off", 44100.0, 512, 8, p, sig));
        }

        // 105. Sidechain internal (sidechainMode=1, no external buffer)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.sidechainMode = 1;
            p.hpfHz = 100.0f; p.hpfSlope = 1;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-sidechain-internal", 44100.0, 512, 8, p, sig));
        }

        // 106. Quality eco (tightness 0.92)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.quality = 0;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-quality-eco", 44100.0, 512, 8, p, sig));
        }

        // 107. Quality master (tightness 1.03)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.quality = 2;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-quality-master", 44100.0, 512, 8, p, sig));
        }

        // 108–112. Per-mode compressor (mode profile affects transientPunch/Retention)
        {
            const char* modeNames[] = {
                "comp-mode-clean", "comp-mode-british", "comp-mode-tubetape",
                "comp-mode-gold",  "comp-mode-modern"
            };
            for (int m = 0; m < 5; ++m)
            {
                NovaConsoleParameters p;
                p.preampOn = false; p.filterOn = false; p.eqOn = false;
                p.compOn = true; p.gateOn = false;
                p.mode = m; p.compThreshDb = -20.0f; p.compRatio = 4.0f;
                auto sig = makeNoise (2, totalSamples, 0.3f);
                check (runScenario (modeNames[m], 44100.0, 512, 8, p, sig));
            }
        }

        // 113. Comp mono
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f;
            auto sig = makeNoise (1, totalSamples, 0.3f);
            check (runScenario ("comp-mono", 44100.0, 512, 8, p, sig));
        }

        // 114. Comp SR 48000
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-sr-48000", 48000.0, 512, 8, p, sig));
        }

        // 115. Comp SR 96000
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-sr-96000", 96000.0, 512, 8, p, sig));
        }

        // 116. Comp block size 64
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f;
            auto sig = makeNoise (2, 4096, 0.3f);
            check (runScenario ("comp-blocksize-64", 44100.0, 64, 64, p, sig));
        }

        // 117. Comp block size 2048
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f;
            auto sig = makeNoise (2, 4096, 0.3f);
            check (runScenario ("comp-blocksize-2048", 44100.0, 2048, 2, p, sig));
        }

        // ── Compressor + stage interactions ──────────────────────────────────

        // 118. Filter + Comp: detector uses HPF-filtered signal (sidechainMode=1)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = true; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.hpfHz = 100.0f; p.hpfSlope = 1;
            p.compThreshDb = -20.0f; p.sidechainMode = 1;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-filter-sidechain-chain", 44100.0, 512, 8, p, sig));
        }

        // 119. EQ + Comp: EQ before compression
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = true;
            p.compOn = true; p.gateOn = false;
            p.lowDb = 4.0f; p.compThreshDb = -20.0f; p.compRatio = 4.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-eq-chain", 44100.0, 512, 8, p, sig));
        }

        // 120. Gate + Comp: both active
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = true;
            p.compThreshDb = -20.0f; p.gateThreshDb = -40.0f; p.gateSmooth = true;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("comp-gate-both-active", 44100.0, 512, 8, p, sig));
        }

        // 121. Full chain Phase 4D: all stages active
        {
            NovaConsoleParameters p;
            p.preampOn = true; p.filterOn = true; p.eqOn = true;
            p.compOn = true; p.gateOn = true;
            p.mode = 1; // british
            p.drive = 40.0f;
            p.hpfHz = 80.0f; p.hpfSlope = 1;
            p.lowDb = 2.0f; p.highDb = 1.5f;
            p.compThreshDb = -18.0f; p.compRatio = 4.0f; p.compMakeupDb = 3.0f;
            p.gateThreshDb = -45.0f; p.gateSmooth = true;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("full-chain-4D-british-all-stages", 44100.0, 512, 8, p, sig));
        }

        // ════════════════════════════════════════════════════════════════════
        // Phase 4D — External sidechain scenarios (122–125)
        // Uses runScenarioWithSidechain: identical sidechain buffer supplied to
        // both reference (OriginalState) and engine (NovaConsoleDSP) paths.
        // sidechainMode=2 activates the External detector path in both.
        // ════════════════════════════════════════════════════════════════════

        // 122. External sidechain — stereo main, stereo sidechain (different signals)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.sidechainMode = 2;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            // Sidechain is a sine at 1 kHz — deliberately different from main noise
            auto sc  = makeSine  (2, totalSamples, 44100.0, 1000.0, 0.6f);
            check (runScenarioWithSidechain ("comp-ext-sidechain-stereo-different",
                                             44100.0, 512, 8, p, sig, sc));
        }

        // 123. External sidechain — nullptr fallback (sidechainMode=2 but no buffer)
        //      Engine must fall back to driven signal, matching reference behavior.
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.sidechainMode = 2;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            // Pass nullptr sidechain — both paths fall back to driven signal
            check (runScenario ("comp-ext-sidechain-nullptr-fallback", 44100.0, 512, 8, p, sig));
        }

        // 124. External sidechain — mono main, mono sidechain
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.sidechainMode = 2;
            auto sig = makeNoise (1, totalSamples, 0.3f);
            auto sc  = makeSine  (1, totalSamples, 44100.0, 500.0, 0.5f);
            check (runScenarioWithSidechain ("comp-ext-sidechain-mono-mono",
                                             44100.0, 512, 8, p, sig, sc));
        }

        // 125. External sidechain — stereo main, stereo sidechain, with internal filter
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -20.0f; p.sidechainMode = 2;
            p.hpfHz = 100.0f; p.hpfSlope = 1;  // HPF applied to detector signal
            auto sig = makeNoise (2, totalSamples, 0.3f);
            auto sc  = makeSine  (2, totalSamples, 44100.0, 440.0, 0.5f);
            check (runScenarioWithSidechain ("comp-ext-sidechain-stereo-with-hpf",
                                             44100.0, 512, 8, p, sig, sc));
        }

        // ════════════════════════════════════════════════════════════════════
        // Phase 4E — Mix Assist / Focus (126–148)
        // Parameters: mix_assist 0..100 (default 50), focus_mode bool (default false)
        // Both stages are always active in the chain — they interact with all
        // previous stages, so scenarios isolate Mix Assist/Focus by disabling others.
        // ════════════════════════════════════════════════════════════════════

        // 126. Mix Assist off (amount=0) — should pass through unmodified
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 0.0f; p.focusMode = false;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("mix-assist-zero-passthrough", 44100.0, 512, 8, p, sig));
        }

        // 127. Mix Assist default (50%) — stereo noise
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 50.0f; p.focusMode = false;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("mix-assist-default-50pct", 44100.0, 512, 8, p, sig));
        }

        // 128. Mix Assist max (100%) — stereo noise
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 100.0f; p.focusMode = false;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("mix-assist-max-100pct", 44100.0, 512, 8, p, sig));
        }

        // 129. Focus Mode on, Mix Assist off
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 0.0f; p.focusMode = true;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("focus-on-mix-assist-zero", 44100.0, 512, 8, p, sig));
        }

        // 130. Focus Mode on, Mix Assist 50%
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 50.0f; p.focusMode = true;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("focus-on-mix-assist-50pct", 44100.0, 512, 8, p, sig));
        }

        // 131. Focus Mode on, Mix Assist max
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 100.0f; p.focusMode = true;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("focus-on-mix-assist-max", 44100.0, 512, 8, p, sig));
        }

        // 132. Mix Assist with loud low-frequency content (triggers lowExcess path)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 75.0f; p.focusMode = false;
            // 60 Hz sine at high amplitude to activate low excess branch
            auto sig = makeSine (2, totalSamples, 44100.0, 60.0, 0.6f);
            check (runScenario ("mix-assist-low-freq-excess", 44100.0, 512, 8, p, sig));
        }

        // 133. Mix Assist with harsh high-frequency content (triggers harshExcess path)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 75.0f; p.focusMode = false;
            // 4 kHz sine to activate harsh band detection
            auto sig = makeSine (2, totalSamples, 44100.0, 4000.0, 0.6f);
            check (runScenario ("mix-assist-harsh-freq-excess", 44100.0, 512, 8, p, sig));
        }

        // 134. Focus Mode on — low-frequency content (activates lowTighten mid path)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 50.0f; p.focusMode = true;
            auto sig = makeSine (2, totalSamples, 44100.0, 80.0, 0.6f);
            check (runScenario ("focus-low-freq-mid-tighten", 44100.0, 512, 8, p, sig));
        }

        // 135. Mix Assist mono — single channel
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 50.0f; p.focusMode = false;
            auto sig = makeNoise (1, totalSamples, 0.3f);
            check (runScenario ("mix-assist-mono", 44100.0, 512, 8, p, sig));
        }

        // 136. Focus Mode mono
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 50.0f; p.focusMode = true;
            auto sig = makeNoise (1, totalSamples, 0.3f);
            check (runScenario ("focus-mono", 44100.0, 512, 8, p, sig));
        }

        // 137. Mix Assist at 48 kHz sample rate
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 50.0f; p.focusMode = false;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("mix-assist-sr-48000", 48000.0, 512, 8, p, sig));
        }

        // 138. Mix Assist at 96 kHz sample rate
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 50.0f; p.focusMode = false;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("mix-assist-sr-96000", 96000.0, 512, 8, p, sig));
        }

        // 139. Mix Assist small block size (64)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 50.0f; p.focusMode = false;
            auto sig = makeNoise (2, 64 * 16, 0.3f);
            check (runScenario ("mix-assist-blocksize-64", 44100.0, 64, 16, p, sig));
        }

        // 140. Mix Assist large block size (2048)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 50.0f; p.focusMode = false;
            auto sig = makeNoise (2, 2048 * 2, 0.3f);
            check (runScenario ("mix-assist-blocksize-2048", 44100.0, 2048, 2, p, sig));
        }

        // 141. Mix Assist silence input — should produce silence (both thresholds inactive)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 100.0f; p.focusMode = true;
            juce::AudioBuffer<float> sig (2, totalSamples);
            sig.clear();
            check (runScenario ("mix-assist-silence-input", 44100.0, 512, 8, p, sig));
        }

        // 142. Mix Assist + Compressor chain
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -16.0f; p.compRatio = 4.0f;
            p.mixAssist = 50.0f; p.focusMode = false;
            auto sig = makeNoise (2, totalSamples, 0.4f);
            check (runScenario ("mix-assist-comp-chain", 44100.0, 512, 8, p, sig));
        }

        // 143. Mix Assist + EQ chain
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = true;
            p.compOn = false; p.gateOn = false;
            p.lowDb = 2.0f; p.highMidDb = -1.5f;
            p.mixAssist = 50.0f; p.focusMode = false;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("mix-assist-eq-chain", 44100.0, 512, 8, p, sig));
        }

        // 144. Focus Mode + Gate chain
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = true;
            p.gateThreshDb = -42.0f; p.gateRangeDb = -18.0f;
            p.mixAssist = 0.0f; p.focusMode = true;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("focus-gate-chain", 44100.0, 512, 8, p, sig));
        }

        // 145. Full chain Phase 4E — all stages, British mode
        {
            NovaConsoleParameters p;
            p.mode = 1; // British
            p.preampOn = true; p.filterOn = true; p.eqOn = true;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -16.0f; p.compRatio = 4.0f;
            p.lowDb = 1.5f;
            p.mixAssist = 60.0f; p.focusMode = false;
            auto sig = makeNoise (2, totalSamples, 0.25f);
            check (runScenario ("full-chain-4E-british-all-stages", 44100.0, 512, 8, p, sig));
        }

        // 146. Full chain Phase 4E — Focus on, British mode
        {
            NovaConsoleParameters p;
            p.mode = 1; // British
            p.preampOn = true; p.filterOn = true; p.eqOn = true;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -16.0f; p.compRatio = 4.0f;
            p.mixAssist = 60.0f; p.focusMode = true;
            auto sig = makeNoise (2, totalSamples, 0.25f);
            check (runScenario ("full-chain-4E-british-focus-on", 44100.0, 512, 8, p, sig));
        }

        // 147. Mix Assist mode-sweep (all 5 modes)
        {
            const char* modeNames[] = {
                "mix-assist-mode-clean", "mix-assist-mode-british",
                "mix-assist-mode-tubetape", "mix-assist-mode-gold",
                "mix-assist-mode-modern"
            };
            for (int m = 0; m < 5; ++m)
            {
                NovaConsoleParameters p;
                p.mode = m;
                p.preampOn = false; p.filterOn = false; p.eqOn = false;
                p.compOn = false; p.gateOn = false;
                p.mixAssist = 50.0f; p.focusMode = false;
                auto sig = makeNoise (2, totalSamples, 0.3f);
                check (runScenario (modeNames[m], 44100.0, 512, 8, p, sig));
            }
        }

        // 148. Mix Assist very low amount (just above skip threshold) — must not skip
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 0.5f; p.focusMode = false; // 0.5% → 0.005 as fraction > 0.0001
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("mix-assist-near-threshold", 44100.0, 512, 8, p, sig));
        }

        // ════════════════════════════════════════════════════════════════════
        // Phase 4F — Smart Gain (149–163)
        // smart_gain: bool (default false)
        // Smart Gain measures pre/post RMS over a 300ms window and applies
        // compensation up to ±6 dB. Off by default — test both states.
        // ════════════════════════════════════════════════════════════════════

        // 149. Smart Gain off — no compensation applied
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.smartGain = false;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("smart-gain-off", 44100.0, 512, 8, p, sig));
        }

        // 150. Smart Gain on — stereo noise (measures RMS delta, applies compensation)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.smartGain = true;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("smart-gain-on-noise", 44100.0, 512, 8, p, sig));
        }

        // 151. Smart Gain on + Compressor (creates RMS delta that Smart Gain compensates)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -16.0f; p.compRatio = 4.0f; p.compMakeupDb = 0.0f;
            p.smartGain = true;
            auto sig = makeNoise (2, totalSamples, 0.4f);
            check (runScenario ("smart-gain-on-with-comp", 44100.0, 512, 8, p, sig));
        }

        // 152. Smart Gain on + EQ boosting (post-RMS higher → Smart Gain attenuates)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = true;
            p.compOn = false; p.gateOn = false;
            p.lowDb = 6.0f; p.highDb = 4.0f;
            p.smartGain = true;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("smart-gain-on-with-eq-boost", 44100.0, 512, 8, p, sig));
        }

        // 153. Smart Gain on + EQ cutting (post-RMS lower → Smart Gain boosts)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = true;
            p.compOn = false; p.gateOn = false;
            p.lowDb = -4.0f; p.highMidDb = -3.0f;
            p.smartGain = true;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("smart-gain-on-with-eq-cut", 44100.0, 512, 8, p, sig));
        }

        // 154. Smart Gain on — mono
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.smartGain = true;
            auto sig = makeNoise (1, totalSamples, 0.3f);
            check (runScenario ("smart-gain-mono", 44100.0, 512, 8, p, sig));
        }

        // 155. Smart Gain on — 48 kHz
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.smartGain = true;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("smart-gain-sr-48000", 48000.0, 512, 8, p, sig));
        }

        // 156. Smart Gain on — 96 kHz
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.smartGain = true;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("smart-gain-sr-96000", 96000.0, 512, 8, p, sig));
        }

        // 157. Smart Gain on — silence (no delta, compensation stays near 0)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.smartGain = true;
            juce::AudioBuffer<float> sig (2, totalSamples);
            sig.clear();
            check (runScenario ("smart-gain-silence", 44100.0, 512, 8, p, sig));
        }

        // 158. Smart Gain on + Mix Assist + Focus — full intelligence chain
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.mixAssist = 50.0f; p.focusMode = true;
            p.smartGain = true;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("smart-gain-mix-assist-focus-chain", 44100.0, 512, 8, p, sig));
        }

        // 159. Full chain Phase 4F — all stages, British mode, Smart Gain on
        {
            NovaConsoleParameters p;
            p.mode = 1; // British
            p.preampOn = true; p.filterOn = true; p.eqOn = true;
            p.compOn = true; p.gateOn = false;
            p.compThreshDb = -16.0f; p.compRatio = 4.0f;
            p.mixAssist = 60.0f; p.focusMode = false;
            p.smartGain = true;
            auto sig = makeNoise (2, totalSamples, 0.25f);
            check (runScenario ("full-chain-4F-british-smart-gain-on", 44100.0, 512, 8, p, sig));
        }

        // 160. Smart Gain on — small block size 64
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.smartGain = true;
            auto sig = makeNoise (2, 64 * 16, 0.3f);
            check (runScenario ("smart-gain-blocksize-64", 44100.0, 64, 16, p, sig));
        }

        // 161. Smart Gain on — large block size 2048
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.smartGain = true;
            auto sig = makeNoise (2, 2048 * 2, 0.3f);
            check (runScenario ("smart-gain-blocksize-2048", 44100.0, 2048, 2, p, sig));
        }

        // 162. Smart Gain on — sine wave input (deterministic RMS)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.smartGain = true;
            auto sig = makeSine (2, totalSamples, 44100.0, 440.0, 0.5f);
            check (runScenario ("smart-gain-sine-440hz", 44100.0, 512, 8, p, sig));
        }

        // 163. Smart Gain — mode sweep
        {
            const char* sgModeNames[] = {
                "smart-gain-mode-clean", "smart-gain-mode-british",
                "smart-gain-mode-tubetape", "smart-gain-mode-gold",
                "smart-gain-mode-modern"
            };
            for (int m = 0; m < 5; ++m)
            {
                NovaConsoleParameters p;
                p.mode = m;
                p.preampOn = false; p.filterOn = false; p.eqOn = false;
                p.compOn = false; p.gateOn = false;
                p.smartGain = true;
                auto sig = makeNoise (2, totalSamples, 0.3f);
                check (runScenario (sgModeNames[m], 44100.0, 512, 8, p, sig));
            }
        }

        // ════════════════════════════════════════════════════════════════════
        // Phase 4G — Analog Engine (164–192)
        // Parameters: analogOn bool (default true), heat/depth/width/drift/noise/crosstalk 0..100
        // RNG seed is deterministic (0x5A17). These scenarios verify that:
        // 1. The engine is off when analogOn=false (passthrough)
        // 2. The RNG sequence and call order are preserved in the extraction
        // 3. All parameter paths (mono/stereo, osFactor, quality, modes) match exactly
        // ════════════════════════════════════════════════════════════════════

        // 164. Analog Engine off (passthrough)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = false;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-off-passthrough", 44100.0, 512, 8, p, sig));
        }

        // 165. Analog Engine on — default parameters, stereo noise
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true;
            p.heat = 28.0f; p.depth = 24.0f; p.width = 52.0f;
            p.drift = 12.0f; p.noise = 0.0f; p.crosstalk = 0.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-on-defaults", 44100.0, 512, 8, p, sig));
        }

        // 166. Analog Engine on — heat max (100)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true;
            p.heat = 100.0f; p.depth = 24.0f; p.width = 52.0f;
            p.drift = 12.0f; p.noise = 0.0f; p.crosstalk = 0.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-heat-max", 44100.0, 512, 8, p, sig));
        }

        // 167. Analog Engine on — drift max (100) — exercises driftModeScale
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true;
            p.heat = 28.0f; p.depth = 24.0f; p.width = 52.0f;
            p.drift = 100.0f; p.noise = 0.0f; p.crosstalk = 0.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-drift-max", 44100.0, 512, 8, p, sig));
        }

        // 168. Analog Engine on — crosstalk max (100) — exercises delay buffer
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true;
            p.heat = 28.0f; p.depth = 24.0f; p.width = 52.0f;
            p.drift = 12.0f; p.noise = 0.0f; p.crosstalk = 100.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-crosstalk-max", 44100.0, 512, 8, p, sig));
        }

        // 169. Analog Engine on — noise max (100)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true;
            p.heat = 28.0f; p.depth = 24.0f; p.width = 52.0f;
            p.drift = 12.0f; p.noise = 100.0f; p.crosstalk = 0.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-noise-max", 44100.0, 512, 8, p, sig));
        }

        // 170. Analog Engine on — all params at 0 (minimal processing)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true;
            p.heat = 0.0f; p.depth = 0.0f; p.width = 0.0f;
            p.drift = 0.0f; p.noise = 0.0f; p.crosstalk = 0.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-all-zero-params", 44100.0, 512, 8, p, sig));
        }

        // 171. Analog Engine mono
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true;
            p.heat = 28.0f; p.depth = 24.0f;
            p.drift = 12.0f; p.noise = 0.0f;
            auto sig = makeNoise (1, totalSamples, 0.3f);
            check (runScenario ("analog-mono", 44100.0, 512, 8, p, sig));
        }

        // 172. Analog Engine on — quality Eco (quality=0)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true; p.quality = 0;
            p.heat = 50.0f; p.drift = 20.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-quality-eco", 44100.0, 512, 8, p, sig));
        }

        // 173. Analog Engine on — quality Master (quality=2)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true; p.quality = 2;
            p.heat = 50.0f; p.drift = 20.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-quality-master", 44100.0, 512, 8, p, sig));
        }

        // 174. Analog Engine on — oversampling 2x (osFactor=2)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true; p.oversampling = 1; // 2x
            p.heat = 40.0f; p.drift = 15.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-oversample-2x", 44100.0, 512, 8, p, sig));
        }

        // 175. Analog Engine on — oversampling 4x (osFactor=4)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true; p.oversampling = 2; // 4x
            p.heat = 40.0f; p.drift = 15.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-oversample-4x", 44100.0, 512, 8, p, sig));
        }

        // 176. Analog Engine on — 48 kHz
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true;
            p.heat = 28.0f; p.drift = 12.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-sr-48000", 48000.0, 512, 8, p, sig));
        }

        // 177. Analog Engine on — 96 kHz
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true;
            p.heat = 28.0f; p.drift = 12.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-sr-96000", 96000.0, 512, 8, p, sig));
        }

        // 178. Analog Engine on — mode-sweep (all 5 modes, exercises driftModeScale)
        {
            const char* analogModeNames[] = {
                "analog-mode-clean", "analog-mode-british",
                "analog-mode-tubetape", "analog-mode-gold", "analog-mode-modern"
            };
            for (int m = 0; m < 5; ++m)
            {
                NovaConsoleParameters p;
                p.mode = m;
                p.preampOn = false; p.filterOn = false; p.eqOn = false;
                p.compOn = false; p.gateOn = false;
                p.analogOn = true;
                p.heat = 40.0f; p.drift = 30.0f; p.crosstalk = 10.0f;
                auto sig = makeNoise (2, totalSamples, 0.3f);
                check (runScenario (analogModeNames[m], 44100.0, 512, 8, p, sig));
            }
        }

        // 179. Analog Engine + Mix Assist interaction
        //      (mixAssistAmt restrains heat/width/drift inside processAnalogEngine)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true;
            p.heat = 60.0f; p.drift = 40.0f; p.width = 60.0f;
            p.mixAssist = 75.0f; p.focusMode = false;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-mix-assist-restrain", 44100.0, 512, 8, p, sig));
        }

        // 180. Analog Engine + Focus Mode interaction
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true;
            p.heat = 60.0f; p.drift = 40.0f; p.width = 60.0f;
            p.mixAssist = 0.0f; p.focusMode = true;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-focus-restrain", 44100.0, 512, 8, p, sig));
        }

        // 181. Analog Engine — small block size 64
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true;
            p.heat = 28.0f; p.drift = 12.0f;
            auto sig = makeNoise (2, 64 * 16, 0.3f);
            check (runScenario ("analog-blocksize-64", 44100.0, 64, 16, p, sig));
        }

        // 182. Analog Engine — large block size 2048
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true;
            p.heat = 28.0f; p.drift = 12.0f;
            auto sig = makeNoise (2, 2048 * 2, 0.3f);
            check (runScenario ("analog-blocksize-2048", 44100.0, 2048, 2, p, sig));
        }

        // 183. Analog Engine — silence input (RNG still runs, state still advances)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true;
            p.heat = 28.0f; p.noise = 50.0f; p.drift = 12.0f;
            juce::AudioBuffer<float> sig (2, totalSamples);
            sig.clear();
            check (runScenario ("analog-silence-input", 44100.0, 512, 8, p, sig));
        }

        // 184. Analog Engine + Compressor chain (most common real-world combination)
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = true; p.gateOn = false;
            p.analogOn = true;
            p.compThreshDb = -16.0f; p.compRatio = 4.0f;
            p.heat = 40.0f; p.drift = 20.0f; p.width = 50.0f;
            auto sig = makeNoise (2, totalSamples, 0.4f);
            check (runScenario ("analog-comp-chain", 44100.0, 512, 8, p, sig));
        }

        // 185. Full chain Phase 4G — all stages active, British mode
        {
            NovaConsoleParameters p;
            p.mode = 1; // British
            p.preampOn = true; p.filterOn = true; p.eqOn = true;
            p.compOn = true; p.gateOn = false;
            p.analogOn = true;
            p.compThreshDb = -16.0f; p.compRatio = 4.0f;
            p.lowDb = 1.5f;
            p.heat = 40.0f; p.depth = 24.0f; p.width = 52.0f;
            p.drift = 15.0f; p.noise = 0.0f; p.crosstalk = 10.0f;
            p.mixAssist = 60.0f; p.focusMode = false; p.smartGain = true;
            auto sig = makeNoise (2, totalSamples, 0.25f);
            check (runScenario ("full-chain-4G-british-all-stages", 44100.0, 512, 8, p, sig));
        }

        // 186. Full chain — TubeTape mode (high drift scale 1.18)
        {
            NovaConsoleParameters p;
            p.mode = 2; // TubeTape
            p.preampOn = true; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true;
            p.heat = 50.0f; p.drift = 50.0f; p.noise = 10.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-tubetape-high-drift", 44100.0, 512, 8, p, sig));
        }

        // 187. Analog Engine + width max (100) — exercises stereoWidthBias
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true;
            p.heat = 28.0f; p.width = 100.0f; p.depth = 50.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-width-max", 44100.0, 512, 8, p, sig));
        }

        // 188. Analog Engine + depth max (100) — exercises mid enhancement path
        {
            NovaConsoleParameters p;
            p.preampOn = false; p.filterOn = false; p.eqOn = false;
            p.compOn = false; p.gateOn = false;
            p.analogOn = true;
            p.heat = 28.0f; p.width = 52.0f; p.depth = 100.0f;
            auto sig = makeNoise (2, totalSamples, 0.3f);
            check (runScenario ("analog-depth-max", 44100.0, 512, 8, p, sig));
        }

        return out;
    }

    static bool runAll()
    {
        bool allPassed = true;
        for (auto& r : runAllResults())
        {
            if (!r.passed)
            {
                allPassed = false;
                assert (false && "NovaConsoleRegressionTest: scenario FAILED");
            }
        }
        return allPassed;
    }
};
