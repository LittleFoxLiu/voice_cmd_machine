# Calibrated voice command acceptance

The user selected a **500 ms global command block** on 2026-12-21 after
reviewing the final-display/flicker replay. Confidence thresholds and display
behavior are unchanged; no display-settling delay is added. The original 250 ms
calibration measurements below remain historical results, not measurements of
this 500 ms selection.

The current detail64 integer-FFT firmware uses runtime thresholds in
`include/voice/voice_model_config.h`:

- B = **0.37890625**: minimum confidence for either path.
- A = **0.8046875**: confidence strictly above A can dispatch on one result.
- B <= confidence <= A requires **two consecutive matching** qualifying results.
- Margin must be **at least 0.15** on both paths.
- After an accepted dispatch, block all further live confirmations for **500 ms**.
  Capture/inference continue; blocked results do not count toward confirmation.
  At expiry the two-result path needs fresh evidence. Boot has no initial block.
- Weak command scores clear pending confirmation but do not release same-label
  suppression. An unmapped/reject label rearms it. Other labels remain independent
  after the global block expires. Production/mapping checks still apply.

`src/voice/voice_acceptance.cpp` owns these decisions. `voice_model.cpp` supplies
scores and invokes the existing command handler only after acceptance. Capture,
integer FFT, model bytes, cache, 20 ms requested stride and OLED scheduling are
unchanged. The manual `test` command remains a raw-prediction diagnostic.

The export metadata still describes its original 0.8 threshold; runtime B is an
explicit firmware override. `vlog` reports effective thresholds, `block_ms` and
`rearm=reject`. The existing `cooldown_ms` column now reports remaining block time
before that result; a blocked mapped result has reason `cooldown`.

## December 22 model selection

Both December 18 checkpoints used the same training, validation and test
recordings. The firmware now uses `adopted_detail64_20261218` (`89bda212bda0`).
The original calibration used `20261218_153321_4decb3` (`54694083e18f`).

| Checkpoint | Desktop clips correct | Validation event F1 | Test event F1 | Test TP / FP / FN |
| --- | ---: | ---: | ---: | ---: |
| Selected `89bda212bda0` | 130/140 | 84.20% | 88.49% | 4686 / 328 / 891 |
| Earlier `54694083e18f` | 129/140 | 82.45% | 88.47% | 4685 / 329 / 892 |

The comparison used [archived integer FFT features](../../voice_recog/artifacts/diagnostics/voice_acceptance_20261220_164524/)
from 348 streams per split, a simulated fixed 260 ms cadence, 13 start phases
and the current 500 ms block. It counted each matched command once using window
end times from phrase onset through 600 ms after phrase end. The archived model
outputs were spot-checked at three positions per stream. The selected checkpoint
ran on all 141,595 windows. Both had 29 false dispatches on command-free test
streams across the phases. Reused clips and timing phases are correlated.
The test F1 difference is one matched event. Board timing was not measured.

On ten additional December 21 `unknown` clips, both models predicted
`brightness_mid` five times, `white_light` four times and `silence` once.
Six selected-model errors and eight earlier-model errors passed the single-result
score and margin gates. These were isolated desktop clips using the training
frontend. Live suppression and BLE delivery were not simulated for those clips.

## Original calibration on checkpoint `54694083e18f`

The 2026-12-20 search evaluated 65,601 parameter combinations/runs on a separate
validation session, then froze the selection before scoring the test session.
Across 348 continuous fake-microphone streams per split and 13 timing phases:

| Held-out test | Precision | Recall | Event F1 |
|---|---:|---:|---:|
| Previous A=90%, B=80%, no block | 93.50% | 81.01% | 86.81% |
| Selected thresholds/rearm + 250 ms block | 91.52% | 86.66% | 89.02% |

This improves F1/recall, not maximum precision. Against the selected rule without
blocking, the block reduced false dispatches from 544 to 448 while losing 57 TP.
Validation F1 barely distinguishes 250 ms from no block; 300 ms and longer hurt
nearby-command recall. At a hypothetical 100 ms processing cadence this selected
rule was worse than the old baseline, so retune if actual throughput changes.

The replay uses real recorded phrases/silence/noise, actual firmware integer FFT,
and prior measured 240 to 280 ms prediction cadence. It is single-speaker synthetic
replay, not fresh on-board speech/latency verification. Ten host regression groups
passed; exact production-filter parity covered 251,484 prediction decisions.
No firmware build or upload was done for this calibration.

Full report/audio/scores/errors/search tables:
`../../voice_recog/artifacts/diagnostics/voice_acceptance_20261220_164524/REPORT.md`.
Temporary replay/search tools are recorded only on
`experiment/voice-acceptance-20261220` in the two projects. Main keeps production
code plus isolated permanent host regressions. The pre-calibration backup remains
`backup/integer-fft-20261220`; do not move it to experiment results.
