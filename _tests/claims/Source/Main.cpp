// Nova claims host.
//   NovaClaims --dump  <plugin.vst3>             list every control with its range and default
//   NovaClaims --run   <store-id> <plugin.vst3>  basics + that plugin's store claims; exit code = failures
#include "Host.h"
#include <iostream>

using namespace claims;

// Checks every plugin must pass, whatever it does.
static void basics (Plugin& pl, Report& r, const juce::String& id)
{
    const bool instrument = pl.numIn() == 0;
    pl.reset();

    // 1. silence in: nothing broken, nothing blowing up
    auto out = pl.run (silence (2));
    r.check (finite (out), "silence in: output has no NaN/inf");
    r.below (peakDb (out), 0, "silence in: no bursts", "dBFS");

    if (! instrument)
    {
        // 2. a normal-level tone at defaults: stays finite, stays sane
        pl.reset();
        out = pl.run (sine (440, 2, 0.25f));
        r.check (finite (out), "tone at defaults: no NaN/inf");
        r.below (peakDb (out), 6.5, "tone at defaults: no runaway level", "dBFS");
        r.above (rmsDb (out, (int) kSR), -80, "tone at defaults: audio comes out", "dBFS");

        // 3. a very hot signal (+6 dBFS) and drums: still finite
        pl.reset();
        out = pl.run (sine (100, 1, 2.0f));
        r.check (finite (out), "+6 dBFS input: no NaN/inf");
        pl.reset();
        out = pl.run (drumLoop (2));
        r.check (finite (out), "drums: no NaN/inf");
    }

    // 4. Bypass: the plugin's own Bypass and the host's (the last "Bypass" parameter, which the VST3
    //    wrapper adds when the plugin doesn't hand it one). Output equals input, at the reported latency.
    if (! instrument)
    {
        juce::Array<juce::AudioProcessorParameter*> bps;
        for (auto* q : pl.proc().getParameters())
            if (q->getName (100) == "Bypass" && q->getNumSteps() == 2) bps.add (q);
        for (int k = 0; k < bps.size(); ++k)
        {
            auto* bp = bps[k];
            const juce::String who = bps.size() > 1 ? (k == 0 ? "plugin Bypass" : "host Bypass") : "Bypass";
            pl.reset(); bp->setValueNotifyingHost (1.f); pl.settle();
            const auto in = pink (1.5, 0.1f);
            out = pl.run (in);
            const int rep = std::max (pl.latency(), 0);
            double best = 1e9; int lag = 0;
            for (int l = 0; l < rep + 4200; ++l)
            {
                const int skip = (int) (0.3 * kSR);   // allow a short bypass crossfade
                const int n = in.getNumSamples() - l - skip;
                if (n < 1000) break;
                Buffer a (2, n), b (2, n);
                for (int c = 0; c < 2; ++c) { a.copyFrom (c, 0, out, c, l + skip, n); b.copyFrom (c, 0, in, c, skip, n); }
                const double d = diffDb (b, a); if (d < best) { best = d; lag = l; }
                if (best < -100) break;
            }
            r.below (best, -40, who + " passes the input through unchanged (difference)", "dB");
            r.check (std::abs (lag - rep) <= 2, who + " timing matches the latency it reports", "audio at " + juce::String (lag) + ", reports " + juce::String (rep) + " samples");
            bp->setValueNotifyingHost (0.f); pl.settle();
        }
    }

    // 4a. the processed audio arrives at the latency the plugin reports (what DAW delay compensation relies on)
    if (! instrument)
    {
        pl.reset();
        const auto in = pink (2, 0.05f);
        const auto o = pl.run (in);
        const int rep = std::max (pl.latency(), 0);
        const int from = (int) (0.6 * kSR), len = (int) (0.5 * kSR);
        const float* x = in.getReadPointer (0); const float* y = o.getReadPointer (0);
        double bestC = -1; int lag = 0;
        for (int l = 0; l < rep + 4200 && from + l + len < o.getNumSamples(); ++l)
        {
            double c = 0, ex = 0, ey = 0;
            for (int i = 0; i < len; ++i) { c += x[from + i] * y[from + l + i]; ex += x[from + i] * x[from + i]; ey += y[from + l + i] * y[from + l + i]; }
            c /= std::sqrt (ex * ey + 1e-30);
            if (c > bestC) { bestC = c; lag = l; }
        }
        const juce::String det = "audio at " + juce::String (lag) + ", reports " + juce::String (rep) + " samples, corr " + juce::String (bestC, 2);
        // below ~0.8 the output is phase-rotated (all-pass crossovers) or reshaped, and the peak is not a delay
        if (bestC > 0.8) r.check (std::abs (lag - rep) <= 3, "processed audio arrives at the reported latency (delay compensation)", det);
        else std::cout << "  (info) output too different from the input to time it: " << det << std::endl;
        pl.reset();
    }

    // 4b. a Mix control: at 0% the dry signal must come out at the reported latency, the same place the
    //     host expects the wet. A dry path that skips the plugin's delay blends out of time (comb filtering).
    if (! instrument)
        if (auto* mx = pl.find ("Mix"); mx != nullptr && mx->getNumSteps() > 2)
        {
            const auto in = pink (2, 0.1f);
            pl.reset(); pl.setNorm ("Mix", 0.f);
            const auto m0 = pl.run (in);
            const int rep = std::max (pl.latency(), 0);
            const int from = (int) (0.5 * kSR), len = (int) (0.5 * kSR);
            const float* x = in.getReadPointer (0); const float* y = m0.getReadPointer (0);
            double bestC = -1; int lag = 0;
            for (int l = 0; l < rep + 4200 && from + l + len < m0.getNumSamples(); ++l)
            {
                double c = 0, ex = 0, ey = 0;
                for (int i = 0; i < len; ++i) { c += x[from + i] * y[from + l + i]; ex += x[from + i] * x[from + i]; ey += y[from + l + i] * y[from + l + i]; }
                c /= std::sqrt (ex * ey + 1e-30);
                if (c > bestC) { bestC = c; lag = l; }
            }
            const juce::String det = "dry at " + juce::String (lag) + ", reports " + juce::String (rep) + " samples, corr " + juce::String (bestC, 2);
            if (bestC > 0.8) r.check (std::abs (lag - rep) <= 2, "Mix 0%: dry comes out at the reported latency (so Mix blends in time)", det);
            else std::cout << "  (info) Mix 0% output is phase-rotated, not timed: " << det << std::endl;
            pl.setNorm ("Mix", 1.f); pl.reset();
        }

    // 5. state round trip: move every control, save, reset, restore, compare
    {
        juce::Random rnd (42);
        std::vector<float> want;
        for (auto* q : pl.proc().getParameters())
        {
            if (q->getName (100).startsWith ("MIDI CC ")) { want.push_back (-1); continue; }
            // Rack: a slot's Mix/Bypass are saved with the plugin in that slot; the test rack is empty
            if (id == "nova-rack" && q->getName (100).startsWith ("Slot ")) { want.push_back (-1); continue; }
            const float v = (q->getName (100).containsIgnoreCase ("bypass")) ? 0.f : rnd.nextFloat();
            q->setValueNotifyingHost (v); want.push_back (0);
        }
        pl.settle();   // the plugin applies them (a preset selector may rewrite others)
        { size_t k = 0; for (auto* q : pl.proc().getParameters()) { if (want[k] >= 0) want[k] = q->getValue(); ++k; } }
        const auto saved = pl.state();
        pl.reset();
        pl.restore (saved);
        int bad = 0; juce::String first;
        int i = 0;
        for (auto* q : pl.proc().getParameters())
        {
            if (want[(size_t) i] >= 0 && std::abs (q->getValue() - want[(size_t) i]) > 0.01f
                && q->getText (want[(size_t) i], 32) != q->getCurrentValueAsText()) { if (! bad++) first = q->getName (40);
                if (bad <= 4) first << (bad > 1 ? juce::String (", ") + q->getName (40) : juce::String()) << " [" << q->getText (want[(size_t) i], 20) << " -> " << q->getCurrentValueAsText() << "]"; }
            ++i;
        }
        r.check (bad == 0, "saved sessions reload every control", bad ? juce::String (bad) + " differ, first: " + first : juce::String (i) + " controls");
        // random settings must not break the audio either
        out = instrument ? pl.runMidiNotes ({ { 0.1, 60, 100, 1.0 } }, 2) : pl.run (drumLoop (2));
        r.check (finite (out), "random settings: no NaN/inf");
        pl.reset();
    }

    // 6. other sample rates
    for (double rate : { 44100.0, 96000.0 })
    {
        pl.proc().releaseResources(); pl.proc().prepareToPlay (rate, kBlock);
        out = instrument ? pl.runMidiNotes ({ { 0.1, 60, 100, 0.5 } }, 1) : pl.run (sine (440, 1, 0.25f, rate));
        r.check (finite (out), "runs at " + juce::String (rate / 1000.0, 1) + " kHz without NaN/inf");
    }
    pl.proc().releaseResources(); pl.proc().prepareToPlay (kSR, kBlock); pl.reset();
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::StringArray args; for (int i = 1; i < argc; ++i) args.add (argv[i]);

    if (args.size() == 2 && args[0] == "--dump")
    {
        juce::String err; auto pl = Plugin::load (juce::File (args[1]), err);
        if (! pl) { std::cout << "LOAD FAILED: " << err << std::endl; return 2; }
        std::cout << pl->proc().getName() << "  in " << pl->numIn() << " out " << pl->numOut() << "  latency " << pl->latency()
                  << "  midi-in " << (pl->proc().acceptsMidi() ? "yes" : "no") << "\n" << pl->dumpParams();
        return 0;
    }
    if (args.size() == 2 && args[0] == "--gain")
    {   // level change at defaults on quiet pink noise and a quiet tone (finds hidden level boosts)
        juce::String err; auto pl = Plugin::load (juce::File (args[1]), err);
        if (! pl) { std::cout << "LOAD FAILED" << std::endl; return 2; }
        if (pl->numIn() == 0) { std::cout << "instrument" << std::endl; return 0; }
        pl->reset();
        const auto pn = pink (4, 0.03f), tn = sine (1000, 4, 0.03f);
        auto o = pl->run (pn); pl->reset(); auto t = pl->run (tn);
        const int from = (int) (1.5 * kSR);
        std::cout << "pink " << juce::String (rmsDb (o, from) - rmsDb (pn, from), 1) << " dB  tone " << juce::String (rmsDb (t, from) - rmsDb (tn, from), 1)
                  << " dB  40Hz " << juce::String (bandDb (o, 32, 50, from) - bandDb (pn, 32, 50, from), 1) << " dB  8k " << juce::String (bandDb (o, 6400, 10000, from) - bandDb (pn, 6400, 10000, from), 1) << " dB" << std::endl;
        return 0;
    }
    if (args.size() == 3 && args[0] == "--run")
    {
        const auto id = args[1];
        Report r; r.begin (id);
        juce::String err; auto pl = Plugin::load (juce::File (args[2]), err);
        if (! r.check (pl != nullptr, "loads", err)) return 1;
        std::cout << "-- basics" << std::endl;
        basics (*pl, r, id);
        if (auto it = specs().find (id); it != specs().end())
        {
            std::cout << "-- store claims" << std::endl;
            pl->reset();
            it->second (*pl, r);
        }
        else std::cout << "-- (no store-claim checks written for " << id << ")" << std::endl;
        int fails = 0; for (auto& x : r.results) if (! x.pass) ++fails;
        std::cout << "RESULT " << id << " " << (r.results.size() - (size_t) fails) << "/" << r.results.size() << " pass" << std::endl;
        return fails;
    }
    std::cout << "usage: NovaClaims --dump <plugin.vst3> | --run <store-id> <plugin.vst3>" << std::endl;
    return 2;
}
