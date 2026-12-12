# Step 3: C++ engine port (header-only, no dependencies)
Files: src/alm_dsp.hpp, alm_params.hpp (generated), alm_engine.hpp, alm_block.hpp. Tests in tests/.
Checked against ALM_DSP_5_4.py v2.8.1:
- Deterministic chain (FM, sub, feedback buffer, saturator 2x, cavity, LP, scream, DC/limiter, tape sat,
  harsh without feedback-folding): sample-level match, max diff 1e-8..8e-7 (float32 rounding).
- Chaotic harsh feedback with wavefolder: diverges after ~1300 samples, but Python does the same with a 1e-7 Hz change.
  Statistics match (RMS 0.319 vs 0.318).
- Random stages (6 noise colours, generator, clock/env/S&H, metal, tape wobble/hiss, gate, crumble): RMS within 0.2 dB,
  band means over 6 seeds within 0.5 dB.
- Fuzz (7200 blocks, NaN/inf/out-of-range params, block sizes 1..20000, input NaN, resets) under ASan+UBSan: 0 bad samples, peak <= 1.0.
- CPU: ~1.3% (defaults) to ~4.7% (everything on, 96 kHz) of one core per instance on the test machine.
NOT done: nothing has been heard; plugin shell (step 4); denormal flush must be enabled by the plugin (JUCE ScopedNoDenormals).
