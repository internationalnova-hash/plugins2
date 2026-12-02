// Nova Swell engine checks: timing on the grid, the swell grows into the hit, levels stay safe.
#include <juce_core/juce_core.h>
#include "SwellEngine.h"
#include <cstdio>

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { std::printf ("FAIL: %s\n", msg); ++failures; } else std::printf ("ok:   %s\n", msg); } while (0)

static float rms (const juce::AudioBuffer<float>& b, int a, int z)
{
    double s = 0; int n = 0;
    for (int ch = 0; ch < b.getNumChannels(); ++ch) for (int i = a; i < z; ++i) { s += b.getSample (ch, i) * b.getSample (ch, i); ++n; }
    return n ? (float) std::sqrt (s / n) : 0.0f;
}

int main()
{
    const double sr = 48000.0;
    // A "word": 0.2 s silence, then a 220 Hz tone with a fast attack and slow decay, then silence.
    juce::AudioBuffer<float> cap (2, (int) (sr * 2.5));
    cap.clear();
    const int on = (int) (sr * 0.2);
    for (int i = 0; i < (int) (sr * 0.7); ++i)
    {
        const float env = std::min (1.0f, i / 200.0f) * std::exp (-3.0f * (float) i / (float) sr);
        const float v = 0.7f * env * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / sr);
        cap.setSample (0, on + i, v); cap.setSample (1, on + i, v * 0.9f);
    }

    const int hit = swell::findHit (cap, sr);
    CHECK (std::abs (hit - on) < (int) (sr * 0.02), "finds the hit within 20 ms");

    swell::Settings s;                 // 1 bar, rise, hit -3 dB
    const double bpm = 120.0;
    auto r = swell::render (cap, hit, sr, bpm, s);
    const int bar = (int) std::round (4.0 * 60.0 / bpm * sr);
    CHECK (r.hitSample == bar, "the hit lands exactly one bar into the file");
    CHECK (r.audio.getNumSamples() > bar, "the file carries the hit after the swell");

    bool finite = true;
    for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < r.audio.getNumSamples(); ++i) finite = finite && std::isfinite (r.audio.getSample (ch, i));
    CHECK (finite, "no NaN or infinity anywhere");
    CHECK (r.audio.getMagnitude (0, r.audio.getNumSamples()) <= juce::Decibels::decibelsToGain (-0.29f), "peak stays under -0.3 dBFS");

    const int gap = (int) (s.gapMs * 0.001 * sr);
    const float early = rms (r.audio, 0, bar / 4), late = rms (r.audio, bar * 3 / 4, bar - gap);
    CHECK (late > early * 4.0f, "the swell grows toward the hit");
    CHECK (rms (r.audio, bar - gap + 200, bar - 10) < 1.0e-4f, "the gap before the hit is silent");

    // Tremolo 1/16: the swell has silent-ish steps on the grid.
    s.tremolo = 2; s.depth = 1.0f;
    auto t = swell::render (cap, hit, sr, bpm, s);
    const int step = (int) std::round (0.25 * 60.0 / bpm * sr);
    const int lastStep = bar - step;                          // last 1/16 before the hit
    const float onPart = rms (t.audio, lastStep + 100, lastStep + step / 2 - 100);
    const float offPart = rms (t.audio, lastStep + step / 2 + 300, bar - gap - 10);
    CHECK (offPart < onPart * 0.1f, "1/16 tremolo chops the swell on the grid");

    // Leave the hit out: the file is exactly the swell length.
    s.tremolo = 0; s.hitDb = -60.0f;
    auto noHit = swell::render (cap, hit, sr, bpm, s);
    CHECK (noHit.audio.getNumSamples() == bar, "without the hit the file is exactly the swell length");

    // Lengths follow the tempo.
    s.length = 3;
    auto two = swell::render (cap, hit, sr, 92.0, s);
    CHECK (std::abs (two.hitSample - (int) std::round (8.0 * 60.0 / 92.0 * sr)) <= 1, "2 bars at 92 BPM is timed right");

    std::printf (failures ? "\n%d check(s) failed\n" : "\nall checks passed\n", failures);
    return failures ? 1 : 0;
}
