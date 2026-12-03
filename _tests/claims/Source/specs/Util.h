#pragma once
#include "../Host.h"
#include <iostream>
#include <set>
namespace claims
{
    // output with the plugin's reported latency removed, same length as n
    inline Buffer aligned (const Buffer& out, int lat, int n)
    {
        Buffer a (2, n); a.clear();
        for (int c = 0; c < 2; ++c) a.copyFrom (c, 0, out, c, std::min (lat, out.getNumSamples()), std::max (0, std::min (n, out.getNumSamples() - lat)));
        return a;
    }
    // true delay: a soft 1 kHz tone burst at 1.0 s, find where it comes out
    inline int measuredDelay (Plugin& pl)
    {
        Buffer in (2, (int) (3 * kSR)); in.clear();
        for (int i = 0; i < 2400; ++i) { float v = 0.3f * (float) (std::sin (2 * M_PI * 1000 * i / kSR) * std::sin (M_PI * i / 2400.0)); in.setSample (0, 48000 + i, v); in.setSample (1, 48000 + i, v); }
        auto out = pl.run (in);
        int pi = 0; float pv = 0; for (int i = 0; i < out.getNumSamples(); ++i) if (std::abs (out.getSample (0, i)) > pv) { pv = std::abs (out.getSample (0, i)); pi = i; }
        return pi - (48000 + 1200);
    }
    // run after a fresh reset with some settings
    inline Buffer runWith (Plugin& pl, std::function<void()> setup, const Buffer& in)
    {
        pl.reset(); if (setup) setup(); pl.settle(); return pl.run (in);
    }
    // a steady stretch (skip the first second: attack/settling)
    inline int s1() { return (int) kSR; }
    inline double gainAt (const Buffer& in, const Buffer& out, double hz) { return toneDb (out, hz, s1()) - toneDb (in, hz, s1()); }
    // multi-tone test signal for EQ checks: 60, 250, 1k, 4k, 12k Hz
    inline Buffer probeTones (double s = 3, float amp = 0.03f)
    {
        Buffer b (2, (int) (s * kSR)); b.clear();
        for (double f : { 60.0, 250.0, 1000.0, 4000.0, 12000.0 })
            for (int i = 0; i < b.getNumSamples(); ++i) { const float v = amp * (float) std::sin (2 * M_PI * f * i / kSR); b.addSample (0, i, v); b.addSample (1, i, v); }
        return b;
    }
    inline Buffer quietMix (double s = 10) { auto b = realMix (s); b.applyGain (0.25f); return b; }   // -12 dB: room before any ceiling
    inline juce::String dbs (double v) { return juce::String (v, 1) + " dB"; }
// gain reduction on a steady 1 kHz tone at `level` dBFS (output - input, steady part)
inline double grAt (Plugin& pl, std::function<void()> setup, double levelDb)
{
    const auto in = sine (1000, 3, (float) juce::Decibels::decibelsToGain (levelDb));
    auto o = runWith (pl, setup, in);
    return rmsDb (o, (int) (2 * kSR)) - rmsDb (in, (int) (2 * kSR));
}
// how fast it clamps down: time for the output to settle after a step from quiet to loud
inline double attackMs (Plugin& pl, std::function<void()> setup)
{
    const auto in = burst (1000, 1.0, 1.0, 2, 0.5f, 0.02f);   // 1 s loud / 1 s quiet
    auto o = runWith (pl, setup, in);
    const int at = (int) (2 * kSR) + pl.latency();               // second loud burst
    const double fin = rmsDb (o, at + (int) (0.7 * kSR), at + (int) (0.9 * kSR));
    for (int i = at; i < at + (int) (0.7 * kSR); i += 48) if (rmsDb (o, i, i + 96) < fin + 1.0) return (i - at) / kSR * 1000;
    return 700;
}
inline double releaseMs (Plugin& pl, std::function<void()> setup)
{
    const auto in = burst (1000, 1.0, 1.5, 2, 0.5f, 0.05f);
    auto o = runWith (pl, setup, in);
    const int at = (int) (3.5 * kSR) + pl.latency();             // start of the second quiet part
    const double fin = rmsDb (o, at + (int) (1.2 * kSR), at + (int) (1.45 * kSR));
    for (int i = at; i < at + (int) (1.2 * kSR); i += 48) if (rmsDb (o, i, i + 96) > fin - 1.0) return (i - at) / kSR * 1000;
    return 1200;
}

    // the strongest frequency in [lo, hi) (fine scan) and its distance from a reference in cents
    inline double strongestHz (const Buffer& b, double lo, double hi, int from)
    {
        double bestF = 0, bestD = -300;
        for (double f = lo; f < hi; f *= 1.001) { const double d = toneDb (b, f, from); if (d > bestD) { bestD = d; bestF = f; } }
        return bestF;
    }
    inline double cents (double f, double ref) { return 1200 * std::log2 (std::max (f, 1.0) / ref); }
}
