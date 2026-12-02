#pragma once
// Nova Stutter engine: finds the words in a capture and builds an on-the-grid stutter from one.
// Pure functions, so the tests can drive them directly.

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

namespace stutter
{
    enum class Mode { stutter = 0, roll = 1, gate = 2 };

    // Rate choices in beats: 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32
    inline double rateBeats (int c) { static const double v[] { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 }; return v[juce::jlimit (0, 5, c)]; }

    struct Word { int start = 0, end = 0; };

    struct Settings
    {
        Mode  mode = Mode::stutter;
        int   rate = 1;            // index into rateBeats
        int   repeats = 10;        // 2..32
        float accel = 0.0f;        // 0..1: repeats speed up to twice the rate
        float gate = 0.7f;         // 0.1..1: how much of each step plays
        float fadeIn = 0.4f;       // 0..1
        float pitch = 0.0f;        // semitones reached by the last repeat (-12..12)
        float pan = 0.0f;          // 0..1 alternating L/R amount
        bool  filterRise = false;
        bool  phone = false, chorus = false, swellIn = false, tapeStop = false;
        float outputDb = 0.0f;
    };

    struct Step { double start = 0, length = 0; float gain = 1, pitch = 0, pan = 0; };   // seconds from the downbeat

    struct Rendered
    {
        juce::AudioBuffer<float> audio;   // starts on the downbeat (plus `leadIn` before it with Swell in)
        int leadIn = 0;                   // samples before the downbeat
        double sampleRate = 48000.0, bpm = 120.0;
        std::vector<Step> steps;          // the repeats, for the pattern lane
        double wordAt = 0, wordLength = 0;// where the full word lands (stutter/roll), seconds
        double total = 0;                 // seconds from the downbeat to the end
    };

    /** Finds up to 16 words/syllables separated by short silences. */
    std::vector<Word> findWords (const juce::AudioBuffer<float>& capture, double sampleRate);

    std::vector<float> peaks (const juce::AudioBuffer<float>& b, int start, int end, int points);

    Rendered render (const juce::AudioBuffer<float>& capture, Word word, double sampleRate, double bpm, const Settings& s);
}
