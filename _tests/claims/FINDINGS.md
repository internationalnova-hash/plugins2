# Claims test findings (2026-12-03)

## nova-clean
- REAL: reports 512 samples latency, actual delay is 2016 (NR STFT path) -> ~31 ms misalignment in a DAW. `prepareToPlay` uses nrHopSize as NR latency.
- ROOT CAUSE: NR overlap-add starts writing each new frame at outputWritePos = 512*(k-1), i.e. its first 512 samples land on positions already read; they're replayed 8192 samples (~170 ms) later as faint ghost content. Real NR delay ~1536 + de-click lookahead ~480 (which also varies with Transient Guard) = ~2016, reported 512.
- FIX PLAN: start outputWritePos one hop ahead (NR latency = 2048 exactly), make the de-click delay fixed (use its maximum), report the sum; run NR always (or a matching delay when Clean is ~0) so latency never changes with a knob; delay the bypass path by the same amount; either wire Low Latency (e.g. skip NR) or remove it.
- REAL: "Low Latency" parameter is never read by the DSP (only declared in the layout).
- REAL: plugin Bypass passes dry audio with 0 delay while reporting 512 -> bypassed track shifts early.
- (earlier click 'pass' was measured at the wrong delay.) Real: ~25/40 injected clicks cut ~27 dB; clicks over loud singing are missed even at full Sensitivity (detector limit, NOTE).
- FIXED (local, not shipped): latency now reported correctly (2528 = 2048 NR + 480 de-click), no ghost frames, dry/Bypass aligned, Low Latency works (480 samples, de-click only), de-click delay fixed.
- CHECK: steady 440 Hz tone at defaults comes out ~13-19 dB quieter.


## nova-heat
- REAL: Magic "auto-gain-compensated" is a fixed trim (-0.3 dB per Drive step); Magic gets +7 LU louder from Drive 2->9 and ~+14 LU over the input.
- REAL (small): the trim runs after the Mix blend, so Mix 0% is not dry (-0.6 dB at default drive).

## nova-translate
- NOTE: "Nova Main Room" and "Mastering Suite" differ by only -21 dB (near-identical); Bluetooth Speaker vs Boombox close (-12.6 dB).

## nova-sub, nova-master, nova-chord: all claims pass.

## nova-voice
- (withdrawn: the "50 cents flat" was the test host landing on -0.5 st; Pitch display rounds. Host fixed.)
- NOTE: Clean mode changes the voice only subtly (difference -23.8 dB); Hybrid -15.9 dB.

## nova-one: all claims pass.

## nova-clean (more)
- REAL: Bypass audio is clean (after a short fade) but is not delayed by the reported 512 samples.

## nova-apex
- NOTE: after reloading a session the host "Program" name falls back to "Modern Master" (knob values do reload). Heavy limiting tops out near -7.5 LUFS.
- PASS: Ceiling holds in every Style, Gain adds loudness.

## nova-clip
- MINOR: reports 4 samples latency while bypassed (bypass audio is not delayed) and 0 when active at 1x -> 4-sample (0.08 ms) shift when toggling.

## nova-level: all claims pass.

## nova-space (shared NovaDSP/Spatial/NovaSpaceDSP, also used by Nova Vox's Space stage)
- REAL: "Decay 0.50 s .. 6.50 s" is not seconds: it only adds up to 0.22 to the room size. At Decay 6.0 s the tail is ~90 dB down by 0.8 s (real RT60 ~1 s); 0.5 s vs 6.0 s barely differ.
- ODD: a small late blip around 3 s after a hit (-74..-86 dBFS) with Pre-Delay 0.
- PASS: Pre-Delay shifts the reverb (~100 ms for 120 ms), Mix 0 is dry. NOTE: Arena and Dream are fairly similar (-9.7 dB).

## nova-delay
- REAL: Ping Pong only cross-feeds the feedback; the input goes into both sides equally, so a centred source's echoes never bounce L/R (echo 1 and 2 both 0.0 dB L-R).
- PASS: 1/4 at 120 BPM = 500 ms, Feedback controls repeats, LP filter darkens.

## nova-aura
- REAL/WEAK: Wide only widens the enhancer component it adds (width 1 + 0.12*mid + 0.35*high), not the track: +0.1 dB side/mid on a stereo mix; a mono source stays mono. Store says "spatial effect for stereo width and depth".
- PASS: Mid Aura lifts presence, High Aura lifts air.

## nova-tone, nova-silk, nova-console, nova-level, nova-sub, nova-master, nova-one: all claims pass.

## nova-motion
- REAL: the processor marks motion, drive, lfo_rate, lfo_depth and decay "read but not yet wired to DSP". The Motion macro only works when turned on screen (the UI moves cutoff/resonance/drive/delay/feedback/reverb); automating Motion from the DAW does nothing. LFO Rate/Depth, Drive and Decay do nothing at all (bit-identical output). Store promises "an LFO for continuous movement" and LP/HP/BP/Notch + studio/hall/plate choices that aren't exposed.
- PASS: Cutoff filters, delay echoes, reverb adds a tail.

## nova-harmony
- SUSPECT (listen): on a steady note it adds no distinct 3rds/5ths; on the real vocal the output spreads energy evenly over all 12 note classes (sounds smeared/chromatic rather than in-key parts?). Rendered to _tests/claims/listen/harmony_*.wav for a listening check.

## nova-vox, nova-doubler, nova-harmony(basics): pass. Vox Curve stage does nothing in its default Flat mode (by design: Amount scales the chosen curve).

## nova-curve (EQ bands are UI state, not DAW parameters -> new Tests/CurveAudioTest.cpp drives the real processor)
- REAL (minor): bell gains are deliberately strengthened (`strengthenGainDb`): +12 dB on the dial = +13.6 dB, -12 = -14.1 dB. Readout doesn't match what you hear for a "precise" EQ.
- NOTE: no DAW automation of bands (only Bypass is a host parameter).
- PASS: flat with no bands, shelves, high/low-pass, notch, band-pass, output gain, session recall, 24 bands stable.

## nova-keys: all claims pass (plays, polyphony, 64-note stealing clean, velocity layers).

## Batch 2 (Bass onward)
- **Nova 7even — FIXED (real bug).** The dry path for Mix was not delayed by the 49-sample oversampling latency, so any Mix setting between 0 and 100% blended dry and wet 1 ms apart = comb filtering (up to 9 dB band dips). Bypass also skipped that delay, so toggling it shifted the track ~1 ms against the host's compensation. Fix: one latency ring (`delayByLatency`) applied to the dry tap and to the bypassed signal. Now 21/21; Mix 50% equals the exact average of 0% and 100% (-220 dB).
- **Nova 2-Track — PASS (test corrected).** Defaults are tonally flat (every band within 0.03 dB, width identical) but do not null against the input: the mid/side crossover is all-pass, so phase rotates. "Completely flat" holds for frequency response, not for sample-exact null.
- **Nova Mid — PASS, wording NOTE.** Full Push never passes the ceiling. But "without peaking higher" only holds relative to the ceiling: quiet drums peaking at -11.8 dBFS come out peaking at 0 dBFS at full Push (RMS +4.3 dB).
- **Nova Rack — PASS (test corrected).** A slot's Mix/Bypass is saved with the plugin in that slot; in an empty rack those reset to defaults on reload (harmless).
- **Nova AI Vocal — PASS, NOTE.** Tune sits before the Mix knob, so Mix 0% still returns the pitch-corrected vocal (deliberate: blending tuned with untuned would chorus). With Tune 0, Mix 0% is dry (-55 dB). De-Ess is subtle on this vocal (-33 dB change), as expected for a de-esser.
- **Nova Bass, Loop Lab, Meter — PASS** (claims + own suites).
- **Nova Desk EQ — FIXED (real bug, same origin as 7even).** Dry (Mix) and raw (Bypass crossfade) taps were not delayed by the 49-sample oversampling latency: a 20.9 dB comb-filter notch at Mix 50%, and a ~1 ms timing jump when toggling Bypass. Fixed with latency delays on both taps, in both float and double precision. Now 23/23.
- **Test-method note:** "Mix 50% = average of 0% and 100%" cannot detect this bug (it holds even when dry is out of time). The basics check now verifies that at Mix 0% the dry signal comes out at the reported latency. Validated: fails on the unfixed 7even build, passes on the fixed one.
- **Nova Royal 670 — FIXED (3 real bugs, shared NovaRoyal670Core).**
  1. Tube stages (HRM Drive, Tube Saturation) used `tanh(g*x)` with no normalisation; the code comment claimed small-signal gain stays at unity, but it is g. At defaults that was **+12.7 dB** on a quiet tone. Now normalised by the small-signal slope (THD still rises monotonically with drive; TubeTransformerValidation passes).
  2. Transformer LF saturation had the same flaw: **+9.6 dB at 40 Hz** at defaults (Weight pushes it further). Now `tanh(k*x)/k`. A quiet mix now passes at -0.7 LU at defaults, previously +15.5 LU.
  3. Dry tap (Mix + Bypass crossfade) not delayed by the 118-sample oversampling latency: same comb/timing bug as 7even. Fixed with a dry ring delay.
  Tests corrected: DC Threshold shapes knee/ratio by design (AC Threshold sets the level). Auto Gain is now within 0.7 LU under heavy limiting. 22/22 + 4 own suites pass.
  **Sound change:** sessions that used these plugins will now play much quieter (about 12 dB) at the same settings — the colour knobs now add harmonics instead of level.
- **Nova Glow — FIXED (same tube/transformer code as Royal 670).** At defaults a quiet signal came out +12.4 dB louder (+25 dB at 40 Hz on a mix), even with Glow at 0. Same normalisation applied; now -0.05 dB. Glow still adds harmonics (+15.7 dB THD). 19/19 + own suites. Same sound-change caveat.
- **Nova Glue — PASS, NOTE.** Its console stage carries the same comment but measures fine (+0.2 dB at defaults, +1.7 dB at full Drive). Auto Gain is deliberately partial (half the average GR): under heavy compression it recovers 1.1 of 7.4 LU lost — works, but weak.
- **pluginval: 49/49 PASS** (strictness 5, in-process, no GUI tests).

## Batch 3 (last 12 + catalog-wide scans)
- **DAW (host) bypass — FIXED in 14 plugins (real bug).** Plugins without their own Bypass parameter get one from the VST3 wrapper; FL Studio / Ableton use it. JUCE's default bypassed path passes audio straight through, EARLY by the plugin's latency: 7even/Desk EQ/Tape 1 ms, Glow/Glue/Velvet 2 ms, Royal 670 2.5 ms, AI Master 1.7 ms, Pitch/Bend/AI Vocal 20 ms, Clean 53 ms, Mirror 87 ms, Clip 4 samples. New shared `_shared/NovaCommon/NovaHostBypass.h` (included via NovaLicense.cmake): processBlock feeds a running delay line, processBlockBypassed plays it at the reported latency — seamless in and out.
- **Nova Tape — FIXED (2 real bugs).** (1) Dry tap for Mix/Bypass not latency-delayed (49 samples, comb filter at partial Mix). (2) Saturator multiplied the input by driveAmount (<1) with a unity-slope curve, so the wet path was 18 dB down at Tape 0 and 10 dB down at the default 65: the Tape knob was mostly a volume knob, and Mix blended in a much quieter signal. Now normalised to unity small-signal gain.
- **Nova Punch — FIXED (real bug).** Punch raised the 50-150 ms after each hit MORE than the attack (+6.2 vs +4.6 dB on real drums) and Body did almost nothing (+0.4 dB). Cause: the Decay phase kept 30% of the Punch boost for up to 300 ms, and the attack phase could last 400 ms. Now Punch owns the attack only (capped at 50 ms) and Body owns decay + sustain: Punch +5.4 attack / +2.1 body, Body +1.2 attack / +4.8 body. Own 4 suites pass.
- **Nova Pitch — PASS.** Retune Speed follows the classic convention (0 = instant, 100 = slowest: starts at the uncorrected +41 cents and glides in over ~300 ms). The test had the direction backwards and measured too late.
- **Nova Bend — PASS (tests corrected).** Pitch +5 = +4.8 cents off target; Flatten holds A3 within 7 cents; Live 796 vs Studio 983 samples (applied on a message-thread timer).
- **Nova Ride — PASS, default NOTE.** Closes a 12 dB phrase gap to 5.8 dB with Target -18. But the default Target is 0 dB (absolute when Music is off), so out of the box it pushes every normal vocal up by the full Range.
- **Nova Swell / Nova Stutter — FIXED.** Preset names showed as "Vocal Â· Hook Riser" in DAWs (UTF-8 read as Latin-1). Swell: the DAW's preset selector doesn't remember the chosen preset after reload (sound restores fine) — minor, like Apex.
- **Default-level scan (quiet -30 dBFS signal, all defaults):** most plugins within ±2 dB. Design NOTES (not changed): Console +13 dB quiet / +4 dB normal level (preamp Drive is a gain stage; Smart Gain off by default and still leaves +7 dB); 7even +10 dB (Preamp Gain); AI Vocal +7 dB (vocal chain); Clip +5.7 dB (Drive 6 dB default, by design); Ride +5.5 dB (Target default above).
- **Align, Melody, Notes, Link, Stutter, Loop Lab, Meter — PASS.**
- **Nova Tape — 3rd real bug FIXED.** The wow/flutter stage has a fixed 64-sample base delay that was never reported to the host, so Tape landed ~1.3 ms late against DAW delay compensation. Latency now reported as 113 samples (49 oversampling + 64); Mix 50% has no comb notch.
- **Nova Punch — 2nd real bug FIXED.** Mix blended the processed bands (which pass through an all-pass crossover) against the raw input: a 20 dB notch around the crossover at Mix 50%. Mix now blends against the crossover band sum (deepest dip at Mix 50%: -0.1 dB). Punch's crossover is all-pass, so like 2-Track it is flat in level but does not sample-null; the timing checks skip it when the output correlation is below 0.8.
- **Delay-compensation scan (processed audio arrives at the reported latency):** 41 pass; AI Vocal, Melody, Punch too reshaped to time (info only).
- **Nova Doubler — FIXED (per your call).** Mix was an equal-power crossfade, so the default Mix 100% removed the lead entirely (doubles only, ~19 ms late). Now the lead always stays at full level and Mix sets how loud the doubles are beside it (0% = lead only, 100% = doubles as loud as the lead). New checks in the claims and in its own IntegrationValidation: lead gain 1.00 at Mix 50% and 100%. Default level +1.9 dB on pink noise. 25/25 claims, 7 own suites pass.
- **Own test suites of all changed plugins: 53/53 + Doubler 7/7 pass.**

## Defaults pass (2026-12-03, per your call: follow SSL/Neve and Waves Vocal Rider)
- **Nova Console — FIXED.** Preamp Drive and Analog Heat used un-normalised tanh(g·x) stages: +13 dB on quiet audio at defaults. Both now divide out their small-signal slope, so Drive/Heat add harmonics and soft compression without a level jump (like a console channel with linked gain/trim). Defaults now +1.2 dB on quiet pink. 17/17 claims.
- **Nova 7even — FIXED.** Class-A preamp and transformer had the same flaw: +10 dB at defaults. Now 0.0 dB; Preamp Gain still adds harmonics. 24/24 claims, 7 own suites pass. (Nova Vox shares Console's DSP: 23/23.)
- **Nova Ride — default changed.** Target default 0 dB → -21 dB (Waves Vocal Rider's default; Range ±6 already matched). Factory presets shifted by -21 dB. With Music on, Target is now measured from -21, so the Music-mode default still means "level with the music". Caveat: an old session that used Music mode with a non-default Target will sit 21 dB higher relative to the music. 19/19 claims, 3 own suites pass.
