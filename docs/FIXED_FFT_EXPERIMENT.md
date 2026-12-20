# Integer FFT hot-path experiment

> Historical experiment: its branch names, compile switches and timings describe
> the earlier test build. Current firmware is integer-only with 64 Mel bands;
> see [current branches](BRANCHES.md). Do not restore temporary benchmark code
> to `main` when reproducing this experiment.

> Historical report. Benchmark programs/build flags described below were removed
> from the active project on 2026-12-20. Reproduction requires the
> [pre-cleanup source archive](../../voice_recog/artifacts/diagnostics/benchmark_cleanup_20261220_161744/source_before_cleanup.zip).


Historical experiment snapshot; current branches are listed in [BRANCHES.md](BRANCHES.md).

Branch `experiment/voice-fixed-fft` extends exact overlap-cache experiment a372953.
The parent measured approximately 2.014 s for the floating frontend and 14 ms
for TFLM invocation on the ESP32-C3. These are parent measurements, not measurements
performed by this agent. Cache reuse alone cannot bootstrap when consecutive
windows advance beyond their overlap.

## Algorithm and layout

- `VOICE_FIXED_FFT=1` selects the experimental backend on this branch. Set it to
  zero to compile the original float FFT without altering model data or shapes.
- Hann and twiddle source values are computed with the same double-to-float
  initialization as before, then represented in Q31. Float mel weights/log floor
  remain unchanged.
- PCM16 is converted to Q30, reserving one guard bit. Q31 products use int64 and
  round to nearest, ties to even. Every butterfly stage divides by two with the
  same rounding. Normalized complex magnitudes stay near at most 2^30 integer
  units, half the signed-int32 numerical range, leaving one guard bit.
- A sum/difference of two int32-by-Q31 products fits int64: twiddle coefficient
  L1 norm is at most approximately sqrt(2)*2^31, below the 2^32 bound needed to
  overflow signed int64 when multiplied by a full int32 component.
- The final spectrum is multiplied by 512/2^30 before the original squared
  magnitude, mel accumulation and natural log. Model FFT normalization therefore
  remains the original unnormalized-DFT convention.
- Fixed and floating extractor objects both occupy 10,636 bytes on the native
  host. Arrays replace one another at compile time; no second FFT workspace is
  allocated. The separate feature cache/ring overhead stays as documented in
  INCREMENTAL_EXPERIMENT.md.

## Numerical checks

`scripts/test_fixed_features.py` compiles float, fixed, and checked fixed readers.
The checked binary uses GCC `-ftrapv` plus int32 stage-range assertions. All three
run on 115 vectors: silence/DC including PCM limits, low-amplitude through
full-scale tones, impulses, random signals at ten amplitudes, clipped multitone
mixtures/DC offsets, Nyquist alternation, clipping steps, chirp and sparse PCM.
Four wrapped-input cases are checked separately.

All vectors pass the existing Python feature tolerance: absolute 0.003 and
relative 0.0005. Largest fixed-vs-float feature difference was 0.00267124176.
The checked binary completed without overflow traps/assertions and was bit-equal
to the normal fixed binary.

Using the existing diagnostic model input scale 0.0784289166 and zero point 48,
41 of 112,700 quantized input elements differed from float (approximately 0.0364%),
always by one int8 level. This includes near-floor and clamped/high-dynamic-range
inputs. The approximation is explicitly NOT bit-identical to float, and finite
vectors are not a proof of speech accuracy over arbitrary real recordings.

Additional regression runs with integer FFT selected by default:

- All six existing native firmware regression groups: PASS.
- Exact cache/window native regression: PASS; cached rows remain byte-identical
  to a full window using the selected integer backend.
- All six Python NativeCompatibilityTests: PASS, including original feature
  tolerances, wrapped PCM, model ABI/protocol and recorder-to-WAV compatibility.
- `git diff --check`: PASS.

## Host performance and hardware limits

For 100 full windows on the Windows host, float took 28,792 us and fixed took
132,134 us. This host has floating-point hardware; its slower integer result is
not a prediction of ESP32-C3 performance. The target has no floating-point unit,
so removing FFT software-float operations is the purpose of this experiment.
On-board feature_us/inference_us/age/cache_frames must decide whether to retain it.

This agent performed no serial access, firmware build or upload. Hardware age-limit
regression and OLED/capture continuity are both NOT TESTED by this agent. Parent
will append actual target results. Synthetic model outputs remain diagnostic-only;
no real speech accuracy is claimed and no microphone sample rate/model format changed.
