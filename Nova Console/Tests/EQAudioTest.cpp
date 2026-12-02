// Plays test tones through the real Nova Console processor and measures what each EQ band,
// the BELL/shelf switches, the EQ on/off and the HPF/LPF actually do to the sound.
// Everything else (drive, compressor, gate, analog, mix assist) is switched off so the
// measurement is the EQ alone.
#include "../Source/PluginProcessor.h"
#include <iostream>
#include <cmath>

static int failures = 0;
static void check (bool ok, const juce::String& what) { std::cout << (ok ? "  PASS  " : "  FAIL  ") << what << std::endl; if (! ok) ++failures; }

static void set (NovaConsoleAudioProcessor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

static void neutral (NovaConsoleAudioProcessor& p)
{
    for (auto* prm : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm)) r->setValueNotifyingHost (r->getDefaultValue());
    set (p, "console_mode", 0);   // Clean
    set (p, "preamp_on", 0); set (p, "drive", 0);
    set (p, "comp_on", 0); set (p, "gate_on", 0); set (p, "analog_on", 0);
    set (p, "analog_heat", 0); set (p, "analog_noise", 0); set (p, "analog_drift", 0); set (p, "analog_crosstalk", 0);
    set (p, "smart_gain", 0); set (p, "focus_mode", 0); set (p, "mix_assist", 0);
    set (p, "eq_on", 1); set (p, "filter_on", 1);
    set (p, "hpf", 20); set (p, "lpf", 20000);
}

// gain in dB that the plugin applies to a -20 dBFS sine at freq
static float gainAt (NovaConsoleAudioProcessor& p, double freq, double sr = 48000.0)
{
    const int bs = 512;
    p.prepareToPlay (sr, bs);
    juce::AudioBuffer<float> buf (2, bs);
    juce::MidiBuffer midi;
    double phase = 0, inSum = 0, outSum = 0;
    const int blocks = (int) (1.6 * sr / bs), measureFrom = (int) (0.9 * sr / bs);
    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < bs; ++i)
        {
            const float v = 0.1f * (float) std::sin (phase);
            phase += 2.0 * juce::MathConstants<double>::pi * freq / sr;
            buf.setSample (0, i, v); buf.setSample (1, i, v);
            if (b >= measureFrom) inSum += (double) v * v;
        }
        p.processBlock (buf, midi);
        if (b >= measureFrom)
            for (int i = 0; i < bs; ++i) outSum += 0.5 * ((double) buf.getSample (0, i) * buf.getSample (0, i) + (double) buf.getSample (1, i) * buf.getSample (1, i));
    }
    return (float) (10.0 * std::log10 (std::max (outSum, 1e-20) / inSum));
}

static void expect (NovaConsoleAudioProcessor& p, double f, float want, float tol, const juce::String& what)
{
    const float g = gainAt (p, f);
    check (std::abs (g - want) <= tol, what + ": " + juce::String (g, 1) + " dB at " + juce::String (f, 0) + " Hz (want " + juce::String (want, 1) + " +/- " + juce::String (tol, 1) + ")");
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    NovaConsoleAudioProcessor p;
    p.setPlayConfigDetails (2, 2, 48000, 512);

    std::cout << "\n[flat] everything at zero" << std::endl;
    neutral (p);
    for (double f : { 60.0, 400.0, 1000.0, 3000.0, 8000.0, 15000.0 }) expect (p, f, 0, 1.0, "flat");
    const float ref1k = gainAt (p, 1000);   // the clean console's own level, measured against below

    std::cout << "\n[HF] +12 dB shelf at 7.6 kHz" << std::endl;
    neutral (p); set (p, "eq_high", 12); set (p, "eq_high_freq", 7600);
    expect (p, 15000, 12 + ref1k, 2.0, "HF shelf boosts the top");
    expect (p, 1000, ref1k, 1.0, "HF shelf leaves the mids");
    set (p, "eq_high_mode", 1);   // BELL
    expect (p, 7600, 12 + ref1k, 2.0, "HF bell boosts its centre");
    { const float g15 = gainAt (p, 18000), g76 = gainAt (p, 7600); check (g15 < g76 - 3, "HF bell falls back above its centre (" + juce::String (g15, 1) + " dB at 18 kHz vs " + juce::String (g76, 1) + ")"); }

    std::cout << "\n[HMF] +10 dB at 2.8 kHz" << std::endl;
    neutral (p); set (p, "eq_high_mid", 10); set (p, "eq_high_mid_freq", 2800);
    expect (p, 2800, 10 + ref1k, 1.5, "HMF boosts its centre");
    expect (p, 300, ref1k, 1.0, "HMF leaves the lows");

    std::cout << "\n[LMF] -10 dB at 420 Hz" << std::endl;
    neutral (p); set (p, "eq_low_mid", -10); set (p, "eq_low_mid_freq", 420);
    expect (p, 420, -10 + ref1k, 1.5, "LMF cuts its centre");
    expect (p, 4000, ref1k, 1.0, "LMF leaves the highs");

    std::cout << "\n[LF] +10 dB shelf at 90 Hz" << std::endl;
    neutral (p); set (p, "eq_low", 10); set (p, "eq_low_freq", 90);
    expect (p, 35, 10 + ref1k, 2.0, "LF shelf boosts the bottom");
    expect (p, 2000, ref1k, 1.0, "LF shelf leaves the mids");
    set (p, "eq_low_mode", 1);
    { const float g20 = gainAt (p, 22), g90 = gainAt (p, 90); check (g90 > ref1k + 8 && g20 < g90 - 2, "LF bell peaks at its centre (" + juce::String (g90, 1) + " dB at 90 Hz, " + juce::String (g20, 1) + " at 22 Hz)"); }

    std::cout << "\n[AIR] +8 dB shelf at 14.5 kHz" << std::endl;
    neutral (p); set (p, "filter_on", 0); set (p, "eq_air", 8); set (p, "eq_air_freq", 14500);
    // A 14.5 kHz shelf only reaches full height about an octave up (~29 kHz). At 48 kHz that's past
    // the top of the audio, so check the rise there and the full +8 dB at a 96 kHz session rate.
    { const float g10 = gainAt (p, 10000), g19 = gainAt (p, 19000), g22 = gainAt (p, 22000);
      check (g19 > g10 + 2 && g22 > g19 && g19 > 3.5f, "AIR rises toward the top at 48 kHz (" + juce::String (g10, 1) + " / " + juce::String (g19, 1) + " / " + juce::String (g22, 1) + " dB at 10 / 19 / 22 kHz)"); }
    { p.setPlayConfigDetails (2, 2, 96000, 512);
      const float g30 = gainAt (p, 30000, 96000.0);
      check (std::abs (g30 - 8) <= 1.5f, "AIR reaches its full +8 dB at 96 kHz: " + juce::String (g30, 1) + " dB at 30 kHz");
      p.setPlayConfigDetails (2, 2, 48000, 512); }
    expect (p, 3000, ref1k, 1.0, "AIR leaves the presence range");

    std::cout << "\n[LPF at its maximum] should be out of the way" << std::endl;
    neutral (p);   // LPF at 20 kHz, filters on: the default state of every session
    for (double f : { 16000.0, 19000.0, 22000.0 }) expect (p, f, 0, 0.3f, "LPF at 20 kHz is out of circuit");
    set (p, "lpf", 19000);
    { const float g = gainAt (p, 22000); check (g < -6, "LPF just below the stop filters again (" + juce::String (g, 1) + " dB at 22 kHz)"); }
    neutral (p);
    expect (p, 22, 0, 0.3f, "HPF at 20 Hz is out of circuit");

    std::cout << "\n[EQ IN] switched off" << std::endl;
    neutral (p); set (p, "eq_high", 12); set (p, "eq_on", 0);
    expect (p, 15000, ref1k, 1.0, "EQ off ignores the HF boost");

    std::cout << "\n[filters]" << std::endl;
    neutral (p); set (p, "hpf", 400); set (p, "hpf_slope", 1);
    { const float g = gainAt (p, 100); check (g < ref1k - 15, "HPF 400 Hz/24 dB removes 100 Hz (" + juce::String (g, 1) + " dB)"); }
    expect (p, 3000, ref1k, 1.0, "HPF leaves 3 kHz");
    neutral (p); set (p, "lpf", 3000); set (p, "lpf_slope", 1);
    { const float g = gainAt (p, 12000); check (g < ref1k - 15, "LPF 3 kHz/24 dB removes 12 kHz (" + juce::String (g, 1) + " dB)"); }
    expect (p, 300, ref1k, 1.0, "LPF leaves 300 Hz");
    neutral (p); set (p, "hpf", 400); set (p, "filter_on", 0);
    expect (p, 100, ref1k, 1.5, "FILTERS off ignores the HPF");

    std::cout << (failures ? "\nFAILURES: " + juce::String (failures) : juce::String ("\nall passed")) << std::endl;
    return failures ? 1 : 0;
}
