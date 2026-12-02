#pragma once
// Nova Swell engine: everything that turns a captured sound into a tempo-timed reverse reverb.
// Pure functions (no plugin state), so the tests can drive them directly.

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <vector>

namespace swell
{
    enum class Mode   { vocal = 0, instrument = 1 };
    enum class Curve  { smooth = 0, rise = 1, slam = 2 };

    // Note lengths in beats: Length choices and Tremolo choices.
    inline double lengthBeats (int choice)   { static const double v[] { 1.0, 2.0, 4.0, 8.0 }; return v[juce::jlimit (0, 3, choice)]; }
    inline double tremoloBeats (int choice)  { static const double v[] { 0.0, 0.5, 0.25, 0.125, 1.0 / 3.0 }; return v[juce::jlimit (0, 4, choice)]; }

    struct Settings
    {
        Mode   mode      = Mode::vocal;
        int    length    = 2;      // 0 = 1/4 bar, 1 = 1/2, 2 = 1 bar, 3 = 2 bars
        Curve  curve     = Curve::rise;
        float  size      = 0.72f;  // 0..1
        float  tone      = 0.0f;   // -1 dark .. +1 bright
        float  width     = 1.2f;   // 0..1.5
        float  gapMs     = 40.0f;  // silence between the swell and the hit
        float  hitDb     = -3.0f;  // level of the original hit after the swell (<= -60 = left out)
        int    tremolo   = 0;      // 0 off, 1 = 1/8, 2 = 1/16, 3 = 1/32, 4 = 1/8T
        float  depth     = 0.6f;   // tremolo depth 0..1
        float  duck      = 0.0f;   // 0..1 dips the end of the swell so the hit cuts through
        float  outputDb  = 0.0f;
    };

    struct Rendered
    {
        juce::AudioBuffer<float> audio;   // the finished WAV: swell + gap (+ hit)
        int    hitSample = 0;             // where the hit starts inside `audio`
        double sampleRate = 48000.0;
        double bpm = 120.0;
        std::vector<float> swellPeaks;    // 0..1, for the display
        std::vector<float> hitPeaks;
    };

    /** Finds the hit: the first strong onset in the capture (sample index). */
    int findHit (const juce::AudioBuffer<float>& capture, double sampleRate);

    /** Peak overview (0..1) of a buffer region, `points` values. */
    std::vector<float> peaks (const juce::AudioBuffer<float>& b, int start, int end, int points);

    /** Builds the reverse-reverb WAV from the capture. Safe to call off the audio thread. */
    Rendered render (const juce::AudioBuffer<float>& capture, int hitSample, double sampleRate, double bpm, const Settings& s);
}
