# Branch guide

| Branch | Purpose |
| --- | --- |
| developing | Active firmware development. Renamed from feature/voice-integer-fft. |
| main | Integrated production implementation from developing, preserving the model previously selected on main. |
| backup/integer-fft-20261220 | Frozen December 20 baseline. |

The completed local experiment branches were archived and removed. Their useful
production implementations were already in development and have been merged
into main. Temporary experiment instrumentation was excluded.

| Completed experiment | Disposition |
| --- | --- |
| voice-acceptance-20261220 | Keep the production filter, with the later user-selected 500 ms block. Do not restore the older 250 ms setting. |
| ble-bridge-20261221 | Keep the production integration. The 650 ms wait remains provisional, with full live radio validation outstanding. |
| logger-backpressure-20261222 | Keep queued output. Host tests support bounded writes during congestion. |
| logger-board-20261222 | Keep queued output for microphone continuity under stalled USB. Do not merge benchmark instrumentation. |
| pcm-heap-20261222 | Keep separate buffer allocation and release. The recorded 140-cycle test showed no progressive heap loss. |

Recovery bundle and original refs are under
../voice_recog/artifacts/diagnostics/branch_cleanup_20261223/.
The experiment worktrees remain detached so their files and raw artifacts are
preserved. The old incremental and timeshare checkouts also remain detached.

Main and developing can carry different model revisions. Main's existing
generated model bytes and metadata were retained together during integration.
Both model archive catalogs were combined. Uncommitted model changes in the
active developing checkout were preserved and were not included in the merge.

Only local branches were changed. No remote branches were pushed or deleted.
No firmware build or upload was performed for this branch cleanup.
