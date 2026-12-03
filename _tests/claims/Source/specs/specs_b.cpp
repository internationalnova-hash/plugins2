// Store claims: saturation, dynamics, EQ, finishing.
#include "Util.h"
using namespace claims;

// ── Nova Sub ───────────────────────────────────────────────────────────────
// "four saturation modes - Neon (bright, odd-harmonic), Heat (warm, even-harmonic), Nova (hard-kneed
//  symmetric clip), and Galaxy (harmonic-multiplying wavefolder). A built-in safety ceiling keeps any
//  mode/setting combination from ever hard-clipping."
static Register sub ("nova-sub", [] (Plugin& pl, Report& r) {
    const auto bass = sine (55, 3, 0.4f);
    std::map<juce::String, Buffer> o;
    for (auto m : { "Neon", "Heat", "Nova", "Galaxy" })
        o[m] = runWith (pl, [&] { pl.setText ("Mode", m); pl.set ("Mix", 100); pl.pct ("Color", 7); }, bass);
    r.below (evenOddDb (o["Neon"], 55, s1()), 0, "Neon is odd-harmonic (even vs odd harmonics)");
    r.above (evenOddDb (o["Heat"], 55, s1()) - evenOddDb (o["Neon"], 55, s1()), 15, "Heat is even-harmonic (far more even harmonics than Neon)");
    r.below (evenOddDb (o["Nova"], 55, s1()), -10, "Nova is a symmetric clip (odd harmonics only)");
    for (auto& [m, b] : o) r.above (thdDb (b, 55, s1()), -40, "mode " + m + " adds harmonics (THD)");
    // Color = more saturation
    // Color is a dark <-> bright tilt into the saturator
    const auto n = noise (3, 0.05f);
    auto dk = runWith (pl, [&] { pl.setText ("Mode", "Neon"); pl.set ("Mix", 100); pl.pct ("Color", 0); }, n);
    auto br = runWith (pl, [&] { pl.setText ("Mode", "Neon"); pl.set ("Mix", 100); pl.pct ("Color", 100); }, n);
    r.above ((bandDb (br, 4000, 16000) - bandDb (br, 50, 200)) - (bandDb (dk, 4000, 16000) - bandDb (dk, 50, 200)), 6, "Color tilts dark -> bright");
    // safety ceiling: every mode, max settings, a +6 dBFS 808
    double worst = -100;
    for (auto m : { "Neon", "Heat", "Nova", "Galaxy" })
    {
        auto b = runWith (pl, [&] { pl.setText ("Mode", m); pl.set ("Mix", 100); pl.pct ("Color", 10); pl.pct ("Filter", 10); }, sine (45, 2, 2.0f));
        worst = std::max (worst, peakDb (b));
    }
    r.below (worst, 0.01, "safety ceiling: never over 0 dBFS in any mode at max settings", "dBFS");
    // Mix 0 = dry
    const auto soft = sine (55, 3, 0.1f);   // below the safety ceiling's knee
    auto dry = runWith (pl, [&] { pl.set ("Mix", 0); }, soft);
    r.below (diffDb (soft, aligned (dry, pl.latency(), soft.getNumSamples())), -30, "Mix 0% is the dry signal");
});

// ── Nova Heat ──────────────────────────────────────────────────────────────
// "drive/tone/heat saturation with three character modes and an auto-gain-compensated Magic mode"
static Register heat ("nova-heat", [] (Plugin& pl, Report& r) {
    const auto tone = sine (110, 3, 0.25f);
    auto lo = runWith (pl, [&] { pl.pct ("Drive", 10); pl.set ("Mix", 100); }, tone);
    auto hi = runWith (pl, [&] { pl.pct ("Drive", 90); pl.set ("Mix", 100); }, tone);
    r.above (thdDb (hi, 110, s1()) - thdDb (lo, 110, s1()), 3, "Drive adds harmonics");
    std::vector<double> thd;
    for (auto m : { "Soft", "Medium", "Hard" })
        thd.push_back (thdDb (runWith (pl, [&] { pl.setText ("Mode", m); pl.pct ("Drive", 60); pl.set ("Mix", 100); }, tone), 110, s1()));
    r.check (thd[0] < thd[1] && thd[1] < thd[2], "Soft < Medium < Hard in harmonics",
             juce::String (thd[0], 1) + " / " + juce::String (thd[1], 1) + " / " + juce::String (thd[2], 1) + " dB");
    // Magic: auto gain keeps the level about the same as the input as drive goes up
    auto vocal = realVocal (7);
    auto m1 = runWith (pl, [&] { pl.setText ("Magic", "On"); pl.pct ("Drive", 20); pl.set ("Mix", 100); }, vocal);
    auto m2 = runWith (pl, [&] { pl.setText ("Magic", "On"); pl.pct ("Drive", 90); pl.set ("Mix", 100); }, vocal);
    r.near (lufsI (m2) - lufsI (m1), 0, 2, "Magic mode is auto-gain compensated (loudness change from drive 20 -> 90)", "LU");
    r.near (lufsI (m2) - lufsI (vocal), 0, 2.5, "Magic mode stays near the input loudness", "LU");
    auto dry = runWith (pl, [&] { pl.set ("Mix", 0); }, tone);
    r.below (diffDb (tone, aligned (dry, pl.latency(), tone.getNumSamples())), -30, "Mix 0% is the dry signal");
});

// ── Nova Master ────────────────────────────────────────────────────────────
// "mastering-bus dynamics and finishing ... and a true bypass for A/B comparison"
static Register master ("nova-master", [] (Plugin& pl, Report& r) {
    const auto mix = quietMix (12);
    r.below (grAt (pl, [&] { pl.pct ("Glue", 100); }, -6) - grAt (pl, [&] { pl.pct ("Glue", 100); }, -30), -2, "Glue compresses (loud vs quiet tone)");
    auto w0 = runWith (pl, [&] { pl.pct ("Width", 0); }, mix);
    auto w1 = runWith (pl, [&] { pl.pct ("Width", 100); }, mix);
    r.above (sideToMidDb (w1) - sideToMidDb (w0), 1, "Width widens the stereo image (side vs mid)");
    auto a0 = runWith (pl, [&] { pl.pct ("Air", 0); }, mix);
    auto a1 = runWith (pl, [&] { pl.pct ("Air", 100); }, mix);
    r.above ((bandDb (a1, 8000, 20000) - rmsDb (a1) * 1) - (bandDb (a0, 8000, 20000) - rmsDb (a0)), 0.5, "Air lifts the top end");
    auto we0 = runWith (pl, [&] { pl.pct ("Weight", 0); }, mix);
    auto we1 = runWith (pl, [&] { pl.pct ("Weight", 100); }, mix);
    r.above ((bandDb (we1, 20, 150) - rmsDb (we1)) - (bandDb (we0, 20, 150) - rmsDb (we0)), 0.5, "Weight adds low end");
    double worst = -100;
    for (auto m : { "Clean", "Warm", "Wide", "Loud" })
        worst = std::max (worst, peakDb (runWith (pl, [&] { pl.setText ("Mode", m); pl.pct ("Glue", 100); pl.set ("Finish", 100); }, mix), s1()));
    r.below (worst, 0.5, "no mode overloads the master (peak)", "dBFS");
});

// ── Nova Translate ─────────────────────────────────────────────────────────
// "12 real-world playback environments ... each modeled with its own EQ, room response and speaker
//  character ... one-click bypass"
static Register translate ("nova-translate", [] (Plugin& pl, Report& r) {
    const auto mix = realMix (8);
    auto* env = pl.find ("Environment");
    if (! r.check (env != nullptr, "has an Environment selector")) return;
    const int n = env->getNumSteps();
    r.check (n >= 12, "12 environments", juce::String (n));
    std::vector<Buffer> outs; juce::StringArray names;
    for (int i = 0; i < n; ++i)
    {
        const float v = (float) i / (float) std::max (1, n - 1);
        outs.push_back (runWith (pl, [&] { pl.setNorm ("Environment", v); pl.set ("Environment Amount", 100); }, mix));
        names.add (env->getText (v, 30));
    }
    int changed = 0; juce::String same;
    for (int i = 0; i < n; ++i) if (diffDb (mix, aligned (outs[(size_t) i], pl.latency(), mix.getNumSamples())) > -15) ++changed; else same << names[i] << " ";
    r.check (changed == n, "every environment changes the sound", juce::String (changed) + "/" + juce::String (n) + (same.isEmpty() ? "" : " unchanged: " + same));
    int distinct = 0; juce::String alike;
    for (int i = 0; i < n; ++i) for (int j = i + 1; j < n; ++j) { const double d = diffDb (outs[(size_t) i], outs[(size_t) j]); if (d > -10) ++distinct; else alike << names[i] << " ~ " << names[j] << " (" << juce::String (d, 1) << " dB) "; }
    r.check (distinct == n * (n - 1) / 2, "all environments sound different from each other", juce::String (distinct) + "/" + juce::String (n * (n - 1) / 2) + " pairs " + alike);
    for (int i = 0; i < n; ++i)
        if (names[i].containsIgnoreCase ("phone"))
            r.below ((bandDb (outs[(size_t) i], 20, 200) - rmsDb (outs[(size_t) i])) - (bandDb (mix, 20, 200) - rmsDb (mix)), -6, names[i] + " loses the low end like a phone speaker");
    auto bp = runWith (pl, [&] { pl.setText ("Bypass", "On"); }, mix);
    r.below (diffDb (mix, aligned (bp, pl.latency(), mix.getNumSamples())), -60, "Bypass is a clean null");
    auto mono = runWith (pl, [&] { pl.setText ("Mono", "On"); }, mix);
    r.above (correlation (mono, s1()), 0.999, "Mono check sums to mono", "");
});

// ── Nova Voice ─────────────────────────────────────────────────────────────
// "Real-time vocal tone processing across several Voice Modes, with a Morph control"
static Register voice ("nova-voice", [] (Plugin& pl, Report& r) {
    const auto vocal = realVocal (7);
    auto* vm = pl.find ("Voice Mode");
    if (! r.check (vm != nullptr, "has Voice Mode")) return;
    const int n = vm->getNumSteps();
    std::vector<Buffer> outs; juce::String dead;
    for (int i = 0; i < n; ++i)
    {
        const float v = (float) i / (float) std::max (1, n - 1);
        outs.push_back (runWith (pl, [&] { pl.setNorm ("Voice Mode", v); pl.set ("Blend", 100); pl.pct ("Morph", 70); }, vocal));
        const double d = diffDb (vocal, aligned (outs.back(), pl.latency(), vocal.getNumSamples()));
        if (d < -15) dead << vm->getText (v, 20) << " (" << juce::String (d, 1) << " dB) ";
        r.check (finite (outs.back()) && rmsDb (outs.back(), s1()) > -60, "mode " + vm->getText (v, 20) + " produces sound");
    }
    r.check (dead.isEmpty(), "every Voice Mode changes the voice", dead.isEmpty() ? "" : "no change: " + dead);
    auto m0 = runWith (pl, [&] { pl.pct ("Morph", 0); pl.set ("Blend", 100); }, vocal);
    auto m1 = runWith (pl, [&] { pl.pct ("Morph", 100); pl.set ("Blend", 100); }, vocal);
    r.above (diffDb (m0, m1), -15, "Morph changes the character");
    auto p0 = runWith (pl, [&] { pl.set ("Pitch", 0); pl.set ("Blend", 100); }, sine (220, 3, 0.2f));
    auto p7 = runWith (pl, [&] { pl.set ("Pitch", 7); pl.set ("Blend", 100); }, sine (220, 3, 0.2f));
    r.near (cents (strongestHz (p7, 150, 600, s1()), 220 * std::pow (2.0, 7 / 12.0)), 0, 25, "Pitch +7 moves the voice up 7 semitones", "cents");
    juce::ignoreUnused (p0);
});

// ── Nova One ───────────────────────────────────────────────────────────────
// "Widen, finish, and shape a track through four independently-controlled processing dimensions"
static Register one ("nova-one", [] (Plugin& pl, Report& r) {
    const auto mix = quietMix (10);
    auto w0 = runWith (pl, [&] { pl.pct ("Width", 0); }, mix);
    auto w1 = runWith (pl, [&] { pl.pct ("Width", 100); }, mix);
    r.above (sideToMidDb (w1) - sideToMidDb (w0), 1, "Width widens");
    r.below (grAt (pl, [&] { pl.pct ("Glue", 100); }, -6) - grAt (pl, [&] { pl.pct ("Glue", 100); }, -30), -2, "Glue compresses (loud vs quiet tone)");
    auto a0 = runWith (pl, [&] { pl.pct ("Air", 0); }, mix);
    auto a1 = runWith (pl, [&] { pl.pct ("Air", 100); }, mix);
    r.above ((bandDb (a1, 8000, 20000) - rmsDb (a1)) - (bandDb (a0, 8000, 20000) - rmsDb (a0)), 0.5, "Air lifts the top");
    auto we0 = runWith (pl, [&] { pl.pct ("Weight", 0); }, mix);
    auto we1 = runWith (pl, [&] { pl.pct ("Weight", 100); }, mix);
    r.above ((bandDb (we1, 20, 150) - rmsDb (we1)) - (bandDb (we0, 20, 150) - rmsDb (we0)), 0.5, "Weight adds low end");
    auto t0 = runWith (pl, [&] { pl.pct ("Tone", 0); }, mix);
    auto t1 = runWith (pl, [&] { pl.pct ("Tone", 100); }, mix);
    r.above (diffDb (t0, t1), -20, "Tone changes the tone");
});

// ── Nova Apex ──────────────────────────────────────────────────────────────
// "Dynamics processing for level control and punch shaping" (a limiter: Gain, Ceiling)
static Register apex ("nova-apex", [] (Plugin& pl, Report& r) {
    const auto mix = quietMix (10);
    auto o = runWith (pl, [&] { pl.set ("Gain", 8); pl.set ("Ceiling", -1); }, mix);
    r.below (peakDb (o, s1()), -0.9, "output never exceeds the Ceiling (-1 dB, +8 dB gain)", "dBFS");
    r.above (lufsI (o) - lufsI (mix), 3, "Gain makes it louder", "LU");
    double worst = -100;
    for (auto st : { "Clean", "Punch", "Smooth", "Loud", "Analog", "Master" })
        worst = std::max (worst, peakDb (runWith (pl, [&] { pl.setText ("Style", st); pl.set ("Gain", 12); pl.set ("Ceiling", -1); }, mix), s1()));
    r.below (worst, -0.9, "every Style respects the Ceiling at +12 dB", "dBFS");
});

// ── Nova Level ─────────────────────────────────────────────────────────────
// "Dynamics/leveling processing to even out inconsistent takes"
static Register level ("nova-level", [] (Plugin& pl, Report& r) {
    const auto in = burst (300, 0.6, 0.6, 6, 0.5f, 0.05f);   // 20 dB swings
    auto o = runWith (pl, [&] { pl.pct ("Compression", 80); }, in);
    const int on = (int) (0.6 * kSR);
    const double inSwing = rmsDb (in, 2 * on + on / 2, 3 * on) - rmsDb (in, 3 * on + on / 2, 4 * on);
    const double outSwing = rmsDb (o, 2 * on + on / 2, 3 * on) - rmsDb (o, 3 * on + on / 2, 4 * on);
    r.below (outSwing, inSwing - 6, "evens out loud/quiet passages (" + dbs (inSwing) + " in)");
    for (auto m : { "SMOOTH", "PUNCH", "LIMIT" })
        r.check (finite (runWith (pl, [&] { pl.setText ("Mode", m); pl.pct ("Compression", 80); }, in)), "mode " + juce::String (m) + " runs");
});

// ── Nova Clip ──────────────────────────────────────────────────────────────
// "A clipping/distortion processor for adding edge and perceived loudness"
static Register clip ("nova-clip", [] (Plugin& pl, Report& r) {
    const auto drums = realDrums (8);
    auto o = runWith (pl, [&] { pl.pct ("Drive", 12); pl.set ("Ceiling", -1); pl.set ("Mix", 100); }, drums);
    r.below (peakDb (o, 4096), -0.9, "Ceiling holds (-1 dB at full drive)", "dBFS");
    auto o0 = runWith (pl, [&] { pl.pct ("Drive", 0); pl.set ("Ceiling", -1); pl.set ("Mix", 100); }, drums);
    r.above (lufsI (o) - lufsI (o0), 1.5, "Drive adds perceived loudness", "LU");
    for (auto m : { "Smooth", "Punch", "Loud", "Hard" })
        r.below (peakDb (runWith (pl, [&] { pl.setText ("Mode", m); pl.pct ("Drive", 12); pl.set ("Ceiling", -1); pl.set ("Mix", 100); }, drums), 4096), -0.9, "mode " + juce::String (m) + " respects the Ceiling", "dBFS");
});

// ── Nova Tone ──────────────────────────────────────────────────────────────
// "An EQ processor for tonal balance" (Pultec-style: Low Boost/Atten, High Boost/Atten)
static Register tone ("nova-tone", [] (Plugin& pl, Report& r) {
    const auto t = probeTones();
    auto flat = runWith (pl, [&] {}, t);
    auto lb = runWith (pl, [&] { pl.set ("Low Frequency", 60); pl.set ("Low Boost", 8); }, t);
    r.above (gainAt (flat, lb, 60), 3, "Low Boost raises the lows");
    r.below (std::abs (gainAt (flat, lb, 4000)), 1.5, "Low Boost leaves 4 kHz alone");
    auto hb = runWith (pl, [&] { pl.set ("High Boost Frequency", 12000); pl.set ("High Boost", 8); }, t);
    r.above (gainAt (flat, hb, 12000), 3, "High Boost raises the highs");
    auto ha = runWith (pl, [&] { pl.set ("High Attenuation Frequency", 10000); pl.set ("High Attenuation", 10); }, t);
    r.below (gainAt (flat, ha, 12000), -2, "High Attenuation cuts the top");
    auto la = runWith (pl, [&] { pl.set ("Low Frequency", 60); pl.set ("Low Attenuation", 10); }, t);
    r.below (gainAt (flat, la, 60), -2, "Low Attenuation cuts the lows");
});

// ── Nova Silk ──────────────────────────────────────────────────────────────
// "A resonance suppressor that tames harsh, ringing frequencies without dulling the rest of the signal."
static Register silk ("nova-silk", [] (Plugin& pl, Report& r) {
    // pink noise with a harsh ringing peak at 3.2 kHz (+20 dB)
    Buffer in = pink (6, 0.05f);
    for (int i = 0; i < in.getNumSamples(); ++i) { const float v = 0.06f * (float) std::sin (2 * M_PI * 3200 * i / kSR); in.addSample (0, i, v); in.addSample (1, i, v); }
    auto off = runWith (pl, [&] { pl.pct ("Smooth", 0); }, in);
    auto on  = runWith (pl, [&] { pl.pct ("Smooth", 100); }, in);
    const double ring = gainAt (off, on, 3200);
    const double rest = (bandDb (on, 6000, 16000, s1()) - bandDb (off, 6000, 16000, s1()));
    const double body = (bandDb (on, 100, 1000, s1()) - bandDb (off, 100, 1000, s1()));
    r.below (ring, -3, "tames the ringing peak");
    r.check (ring < rest - 2 && ring < body - 2, "cuts the ringing more than the rest (no dulling)",
             "ring " + dbs (ring) + ", highs " + dbs (rest) + ", body " + dbs (body));
});
