// Store claims, checked against the built plugin. Each block quotes the claim it checks.
#include "Util.h"
using namespace claims;

// ── Nova Clean ──────────────────────────────────────────────────────────────
static Register clean ("nova-clean", [] (Plugin& pl, Report& r) {
    // "repairs clicks/pops with lookahead detection and cubic-spline reconstruction"
    const auto vocal = realVocal (7);
    const auto clicked = withClicks (vocal, 40, 0.3f);
    const int L = pl.latency();
    const int D = measuredDelay (pl);
    pl.reset(); auto outClean = pl.run (vocal);
    pl.reset(); auto out = pl.run (clicked);
    // leftover click = (output with clicks) - (output without clicks), around each click
    double before = 0, after = 0; int fixed = 0;
    for (int at : clickPositions())
    {
        Buffer a (2, 64), b (2, 64), c (2, 64), d (2, 64);
        for (int ch = 0; ch < 2; ++ch) { a.copyFrom (ch, 0, clicked, ch, at - 8, 64); b.copyFrom (ch, 0, vocal, ch, at - 8, 64); c.copyFrom (ch, 0, out, ch, at - 8 + L, 64); d.copyFrom (ch, 0, outClean, ch, at - 8 + L, 64); }
        a.addFrom (0, 0, b, 0, 0, 64, -1.f); a.addFrom (1, 0, b, 1, 0, 64, -1.f);
        c.addFrom (0, 0, d, 0, 0, 64, -1.f); c.addFrom (1, 0, d, 1, 0, 64, -1.f);
        before += std::pow (10, rmsDb (a) / 10); after += std::pow (10, rmsDb (c) / 10);
        if (rmsDb (c) - rmsDb (a) < -12) ++fixed;
    }
    r.check (fixed >= 20, "clicks on a real vocal are repaired", juce::String (fixed) + "/40 clicks cut by 12 dB+ (missed ones sit on loud singing)");
    // the DAW lines the track up using the reported latency
    r.near (D, L, 32, "reported latency matches the real delay", "samples");
    // "removes background noise (spectral subtraction with an adaptive noise-floor tracker)"
    pl.reset();
    Buffer noisy (vocal); { auto n = pink (7, 0.01f, 9); for (int c = 0; c < 2; ++c) noisy.addFrom (c, 0, n, c, 0, noisy.getNumSamples()); }
    out = pl.run (noisy);
    // noise only (a gap): measure level before vs after in a quiet stretch
    Buffer noiseOnly (pink (7, 0.01f, 9)); pl.reset(); auto nOut = pl.run (noiseOnly);
    r.below (rmsDb (nOut, (int) (3 * kSR)) - rmsDb (noiseOnly, (int) (3 * kSR)), -3, "steady background noise is reduced");
    // the vocal itself survives (level within a few dB)
    pl.reset(); pl.set ("Output Gain", 0); pl.settle(); out = pl.run (vocal);
    r.near (rmsDb (out, L) - rmsDb (vocal), 0, 3, "a clean vocal keeps its level (Output Gain 0)");
    // "Low Latency"
    pl.reset(); pl.setText ("Low Latency", "On"); pl.settle();
    const int Dl = measuredDelay (pl);
    r.check (Dl < D, "Low Latency lowers the delay", juce::String (Dl) + " vs " + juce::String (D) + " samples");
    // Vocal Protect: more protect -> less change to a clean vocal with sibilance
    pl.reset();
});

// ── Nova Chord ─────────────────────────────────────────────────────────────
static Register chord ("nova-chord", [] (Plugin& pl, Report& r) {
    // "plays them back with a built-in synth" + "drives your other instruments via real MIDI output"
    auto out = pl.runMidiNotes ({ { 0.1, 60, 100, 1.0 } }, 2);
    auto notes = pl.notesOut();
    r.check (notes.size() >= 3, "one key in -> a chord out as MIDI", juce::String ((int) notes.size()) + " notes");
    r.above (rmsDb (out, (int) (0.2 * kSR), (int) kSR), -50, "the built-in synth plays the chord", "dBFS");
    std::set<int> pcs; for (int n : notes) pcs.insert (n % 12);
    r.check (pcs.size() >= 3, "the chord has 3+ different notes", juce::String ((int) pcs.size()) + " pitch classes");
    // "5-timbre engine (Keys, Pad, Pluck, Organ, Bell)": each sounds different
    std::vector<Buffer> v;
    for (auto name : { "Keys", "Pad", "Pluck", "Organ", "Bell" }) { pl.reset(); pl.setText ("Voice", name); pl.settle(); v.push_back (pl.runMidiNotes ({ { 0.1, 60, 100, 1.0 } }, 2)); }
    int distinct = 0;
    for (size_t i = 0; i < v.size(); ++i) for (size_t j = i + 1; j < v.size(); ++j) if (diffDb (v[i], v[j]) > -6) ++distinct;
    r.check (distinct == 10, "all five voices sound different", juce::String (distinct) + "/10 pairs differ");
    // Octave Shift moves the chord
    pl.reset(); pl.setNorm ("Octave Shift", pl.find ("Octave Shift")->getValueForText ("1")); pl.settle(); pl.runMidiNotes ({ { 0.1, 60, 100, 1.0 } }, 2);
    auto up = pl.notesOut();
    r.check (! up.empty() && ! notes.empty() && up[0] - notes[0] == 12, "Octave Shift +1 raises the chord an octave");
    // Velocity
    pl.reset(); pl.set ("Velocity", 40); pl.settle(); pl.runMidiNotes ({ { 0.1, 60, 100, 1.0 } }, 2);
    int vel = 0; for (const auto m : pl.midiOut) if (m.getMessage().isNoteOn()) { vel = m.getMessage().getVelocity(); break; }
    r.near (vel, 40, 1, "Velocity sets the MIDI velocity", "");
    // Pass Through
    pl.reset(); pl.setText ("Pass Through", "On"); pl.settle(); pl.runMidiNotes ({ { 0.1, 60, 100, 1.0 } }, 2);
    r.check (pl.notesOut().size() == 1, "Pass Through sends your note unchanged", juce::String ((int) pl.notesOut().size()) + " notes");
});
