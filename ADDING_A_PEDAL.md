# Adding another pedal (for example a Big Muff fuzz)

The Pedals tab and the engine are built so a new pedal is about one function and a few lines. Checklist:

1. **Parameters**: add them to `ALM_plugin_spec.json` (`"tab": "Pedals"`, a new `"card"` such as `"BIG MUFF"`, ids with one
   prefix, e.g. `bm_mix`, `bm_sustain`, `bm_tone`, `bm_level`). `bm_mix` default 0 = off. Run `python3 tools/gen_params.py`.
   The editor builds the card and sliders by itself from the spec.
2. **Engine** (`src/alm_engine.hpp`): copy `hm2()`. Keep its pattern:
   - the dry path always goes through a ring of `LAT_PEDAL` samples, so the slot never changes timing;
   - the clipping runs inside `hmOs.run(osH, n, x, wet, lambda)` (the `Os2x` helper, 2x oversampling, 31 samples delay): give the new
     pedal its own `Os2x` member, and design its filters at `2 * fs`;
   - finish with `softKnee(wet)` so the 2x filter overshoot can never pass full scale.
   Add its controls to the `ctl` enum and call `S(...)` for them in `src/alm_block.hpp`, then call the function next to `hm2(...)`.
   Chain order is: ... tape, ring mod, EQ (Pre), Fuzz wah, Big Muff, HM-2, [new pedal here], Harsh, EQ (Post), effect dry/wet, Master.
   Every pedal slot delays by `LAT_PEDAL` (31) samples, always. A new pedal means `NUM_PEDALS` + 1 (the total reported latency `LATENCY` follows by itself; the Python compare test shifts by `(NUM_PEDALS)*31` samples).
3. **Safety rules (same as Harsh / HM-2)**: off by default; never switched on by Randomize / Mutate / Autorandom
   (add the prefix to `pedalPrefixes` in `plugin/PluginProcessor.cpp` and its mix to the PANIC list); output never above full scale.
4. **Tests**: copy the HM-2 tests in `tests/fx_test.cpp` (off = untouched, tone/gain, ceiling, no timing jump) and the Randomize/Mutate
   test in `tests/plugin_test.cpp`; the fuzz and stress runs pick up new parameters by themselves.
5. **Big Muff notes (now implemented as `bigMuff()`)**: two cascaded clipping stages with diode pairs and a lot of gain, the
   Sustain control sets that gain, a passive tone stack that blends a low-pass and a high-pass (Tone knob) with a mid scoop around
   1 kHz, Volume at the end. Fits the same pattern: 2x oversampled gain + clip + clip, tone stack, level.

## Lesson from the Turbo RAT / Wall round
- In `src/alm_block.hpp` the Amount of every pedal MUST go through `clip01(...)` (see `hm_mix`, `rt_mix`, `wl_mix`); the fuzz test feeds out-of-range values and found a pedal whose Amount was not clamped (output above full scale).
- Add the pedal's parameters to the "push hot" line in `tests/fuzz.cpp`, to the lists in `tests/plugin_test.cpp`, and update the shift in `tests/compare_py.py` to `NUM_PEDALS*31`.
