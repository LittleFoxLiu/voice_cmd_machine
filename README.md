# Voice command machine

PlatformIO/Arduino firmware for the Adafruit QT Py ESP32-C3 with an INMP441 I2S microphone and SH1106 128x64 OLED. The complete dataset/model/Windows workflow is in [the model project guide](../voice_recog/README.md).

## Behavior

- Existing serial commands and individual self-registering command files are preserved.
- The microphone retains startup background-peak calibration, the current 10x loud threshold and the five-second quiet display timeout.
- A trained TFLite Micro model handles voice recognition; loudness detection only manages the quiet display timeout. **Accepted voice phrases only print text on the OLED. They never invoke LED commands**, including the phrases "light on" and "light off".
- Serial LED commands remain explicit manual commands. Voice display is a separate Display-target handler.
- No audio is sent anywhere during normal recognition. Explicit `record label [number]` requests capture one second from the board microphone for USB dataset collection.
- There is no real trained model installed by default. Generated synthetic artifacts live in the sibling model project and cannot silently execute commands.

## Modules

| Location | Purpose |
| --- | --- |
| `src/input/audio_capture.cpp` | Sole I2S owner; nonblocking mono PCM16 capture |
| `src/microphone_control.cpp` | Fan-out to recording/inference and existing peak/quiet detection |
| `src/input/serial_input.cpp` | Collects serial tokens/arguments and dispatches commands |
| `src/commands.cpp` | Dispatches registered commands and updates each active target |
| `src/commands/record_*.cpp` | Registered recording start/stop/status handlers; argument validation and calls into the recorder |
| `src/voice/recording.cpp` | Bounded clip capture, packet transmission, cancellation and errors |
| `include/input/recording_protocol.h` | Explicit LE header encoding and CRC32 |
| `src/voice/voice_features.cpp` | Portable log-mel frontend matching Python |
| `src/voice/voice_model.cpp` | TFLM initialization, audio snapshots, inference worker and validation |
| `src/voice/generated/voice_model_data.cpp` | Generated model and label metadata (placeholder until training) |
| `src/commands/display_voice.cpp` | Readable recognized-phrase display, Display target only |
| `scripts/test_recording.ps1` | Four reproducible native test groups |

## Wiring

INMP441 VDD=3.3V, shared GND, SD=GPIO5, SCK=GPIO6, WS=GPIO7, L/R=GND. OLED SDA=GPIO3, SCL=GPIO4, I2C address `0x3C`. Audio contract: 16 kHz mono signed16 LE, 16,000 samples per clip; I2S reception uses 32-bit stereo slots with left input selected.

## Build and tests (PowerShell)

```powershell
Set-Location 'C:\Users\Gary Liu\Desktop\voice_cmd_machine'
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run
.\scripts\test_recording.ps1 -Compiler 'C:\Program Files\mingw64\bin\g++.exe'
```

The pinned TFLM dependency is `spaziochirale/Chirale_TensorFLowLite@2.0.0`, built from source for the C3. The first dependency build takes longer than incremental builds. The runtime registers only Conv2D, DepthwiseConv2D, AveragePool2D, FullyConnected, Reshape and Softmax. Do not substitute a general Python/PC recognizer.

For hardware upload, monitoring, recording commands, training, feature parity tests, model installation and the complete hardware checklist, follow [../voice_recog/README.md](../voice_recog/README.md). Close the serial monitor before running the collector; both use the same native USB port.

## Recording command flow

`record label [number]`, `stoprecord` and `recordstatus` all go through `executeCommand()` and self-registering command files. `record_start.cpp` validates the label/index arguments and calls `recording_start()`; the stop/status files call their matching recorder APIs. They use `CommandTarget::Recording`, so recording requests do not replace LED or display commands. The serial module only collects arguments up to Enter; argument pointers are consumed synchronously and the recorder copies the label it retains.

## Recording protocol V1

Packets use an explicitly encoded 24-byte LE header, corresponding to Python `<8sBBHIII>`:

| Offset | Bytes | Meaning |
| --- | ---: | --- |
| 0 | 8 | `VCREC1\r\n` magic |
| 8 | 1 | version=1 |
| 9 | 1 | type: BEGIN=1, PCM=2, END=3, ERROR=4 |
| 10 | 2 | payload length, at most 1024 |
| 12 | 4 | recording ID |
| 16 | 4 | sequence (BEGIN=0, then increases) |
| 20 | 4 | IEEE CRC32 over header bytes8..19 followed by payload |

BEGIN is UTF-8 JSON containing label, sample number, rate, sample count, channels, bits, byte order, format and window duration. PCM contains raw signed16 LE samples. END JSON includes total sample count and CRC32 of the entire PCM clip. ERROR JSON reports the reason for aborting. The receiver also verifies requested label/number, strict metadata, sequence continuity, exact byte count and total checksum before saving a unique WAV. Log text can occur between frames; output is gated while a binary frame is partially transmitted. No clip is saved on a partial, corrupt or incomplete transfer.

## Memory and hardware status

The inference arena is dynamically allocated only when a model is present and accepted. The default budget is 96 KiB, with a hard limit of 150 KiB. Two PCM windows, feature/FFT workspace and a worker stack are additional allocations; recording temporarily adds 32,000 bytes. Boot diagnostics print actual tensor allocation/free heap, and predictions print timings. Static build RAM is not total runtime RAM.

Verified during implementation: all 44 Python tests and all four native firmware groups passed; the actual 8,016-byte generated int8 model also built successfully for the C3 and the original placeholder source/build was restored. The final generated-model build used 465,523 bytes of application flash; the restored default firmware used 457,259 bytes. Both used 20,548 bytes of static RAM. See [the verification report](../voice_recog/VERIFICATION.md) for commands and limits.

The board was not detected during implementation. Native hardware mocks and synthetic desktop inference are separate from real microphone/board verification. No upload or real speech-accuracy claim is made. The default firmware remains useful for collecting the missing real recordings.
