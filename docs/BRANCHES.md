# Retained branches

Current working configuration: `feature/voice-integer-fft` now selects integer
FFT (`VOICE_FIXED_FFT=1`) with the current 64-band detail64 model after reference
compatibility checks. The trainer/model remain unchanged; float comparisons use
`VOICE_FIXED_FFT=0`. Window stride is 20 ms and the old 624 ms cap remains disabled.
Integer64 and the selected OLED defaults have now been built/uploaded and measured.
See [the OLED results](OLED_PERFORMANCE.md) for current evidence and limits.
[Compatibility evidence](../../voice_recog/artifacts/diagnostics/integer64_20261218_210355/REPORT.md)
is distinct from the historical 20-band branch timing results below.

There are four local branches in each repository. `main` contains the selected
integer FFT version. Continue development with `feature/voice-integer-fft`
checked out; `main` and that feature branch point to the same version at this
handoff. Later feature commits do not automatically move `main`.

| Branch | Purpose |
|---|---|
| `main` | Saved selected integer FFT version, including the optimized processing and 624 ms stale-result cutoff. |
| `feature/voice-integer-fft` | Selected design: integer FFT, overlapping feature cache, one recognition job, 100 ms window stride; reject results older than 624 ms. |
| `feature/voice-floating-fft` | Same scheduler, cache, window stride and compatibility fixes; original floating-point FFT selected. Its stale-age limit stays disabled because integer timings do not apply to it. |
| `backup/voice-latency-20261213` | Exact pre-experiment source snapshot from December 13, 2026. |

In `voice_recog`, both feature branches intentionally contain identical model
training/export tools. FFT selection and stale-result enforcement belong only
to the corresponding firmware branch. All smoke-workflow and Dense-quantization
compatibility fixes are preserved in both feature versions.

## Integer stale-result limit

`include/voice/voice_model_config.h` sets `VOICE_RESULT_MAX_AGE_MS` to `0x0270`
(624 ms). Existing enforcement in `src/voice/voice_model.cpp` discards a result
when its age is greater than that limit, before confirmation or command dispatch.
The age runs from the end of the captured audio window to main-loop consumption;
it includes scheduling and alignment lag, and is not the length of the utterance.

The complete successful BENCH rows in the `fixed_cache_100ms` and
`preferred_corrected_golden` logs both have maximum age **520 ms**. This includes
the 49-row cold calculation following recording, not just the 99 ms maximum
in the steady-state corrected-model stress interval. The requested factor gives
**520 x 1.2 = 624 ms**. Existing recording/error epoch invalidation is preserved.
A larger or different trained model may need a new measurement and cutoff.

The floating-point alternative uses `VOICE_FIXED_FFT=0` and retains a disabled
age cap (`VOICE_RESULT_MAX_AGE_MS=0`) instead of applying the integer model's
624 ms cutoff to a backend previously measured around two seconds.

## Preservation and historical reports

The former local `main`, `experiment/*` and `feature/voice-low-latency` names were
consolidated. Their complete pre-cleanup histories are preserved in verified
Git bundles, including every removed branch tip:

- Firmware: `.pio/latency/branch-consolidation-20261214/research-before-consolidation.bundle`
- Model tools: `artifacts/latency_experiments/20261213/branch-consolidation-20261214/research-before-consolidation.bundle`

Each archive folder includes `before.json` with the old branch-to-commit map.
The original duplicate `main` refs were removed during the three-branch cleanup,
then restored at the optimized integer version at the user's request. Backup
refs still point to their exact original commits (firmware `1fe3c79`, model tools
`c638d66`). Existing remote
refs were not changed or pushed. Old experiment worktrees were left intact at
detached commits, preserving ignored local test artifacts without extra branches.

Existing experiment reports describe the historical measurements and build
settings; removed branch names in those reports refer to the archived snapshots.
The floating branch shares the optimal non-FFT code but has not been separately
benchmarked with that exact final combination. The 624 ms integer cap is a new
configuration derived from the recorded measurements. This consolidation did
not compile or upload firmware. Previously uploaded firmware is unchanged until
the newly selected branch is built and uploaded.
