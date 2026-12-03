// Nova Curve audio test: sets bands the way the screen does (applyRealtimeParamFromUi) and measures
// tones through the real processor: bell, shelves, pass filters, notch, output gain, state recall.
#include "../Source/PluginProcessor.h"
#include <iostream>
#include <cmath>

static int fails = 0, passes = 0;
static void check (bool ok, const juce::String& what, const juce::String& detail)
{ (ok ? passes : fails)++; std::cout << (ok ? "  PASS  " : "  FAIL  ") << what << "  (" << detail << ")" << std::endl; }

static constexpr double sr = 48000.0;
static double levelAt (NovaCurveAudioProcessor& p, double hz)
{
    p.prepareToPlay (sr, 512);
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; double ph = 0, sum = 0; int n = 0;
    for (int blk = 0; blk < 200; ++blk)
    {
        for (int i = 0; i < 512; ++i) { const float v = 0.05f * (float) std::sin (ph); ph += 2 * M_PI * hz / sr; b.setSample (0, i, v); b.setSample (1, i, v); }
        p.processBlock (b, m);
        if (blk > 100) for (int i = 0; i < 512; ++i) { sum += b.getSample (0, i) * b.getSample (0, i); ++n; }
    }
    return 20 * std::log10 (std::sqrt (sum / n) / (0.05 / std::sqrt (2.0)));
}
static void clearBands (NovaCurveAudioProcessor& p) { for (int i = 0; i < NovaCurveAudioProcessor::maxBands; ++i) p.applyRealtimeParamFromUi ("enabled", i, 0); p.applyRealtimeParamFromUi ("outputgaindb", 0, 0); }
static void band (NovaCurveAudioProcessor& p, int type, float hz, float gain, float q)
{
    clearBands (p);
    p.applyRealtimeParamFromUi ("type", 0, (float) type); p.applyRealtimeParamFromUi ("mode", 0, 0);
    p.applyRealtimeParamFromUi ("frequency", 0, hz); p.applyRealtimeParamFromUi ("gaindb", 0, gain); p.applyRealtimeParamFromUi ("q", 0, q);
    p.applyRealtimeParamFromUi ("enabled", 0, 1);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    NovaCurveAudioProcessor p;
    clearBands (p);
    check (std::abs (levelAt (p, 1000)) < 0.3, "no bands = flat", juce::String (levelAt (p, 1000), 2) + " dB");
    band (p, 0, 1000, 12, 1);
    const double at = levelAt (p, 1000), off = levelAt (p, 100);
    check (std::abs (at - 12) < 1.0, "bell +12 dB at 1 kHz", juce::String (at, 2) + " dB");
    check (std::abs (off) < 1.0, "bell leaves 100 Hz alone", juce::String (off, 2) + " dB");
    band (p, 1, 200, 9, 0.7f);
    check (levelAt (p, 50) > 7, "low shelf boosts the lows", juce::String (levelAt (p, 50), 2) + " dB");
    band (p, 2, 5000, 9, 0.7f);
    check (levelAt (p, 15000) > 7, "high shelf boosts the highs", juce::String (levelAt (p, 15000), 2) + " dB");
    band (p, 3, 300, 0, 0.7f);
    check (levelAt (p, 50) < -12, "high-pass cuts below its frequency", juce::String (levelAt (p, 50), 2) + " dB");
    band (p, 4, 2000, 0, 0.7f);
    check (levelAt (p, 12000) < -12, "low-pass cuts above its frequency", juce::String (levelAt (p, 12000), 2) + " dB");
    band (p, 5, 1000, 0, 4);
    check (levelAt (p, 1000) < -15, "notch removes its frequency", juce::String (levelAt (p, 1000), 2) + " dB");
    band (p, 6, 1000, 0, 2);
    check (levelAt (p, 100) < levelAt (p, 1000) - 10, "band-pass keeps its band", juce::String (levelAt (p, 100), 1) + " vs " + juce::String (levelAt (p, 1000), 1));
    band (p, 0, 1000, -12, 1);
    check (std::abs (levelAt (p, 1000) + 12) < 1.0, "bell cut -12 dB", juce::String (levelAt (p, 1000), 2) + " dB");
    clearBands (p); p.applyRealtimeParamFromUi ("outputgaindb", 0, 6);
    check (std::abs (levelAt (p, 1000) - 6) < 0.3, "output gain +6 dB", juce::String (levelAt (p, 1000), 2) + " dB");
    // a saved session brings the curve back
    band (p, 0, 1000, 12, 1);
    juce::MemoryBlock mb; p.getStateInformation (mb);
    NovaCurveAudioProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
    check (std::abs (levelAt (q, 1000) - 12) < 1.0, "saved session restores the bands", juce::String (levelAt (q, 1000), 2) + " dB");
    // all 24 bands on at once stays finite
    clearBands (p);
    for (int i = 0; i < NovaCurveAudioProcessor::maxBands; ++i) { p.applyRealtimeParamFromUi ("type", i, (float) (i % 8)); p.applyRealtimeParamFromUi ("frequency", i, 40.f * std::pow (1.3f, (float) i)); p.applyRealtimeParamFromUi ("gaindb", i, (i % 2 ? 9.f : -9.f)); p.applyRealtimeParamFromUi ("q", i, 2); p.applyRealtimeParamFromUi ("enabled", i, 1); }
    const double all = levelAt (p, 1000);
    check (std::isfinite (all), "24 bands at once stays stable", juce::String (all, 1) + " dB");
    std::cout << "RESULT " << passes << "/" << (passes + fails) << " pass" << std::endl;
    return fails;
}
