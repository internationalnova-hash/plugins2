// Host scenarios that real DAWs (FL Studio in particular) put the plugin through:
// Preview/bypass left on while capturing, the host re-preparing the plugin mid-capture
// (FL does this on transport/device changes), capturing while the transport is stopped
// (silence), odd block sizes - and whether each one ends in a usable master.
#include <juce_events/juce_events.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include <iostream>
#include <cmath>

namespace
{
    int failures = 0;
    void check (bool cond, const juce::String& what)
    {
        std::cout << (cond ? "  PASS  " : "  FAIL  ") << what << "\n";
        if (! cond) ++failures;
    }
    bool pumpUntil (std::function<bool()> pred, int timeoutMs)
    {
        const auto deadline = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
        while (! pred())
        {
            if (juce::Time::getMillisecondCounter() > deadline) return false;
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        }
        return true;
    }
    const char* name (NovaAIMasterButtonState s)
    {
        switch (s)
        {
            case NovaAIMasterButtonState::Idle: return "Idle";
            case NovaAIMasterButtonState::Analyzing: return "Analyzing";
            case NovaAIMasterButtonState::Ready: return "Ready";
            case NovaAIMasterButtonState::Processing: return "Processing";
            case NovaAIMasterButtonState::Complete: return "Complete";
        }
        return "?";
    }
    // A loud-ish "mix": low tone + mid tone + noise, about -14 LUFS
    void fill (juce::AudioBuffer<float>& b, double sr, juce::int64& t, float level = 1.0f)
    {
        juce::Random r (42 + (int) t);
        for (int i = 0; i < b.getNumSamples(); ++i, ++t)
        {
            const double s = (double) t / sr;
            const float v = level * (0.25f * (float) std::sin (2 * juce::MathConstants<double>::pi * 60 * s)
                                   + 0.15f * (float) std::sin (2 * juce::MathConstants<double>::pi * 440 * s)
                                   + 0.05f * (r.nextFloat() * 2 - 1));
            for (int ch = 0; ch < b.getNumChannels(); ++ch) b.setSample (ch, i, v);
        }
    }
    float rmsDb (const juce::AudioBuffer<float>& b) { return juce::Decibels::gainToDecibels (b.getRMSLevel (0, 0, b.getNumSamples()), -120.0f); }

    struct Host
    {
        NovaAIMasterProcessor p;
        double sr; int bs; juce::int64 t = 0; juce::MidiBuffer midi;
        Host (double s, int b) : sr (s), bs (b) { p.setPlayConfigDetails (2, 2, sr, bs); p.prepareToPlay (sr, bs); }
        void play (double seconds, float level = 1.0f)
        {
            juce::AudioBuffer<float> b (2, bs);
            for (int n = 0; n < (int) (seconds * sr / bs); ++n) { fill (b, sr, t, level); p.processBlock (b, midi); }
        }
        void click() { p.beginAnalyze(); }
        bool waitFor (NovaAIMasterButtonState s) { return pumpUntil ([&] { return p.getButtonState() == s; }, 15000); }
        float outputDb (double seconds)
        {
            juce::AudioBuffer<float> b (2, bs), all (2, (int) (seconds * sr));
            int w = 0;
            for (int n = 0; n < (int) (seconds * sr / bs); ++n) { fill (b, sr, t); p.processBlock (b, midi); for (int ch = 0; ch < 2; ++ch) all.copyFrom (ch, w, b, ch, 0, bs); w += bs; }
            all.setSize (2, w, true);
            return rmsDb (all);
        }
    };
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    juce::AudioBuffer<float> ref (2, 48000); juce::int64 t0 = 0; fill (ref, 48000, t0);
    const float inDb = rmsDb (ref);
    std::cout << "input level " << inDb << " dB RMS\n";
    NovaMasterUserPrefs prefs; prefs.loudness = NovaLoudnessMode::Loud;

    std::cout << "\n[1] Normal: click, play 10 s, click, master\n";
    {
        Host h (48000, 512);
        h.click(); h.play (10); h.click();
        check (h.waitFor (NovaAIMasterButtonState::Ready), juce::String ("analysis finishes (state ") + name (h.p.getButtonState()) + ")");
        h.p.beginMaster (prefs);
        check (h.waitFor (NovaAIMasterButtonState::Complete), "master completes");
        const float out = h.outputDb (3);
        std::cout << "        output " << out << " dB RMS\n";
        check (out > inDb + 1.0f, "Loud master is louder than the input");
    }

    std::cout << "\n[2] Preview (bypass) left on while capturing\n";
    {
        Host h (48000, 512);
        h.p.apvts.getParameter ("bypass")->setValueNotifyingHost (1.0f);
        h.click(); h.play (10); h.click();
        pumpUntil ([] { return false; }, 1500);
        std::cout << "        state after capture: " << name (h.p.getButtonState()) << "\n";
        check (h.p.getButtonState() == NovaAIMasterButtonState::Ready, "capture still works with Preview on");
    }

    std::cout << "\n[3] Host re-prepares the plugin mid-capture (FL transport/device change)\n";
    {
        Host h (48000, 512);
        h.click(); h.play (4);
        h.p.prepareToPlay (48000, 512);
        h.play (6); h.click();
        pumpUntil ([] { return false; }, 1500);
        std::cout << "        state after capture: " << name (h.p.getButtonState()) << "\n";
        check (h.p.getButtonState() == NovaAIMasterButtonState::Ready, "capture survives a re-prepare");
    }

    std::cout << "\n[4] Transport stopped: capture hears only silence\n";
    {
        Host h (48000, 512);
        h.click(); h.play (5, 0.0f); h.click();
        pumpUntil ([] { return false; }, 1500);
        std::cout << "        state after capture: " << name (h.p.getButtonState()) << "\n";
        check (h.p.getButtonState() != NovaAIMasterButtonState::Ready, "silence is not treated as a mix ready to master");
    }

    std::cout << "\n[5] Capture runs past the 3-minute buffer\n";
    {
        Host h (44100, 1024);
        h.click(); h.play (185);
        check (h.waitFor (NovaAIMasterButtonState::Ready), juce::String ("auto-stops and analyses (state ") + name (h.p.getButtonState()) + ")");
    }

    std::cout << "\n[6] After a master, capture a new section and master again\n";
    {
        Host h (48000, 512);
        h.click(); h.play (6); h.click(); h.waitFor (NovaAIMasterButtonState::Ready);
        h.p.beginMaster (prefs); h.waitFor (NovaAIMasterButtonState::Complete);
        h.click();   // the big ring: what happens?
        pumpUntil ([] { return false; }, 300);
        std::cout << "        ring click after Complete -> " << name (h.p.getButtonState()) << "\n";
    }

    std::cout << (failures ? "\nFAILURES: " : "\nall passed") << (failures ? juce::String (failures) : juce::String()) << "\n";
    return failures ? 1 : 0;
}
