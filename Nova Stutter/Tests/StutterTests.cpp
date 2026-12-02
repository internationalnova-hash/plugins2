// Nova Stutter engine checks: word finding, repeats on the grid, the word landing, safe levels.
#include <juce_core/juce_core.h>
#include "StutterEngine.h"
#include <cstdio>

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { std::printf ("FAIL: %s\n", msg); ++failures; } else std::printf ("ok:   %s\n", msg); } while (0)

static float rms (const juce::AudioBuffer<float>& b, int a, int z)
{
    double s = 0; int n = 0;
    a = std::max (0, a); z = std::min (z, b.getNumSamples());
    for (int ch = 0; ch < b.getNumChannels(); ++ch) for (int i = a; i < z; ++i) { s += b.getSample (ch, i) * b.getSample (ch, i); ++n; }
    return n ? (float) std::sqrt (s / n) : 0.0f;
}

int main()
{
    const double sr = 48000.0;
    // Three "words" (250 ms tones) with 150 ms gaps, after 100 ms of silence.
    juce::AudioBuffer<float> cap (2, (int) (sr * 1.6));
    cap.clear();
    const double f[] { 200.0, 260.0, 330.0 };
    for (int w = 0; w < 3; ++w)
    {
        const int at = (int) (sr * (0.1 + w * 0.4));
        for (int i = 0; i < (int) (sr * 0.25); ++i)
        {
            const float env = std::min (1.0f, i / 240.0f) * std::min (1.0f, ((float) (sr * 0.25) - i) / 480.0f);
            const float v = 0.5f * env * (float) std::sin (2.0 * juce::MathConstants<double>::pi * f[w] * i / sr);
            cap.setSample (0, at + i, v); cap.setSample (1, at + i, v);
        }
    }
    const auto words = stutter::findWords (cap, sr);
    CHECK (words.size() == 3, "finds the three words");
    if (words.size() < 2) return 1;
    CHECK (std::abs (words[1].start - (int) (sr * 0.5)) < (int) (sr * 0.03), "word 2 starts where it should");

    stutter::Settings s;    // stutter, 1/8, 10 repeats, gate 70%
    const double bpm = 120.0, beat = 60.0 / bpm;
    auto r = stutter::render (cap, words[1], sr, bpm, s);
    CHECK ((int) r.steps.size() == s.repeats, "makes the asked number of repeats");
    bool onGrid = true;
    for (size_t k = 0; k < r.steps.size(); ++k) onGrid = onGrid && std::abs (r.steps[k].start - k * 0.5 * beat) < 1.0e-6;
    CHECK (onGrid, "every 1/8 repeat starts on the grid");
    CHECK (std::abs (r.wordAt - 10 * 0.5 * beat) < 1.0e-6, "the full word lands right after the repeats");
    CHECK (std::abs (std::fmod (r.wordAt, 0.25 * beat)) < 1.0e-6, "the word lands on a 16th line");
    CHECK (r.leadIn == 0, "no lead-in without Swell in: the WAV starts on the beat");
    CHECK (rms (r.audio, 0, (int) (0.1 * sr)) > 0.01f, "the first repeat plays on the downbeat");

    // Gate 50%: the back half of each step is silent.
    s.gate = 0.5f;
    auto g = stutter::render (cap, words[1], sr, bpm, s);
    const int step = (int) (0.5 * beat * sr);
    CHECK (rms (g.audio, step * 3 + step / 2 + 400, step * 4 - 100) < 1.0e-3f, "gate 50% leaves the back half of each step silent");

    bool finite = true;
    for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < r.audio.getNumSamples(); ++i) finite = finite && std::isfinite (r.audio.getSample (ch, i));
    CHECK (finite, "no NaN or infinity");
    CHECK (r.audio.getMagnitude (0, r.audio.getNumSamples()) <= juce::Decibels::decibelsToGain (-0.29f), "peak stays under -0.3 dBFS");

    // Accel: steps get shorter toward the end.
    s.accel = 1.0f; s.gate = 0.7f;
    auto a = stutter::render (cap, words[1], sr, bpm, s);
    CHECK (a.steps.back().length < a.steps.front().length * 0.6, "accel speeds the repeats up like a roll");

    // Every colour on at once stays safe, and Swell in adds exactly one beat of lead-in.
    s.phone = s.chorus = s.swellIn = s.tapeStop = s.filterRise = true; s.pitch = 7.0f; s.pan = 1.0f;
    auto all = stutter::render (cap, words[1], sr, bpm, s);
    CHECK (all.leadIn == (int) std::round (beat * sr), "Swell in adds a one-beat lead-in");
    bool ok = true;
    for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < all.audio.getNumSamples(); ++i) ok = ok && std::isfinite (all.audio.getSample (ch, i));
    CHECK (ok && rms (all.audio, 0, all.leadIn) > 1.0e-3f, "all colours together render cleanly with an audible swell-in");

    // Gate mode: no word landing at the end.
    s = {}; s.mode = stutter::Mode::gate;
    auto gm = stutter::render (cap, words[0], sr, bpm, s);
    CHECK (gm.wordLength == 0.0, "gate mode chops the phrase without a landing word");

    std::printf (failures ? "\n%d check(s) failed\n" : "\nall checks passed\n", failures);
    return failures ? 1 : 0;
}
