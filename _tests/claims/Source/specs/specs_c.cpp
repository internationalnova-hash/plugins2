// Store claims: compressors, EQs, analog colour, transient, leveling.
#include "Util.h"
using namespace claims;

// ── Nova Velvet ────────────────────────────────────────────────────────────
// "Opto-style compression with threshold, ratio, attack, release and gain, Fixed / Fix-Man / Manual
//  timing, a sidechain high-pass, and Clean, Tube and Vintage analog modes with adjustable tube drive"
static Register velvet ("nova-velvet", [] (Plugin& pl, Report& r) {
    auto base = [&] { pl.setText ("Time Select", "Manual"); pl.set ("Ratio", 4); pl.set ("Threshold", -20); pl.setText ("Analog Mode", "Clean"); pl.set ("Mix", 100); };
    const double gLoud = grAt (pl, base, -6), gQuiet = grAt (pl, base, -40);
    r.below (gLoud - gQuiet, -4, "compresses loud signals more than quiet ones (GR difference)");
    auto lowT = [&] { base(); pl.set ("Threshold", -35); };
    r.below (grAt (pl, lowT, -10), grAt (pl, base, -10) - 2, "lower Threshold = more compression");
    auto hiR = [&] { base(); pl.set ("Ratio", 10); };
    r.below (grAt (pl, hiR, -6), gLoud - 1, "higher Ratio = more compression");
    const double aFast = attackMs (pl, [&] { base(); pl.set ("Attack", 1); }), aSlow = attackMs (pl, [&] { base(); pl.set ("Attack", 100); });
    r.check (aSlow > aFast * 1.5, "Attack sets how fast it grabs", juce::String (aFast, 0) + " vs " + juce::String (aSlow, 0) + " ms");
    const double rFast = releaseMs (pl, [&] { base(); pl.set ("Release", 50); }), rSlow = releaseMs (pl, [&] { base(); pl.set ("Release", 1500); });
    r.check (rSlow > rFast * 1.5, "Release sets how fast it lets go", juce::String (rFast, 0) + " vs " + juce::String (rSlow, 0) + " ms");
    // sidechain HPF: bass hits the compressor less
    const double bassNoHpf = rmsDb (runWith (pl, [&] { base(); pl.set ("Sidechain HPF", 20); }, sine (50, 3, 0.5f)), s1() * 2);
    const double bassHpf   = rmsDb (runWith (pl, [&] { base(); pl.set ("Sidechain HPF", 250); }, sine (50, 3, 0.5f)), s1() * 2);
    r.above (bassHpf - bassNoHpf, 1, "Sidechain HPF stops bass from pumping it");
    const auto t = sine (200, 3, 0.3f);
    const double clean = thdDb (runWith (pl, [&] { base(); pl.setText ("Analog Mode", "Clean"); }, t), 200, s1());
    const double tube = thdDb (runWith (pl, [&] { base(); pl.setText ("Analog Mode", "Tube"); pl.set ("Tube Drive", 80); }, t), 200, s1());
    r.above (tube - clean, 3, "Tube mode + Tube Drive adds harmonics vs Clean");
    const double gUp = rmsDb (runWith (pl, [&] { base(); pl.set ("Gain", 10); }, t), s1()) - rmsDb (runWith (pl, [&] { base(); pl.set ("Gain", 0); }, t), s1());
    r.near (gUp, 10, 1.5, "Gain is makeup gain (+10 dB)");
});

// ── Nova Glow ──────────────────────────────────────────────────────────────
// "Peak Reduction and Gain in Compress or Limit mode, with sidechain high-pass and emphasis, a Glow
//  control for tube character, Clean and Vintage analog modes, stereo link, optional analog noise"
static Register glow ("nova-glow", [] (Plugin& pl, Report& r) {
    auto pr = [&] (float v) { return [&pl, v] { pl.set ("Peak Reduction", v); pl.setText ("Analog Mode", "Clean"); pl.set ("Mix", 100); pl.set ("Gain", 0); }; };
    r.below (grAt (pl, pr (80), -6), grAt (pl, pr (10), -6) - 3, "Peak Reduction compresses");
    const double comp = grAt (pl, [&] { pr (60)(); pl.setText ("Compress/Limit", "Compress"); }, -3);
    const double lim  = grAt (pl, [&] { pr (60)(); pl.setText ("Compress/Limit", "Limit"); }, -3);
    r.below (lim, comp - 0.5, "Limit clamps harder than Compress");
    const double g0 = thdDb (runWith (pl, [&] { pr (40)(); pl.set ("Glow", 0); }, sine (200, 3, 0.3f)), 200, s1());
    const double g1 = thdDb (runWith (pl, [&] { pr (40)(); pl.set ("Glow", 100); }, sine (200, 3, 0.3f)), 200, s1());
    r.above (g1 - g0, 3, "Glow adds tube character (harmonics)");
    auto n = runWith (pl, [&] { pr (0)(); pl.pct ("Noise", 100); }, silence (2));
    auto nn = runWith (pl, [&] { pr (0)(); pl.pct ("Noise", 0); }, silence (2));
    r.check (rmsDb (n) > rmsDb (nn) + 10 && rmsDb (n) < -50, "Noise adds a little analog hiss when on", dbs (rmsDb (nn)) + " -> " + dbs (rmsDb (n)));
});

// ── Nova Glue ──────────────────────────────────────────────────────────────
// "threshold, stepped attack and release with Auto, 2:1 to 10:1 ratio, makeup, Glue, drive,
//  sidechain high-pass, parallel mix, auto gain and stereo link"
static Register glue ("nova-glue", [] (Plugin& pl, Report& r) {
    auto base = [&] { pl.set ("Threshold", -20); pl.set ("Ratio", 4); pl.set ("Mix", 100); pl.setText ("Auto Gain", "Off"); pl.set ("Makeup", 0); };
    r.below (grAt (pl, base, -6) - grAt (pl, base, -40), -4, "compresses loud signals more than quiet ones");
    r.below (grAt (pl, [&] { base(); pl.set ("Ratio", 10); }, -6), grAt (pl, [&] { base(); pl.set ("Ratio", 2); }, -6) - 2, "10:1 compresses more than 2:1");
    auto* rt = pl.find ("Ratio");
    r.check (rt != nullptr && rt->getText (0, 20).contains ("2") && rt->getText (1, 20).contains ("10"), "ratio range 2:1 to 10:1", rt ? rt->getText (0, 20) + " .. " + rt->getText (1, 20) : "");
    const double mk = grAt (pl, [&] { base(); pl.set ("Makeup", 10); }, -40) - grAt (pl, base, -40);
    r.near (mk, 10, 1.5, "Makeup adds gain (+10 dB)");
    const double par = grAt (pl, [&] { base(); pl.set ("Mix", 50); }, -6);
    r.check (par > grAt (pl, base, -6) + 1, "Mix blends in the dry (parallel)", dbs (par));
    {   // Auto Gain is deliberately partial (half the average GR, 2.5 s smoothing: an A/B aid, not a maximiser)
        const auto dr = realDrums (8);
        auto off = runWith (pl, [&] { base(); }, dr);
        auto ag = runWith (pl, [&] { base(); pl.setText ("Auto Gain", "On"); }, dr);
        const double dOff = lufsI (off) - lufsI (dr), dOn = lufsI (ag) - lufsI (dr);
        std::cout << "  (info) heavy compression: Auto Gain off " << dOff << " LU, on " << dOn << " LU vs input" << std::endl;
        r.check (dOn > dOff + 0.5 && std::abs (dOn) < std::abs (dOff), "Auto Gain brings the level back toward the input (partial by design)",
                 juce::String (dOff, 1) + " -> " + juce::String (dOn, 1) + " LU");
    }
});

// ── Nova Royal 670 ─────────────────────────────────────────────────────────
// "Program-dependent tube limiting with AC/DC threshold, six time constants, tube saturation,
//  transformer colour and harmonic drive. Stereo or mid/side, sidechain HPF, Auto Gain, up to 4x OS"
static Register royal ("nova-royal-670", [] (Plugin& pl, Report& r) {
    // AC Threshold sets where limiting starts; DC Threshold shapes the knee/ratio (by design, not a 2nd threshold)
    auto base = [&] { pl.set ("Input", 0); pl.set ("Mix", 100); pl.setText ("Auto Gain", "Off"); pl.set ("Analog Noise", 0); };
    r.below (grAt (pl, [&] { base(); pl.set ("AC Threshold", -20); }, -6) - grAt (pl, [&] { base(); pl.set ("AC Threshold", 10); }, -6), -2, "lower AC threshold = more limiting");
    {
        const auto in = quietMix (8);
        auto soft = runWith (pl, [&] { base(); pl.set ("AC Threshold", -20); pl.set ("DC Threshold", -20); }, in);
        auto hard = runWith (pl, [&] { base(); pl.set ("AC Threshold", -20); pl.set ("DC Threshold", 20); }, in);
        r.above (diffDb (soft, hard), -30, "DC Threshold changes the limiting character");
    }
    auto* tc = pl.find ("Time Constant");
    r.check (tc != nullptr && tc->getNumSteps() == 6, "six time constants", tc ? juce::String (tc->getNumSteps()) : "");
    if (tc != nullptr)
    {
        const double f = releaseMs (pl, [&] { base(); pl.set ("AC Threshold", -20); pl.setNorm ("Time Constant", 0); });
        const double s = releaseMs (pl, [&] { base(); pl.set ("AC Threshold", -20); pl.setNorm ("Time Constant", 0.6f); });
        r.check (s > f * 1.5, "time constants change the release", juce::String (f, 0) + " vs " + juce::String (s, 0) + " ms");
    }
    const double t0 = thdDb (runWith (pl, [&] { base(); pl.set ("Tube Saturation", 0); pl.set ("HRM Drive", 0); }, sine (200, 3, 0.3f)), 200, s1());
    const double t1 = thdDb (runWith (pl, [&] { base(); pl.set ("Tube Saturation", 100); pl.set ("HRM Drive", 100); }, sine (200, 3, 0.3f)), 200, s1());
    r.above (t1 - t0, 3, "tube saturation / harmonic drive add harmonics");
    {   // colour controls add harmonics, not level: a quiet signal passes at about unity at defaults
        const auto q = sine (1000, 3, 0.05f);
        auto o = runWith (pl, [&] { base(); pl.set ("Output", 0); pl.set ("AC Threshold", 10); }, q);
        r.near (rmsDb (o, (int) kSR) - rmsDb (q, (int) kSR), 0, 1.5, "defaults pass a quiet signal at about unity (colour is not a level boost)", "dB");
    }
    {   // Auto Gain: pushing into heavy limiting keeps the loudness close to the input's
        const auto m = quietMix (8);
        auto heavy = runWith (pl, [&] { base(); pl.set ("Output", 0); pl.set ("AC Threshold", -20); pl.setText ("Auto Gain", "On"); }, m);
        auto heavyOff = runWith (pl, [&] { base(); pl.set ("Output", 0); pl.set ("AC Threshold", -20); }, m);
        std::cout << "  (info) heavy limiting: Auto Gain off " << (lufsI (heavyOff) - lufsI (m)) << " LU, on " << (lufsI (heavy) - lufsI (m)) << " LU vs input" << std::endl;
        r.near (lufsI (heavy) - lufsI (m), 0, 2.5, "Auto Gain keeps levels matched under heavy limiting", "LU");
    }
});

// ── Nova Punch ─────────────────────────────────────────────────────────────
// "Shape attack with Punch and sustain with Body, ... Focus, Sensitivity, Clip Safe keeps the extra punch
//  from peaking, with a blend control"
static Register punch ("nova-punch", [] (Plugin& pl, Report& r) {
    const auto d = realDrums (8);
    // Punch and Body are bipolar (50 = neutral). Measure around each drum hit: the first 10 ms (attack)
    // against 50-150 ms after it (body), relative to the neutral setting.
    std::vector<int> on; { const int w = 48;
        for (int i = 1440; i + 9600 < d.getNumSamples(); i += w)
            if (rmsDb (d, i, i + w) > rmsDb (d, i - 1440, i) + 8 && rmsDb (d, i, i + w) > -40 && (on.empty() || i - on.back() > 7200)) on.push_back (i); }
    auto shape = [&] (float p, float b) {
        auto o = runWith (pl, [&] { pl.set ("Punch", p); pl.set ("Body", b); pl.set ("Mix", 100); pl.setText ("Clip Safe", "Off"); }, d);
        double a = 0, y = 0; for (int i : on) { a += std::pow (10, rmsDb (o, i, i + 480) / 10); y += std::pow (10, rmsDb (o, i + 2400, i + 7200) / 10); }
        return std::pair<double, double> { 10 * std::log10 (a), 10 * std::log10 (y) }; };
    const auto n0 = shape (50, 50), pu = shape (100, 50), bo = shape (50, 100);
    const double pA = pu.first - n0.first, pB = pu.second - n0.second, bA = bo.first - n0.first, bB = bo.second - n0.second;
    r.check (pA > 2 && pA > pB + 1.5, "Punch raises the attack more than the body", "attack +" + juce::String (pA, 1) + ", body +" + juce::String (pB, 1) + " dB");
    r.check (bB > 2 && bB > bA + 1.5, "Body raises the sustain more than the attack", "attack +" + juce::String (bA, 1) + ", body +" + juce::String (bB, 1) + " dB");
    auto safe = runWith (pl, [&] { pl.set ("Punch", 100); pl.set ("Mix", 100); pl.setText ("Clip Safe", "On"); }, d);
    r.below (peakDb (safe, 4096), std::max (peakDb (d), -0.3) + 0.3, "Clip Safe keeps the extra punch from peaking higher", "dBFS");
    auto flat = runWith (pl, [&] { pl.set ("Punch", 50); pl.set ("Body", 50); pl.set ("Mix", 100); pl.setText ("Clip Safe", "Off"); }, d);
    auto lowOnly = runWith (pl, [&] { pl.set ("Punch", 100); pl.setText ("Focus", "Low"); pl.set ("Mix", 100); pl.setText ("Clip Safe", "Off"); }, d);
    const double lowCh = bandDb (lowOnly, 20, 200) - bandDb (flat, 20, 200), hiCh = bandDb (lowOnly, 4000, 16000) - bandDb (flat, 4000, 16000);
    r.check (std::abs (lowCh) > std::abs (hiCh) + 0.5, "Focus Low works on the lows more than the highs", "low " + dbs (lowCh) + ", high " + dbs (hiCh));
});

// ── Nova Ride ──────────────────────────────────────────────────────────────
// "Set a target level and range, choose Natural, Tight or Live, and Nova Ride keeps the vocal sitting where you want it"
static Register ride ("nova-ride", [] (Plugin& pl, Report& r) {
    // a vocal with phrases 12 dB apart
    Buffer v = realVocal (7); Buffer in (2, v.getNumSamples() * 2);
    for (int c = 0; c < 2; ++c) { in.copyFrom (c, 0, v, c, 0, v.getNumSamples()); in.copyFrom (c, v.getNumSamples(), v, c, 0, v.getNumSamples()); in.applyGain (c, v.getNumSamples(), v.getNumSamples(), 0.25f); }
    // Target is an absolute level when Music is off (default 0 dB would push every normal vocal up by the full range)
    auto o = runWith (pl, [&] { pl.setText ("Range", juce::CharPointer_UTF8 ("\xc2\xb1" "12 dB")); pl.set ("Target", -18); }, in);
    const int n = v.getNumSamples();
    const double inSw = rmsDb (in, 0, n) - rmsDb (in, n, 2 * n), outSw = rmsDb (o, n / 2, n) - rmsDb (o, n + n / 2, 2 * n);
    r.below (outSw, inSw - 5, "rides a quiet phrase back up (loud-quiet gap, " + dbs (inSw) + " in)");
    // defaults (Target -21 dB, like Waves Vocal Rider): a vocal already near -21 dB is left near where it is
    {
        Buffer w = v; const double lvl = rmsDb (w, 0, n);
        w.applyGain ((float) juce::Decibels::decibelsToGain (-21.0 - lvl));
        auto d = runWith (pl, [&] {}, w);
        r.below (std::abs (rmsDb (d, n / 4, n) - rmsDb (w, n / 4, n)), 3, "defaults: a vocal already around the -21 dB target isn't pushed up or down", "dB");
    }
});

// ── Nova Tape ──────────────────────────────────────────────────────────────
// "Studio and Vintage tape types, 7.5/15/30 ips, bias, wow and flutter, tape noise, low and high cut, mix"
static Register tape ("nova-tape", [] (Plugin& pl, Report& r) {
    const auto t = sine (200, 4, 0.3f);
    const double s0 = thdDb (runWith (pl, [&] { pl.set ("Tape", 0); pl.set ("Mix", 100); }, t), 200, s1());
    const double s1v = thdDb (runWith (pl, [&] { pl.set ("Tape", 100); pl.set ("Mix", 100); }, t), 200, s1());
    r.above (s1v - s0, 3, "Tape amount adds saturation");
    auto* ips = pl.find ("IPS");
    r.check (ips != nullptr && ips->getNumSteps() == 3, "three speeds (7.5/15/30 ips)", ips ? ips->getText (0, 9) + "/" + ips->getText (0.5f, 9) + "/" + ips->getText (1, 9) : "");
    auto wf = runWith (pl, [&] { pl.set ("Wow / Flutter", 100); pl.set ("Mix", 100); }, sine (1000, 4, 0.2f));
    // wow/flutter: the pitch wobbles -> energy spreads around 1 kHz
    const double spread = bandDb (wf, 950, 990, s1()) - toneDb (wf, 1000, s1());
    const double spread0 = bandDb (runWith (pl, [&] { pl.set ("Wow / Flutter", 0); pl.set ("Mix", 100); }, sine (1000, 4, 0.2f)), 950, 990, s1()) - toneDb (sine (1000, 4, 0.2f), 1000, s1());
    r.above (spread - spread0, 6, "Wow / Flutter wobbles the pitch");
    auto n = runWith (pl, [&] { pl.set ("Noise", 100); }, silence (2));
    r.above (rmsDb (n), -90, "Noise adds tape hiss", "dBFS");
    const auto pt = probeTones();
    auto lc = runWith (pl, [&] { pl.set ("Low Cut", 150); pl.set ("Mix", 100); }, pt);
    auto hc = runWith (pl, [&] { pl.set ("High Cut", 5000); pl.set ("Mix", 100); }, pt);
    auto fl = runWith (pl, [&] { pl.set ("Mix", 100); }, pt);
    r.below (gainAt (fl, lc, 60), -3, "Low Cut cuts the lows");
    r.below (gainAt (fl, hc, 12000), -3, "High Cut cuts the highs");
});

// ── Nova 7even ─────────────────────────────────────────────────────────────
// "Preamp gain with Clean, Classic and Hot characters, a stepped high-pass, stepped low and mid EQ bands,
//  a 12 kHz high shelf, phase invert, mix and oversampling"
static Register seven ("nova-7even", [] (Plugin& pl, Report& r) {
    const auto pt = probeTones();
    auto fl = runWith (pl, [&] {}, pt);
    auto hs = runWith (pl, [&] { pl.set ("High Shelf", 10); }, pt);
    r.above (gainAt (fl, hs, 12000), 4, "12 kHz high shelf boosts the top");
    auto lg = runWith (pl, [&] { pl.setText ("Low Frequency", "60"); pl.set ("Low Gain", 10); }, pt);
    r.above (gainAt (fl, lg, 60), 3, "low band boosts");
    auto mg = runWith (pl, [&] { pl.set ("Mid Frequency", 1000); pl.set ("Mid Gain", 10); }, pt);
    r.above (gainAt (fl, mg, 1000) , 2, "mid band boosts (near 1 kHz)");
    auto hp = runWith (pl, [&] { pl.setNorm ("HPF", 1.f); }, pt);
    r.below (gainAt (fl, hp, 60), -6, "HPF cuts the lows");
    auto ph = runWith (pl, [&] { pl.setText ("Phase Invert", "On"); }, pt);
    r.below (correlation ([&] { Buffer x (2, pt.getNumSamples()); x.copyFrom (0, 0, fl, 0, 0, x.getNumSamples()); x.copyFrom (1, 0, ph, 0, 0, x.getNumSamples()); return x; }(), s1()), -0.9, "Phase Invert flips polarity", "corr");
    std::vector<double> h;
    for (auto c : { "Clean", "Classic", "Hot" }) h.push_back (thdDb (runWith (pl, [&] { pl.setText ("Character", c); pl.set ("Preamp Gain", 70); }, sine (200, 3, 0.25f)), 200, s1()));
    r.check (h[0] < h[1] && h[1] < h[2], "Clean < Classic < Hot in harmonics", juce::String (h[0], 1) + " / " + juce::String (h[1], 1) + " / " + juce::String (h[2], 1));
});

// ── Nova Desk EQ ───────────────────────────────────────────────────────────
// "Four bands (low and high switchable shelf or bell, two fully parametric mids), stepped high- and
//  low-pass filters, and two EQ types: E ... G ... Drive adds console saturation, with mix and oversampling"
static Register desk ("nova-desk-eq", [] (Plugin& pl, Report& r) {
    const auto pt = probeTones();
    auto fl = runWith (pl, [&] {}, pt);
    r.above (gainAt (fl, runWith (pl, [&] { pl.set ("Low Frequency", 60); pl.set ("Low Gain", 10); }, pt), 60), 4, "low band boosts");
    r.above (gainAt (fl, runWith (pl, [&] { pl.set ("Low Mid Frequency", 250); pl.set ("Low Mid Gain", 10); }, pt), 250), 4, "low-mid band boosts at its frequency");
    r.above (gainAt (fl, runWith (pl, [&] { pl.set ("High Mid Frequency", 4000); pl.set ("High Mid Gain", 10); }, pt), 4000), 4, "high-mid band boosts at its frequency");
    r.above (gainAt (fl, runWith (pl, [&] { pl.set ("High Frequency", 12000); pl.set ("High Gain", 10); }, pt), 12000), 4, "high band boosts");
    r.below (gainAt (fl, runWith (pl, [&] { pl.set ("HPF Frequency", 150); pl.setText ("HPF In", "On"); }, pt), 60), -6, "high-pass cuts the lows");
    r.below (gainAt (fl, runWith (pl, [&] { pl.set ("LPF Frequency", 5000); pl.setText ("LPF In", "On"); }, pt), 12000), -6, "low-pass cuts the highs");
    auto e = runWith (pl, [&] { pl.setText ("EQ Type", "E"); pl.set ("Low Mid Frequency", 250); pl.set ("Low Mid Gain", 10); }, noise (3, 0.05f));
    auto g = runWith (pl, [&] { pl.setText ("EQ Type", "G"); pl.set ("Low Mid Frequency", 250); pl.set ("Low Mid Gain", 10); }, noise (3, 0.05f));
    r.above (diffDb (e, g), -30, "E and G curves differ");
    const double d0 = thdDb (runWith (pl, [&] { pl.set ("Drive", 0); }, sine (200, 3, 0.3f)), 200, s1());
    const double d1 = thdDb (runWith (pl, [&] { pl.set ("Drive", 100); }, sine (200, 3, 0.3f)), 200, s1());
    r.above (d1 - d0, 3, "Drive adds console saturation");
});

// ── Nova Mid ───────────────────────────────────────────────────────────────
// "One Push control drives a wide midrange bell into a 4x-oversampled soft clipper with a draggable ceiling,
//  ... heavier and denser without peaking higher. The sub and the top end stay clean."
static Register mid ("nova-mid", [] (Plugin& pl, Report& r) {
    const auto d = realDrums (8);
    auto p0 = runWith (pl, [&] { pl.set ("Push", 0); }, d);
    auto p1 = runWith (pl, [&] { pl.set ("Push", 20); }, d);
    r.above ((bandDb (p1, 400, 3000) - bandDb (p0, 400, 3000)), 2, "Push adds midrange weight");
    r.below (peakDb (p1, 4096), 0.05, "without peaking higher: full Push never passes the 0 dBFS ceiling", "dBFS");
    {   // the same drums 12 dB down: how much do the peaks rise at full Push?
        auto q = d; q.applyGain (juce::Decibels::decibelsToGain (-12.0f));
        auto q0 = runWith (pl, [&] { pl.set ("Push", 0); }, q);
        auto q1 = runWith (pl, [&] { pl.set ("Push", 20); }, q);
        std::cout << "  (info) quiet drums: peak " << peakDb (q0, 4096) << " -> " << peakDb (q1, 4096) << " dBFS at full Push; RMS "
                  << rmsDb (q0, 4096) << " -> " << rmsDb (q1, 4096) << std::endl;
    }
    r.below (std::abs (bandDb (p1, 20, 60) - bandDb (p0, 20, 60)), 2, "the sub stays clean");
    auto c = runWith (pl, [&] { pl.set ("Push", 20); pl.set ("Ceiling", -6); }, d);
    r.below (peakDb (c, 4096), -5.8, "the Ceiling caps the peaks", "dBFS");
});

// ── Nova Doubler ───────────────────────────────────────────────────────────
// "2 or 4 independent virtual doubles ... micro-delay, micro-pitch, pan ... WIDTH, TIGHTNESS, MIX, VOICES.
//  no chorus, no flange, no comb filtering"
static Register doubler ("nova-doubler", [] (Plugin& pl, Report& r) {
    const auto v = realVocal (7);
    auto w0 = runWith (pl, [&] { pl.set ("Width", 0); pl.set ("Mix", 60); }, v);
    auto w1 = runWith (pl, [&] { pl.set ("Width", 100); pl.set ("Mix", 60); }, v);
    r.above (sideToMidDb (w1) - sideToMidDb (w0), 3, "Width spreads the doubles");
    r.below (correlation (w1, s1()), 0.95, "a mono vocal becomes stereo", "corr");
    auto m0 = runWith (pl, [&] { pl.set ("Mix", 0); }, v);
    r.below (diffDb (v, aligned (m0, pl.latency(), v.getNumSamples())), -30, "Mix 0% is the dry vocal");
    // no comb filtering: the spectrum of a steady tone stack stays smooth (no deep notches)
    const auto pn = pink (6, 0.05f);
    auto o = runWith (pl, [&] { pl.set ("Width", 50); pl.set ("Mix", 60); }, pn);
    double worst = 0;
    for (double f = 200; f < 8000; f *= 1.06) worst = std::min (worst, (bandDb (o, f, f * 1.06, s1()) - bandDb (pn, f, f * 1.06, s1())) - (rmsDb (o, s1()) - rmsDb (pn, s1())));
    r.above (worst, -6, "no comb-filter notches (deepest dip vs average)");
    r.check (finite (runWith (pl, [&] { pl.setNorm ("Voices", 1); }, v)), "4 voices runs");
    // the doubles are mixed WITH the lead: at defaults (Mix 100%) the lead is still there at full level
    for (float mx : { 100.f, 50.f })
    {
        auto d = runWith (pl, [&] { pl.set ("Mix", mx); }, v);
        const auto a = aligned (d, pl.latency(), v.getNumSamples());
        double xy = 0, xx = 0;
        for (int c = 0; c < 2; ++c)
            for (int i = s1(); i < v.getNumSamples(); ++i) { xy += (double) v.getSample (c, i) * a.getSample (c, i); xx += (double) v.getSample (c, i) * v.getSample (c, i); }
        const double g = xy / std::max (1e-12, xx);
        r.check (g > 0.9 && g < 1.1, "Mix " + juce::String (mx, 0) + "%: the lead vocal stays in at full level under the doubles", "lead gain " + juce::String (g, 3));
    }
    juce::ignoreUnused (w0);
});
