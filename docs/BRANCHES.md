# Retained branches

The three normal branches remain, with a dedicated calibration experiment branch:

| Branch | Purpose |
|---|---|
| `main` | Integrated current integer64 application/training workflow. |
| `feature/voice-integer-fft` | Active development branch; selected checkout. |
| `backup/integer-fft-20261220` | Preserved pre-calibration baseline from the 2026-12-20 consolidation. |
| `experiment/voice-acceptance-20261220` | Recorded replay/search tools and results, kept separate from production. |

`main` and `feature/voice-integer-fft` include the selected production acceptance
filter. The backup stays at its original consolidation tip; do not move it to
experiment results. Temporary experiment tools are excluded from production.
No remote branches were deleted or pushed. Continue on the integer feature branch.

## Current configuration

Firmware contains only the integer FFT backend, 64 Mel bands, a one-second
16 kHz PCM16 window and a configured 20 ms window stride. One recognition worker,
latest-window scheduling and aligned overlapping-feature reuse remain in place.
The stride is a request interval, not the measured processing rate. The old
624 ms stale-result cutoff remains disabled. Confirmation requires two matching
qualifying results in [0.37890625,0.8046875], or one strictly above 0.8046875,
always with margin >=0.15. A 500 ms global command block follows acceptance, selected by the user on 2026-12-21;
weak scores no longer rearm duplicate suppression. See [calibration](VOICE_ACCEPTANCE.md).

The December 20 branch snapshot predates the December 21 detail64 export.
Use [the generated metadata](../src/voice/generated/model_metadata.json) in the
checkout under review to identify its model.
The training float32 radix-2 reference remains: it defines the model frontend and
is not a second firmware FFT backend. Integer/reference compatibility checks
remain separate host tools. The manual voice `test` command is retained.

## Recovery and historical experiments

The old local float FFT branches and `backup/voice-latency-20261213` were removed.
Before consolidation, both repositories' complete refs and existing stashes were
saved in verified Git bundles, with working-source ZIP snapshots and a ref/hash
manifest. They are under:

`voice_recog/artifacts/diagnostics/branch_consolidation_20261220_162957/`

Use `voice_cmd_machine-before.bundle` or `voice_recog-before.bundle` for their
respective histories. `before.json` records the old branch tips. Historical
experiment worktrees remain detached and were also bundled; their ignored local
artifacts were preserved. Older reports describe their original configurations,
including 20 Mel bands, float FFT, 100 ms stride or the former 624 ms age limit;
those are not the current settings.

This consolidation performed source review only. It did not compile, upload,
install a model, retrain, or change the image already running on the ESP.
