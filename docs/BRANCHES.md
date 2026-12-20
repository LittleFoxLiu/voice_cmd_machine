# Retained branches

As of 2026-12-20, each project has three local branches:

| Branch | Purpose |
|---|---|
| `main` | Integrated current integer64 application/training workflow. |
| `feature/voice-integer-fft` | Active development branch; selected checkout. |
| `backup/integer-fft-20261220` | Fresh snapshot of the integrated current code, replacing the old backup. |

The three branches point to the same final consolidation commit in each project.
Future development on the feature branch does not automatically update the other
branches. No remote branches were deleted or pushed.

## Current configuration

Firmware contains only the integer FFT backend, 64 Mel bands, a one-second
16 kHz PCM16 window and a configured 20 ms window stride. One recognition worker,
latest-window scheduling and aligned overlapping-feature reuse remain in place.
The stride is a request interval, not the measured processing rate. The old
624 ms stale-result cutoff remains disabled. Confirmation requires two matching
qualifying results except that confidence strictly above 0.90 needs only one.

The detail64 model and metadata remain unchanged (SHA256
`54694083e18f22a4511786db7c4f29272fb11d3b4daf0b78040d33d4d7bbc247`).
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
