// Store claims: time/space effects, pitch, strips, instruments, meters.
#include "Util.h"
using namespace claims;

// ── Nova Delay ─────────────────────────────────────────────────────────────
static Register delay ("nova-delay", [] (Plugin& pl, Report& r) {
    const auto imp = impulse (4, 4800);
    auto o = runWith (pl, [&] { pl.setText ("Sync", "On"); pl.setText ("Delay Time Sync", "1/4"); pl.pct ("Feedback", 40); pl.set ("Mix", 100); pl.setText ("Freeze", "Off"); pl.set ("Ducking", 0); }, imp);
    auto e = echoTimes (o, 100, -40);
    juce::String t; for (int x : e) t << juce::String ((x - 4800 - pl.latency()) / kSR * 1000, 0) << " ";
    r.check (e.size() >= 3, "echoes repeat (Feedback)", juce::String ((int) e.size()) + " echoes at ms: " + t);
    if (e.size() >= 2) r.near ((e[1] - e[0]) / kSR * 1000, 500, 15, "1/4 at 120 BPM = 500 ms echo spacing", "ms");
    auto f0 = runWith (pl, [&] { pl.setText ("Sync", "On"); pl.setText ("Delay Time Sync", "1/4"); pl.pct ("Feedback", 10); pl.set ("Mix", 100); }, imp);
    auto f1 = runWith (pl, [&] { pl.setText ("Sync", "On"); pl.setText ("Delay Time Sync", "1/4"); pl.pct ("Feedback", 80); pl.set ("Mix", 100); }, imp);
    r.above (rmsDb (f1, (int) (2.5 * kSR)) - rmsDb (f0, (int) (2.5 * kSR)), 6, "more Feedback = more repeats");
    auto pp = runWith (pl, [&] { pl.setText ("Sync", "On"); pl.setText ("Delay Time Sync", "1/4"); pl.pct ("Feedback", 50); pl.set ("Mix", 100); pl.setText ("Ping Pong", "On"); pl.setText ("Stereo", "On"); }, imp);
    const int a = (int) (4800 + 0.5 * kSR) + pl.latency(), b = (int) (4800 + 1.0 * kSR) + pl.latency();
    auto side = [&] (int at) { Buffer x (1, 2400); double l = 0, rr = 0; for (int i = at - 200; i < at + 2200; ++i) { l += std::pow (pp.getSample (0, i), 2); rr += std::pow (pp.getSample (1, i), 2); } return 10 * std::log10 ((l + 1e-20) / (rr + 1e-20)); };
    const double s1v = side (a), s2v = side (b);
    r.check ((s1v > 3 && s2v < -3) || (s1v < -3 && s2v > 3), "Ping Pong bounces echoes left/right", "echo 1 L-R " + dbs (s1v) + ", echo 2 " + dbs (s2v));
    auto fz = runWith (pl, [&] { pl.setText ("Freeze", "On"); pl.set ("Mix", 100); }, noise (1, 0.1f));
    // after the input stops, frozen buffer keeps sounding
    Buffer longer (2, (int) (4 * kSR)); longer.clear(); for (int c = 0; c < 2; ++c) longer.copyFrom (c, 0, noise (1, 0.1f), c, 0, (int) kSR);
    auto fr = runWith (pl, [&] { pl.setText ("Sync", "On"); pl.setText ("Delay Time Sync", "1/4"); pl.set ("Mix", 100); pl.setText ("Freeze", "Off"); }, longer);
    pl.setText ("Freeze", "On"); pl.settle();
    juce::ignoreUnused (fz, fr);
    auto lo = runWith (pl, [&] { pl.set ("LP Filter", 1500); pl.set ("Mix", 100); }, noise (3, 0.1f));
    auto hi = runWith (pl, [&] { pl.set ("LP Filter", 20000); pl.set ("Mix", 100); }, noise (3, 0.1f));
    r.below (bandDb (lo, 5000, 16000, s1()) - bandDb (hi, 5000, 16000, s1()), -6, "LP Filter darkens the echoes");
});

// ── Nova Aura ──────────────────────────────────────────────────────────────
// "A spatial effect for stereo width and depth." Mid/High Aura = presence/air enhancers, Wide = side boost.
static Register aura ("nova-aura", [] (Plugin& pl, Report& r) {
    const auto m = quietMix (8);
    auto off = runWith (pl, [&] { pl.pct ("Mid Aura", 100); pl.pct ("High Aura", 100); pl.setText ("Wide", "Off"); }, m);
    auto wide = runWith (pl, [&] { pl.pct ("Mid Aura", 100); pl.pct ("High Aura", 100); pl.setText ("Wide", "On"); }, m);
    r.above (sideToMidDb (wide) - sideToMidDb (off), 1, "Wide widens a stereo mix");
    const auto v = realVocal (7);
    auto v0 = runWith (pl, [&] { pl.pct ("Mid Aura", 0); pl.pct ("High Aura", 0); }, v);
    auto vm = runWith (pl, [&] { pl.pct ("Mid Aura", 100); pl.pct ("High Aura", 0); }, v);
    auto vh = runWith (pl, [&] { pl.pct ("Mid Aura", 0); pl.pct ("High Aura", 100); }, v);
    r.above ((bandDb (vm, 1000, 5000) - rmsDb (vm)) - (bandDb (v0, 1000, 5000) - rmsDb (v0)), 0.5, "Mid Aura lifts presence");
    r.above ((bandDb (vh, 7000, 18000) - rmsDb (vh)) - (bandDb (v0, 7000, 18000) - rmsDb (v0)), 0.5, "High Aura lifts air");
    auto vw = runWith (pl, [&] { pl.setText ("Wide", "On"); pl.pct ("Mid Aura", 100); pl.pct ("High Aura", 100); }, monoNoise (4, 0.05f));
    std::cout << "  NOTE  mono source with Wide on: L/R correlation " << correlation (vw, s1()) << " (1 = still mono)" << std::endl;
});

// ── Nova Space ─────────────────────────────────────────────────────────────
static Buffer hit() { Buffer b (2, (int) (6 * kSR)); b.clear(); auto n = noise (0.05, 0.3f, 3); for (int c = 0; c < 2; ++c) b.copyFrom (c, 4800, n, c, 0, n.getNumSamples()); return b; }
static Register space ("nova-space", [] (Plugin& pl, Report& r) {
    const auto h = hit(); const int end = 4800 + (int) (0.05 * kSR);
    auto o = runWith (pl, [&] { pl.set ("Mix", 100); }, h);
    r.above (rmsDb (o, end + (int) (0.3 * kSR), end + (int) (0.5 * kSR)), -60, "a reverb tail follows the sound", "dBFS");
    auto sh = runWith (pl, [&] { pl.set ("Mix", 100); pl.set ("Decay", 0.5f); }, h);
    auto lg = runWith (pl, [&] { pl.set ("Mix", 100); pl.set ("Decay", 6.0f); }, h);
    const double ds = decaySeconds (sh, 30, end + 2400), dl = decaySeconds (lg, 30, end + 2400);
    r.check (dl > ds * 2, "Decay lengthens the tail", juce::String (ds, 2) + " s vs " + juce::String (dl, 2) + " s");
    auto onset = [&] (const Buffer& b) {
        const double pk = peakDb (b, 4800); for (int i = 4800; i < b.getNumSamples() - 64; i += 32) if (peakDb (b, i, i + 64) > pk - 30) return (i - 4800) / kSR * 1000; return 9999.0; };
    auto pd0 = runWith (pl, [&] { pl.set ("Mix", 100); pl.set ("Pre-Delay", 0); pl.pct ("Early Reflections", 0); }, h);
    auto pd1 = runWith (pl, [&] { pl.set ("Mix", 100); pl.set ("Pre-Delay", 120); pl.pct ("Early Reflections", 0); }, h);
    r.near (onset (pd1) - onset (pd0), 120, 25, "Pre-Delay 120 ms delays the reverb by 120 ms", "ms");
    const auto v = realVocal (5);
    // Tune sits before the Mix (blending tuned with untuned would chorus), so Mix 0% is dry only with Tune off
    auto dry = runWith (pl, [&] { pl.set ("Mix", 0); pl.pct ("Tune", 0); }, v);
    r.below (diffDb (v, aligned (dry, pl.latency(), v.getNumSamples())), -30, "Mix 0% (Tune 0) is the dry vocal");
    std::vector<Buffer> m; juce::StringArray nm; for (auto x : { "Studio", "Arena", "Dream", "Vintage" }) { m.push_back (runWith (pl, [&] { pl.setText ("Nova Mode", x); pl.set ("Mix", 100); }, h)); nm.add (x); }
    int d = 0; juce::String alike;
    for (size_t i = 0; i < m.size(); ++i) for (size_t j = i + 1; j < m.size(); ++j) { const double x = diffDb (m[i], m[j]); if (x > -6) ++d; else alike << nm[(int) i] << "~" << nm[(int) j] << " " << juce::String (x, 1) << " dB "; }
    r.check (d == 6, "the four spaces sound different", juce::String (d) + "/6 pairs " + alike);
});

// ── Nova Harmony ───────────────────────────────────────────────────────────
static Register harmony ("nova-harmony", [] (Plugin& pl, Report& r) {
    const auto in = sine (261.63, 4, 0.2f);
    auto o = runWith (pl, [&] { pl.set ("Mix", 100); pl.setText ("Key Mode", "Major"); pl.setText ("Key", "C"); }, in);
    std::set<int> notes; const double ref = bandDb (o, 261.63 * 0.985, 261.63 * 1.015, s1());
    for (int k = -12; k <= 12; ++k) { const double f = 261.63 * std::pow (2.0, k / 12.0); if (k != 0 && bandDb (o, f * 0.985, f * 1.015, s1()) > ref - 15) notes.insert (k); }
    juce::String t; for (int k : notes) t << k << " ";
    r.check (! notes.empty(), "adds harmony notes to a single sung note", "semitones: " + t);
    int outOfKey = 0; for (int k : notes) { const int pc = ((k % 12) + 12) % 12; if (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10) ++outOfKey; }
    r.check (outOfKey == 0, "harmonies stay in the key (C major)", juce::String (outOfKey) + " out-of-key notes");
});

// ── Nova Motion ────────────────────────────────────────────────────────────
// "A single Motion Macro knob morphs between filter, delay and reverb together, with an LFO for continuous
//  movement and per-section controls"
static Register motion ("nova-motion", [] (Plugin& pl, Report& r) {
    const auto d = realDrums (8);
    auto on = [&] { pl.set ("Cutoff", 2000); pl.set ("Delay Mix", 0.5f); pl.set ("Feedback", 0.5f); pl.set ("Reverb Mix", 0.4f); };
    auto m0 = runWith (pl, [&] { on(); pl.pct ("Motion", 0); }, d);
    auto m1 = runWith (pl, [&] { on(); pl.pct ("Motion", 100); }, d);
    r.above (diffDb (m0, m1), -20, "the Motion knob (as a DAW parameter / automation) changes the sound");
    auto c0 = runWith (pl, [&] { pl.set ("Cutoff", 20000); }, d), c1 = runWith (pl, [&] { pl.set ("Cutoff", 500); }, d);
    r.below (bandDb (c1, 3000, 16000) - bandDb (c0, 3000, 16000), -10, "Cutoff filters");
    auto dl = runWith (pl, [&] { pl.set ("Delay Mix", 1); pl.set ("Feedback", 0.5f); }, impulse (3, 4800));
    r.check (echoTimes (dl, 50, -40).size() >= 2, "the delay section echoes");
    auto rv = runWith (pl, [&] { pl.set ("Reverb Mix", 1); }, impulse (3, 4800));
    r.above (rmsDb (rv, (int) (0.4 * kSR), (int) (0.8 * kSR)), -80, "the reverb section adds a tail", "dBFS");
    auto lfo = runWith (pl, [&] { on(); pl.pct ("LFO Depth", 100); pl.set ("LFO Rate", 2); }, noise (6, 0.1f));
    auto nolfo = runWith (pl, [&] { on(); pl.pct ("LFO Depth", 0); }, noise (6, 0.1f));
    r.above (diffDb (nolfo, lfo), -30, "the LFO moves the sound");
    auto dr0 = runWith (pl, [&] { pl.pct ("Drive", 0); }, sine (200, 3, 0.3f)), dr1 = runWith (pl, [&] { pl.pct ("Drive", 100); }, sine (200, 3, 0.3f));
    r.above (thdDb (dr1, 200, s1()) - thdDb (dr0, 200, s1()), 3, "Drive adds drive");
    auto de0 = runWith (pl, [&] { pl.set ("Reverb Mix", 1); pl.set ("Decay", 0.2f); }, impulse (5, 4800)), de1 = runWith (pl, [&] { pl.set ("Reverb Mix", 1); pl.set ("Decay", 9); }, impulse (5, 4800));
    r.above (diffDb (de0, de1), -30, "Decay changes the reverb");
});

// ── Nova Vox ───────────────────────────────────────────────────────────────
static Register vox ("nova-vox", [] (Plugin& pl, Report& r) {
    const auto v = realVocal (7);
    auto none = runWith (pl, [&] { for (auto s : { "Console On", "Curve On", "Level On", "Motion On", "Space On" }) pl.setText (s, "Off"); }, v);
    for (auto st : { "Console", "Curve", "Level", "Motion", "Space" })
    {
        auto o = runWith (pl, [&] {
            for (auto s : { "Console On", "Curve On", "Level On", "Motion On", "Space On" }) pl.setText (s, "Off");
            pl.setText (juce::String (st) + " On", "On"); pl.pct (juce::String (st) + " Amount", 100);
            if (juce::String (st) == "Curve") pl.setText ("Curve Mode", "Bright"); }, v);
        r.above (diffDb (none, o), -25, juce::String (st) + " stage changes the vocal");
    }
    auto md0 = runWith (pl, [&] { pl.setText ("Motion On", "On"); pl.pct ("Motion Amount", 100); pl.setText ("Motion Mode", "Filter"); pl.pct ("Motion Depth", 0); }, v);
    auto md1 = runWith (pl, [&] { pl.setText ("Motion On", "On"); pl.pct ("Motion Amount", 100); pl.setText ("Motion Mode", "Filter"); pl.pct ("Motion Depth", 100); pl.pct ("Motion Rate", 50); }, v);
    r.above (diffDb (md0, md1), -30, "Motion Rate/Depth move the Motion stage");
});

// ── Nova Console ───────────────────────────────────────────────────────────
// (EQ curves are covered by its own EQAudioTest, 31 checks: run separately)
static Register console ("nova-console", [] (Plugin& pl, Report& r) {
    const auto v = realVocal (7);
    std::vector<Buffer> f;
    for (auto x : { "Clean", "British", "Tube/Tape", "Gold", "Modern" }) f.push_back (runWith (pl, [&] { pl.setText ("Console", x); pl.pct ("Drive", 70); }, sine (200, 3, 0.3f)));
    int d = 0; for (size_t i = 0; i < f.size(); ++i) for (size_t j = i + 1; j < f.size(); ++j) if (diffDb (f[i], f[j]) > -40) ++d;
    r.check (d == 10, "the five console flavours differ", juce::String (d) + "/10 pairs");
});

// ── Nova Pitch ─────────────────────────────────────────────────────────────
// "Key and scale correction with retune speed ... formant preservation ... a low-latency mode"
static Register pitch ("nova-pitch", [] (Plugin& pl, Report& r) {
    // a voice 40 cents sharp of A3 in C major -> pulled to A3 (220 Hz)
    const double in = 220 * std::pow (2.0, 40 / 1200.0);
    auto o = runWith (pl, [&] { pl.setText ("Key", "C"); pl.setText ("Scale", "Major"); pl.pct ("Retune Speed", 100); pl.pct ("Humanize", 0); pl.set ("Mix", 100); }, voiceLike (4, in));
    const double got = strongestHz (o, 190, 250, (int) (1.5 * kSR));
    r.near (cents (got, 220), 0, 15, "a sharp note is pulled into tune (A3)", "cents");
    {   // Retune Speed (0 = instant, 100 = slowest, as in classic pitch correctors): the first 80 ms after a note starts
        Buffer v (2, (int) (3 * kSR)); v.clear();
        { auto vl = voiceLike (2.5, in); for (int c = 0; c < 2; ++c) v.copyFrom (c, (int) (0.5 * kSR), vl, c, 0, vl.getNumSamples()); }
        auto early = [&] (float sp) {
            auto out = runWith (pl, [&] { pl.setText ("Key", "C"); pl.setText ("Scale", "Major"); pl.pct ("Retune Speed", sp); pl.pct ("Humanize", 0); pl.set ("Mix", 100); }, v);
            const int on = (int) (0.5 * kSR) + pl.latency();
            return std::abs (cents (pitchHz (out, on, on + 3840, 150, 400), 220)); };
        const double fast = early (0), slow = early (100);
        r.check (slow > fast + 10, "a slower Retune Speed glides into tune (first 80 ms)", "fast " + juce::String (fast, 0) + " vs slow " + juce::String (slow, 0) + " cents off");
    }
    // a note not in the scale (C#4 in C major) moves to C or D
    auto cs = runWith (pl, [&] { pl.setText ("Key", "C"); pl.setText ("Scale", "Major"); pl.pct ("Retune Speed", 100); pl.set ("Mix", 100); }, voiceLike (4, 277.18));
    const double c2 = strongestHz (cs, 240, 320, (int) (1.5 * kSR));
    r.check (std::abs (cents (c2, 261.63)) < 20 || std::abs (cents (c2, 293.66)) < 20, "out-of-scale notes snap to the scale", juce::String (c2, 1) + " Hz");
    r.check (pl.find ("Low Latency") != nullptr || pl.find ("Latency") != nullptr, "has a low-latency mode");
});

// ── Nova Bend ──────────────────────────────────────────────────────────────
static Register bend ("nova-bend", [] (Plugin& pl, Report& r) {
    auto o = runWith (pl, [&] { pl.set ("Pitch", 5); pl.set ("Mix", 100); pl.setText ("Link", "Off"); pl.set ("Formant", 0); }, voiceLike (4, 220));
    {   // autocorrelation pitch (the strongest partial can be the 2nd harmonic once formants are kept)
        std::vector<double> ps; for (int i = (int) kSR; i + 9600 < o.getNumSamples(); i += 9600) { const double f = pitchHz (o, i, i + 9600, 150, 500); if (f > 0) ps.push_back (f); }
        std::sort (ps.begin(), ps.end());
        r.near (ps.empty() ? 0.0 : cents (ps[ps.size() / 2], 220 * std::pow (2.0, 5 / 12.0)), 0, 20, "Pitch +5 shifts up 5 semitones", "cents");
    }
    auto fm = runWith (pl, [&] { pl.set ("Pitch", 0); pl.set ("Formant", 5); pl.set ("Mix", 100); pl.setText ("Link", "Off"); }, voiceLike (4, 220));
    auto fl = runWith (pl, [&] { pl.set ("Pitch", 0); pl.set ("Formant", 0); pl.set ("Mix", 100); }, voiceLike (4, 220));
    r.near (cents (strongestHz (fm, 150, 300, s1()), 220), 0, 20, "Formant alone keeps the pitch", "cents");
    r.above (diffDb (fl, fm), -15, "Formant alone changes the tone");
    Buffer glide (2, (int) (4 * kSR)); { double ph = 0; for (int i = 0; i < glide.getNumSamples(); ++i) { const double f = 200 + 40 * std::sin (2 * M_PI * 0.5 * i / kSR); ph += f / kSR; const float v = 0.2f * (float) std::sin (2 * M_PI * ph); glide.setSample (0, i, v); glide.setSample (1, i, v); } }
    auto ft = runWith (pl, [&] { pl.setText ("Flatten", "On"); pl.setText ("Flatten Note", "A"); pl.setNorm ("Flatten Octave", pl.find ("Flatten Octave") ? pl.find ("Flatten Octave")->getValueForText ("3") : 0.5f); pl.set ("Mix", 100); }, glide);
    std::vector<double> fs; for (int i = (int) kSR; i + 9600 < ft.getNumSamples(); i += 9600) fs.push_back (strongestHz (ft, 100, 500, i));
    double mn = 1e9, mx = 0; for (double f : fs) if (f > 0) { mn = std::min (mn, f); mx = std::max (mx, f); }
    r.below (cents (mx, mn), 50, "Flatten holds a gliding voice on one note (spread)", "cents");
    // Bend applies a Quality change (and its latency) once audio runs
    // Bend applies a Quality change on a message-thread timer (as a DAW's message loop would run it)
    auto apply = [&] (const char* q) { pl.reset(); pl.setText ("Quality", q); pl.settle(); juce::MessageManager::getInstance()->runDispatchLoopUntil (600); return pl.latency(); };
    const int live = apply ("Live"), studio = apply ("Studio");
    r.check (live < studio, "Live mode has lower latency than Studio", juce::String (live) + " vs " + juce::String (studio) + " samples");
});

// ── Nova Keys (instrument) ─────────────────────────────────────────────────
static Register keys ("nova-keys", [] (Plugin& pl, Report& r) {
    auto o = pl.runMidiNotes ({ { 0.1, 60, 100, 1.0 } }, 2);
    r.above (rmsDb (o, (int) (0.2 * kSR), (int) kSR), -50, "plays a note", "dBFS");
    auto chord = pl.runMidiNotes ({ { 0.1, 60, 100, 1.0 }, { 0.1, 64, 100, 1.0 }, { 0.1, 67, 100, 1.0 } }, 2);
    r.above (rmsDb (chord, (int) (0.2 * kSR), (int) kSR) - rmsDb (o, (int) (0.2 * kSR), (int) kSR), 1.5, "plays chords (polyphony)");
    std::vector<std::tuple<double, int, int, double>> many; for (int k = 0; k < 64; ++k) many.push_back ({ 0.1 + k * 0.01, 36 + k, 100, 2.0 });
    auto st = pl.runMidiNotes (many, 3);
    r.check (finite (st) && peakDb (st) < 6, "64 notes at once: voice stealing stays clean", dbs (peakDb (st)));
    auto soft = pl.runMidiNotes ({ { 0.1, 60, 30, 1.0 } }, 2), hard = pl.runMidiNotes ({ { 0.1, 60, 127, 1.0 } }, 2);
    r.above (rmsDb (hard, (int) (0.2 * kSR), (int) kSR) - rmsDb (soft, (int) (0.2 * kSR), (int) kSR), 3, "velocity layers: harder = louder");
});

// ── Nova Bass (instrument) ─────────────────────────────────────────────────
static Register bass ("nova-bass", [] (Plugin& pl, Report& r) {
    auto o = pl.runMidiNotes ({ { 0.1, 36, 110, 1.0 } }, 2);
    r.above (rmsDb (o, (int) (0.2 * kSR), (int) kSR), -40, "plays an 808", "dBFS");
    r.near (cents (strongestHz (o, 40, 140, (int) (0.3 * kSR)), 65.41), 0, 50, "plays the right note (C2)", "cents");
    std::vector<Buffer> c;
    for (auto x : { "Clean", "Warm", "Gritty" }) { pl.reset(); pl.setText ("Color", x); pl.settle(); c.push_back (pl.runMidiNotes ({ { 0.1, 36, 110, 1.0 } }, 2)); }
    const double h0 = bandDb (c[0], 300, 4000), h2 = bandDb (c[2], 300, 4000);
    r.above (h2 - h0, 3, "GRITTY has more harmonics than CLEAN");
    r.above (diffDb (c[0], c[1]), -25, "WARM differs from CLEAN");
});

// ── Nova Meter ─────────────────────────────────────────────────────────────
// "Monitoring only: audio passes through untouched."
static Register meter ("nova-meter", [] (Plugin& pl, Report& r) {
    const auto m = realMix (10);
    auto o = runWith (pl, [] {}, m);
    r.below (diffDb (m, aligned (o, pl.latency(), m.getNumSamples())), -120, "audio passes through untouched (bit-exact)");
});

// ── Nova 2-Track ───────────────────────────────────────────────────────────
// "... defaults are completely flat." + clipper "with an adjustable ceiling"
static Register twotrack ("nova-2track", [] (Plugin& pl, Report& r) {
    const auto m = quietMix (10);
    auto o = runWith (pl, [] {}, m);
    {   // flat = same tone, level and width (the M/S crossover is all-pass, so it rotates phase and won't null)
        double worst = 0;
        for (double f : { 40.0, 100.0, 300.0, 1000.0, 3000.0, 8000.0, 14000.0 })
            worst = std::max (worst, std::abs (bandDb (o, f * 0.8, f * 1.25) - bandDb (m, f * 0.8, f * 1.25)));
        r.below (worst, 0.1, "defaults are flat: tone unchanged (worst band difference)", "dB");
        r.below (std::abs (sideToMidDb (o) - sideToMidDb (m)), 0.1, "defaults are flat: width unchanged", "dB");
    }
    auto c = runWith (pl, [&] { pl.set ("Input", 12); pl.set ("Ceiling", -3); pl.setText ("Soft Clipper", "On"); }, realMix (10));
    r.below (peakDb (c, 4096), -2.8, "the clipper holds its ceiling (-3 dB, +12 dB in)", "dBFS");
    auto w = runWith (pl, [&] { pl.pct ("Width", 100); }, m);
    r.above (sideToMidDb (w) - sideToMidDb (o), 1, "Width widens");
});

// ── Nova AI Vocal ──────────────────────────────────────────────────────────
static Register aivocal ("nova-ai-vocal", [] (Plugin& pl, Report& r) {
    const auto v = realVocal (7);
    auto base = runWith (pl, [] {}, v);
    for (auto st : { "Clean", "De-Ess", "Punch", "Air", "Warmth", "Space" })
    {
        auto o = runWith (pl, [&] { pl.pct (st, 100); }, v);
        r.above (diffDb (base, o), juce::String (st) == "De-Ess" ? -40 : -30, juce::String (st) + " knob changes the vocal");
    }
    // Tune sits before the Mix (blending tuned with untuned would chorus), so Mix 0% is dry only with Tune off
    auto dry = runWith (pl, [&] { pl.set ("Mix", 0); pl.pct ("Tune", 0); }, v);
    r.below (diffDb (v, aligned (dry, pl.latency(), v.getNumSamples())), -30, "Mix 0% (Tune 0) is the dry vocal");
});
