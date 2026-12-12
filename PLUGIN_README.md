# Leather Sound Module VST3 (step 4)
Source: plugin/ (JUCE 8.0.4) + src/ (engine). Windows build comes in step 5 (GitHub Actions).
- 59 engine controls + Master, Noise colour, 2x oversampling = 62 automatable parameters.
- Preset menu: Init + 32 factory presets (9 synth, 13 FX, 10 Japanoise) (host program list too). Locks (L) are saved with the project.
- Buttons: Randomize ALL / Voice / Chaos / Harsh, Mutate (+amount), +Fatigue, Autorandom, PANIC.
- Randomize never switches Harsh, the burst gate or Input Level on. Output never exceeds Master (hard clip at 1.0 too).
- Audio I/O is chosen only by the host. Input channels (mono or stereo) are summed to mono for the contact-mic / live path.
- Tests: tests/plugin_test.cpp (headless), engine tests in tests/. Linux build verified; Windows not built yet.

## Effect mode (new)

Set **Mode = Effect** (top row) and the plugin stops making its own sound. It processes the audio
that Reaper sends into it, so you can put it:
- as an FX on a track holding an audio item, or
- after a VST instrument (the instrument plays, this plugin treats the sound).

Controls:
- **In (dB)**: input gain into the chain (-24..+24).
- **Dry/Wet**: 0 = untouched sound, 1 = fully processed.
- **Master**: final level (also scales the dry path). Output never exceeds full scale.

Notes:
- Dimmed controls (sub, FM, noise mix, generator, metal, friction, elasticity, Input level) belong to
  Synth mode only; the noise/oscillator sources are muted in Effect mode.
- Silence in = silence out (a gate closes below -80 dBFS, so Harsh/feedback cannot hum by itself).
- Stereo is processed as two independent engines (L and R). Mono in is duplicated to both sides.
- Latency is a constant 62 samples (about 1.3 ms at 48 kHz); Reaper compensates automatically. It no longer changes when the HM-2 is switched on or off.
- Presets "FX ..." (11th-16th in the list) switch to Effect mode; other presets switch back to Synth.
- Harsh, Burst gate and Input Level still start at 0 and are never switched on by Randomize/Mutate.

## Bug-fix round (deep check)
- Fixed: NaN / broken sound from the Harsh feedback band-pass at very low sample rates (8-16 kHz). Tone is now limited to 0.4 x sample rate.
- Added: final safety net after the whole chain (Harsh, ring mod, tape): non-finite output clears the state and gives silence.
- Fixed: switching Synth <-> Effect now starts from clean states (no old synth tail or stale right-channel feedback).
- Added: Effect mode reports a 1 s tail to the host (so renders do not cut the Harsh/feedback tail).
- Tests added: sample rates 8 kHz-384 kHz, block sizes 1-20000 (also bigger than prepared), garbage/truncated state, state round trip, mode switch.

## Pedals tab: HM-2 distortion and 10-band EQ (VST only)
**HM-2 DISTORTION** (after the Boss Heavy Metal, built from public circuit analyses): input high-pass, 6-60 dB gain, asymmetric clipping amp with crossover grit,
two diode-pair clippers, then a Low band (87 Hz) and a High hump (960 + 1300 Hz), then Level.
- Amount 0 = off (default). Never switched on by Randomize / Mutate / Autorandom. PANIC turns it off.
- Dist, Low (+-15 dB), High (+-16 dB), Level (-24..0 dB).
- It sits before the Harsh stage, so both can stack.
- Digital clipping aliases a little; band limits between the stages keep it tamer. It is very loud at Dist 1: start with Level low.

**10-BAND EQ**: 31, 63, 125, 250, 500, 1k, 2k, 4k, 8k, 16k Hz, +-12 dB, Q 1.41. Switch it with the **EQ box at the top: Off / Pre / Post**.
- Pre = before the HM-2 (tighten the sound that hits the distortion). Post = end of the chain (final tone shaping, only on the processed sound in Effect mode).
- A soft ceiling after the EQ keeps boosts from passing full scale. Randomize and Mutate never touch the EQ.
- New presets 17-19: FX HM-2 chainsaw, FX HM-2 tight, FX Scoop EQ.

## Bug-fix round 2 (pedals)
- HM-2 now runs at 2x oversampling: aliasing about 7 dB lower at 48 kHz. Reusable helper `Os2x`; see ADDING_A_PEDAL.md (for a future Big Muff).
- Latency is now a constant 62 samples whether the HM-2 is on, off or partly mixed in (Dry/Wet alignment stays correct).
- Fixed: Pre EQ boosts and the 2x filter overshoot could pass full scale; both now have a soft ceiling.
- Tests added: EQ accuracy at 8 kHz-384 kHz, no timing jump when the HM-2 is switched on, old saved states without pedal entries.

## Big Muff fuzz (Pedals tab)
Big Muff Pi style fuzz, built from public circuit analyses: input booster (~17 dB), two cascaded clipping stages (23 dB and 25 dB, diode pair at about +-0.6 V,
band-limited like the real stages), Sustain between them, passive tone stack (low-pass 589 Hz blended with high-pass 1250 Hz = mid scoop near 900 Hz), recovery stage, Level.
- Amount 0 = off (default). Never switched on by Randomize / Mutate / Autorandom; PANIC turns it off. Sustain, Tone, Level.
- Order in the chain: EQ (Pre), Big Muff, HM-2, Harsh, EQ (Post). Both pedals can run together.
- Each pedal slot adds 31 samples, so the reported latency is now a constant 93 samples at that time (now 186, see the Japanoise round).
- New presets 20-21: FX Big Muff wall, FX Big Muff lead.
- The exact component values differ between Big Muff versions (and between the sources I read); the numbers here are one consistent choice, not a copy of one specific pedal.

## Output gain (louder in the DAW)
New **Out** slider (top bar, 0 to +24 dB, default +6 dB) before Master. A soft ceiling keeps the sound inside full scale, so Master is still the limit.
In Effect mode it only affects the processed sound; Dry/Wet 0 is still the untouched input.
Every factory preset now stores its own Out value (quiet presets +3..+10 dB, the loud walls 0 dB), so presets come out at a similar loudness:
clean synth presets went from about -18 dBFS RMS (peaks -9) to about -11 (peaks -3).

## Fuzz wah (Pedals tab)
A vintage Japanese style fuzz wah, in the spirit of the Guyatone FS-5 Wah-Fuzz (seen in a photo of Merzbow's gear) and the Shin-ei fuzz wahs.
No schematic of the FS-5 was available, so this is a character model, not a copy.
- **Pedal** = wah position, heel (about 400 Hz) to toe (about 2.2 kHz), resonant band-pass (Q 4.5). It is a normal host parameter: move it by hand or automate it in Reaper
  (envelope, MIDI CC, expression pedal). It never moves by itself. The filter is updated every 16 samples, so automation does not step.
- **Fuzz**: raspy, gated, asymmetric fuzz with a little octave-up grit. **Tone**: about 700 Hz to 9 kHz. **Balance**: 0 wah only, 0.5 both, 1 fuzz only. **Level**.
- Amount 0 = off (default). Never switched on by Randomize / Mutate / Autorandom; PANIC turns it off.
- Order in the chain: EQ (Pre), Fuzz wah, Big Muff, HM-2, Harsh, EQ (Post). Wah before the fuzz, like the classic order. Works in Synth and Effect mode.
- Latency: now a constant 186 samples (about 2.6 ms at 48 kHz): every pedal slot adds 31.
- New presets 22-23: FX Fuzz wah, FX Fuzz wah scream.

## Japanoise round: Turbo RAT, Wall stage, 10 new presets
Everything here is OFF by default, never switched on by Randomize / Mutate / Autorandom, and PANIC turns the two new Amounts off. Pedals tab, new cards **TURBO RAT** and **WALL**.

**Turbo RAT** (ProCo RAT / Turbo RAT style, modelled from the public analysis of the circuit; no original unit was compared): op-amp stage with gain 1 + Rd/Zg (0 to about 67 dB, audio taper, gain rising with frequency), LM308 limits (about 300 kHz gain-bandwidth, 0.3 V/us slew), diode pair (Clip 0 = silicon 0.65 V, 1 = LEDs 1.7 V like the Turbo RAT), Filter (one-pole low-pass 32 kHz down to 475 Hz), Level. Sits first in the pedal chain (Merzbow's documented chain was a RAT-type pedal early in the signal path).

**Wall**: splits the sound into low / mid / high (crossovers 80..400 Hz and 1.2..5 kHz with Split), slams each band into hard clipping separately (Low and High add up to +-12 dB extra on their band), adds them and clips the sum again. Sits after the HM-2. Meant for dense full-spectrum noise.

**Presets 24-33** (5 synth, 5 effect): JP Wall of noise, JP Turbo scream, JP Low concussion, JP Pause cut, JP Metal contact wall, FX JP Turbo RAT, FX JP RAT into wall, FX JP Wall, FX JP Total destruction, FX JP Feedback shriek. They switch the pedals they use on; any normal preset switches them off again.

Bug check after this round: block-size independence, switch-on clicks, state leaks, DC, tails, 11 sample rates, NaN/inf/out-of-range on every new control all passed; one bug found and fixed earlier (new Amounts were not clamped to 0..1). Preset values and ranges were validated against the spec.

Latency is now 186 samples (5 pedal slots x 31 + 31), about 3.9 ms at 48 kHz, reported to the host.

Measured on Linux only (see tests): Turbo RAT harmonics, Filter darkening, LED louder than silicon, Wall dense spectrum, peaks <= 1, 12-sample-rate stress, ASan/UBSan fuzz. Nothing has been listened to by anyone, and the Windows/MSVC build has still never been run.

## Burst edge (Masonna stop too aggressive)
New Harsh-tab control **Burst edge** (0..1, default 0 = the old hard ~1 ms cut, so nothing changes unless you turn it up; up to about 60 ms fade). Steepest 1 ms level drop of the gated harsh stage measured on Linux: 0.55 at edge 0, 0.21 at 0.5, 0.14 at 1. Presets: Masonna burst now has Edge 0.55, Burst on 70 %, rate 6; JP Pause cut has Edge 0.3. The control is a normal Harsh parameter, so Randomize/Mutate may move it, but the Burst gate itself still starts at 0 and is never switched on by them. Test: `tests/edge_test.cpp`.

## "Digital when loud" round
Measured on Linux with a hard-clipped 3.4 kHz sine (share of output power that is not on a harmonic = folded-back aliasing): Wall -17 dB -> -37 dB, HM-2 -24 dB -> -47 dB, RAT + Wall + Out +24 dB -13 dB -> -21 dB. Method: first-order antiderivative anti-aliasing (ADAA, `TanhAdaa`, `Clip4Adaa`, `KneeAdaa` in `alm_dsp.hpp`) on the Wall clippers, the HM-2 clippers and the Out-gain / Post-EQ soft knee. No extra latency.
New Harsh control **Soft ceiling** (`hsh_soft`, default 0 = old hard clip): rounds the Loud push into the ceiling with an anti-aliased saturator. Factory presets that use the Harsh stage now have it at 0.6. Out gains of all presets were re-measured.
Not changed: the Harsh stage's own clipper and its feedback loop run at the normal sample rate (they cannot be oversampled cheaply), so very bright harsh settings can still alias. Tests: `tests/alias_test.cpp`; the bug-hunt test caught one bug of this round (the HM-2 anti-aliasing state was reset to 0 instead of its bias point and leaked a small click when the pedal was switched back on) and it is fixed.

## Analog round
New **ANALOG** card (Pedals tab), off by default (Amount 0 = bit-exact bypass), never touched by Randomize / Mutate / Autorandom, PANIC turns it off. It sits after the Harsh stage and Post-EQ, before Out gain, no latency:
- **Sag**: slow, level-dependent gain loss like a tired power supply (attack 150 ms, recovery 0.4 s, up to about -3 dB). Measured: x0.96 at the start of a loud tone, x0.84 after 2.5 s.
- **Warmth**: asymmetric (biased) soft saturation, anti-aliased: even harmonics (2nd/1st = 0.05 at full Warmth on a 0.5 sine), unity gain for small signals.
- **Softness**: finite bandwidth, one-pole low-pass 16 kHz (0) down to 7 kHz (1): at 1 a 10 kHz tone is about halved in level.
Factory presets with Harsh or pedals on use it at Amount 0.6 (Sag 0.4, Warmth 0.5, Softness 0.5); Out gains re-measured.
Bug audit of this round: a comment I inserted on the same line as the Wall's oversampler setup silently switched the Wall off (silent output); the old "finite and <= 1" tests could not see that, so the bug-hunt test now also demands that every pedal makes sound. The anti-aliasing table is built in `prepare()` (not on the audio thread) and the anti-aliasing helpers sanitise NaN/inf. New ctest entries: bughunt, burst_edge, anti_alias, analog.

## From Pirkle, "Designing Audio Effect Plugins in C++" (chapters 19 and 22)
- Asymmetric clipping creates a DC offset, which tube and transistor stages remove with a coupling capacitor (a first-order high-pass). The Analog stage lacked it: up to -0.035 DC at full Warmth. Fixed with a 15 Hz high-pass inside the stage (test: |DC| < 0.003). All factory presets measured: worst DC 0.004.
- The book also warns that asymmetric waveshapers built from two different halves get a kink at the origin (extra high-frequency content). The Analog stage uses one smooth biased tanh instead, which the book lists as the kink-free approach.
- Chapter 22 shows 4x oversampling removing nearly all aliasing of a soft clipper; this project uses 2x plus anti-aliasing (ADAA) on the hard clippers. A 4x option remains on the to-do list.

## Crusher pedal (Pedals tab, card CRUSHER)
Digital lo-fi pedal after the Wall: **Amount** (off by default, never touched by Randomize / Mutate / Autorandom, PANIC turns it off), **Cutoff** (200 Hz to 20 kHz low-pass in front of the decimator), **Decim** (1 to 64, fractional sample-rate reduction by sample-and-hold), **Gain** (0 to 36 dB into an anti-aliased soft clipper), **Bits** (16 = off, down to 2) and **Level**. The aliasing of the decimator is the effect, so it runs at the normal rate with no oversampling and adds **no latency** (still 186 samples). It is an original design with the same four main controls as the common "Cutoff / Decim / Gain / Out" crusher pedals; the internals of any particular commercial pedal were not available and were not copied. Presets 34 and 35: JP Digital crush, FX JP Crusher. Tests: `tests/crusher_test.cpp` (bypass is bit-exact, Decim 8 holds samples, Bits 3 gives 3 levels, Cutoff darkens, hostile values).

## Rewrite of the Analog stage after Pirkle (ch. 19, TriodeClassA / ClassATubePre)
The Analog stage now follows the book's class-A triode design: **two cascaded triode stages**, each = biased arctangent waveshaper (asymmetric without the kink the book warns about; anti-aliased with ADAA, `AtanAdaa` in `alm_dsp.hpp`) + inverted plate output + coupling-capacitor high-pass (18 Hz) + cathode-bypass low shelf (88-90 Hz, -4 dB / -2 dB at full Warmth); the two inversions cancel. Sag (which the book's model leaves out) comes before the stages, Softness after them. Controls are unchanged (Amount, Sag, Warmth, Softness). Tests unchanged and passing (bypass bit-exact, 2nd harmonic 0.049, DC 0.0000, small-signal gain x0.88 at 300 Hz because of the shelf, sag x0.91 -> x0.81). Worst DC over all presets: 0.003. Out gains re-measured.
What was not rewritten: the rest of the engine already uses the book's techniques (oversampling around the nonlinear parts only, soft-knee waveshapers, DC-blocking high-passes, smoothed parameters). The book's framework classes (AudioFilter, ASPiK/RackAFX plumbing) are not used because this project is a single JUCE plugin with its own tested engine.

## First Windows build (GitHub log, Dec 11)
The first MSVC build stopped with exit code 1 because `tests/bughunt.cpp` used `M_PI`, which Visual C++ does not define (Linux compilers do). Replaced by `alm::kPi`. The rest of the log was only harmless warnings (C4458: a local variable named like a class member). Rule from now on: never use `M_PI` and friends; use `alm::kPi`.

## GUI round (from Pirkle ch. 6-7 and 21)
- Window is now 1160x900 with an analyzer strip at the bottom: log-frequency FFT spectrum (2048-pt Hann, dB re full scale, graticule, peak-hold), waveform view (min/max per pixel, graticule), and LED-style OUT/IN level meters (RMS ballistics, peak hold, latched CLIP lamp, click to clear).
- Pedal cards have an ON/OFF LED (click it to switch the stage; it restores the previous Amount).
- Master and Dry/Wet show 2 decimals.
- Audio thread only writes lock-free atomics; all FFT work runs on the GUI thread. Not heard or seen on a real Windows host yet.

## FX-only round
- The plugin now loads as an **effect** (Mode defaults to Effect; VST3 category Fx): it makes no sound until audio comes in, so you decide when to use it. The Synth mode is still in the Mode box for old projects.
- All old presets were deleted and rewritten: 27 effect presets (Init = clean, then pedal and Harsh-stage designs such as Masonna burst, Merzbow wall, Dead body love, Pause cut, Low concussion, Digital crush, Metal scrape, RAT, Wall, Crusher, Big Muff, HM-2, Fuzz wah). Out gains were re-levelled with a -12 dBFS guitar-like riff so peaks land near -3 dBFS. Init stays at 0 dB.
- Measured only; not heard.
