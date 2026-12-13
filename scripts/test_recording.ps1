param([string]$Compiler = "g++")
$ErrorActionPreference = "Stop"
$taskRoot = Split-Path -Parent $PSScriptRoot
Push-Location -LiteralPath $taskRoot
try {
    $taskOut = Join-Path $taskRoot ".pio/native-recording"
    New-Item -ItemType Directory -Path $taskOut -Force | Out-Null
    $taskFlags = @("-std=c++17", "-Wall", "-Wextra", "-Werror", "-pedantic", "-static-libgcc", "-static-libstdc++", "-I", "test/native_recording", "-I", "include")
    $taskRecordExe = Join-Path $taskOut "recording_test.exe"
    & $Compiler @taskFlags test/native_recording/recording_test.cpp src/voice/recording.cpp src/input/serial_input.cpp src/commands.cpp src/commands/record_start.cpp src/commands/record_stop.cpp src/commands/record_status.cpp -o $taskRecordExe
    if ($LASTEXITCODE -ne 0) { throw "Recorder native compilation failed." }
    & $taskRecordExe (Join-Path $taskOut "recording.bin")
    if ($LASTEXITCODE -ne 0) { throw "Recorder native tests failed." }
    $taskCaptureExe = Join-Path $taskOut "capture_test.exe"
    & $Compiler @taskFlags test/native_recording/capture_test.cpp src/input/audio_capture.cpp -o $taskCaptureExe
    if ($LASTEXITCODE -ne 0) { throw "Capture native compilation failed." }
    & $taskCaptureExe
    if ($LASTEXITCODE -ne 0) { throw "Capture native tests failed." }
    $taskMicrophoneExe = Join-Path $taskOut "microphone_test.exe"
    & $Compiler @taskFlags test/native_recording/microphone_test.cpp src/input/audio_capture.cpp src/microphone_control.cpp -o $taskMicrophoneExe
    if ($LASTEXITCODE -ne 0) { throw "Microphone native compilation failed." }
    & $taskMicrophoneExe
    if ($LASTEXITCODE -ne 0) { throw "Microphone native tests failed." }
    $taskVoiceDisplayExe = Join-Path $taskOut "voice_display_test.exe"
    & $Compiler @taskFlags test/native_recording/voice_display_test.cpp src/commands.cpp src/commands/display_voice.cpp src/commands/led_on.cpp src/commands/led_off.cpp src/input/serial_input.cpp src/commands/record_start.cpp src/commands/record_stop.cpp src/commands/record_status.cpp -o $taskVoiceDisplayExe
    if ($LASTEXITCODE -ne 0) { throw "Voice display native compilation failed." }
    & $taskVoiceDisplayExe
    if ($LASTEXITCODE -ne 0) { throw "Voice display native tests failed." }
} finally {
    Pop-Location
}
