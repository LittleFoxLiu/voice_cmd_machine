# Incremental feature-cache experiment

> Historical experiment: its branch names, compile switches and timings describe
> the earlier test build. Current firmware is integer-only with 64 Mel bands;
> see [current branches](BRANCHES.md). Do not restore temporary benchmark code
> to `main` when reproducing this experiment.

> Historical report. Benchmark programs/build flags described below were removed
> from the active project on 2026-12-20. Reproduction requires the
> [pre-cleanup source archive](../../voice_recog/artifacts/diagnostics/benchmark_cleanup_20261220_161744/source_before_cleanup.zip).


Historical experiment snapshot; current branches are listed in [BRANCHES.md](BRANCHES.md).

Branch: `experiment/voice-incremental`, based on opt-in timing baseline `05d8bb2`.
Original firmware is preserved on `backup/voice-latency-20261213`.

## Design

- `voice/voice_features.*`: exposes one-row extraction; the full-window API calls
  the same arithmetic for each row. Neither the model input nor Python contract
  changes.
- `voice/voice_window.*`: captures PCM into a 16,320-sample ring and copies stable
  16,000-sample snapshots aligned to the 320-sample feature hop. One extra hop
  prevents loss of the alignment prefix after irregular 240/256-sample reads.
- `voice/voice_feature_cache.*`: worker-owned cache reuses overlapping rows and
  extracts only newly introduced rows. It is reset when the capture epoch changes.
- `voice_model.cpp`: retains one serialized interpreter; main-loop capture does
  copies/counters only. Snapshot cadence aligns to the feature grid. Reset and
  recording invalidate old predictions as before. Diagnostic BENCH includes the
  number of recomputed rows. A pending result mailbox blocks starting another
  inference until the main loop consumes that result.

The age cutoff remains configurable and unchanged by this branch. The parent
experiment may disable it independently. Synthetic models remain diagnostic-only.

## Local checks performed

- New native feature-cache regression: PASS, including byte-for-byte equality
  with full extraction over random PCM, fixed-grid overlap, irregular chunks,
  circular-wrap copies, repeated/large-gap windows, reset/silence, and invalid inputs.
- Existing Python native compatibility subset: PASS (5 tests): original C++/Python
  parity on silence/DC/tone/random/impulse and wrapped PCM, model ABI, protocol,
  and exact firmware-recorder PCM transfer into the Python receiver.
- Existing six native firmware regression groups: PASS (recorder/serial, capture,
  microphone fan-out/quiet/reset, asynchronous display commands, exact SH1106
  transport, and flow-controller initialization/scheduling guards).

Host-only illustrative benchmark, 40 windows advanced by 200 ms:

| Method | Total wall time | Extracted rows |
| --- | ---: | ---: |
| Full frontend | 12,074 us | 1,960 |
| Cached frontend | 2,349 us | 439 |

This run was approximately 5.14x faster on the Windows host; timing is not an
ESP32 estimate. First window computes 49 rows, each later window computes 10.
No neural-network inference is included in this frontend-only benchmark.

The cache object is 14,584 bytes on the 64-bit host (expected 14,576 on RV32 with
8-byte uint64 alignment), compared with the 10,636-byte original extractor.
The ring expands by 640 bytes; static position/epoch counters add a few dozen
bytes. Total incremental working memory is approximately 4.6 KiB, not another
96 KiB interpreter arena. Actual MCU allocation/layout belongs in board results.

## Limits and required board checks

- No hardware, firmware build, upload, or serial access was performed by this agent.
- Age-limit issue: NOT TESTED on hardware by this branch's agent.
- OLED/capture continuity issue: NOT TESTED on hardware by this branch's agent.
- If real processing advances the audio window by >=980 ms, the cache has no rows
  to reuse. Cold-start/gap cost remains a full frontend. Do not extrapolate the
  host speedup to an overloaded MCU; inspect feature_us/inference_us/cache_frames.
- The stable PCM snapshot prevents capture/worker races. Alignment intentionally
  adds at most one feature hop (<20 ms) of window lag, included in BENCH age.
- Sampling cadence must be a positive multiple of the 320-sample feature hop.
- Speech recognition quality still requires a real trained speech model/data;
  synthetic smoke output is only infrastructure/performance evidence.
