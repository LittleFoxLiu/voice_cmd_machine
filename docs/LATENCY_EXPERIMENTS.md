# Voice responsiveness experiments

> Historical experiment: its branch names, compile switches and timings describe
> the earlier test build. Current firmware is integer-only with 64 Mel bands;
> see [current branches](BRANCHES.md). Do not restore temporary benchmark code
> to `main` when reproducing this experiment.

> Historical report. Benchmark programs/build flags described below were removed
> from the active project on 2026-12-20. Reproduction requires the
> [pre-cleanup source archive](../../voice_recog/artifacts/diagnostics/benchmark_cleanup_20261220_161744/source_before_cleanup.zip).


Historical measurement report. Current branch choices and the newly enabled
624 ms integer stale-result cutoff are documented in [BRANCHES.md](BRANCHES.md).
Branch names below refer to the pre-consolidation archived snapshots; the
recorded performance runs used a disabled cutoff unless otherwise stated.

## Selection and preservation

Selected firmware branch: `feature/voice-low-latency`. Use one recognition worker,
a 100 ms window stride, fixed-point FFT, and an overlapping-feature cache.
Model tools are in sibling `voice_recog`; see its `MODEL_WORKFLOW_AUDIT.md` and
`MODEL_PERFORMANCE_AUDIT.md`. Tests were explicitly authorized, including board uploads.

Firmware `main` and `backup/voice-latency-20261213` preserve the original
`1fe3c793f794c8c9cf7e976f1b3aed33d8e0ecd6`.
The model project initially had no Git history; its original source snapshot is
`main` and `backup/voice-latency-20261213` at
`c638d666f079b902e0d417d9f8fa493df97af888`. Real audio and environments remain outside Git.
Experimental snapshots are retained in the verified Git bundles described in
BRANCHES.md; no remote push was made.

## Board measurements

ESP32-C3, single core, 160 MHz, COM13; INMP441 SD5/SCK6/WS7/LR-ground;
SH1106 128x64 at 0x3C, SDA3/SCL4, global 180-degree rotation.
The six controlled runs used the same 8,016-byte synthetic model and benchmark
build environment. All figures below are wall-clock time, including preemption.

| Variant | Windows | Feature ms median | Invoke ms median | Result age ms median | Age p95 ms | Free heap bytes median |
|---|---:|---:|---:|---:|---:|---:|
| baseline_200ms | 16 | 2014.0 | 14.0 | 2033 | 2050 | 89444 |
| short_100ms | 15 | 2029.6 | 14.1 | 2048 | 2090 | 89532 |
| timeshare_200ms | 18 | 1997.2 | 14.0 | 4077.5 | 4113 | 52704 |
| combined_100ms | 16 | 2001.1 | 14.0 | 4114.5 | 4135 | 52572 |
| fixed_cache_200ms | 160 | 101.3 | 13.6 | 126 | 134 | 85388 |
| fixed_cache_100ms | 321 | 50.8 | 13.9 | 74 | 84 | 85388 |

Result age starts at the end of a captured audio window and ends when its result
reaches the main loop. It is not the complete spoken-command response time:
utterance duration, window alignment, two accepted confirmations, confidence/margin
thresholds, duplicate suppression and OLED transfer completion also affect response.
The selected legacy-model run reduced median processing age from 2,033 to 74 ms
(about 27.5 times); it processed 321 windows in 32 seconds with exactly 100 ms strides.
Its feature cache computed five new frames per update instead of 49.

Every six-way run had zero I2S read failures and zero reported display errors;
each produced two valid one-second/16,000-sample PCM recordings with sequence and
whole-clip CRC validation, then resumed inference. Display acknowledgements confirm
transfers, not visible pixel correctness. The host acknowledgement timing also
contains USB/host scheduling and should not be treated as OLED transfer time.
The original age limit rejected all 16 baseline results; the measured selected-design snapshot disabled
that limit and retains epoch invalidation across recording and audio errors.

**Important numerical limitation:** the common historical synthetic model used
per-channel Dense weights. Subsequent checks proved the installed embedded kernel
handled those incorrectly (up to 17 output LSB difference). These six runs establish
relative computational workload and scheduling behavior, not correct recognition
scores or speech accuracy. It is rejected by the final importer and firmware.
A corrected model and complete board numerical verification are reported below.

## Why recognition was slow

About 99.3 percent of measured feature-plus-model time belonged to the original
frontend, not TFLite invocation. The C3 lacks a hardware floating-point unit.
Its original 49 FFTs per window execute 112,896 complex butterflies: approximately
1,128,960 software floating-point arithmetic helper calls, plus 980 logarithms.
The actual build used `-Os`, not `-O0`; `delay(1)` yielded one tick at 1,000 Hz.
Trigonometric table setup runs during construction, not every audio update.
The software-float interpretation is consistent with Espressif's
[performance guidance](https://docs.espressif.com/projects/esp-idf/en/release-v5.5/esp32c3/api-guides/performance/speed.html)
and [core/FPU overview](https://developer.espressif.com/blog/2025/10/cores_with_fpu/);
per-stage counts and timing attribution come from this project's compiled code
and board logs, not those general documents.

Requesting windows twice as often did not make a two-second frontend finish faster.
Two time-sliced jobs on one core split the same CPU and retained older audio;
measured result age increased to about four seconds and free heap fell by roughly
36 KiB. Combining those jobs with shorter requests still performed poorly.
Those designs are archived for comparison and were not selected.

The selected FFT uses bounded fixed-point arithmetic with 64-bit products and
restores the original magnitude normalization before the same mel/log frontend.
A sample-grid-aligned cache reuses overlapping feature rows and recomputes rows
entering the window. Cold/reset windows still require all 49 rows. There is one
interpreter and a protected result mailbox; no unbounded queue or second I2S owner.
Cache state is invalidated by recording, audio errors, and stream epochs.

Fixed and original FFT outputs are numerically close, not bit-identical. Host
comparison covered 115 signals plus wrapped cases against the original Python
contract (atol 0.003, rtol 0.0005); maximum feature difference was 0.00267124.
41 of 112,700 quantized features differed, all by one LSB. Overflow-trap checks
passed. The FFT workspace remains 10,636 bytes; the cache and larger ring add
roughly 4.6 KiB. Firmware static RAM is about 20.7 KiB; dynamic model/capture
buffers are separate. The diagnostic arena budget was 98,304 bytes, with 5,316
bytes actually used by the legacy model; future trained models can differ.

## Module ownership and behavior

- `control/flow_control.cpp` retains startup and runtime scheduling. Microphone
  service alternates with bounded serial, display, and recording work.
- `voice/voice_window.*` owns bounded, sample-grid-aligned audio snapshots.
- `voice/voice_feature_cache.*` owns reuse/reset of overlapping feature rows.
- `voice/voice_features.cpp` owns DSP; `VOICE_FIXED_FFT=0` selects the original
  float backend for comparisons. `voice_model.cpp` owns the worker, interpreter,
  prediction acceptance, and result invalidation.
- `voice/voice_model_validation.*` checks Dense compatibility before arena
  allocation and optionally checks network and frontend golden vectors at startup.
- `commands/voice/voice_status.cpp` exposes read-only `voicestatus`. Benchmark telemetry
  and synthetic execution are opt-in; the normal build defaults to both disabled.
- `scripts/benchmark_voice.py` records raw serial, metrics, recording files and
  display stress events. `--expect-placeholder` checks normal no-model firmware.

Voice results remain OLED text only; they do not execute onboard LED commands.
Manual LED commands remain independent. Ahh behavior stays removed. Recognition
stays local; USB audio transfer is used only by explicit recording tests.
Five quiet seconds still request display off. Confidence, margin, confirmations,
one-second duplicate suppression, raw PCM format and recording framing are unchanged.

## Model workflow fixes

The Python workflow now rejects invalid epoch/config values, malformed recording
sidecars and empty datasets instead of creating misleading production exports.
The converter disables per-channel quantization specifically for Dense layers;
per-channel convolution remains enabled. Export/install and firmware reject
unsupported historical Dense quantization. No generated diagnostic byte arrays
are committed in place of the user's original placeholder.

The corrected diagnostic model is 7,696 bytes, SHA256
`907d231e66ed1d8dec286720828ade483e79558369cfd397afb5331446f38809`.
It is synthetic and explicitly not a trained command recognizer. The optional
board check compares eight desktop network input/output vectors and a 16,000-sample
PCM frontend fixture, with at most one quantization LSB allowed. Checks run before
capture and reset the feature cache on exit. Normal builds need no fixture headers.

## Validation and reproduction

Final native tests passed all six firmware workflow groups and cache tests.
Final Python run passed 53 tests (no skips), including frontend and workflow checks.
Smoke training, evaluation, quantization, export/re-export, default synthetic-model
rejection and explicitly allowed synthetic install were exercised in isolated artifacts.
The model import script backs up exact generated bytes and restores them in `finally`;
it rebuilds the restored firmware and never uploads by itself.

Artifacts: sibling `voice_recog/artifacts/latency_experiments/20261213/hardware/`
contains per-run `metrics.json`, `serial.log`, `events.json` and recordings.
`incomplete_capture_before_upload` is explicitly invalid and excluded.
Firmware `.pio/latency/builds/<variant>/` preserves images, maps and manifests;
`.pio/latency/` preserves build logs and the exact original model backup.
Artifacts are local, ignored by Git. No user's real training clips were replaced.

```powershell
# Compare selected firmware; synthetic diagnostic installation must be explicit.
platformio run -e voice_benchmark -t upload --upload-port COM13
python scripts/benchmark_voice.py --port COM13 --duration 45 --stress --clips 3 --output <new-folder>
# Normal firmware has no trained model until the user trains and installs one.
platformio run -e adafruit_qtpy_esp32c3 -t upload --upload-port COM13
python scripts/benchmark_voice.py --port COM13 --duration 15 --stress --clips 1 --expect-placeholder --output <new-folder>
```

## Final hardware numerical checks and restoration

The corrected model was uploaded with write-hash verification and checked on the
actual ESP32-C3. All eight network output vectors matched exactly (maximum zero
LSB); the actual frontend PCM fixture passed with maximum one LSB. The 45-second
OLED stress run processed 450 windows: feature median 50.801 ms, Invoke median
13.8725 ms, result age median 74 ms / p95 83 ms / maximum 99 ms. All 34 stress
frame transfers were acknowledged, three one-second recordings passed CRC/sequence/
sample-count checks, and 60 predictions followed recording. A cold post-recording
window recomputed all 49 rows: 496.452 ms feature time and 520 ms result age;
that reset cost is excluded from the steady-state 74 ms statistic. The next ages
were 292, 175, 110, 79 and 74 ms as the worker caught up; the recording pause also
requires collecting a fresh one-second window. Free heap was stable
at 85,368 bytes, largest block 73,716 bytes. No I2S or display errors were reported.

Mandatory issue tracking:

| Issue | Baseline | Selected corrected-model run |
|---|---|---|
| 1.5-second result-age rejection | FAIL: 16/16 results stale | PASS: limit disabled, no stale rejection; max observed age 99 ms |
| OLED update causes I2S capture errors | PASS in measured stress run: zero errors | PASS: zero I2S errors during OLED stress and recording/recovery |
| Visible screen pixel correctness / spoken-command accuracy | NOT TESTED | NOT TESTED: transfer ACKs and synthetic vectors do not establish these |

Final restoration: PASS. Normal environment `adafruit_qtpy_esp32c3` built and
uploaded on COM13 with flash hash verification. It uses 461,373 bytes application
flash and 20,756 bytes static RAM. The exact original generated placeholder SHA256
is `2739d86bafc1c735fb296072e47843674c37d05a91b9d22c933f1394b31876b9`.
No temporary metadata or golden fixture headers remain, and normal diagnostic
flags are zero. Runtime status confirms model_bytes=0 / initialized=0. A final
15-second OLED stress run acknowledged 12 frames, reported zero I2S/display
errors, and saved one additional CRC/sequence-valid one-second recording.
No inference is expected with the original empty placeholder. A trained model
must still be collected, trained and installed before real voice commands work.

The real import/restore script also passed against the corrected model: both the
temporary model build and rebuilt original placeholder succeeded. Exact source
restoration and absence of metadata were rechecked after it completed.
The board is left running this normal selected-branch image; COM13 was closed
after the test. In total, eight valid hardware runs produced 16 valid recordings;
the pre-upload incomplete capture is excluded. Full logs remain in the local
artifact paths above. All original backup refs were verified unchanged.
