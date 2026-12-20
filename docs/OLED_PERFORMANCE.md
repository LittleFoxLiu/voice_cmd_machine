# OLED comparison and selected defaults

The selected normal configuration is **400 kHz, bounded partial-region uploads,
and brief hiding during transfer**. The unchanged 16-byte transfer steps remain
interleaved with microphone servicing. A framebuffer scan in the scheduled
prepare step computes conservative old/new content bounds; no second framebuffer
was introduced. Mode changes and uncertain content use a full refresh.

## Measured comparison, December 18

All cases used the same integer64 real-model test image and two requested text
updates per second. Trials affected by an automatic voice command were excluded
from the timing medians below; the raw trials are preserved.

| Policy | Clean trials | Host command-to-ACK median | ESP request-to-ACK median | Pixel bytes median | Capture errors |
|---|---:|---:|---:|---:|---:|
| 100_full_hide | 20 | 302.0 ms | 268.0 ms | 1024 | 0 |
| 400_full_hide | 18 | 225.2 ms | 196.0 ms | 1024 | 0 |
| 400_dirty_hide | 20 | 59.9 ms | 41.0 ms | 166 | 0 |
| 400_dirty_live | 20 | 68.7 ms | 40.0 ms | 166 | 0 |

The selected partial/hide case was about **5 times faster** end to end than the
100 kHz full-frame baseline and transferred approximately 84% fewer pixel bytes.
The 400 kHz setting is within the [SH1106 datasheet's I2C timing limit](https://files.waveshare.com/upload/0/08/SH1106_V2.3.pdf#page=43).
These are framebuffer I2C acknowledgements, not optical pixel measurements or
speech-to-display latency. Keeping the screen on saved about 1 ms on the ESP;
the requested visual demonstrations ran, but no clean/garbled answer was recorded.
Brief hiding therefore remains the default.

The matched-load runs reported no capture or I2C failures. A separate artificial
~40 replacement requests/second stress test produced capture errors in **every**
policy, even after scan coalescing. This remains an explicit load limit to
investigate; it was not fixed by raising bus speed. Dark-cancellation checks
produced no late frame acknowledgements. Four final-comparison recordings passed
framing/sequence/CRC checks (one second, 32,000 PCM bytes each).

## Native and firmware validation

Nine native workflow groups passed, including a virtual-RAM test for partial
bounds, old-text erasure, full/dirty and hidden/live updates, replacement, dark
cancellation and deferred error recovery. The compiled 64-band frontend passed
115 numerical vectors and four wrapped cases (maximum one input int8 level
versus float); the cache regression verified bit-exact cached/full output.
These checks do not prove real speech accuracy or exact board/frontend parity.

The test environment was built/uploaded successfully. Production defaults were
selected on December 20; final normal-build/upload results and current board
status are recorded in the completion report linked below. The subsequent cleanup removed `dbench`, policy setters and benchmark build
environments from the source entirely. Future firmware validation still
requires a request; this experiment does not grant standing upload permission.

## Reproduction and evidence

- [Comparison artifacts](../../voice_recog/artifacts/diagnostics/oled_speed_20261218_213347/): source backup, native/build/upload logs, all serial JSONL, playback-free command timestamps, trials, summaries and CRC-checked recordings.
- [Completion report](../../voice_recog/artifacts/diagnostics/oled_finish_20261220_154906/REPORT.md): resumed work, final firmware image/status and validation.
- `scripts/test_recording.ps1 -Compiler <g++> -OutputDirectory <diagnostics/native>` runs ten native groups, now including the isolated voice-acceptance regression.
- The comparison environment and harness have since been retired. The archived `compare_oled.py` / `matched_load.py` describe the original experiment; reproducing it requires the pre-cleanup source archive, not the current normal firmware.
- The pre-experiment source is preserved as `source_before.zip`; the resumed source is separately backed up under the completion artifacts. No model bytes were regenerated.

## Benchmark removal ? December 20

The current source retains only the selected 400 kHz, partial-region, hidden
transfer behavior. There are no benchmark environments, alternate policy setters
or benchmark-only telemetry. The manual voice `test` command and host correctness
regressions remain. Optional model golden fixtures were removed while production
FlatBuffer/tensor/Dense-quantization checks were kept. The cleanup is source-only;
no new build, upload, timing or optical check was performed for it.
