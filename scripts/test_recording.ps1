param([string]$Compiler = "g++", [string]$OutputDirectory = "")
$ErrorActionPreference = "Stop"
$taskRoot = Split-Path -Parent $PSScriptRoot
Push-Location -LiteralPath $taskRoot
try {
    $taskOut = if ($OutputDirectory) { [System.IO.Path]::GetFullPath($OutputDirectory) } else { Join-Path $taskRoot ".pio/native-recording" }
    New-Item -ItemType Directory -Path $taskOut -Force | Out-Null
    $taskFlags = @("-std=c++17", "-Wall", "-Wextra", "-Werror", "-pedantic", "-static-libgcc", "-static-libstdc++", "-I", "test/native_recording", "-I", "include")
    $diagnosticSources = @("src/diagnostics/error_manager.cpp", "src/diagnostics/error_messages.cpp")
    foreach ($locations in 0, 1) {
        $taskDiagnostics = Join-Path $taskOut "diagnostics_$locations.exe"
        & $Compiler @taskFlags "-DDIAGNOSTICS_SOURCE=$locations" @diagnosticSources test/native_recording/diagnostics_test.cpp src/diagnostics/system_monitor.cpp src/commands/diagnostics/diagnostics.cpp src/control/commands.cpp src/output/log.cpp -o $taskDiagnostics
        if ($LASTEXITCODE -ne 0) { throw "Diagnostics native compilation failed." }
        & $taskDiagnostics
        if ($LASTEXITCODE -ne 0) { throw "Diagnostics native tests failed." }
    }
    $taskRecordExe = Join-Path $taskOut "recording_test.exe"
    & $Compiler @taskFlags test/native_recording/recording_test.cpp src/voice/recording.cpp src/input/serial_input.cpp src/control/commands.cpp src/commands/recording/record_start.cpp src/commands/recording/record_stop.cpp src/commands/recording/record_status.cpp test/native_recording/serial_text_stub.cpp @diagnosticSources -o $taskRecordExe
    if ($LASTEXITCODE -ne 0) { throw "Recorder native compilation failed." }
    & $taskRecordExe (Join-Path $taskOut "recording.bin")
    if ($LASTEXITCODE -ne 0) { throw "Recorder native tests failed." }
    $taskCaptureExe = Join-Path $taskOut "capture_test.exe"
    & $Compiler @taskFlags test/native_recording/capture_test.cpp src/input/audio_capture.cpp test/native_recording/serial_text_stub.cpp @diagnosticSources -o $taskCaptureExe
    if ($LASTEXITCODE -ne 0) { throw "Capture native compilation failed." }
    & $taskCaptureExe
    if ($LASTEXITCODE -ne 0) { throw "Capture native tests failed." }
    $taskMicrophoneExe = Join-Path $taskOut "microphone_test.exe"
    & $Compiler @taskFlags test/native_recording/microphone_test.cpp src/input/audio_capture.cpp src/control/microphone_control.cpp test/native_recording/serial_text_stub.cpp @diagnosticSources -o $taskMicrophoneExe
    if ($LASTEXITCODE -ne 0) { throw "Microphone native compilation failed." }
    & $taskMicrophoneExe
    if ($LASTEXITCODE -ne 0) { throw "Microphone native tests failed." }
    $taskVoiceDisplayExe = Join-Path $taskOut "voice_display_test.exe"
    & $Compiler @taskFlags test/native_recording/voice_display_test.cpp src/control/commands.cpp src/output/display_control.cpp src/commands/display/display_voice.cpp src/commands/display/display_song.cpp src/animations/song.cpp src/output/chinese/chinese_text.cpp src/commands/display/display_image.cpp src/commands/display/display_foxz.cpp src/animations/foxz.cpp src/commands/display/display_off.cpp src/commands/display/display_full.cpp src/commands/led/led.cpp src/input/serial_input.cpp src/commands/recording/record_start.cpp src/commands/recording/record_stop.cpp src/commands/recording/record_status.cpp test/native_recording/serial_text_stub.cpp @diagnosticSources -o $taskVoiceDisplayExe
    if ($LASTEXITCODE -ne 0) { throw "Voice display native compilation failed." }
    & $taskVoiceDisplayExe
    if ($LASTEXITCODE -ne 0) { throw "Voice display native tests failed." }
    $taskMonitorExe = Join-Path $taskOut "monitor_transport_test.exe"
    & $Compiler @taskFlags test/native_recording/monitor_transport_test.cpp src/output/monitor.cpp test/native_recording/serial_text_stub.cpp @diagnosticSources -o $taskMonitorExe
    if ($LASTEXITCODE -ne 0) { throw "Monitor transport native compilation failed." }
    & $taskMonitorExe
    if ($LASTEXITCODE -ne 0) { throw "Monitor transport native tests failed." }
    $taskFlowExe = Join-Path $taskOut "flow_control_test.exe"
    & $Compiler @taskFlags test/native_recording/flow_control_test.cpp src/control/flow_control.cpp src/main.cpp -o $taskFlowExe
    if ($LASTEXITCODE -ne 0) { throw "Flow control native compilation failed." }
    & $taskFlowExe
    if ($LASTEXITCODE -ne 0) { throw "Flow control native tests failed." }
    $taskVoiceTestExe = Join-Path $taskOut "voice_test_command_test.exe"
    & $Compiler @taskFlags test/native_recording/voice_test_command_test.cpp src/commands/voice/voice_test.cpp src/commands/recording/record_start.cpp src/input/serial_input.cpp src/control/commands.cpp test/native_recording/serial_text_stub.cpp @diagnosticSources -o $taskVoiceTestExe
    if ($LASTEXITCODE -ne 0) { throw "Voice test command native compilation failed." }
    & $taskVoiceTestExe
    if ($LASTEXITCODE -ne 0) { throw "Voice test command native tests failed." }
    $taskVoiceLogExe = Join-Path $taskOut "voice_log_command_test.exe"
    & $Compiler @taskFlags test/native_recording/voice_log_command_test.cpp src/commands/voice/voice_log.cpp src/output/log.cpp src/control/commands.cpp @diagnosticSources -o $taskVoiceLogExe
    if ($LASTEXITCODE -ne 0) { throw "Voice log command native compilation failed." }
    & $taskVoiceLogExe
    if ($LASTEXITCODE -ne 0) { throw "Voice log command native tests failed." }
    $taskAcceptanceExe = Join-Path $taskOut "voice_acceptance_test.exe"
    & $Compiler @taskFlags test/native_recording/voice_acceptance_test.cpp src/voice/voice_acceptance.cpp -o $taskAcceptanceExe
    if ($LASTEXITCODE -ne 0) { throw "Voice acceptance native compilation failed." }
    & $taskAcceptanceExe
    if ($LASTEXITCODE -ne 0) { throw "Voice acceptance native tests failed." }
    $taskWakeGateExe = Join-Path $taskOut "wake_gate_test.exe"
    & $Compiler @taskFlags test/native_recording/wake_gate_test.cpp src/voice/wake_gate.cpp -o $taskWakeGateExe
    if ($LASTEXITCODE -ne 0) { throw "Wake gate native compilation failed." }
    & $taskWakeGateExe
    if ($LASTEXITCODE -ne 0) { throw "Wake gate native tests failed." }
    $taskWakeCommandExe = Join-Path $taskOut "wake_command_test.exe"
    & $Compiler @taskFlags test/native_recording/wake_command_test.cpp src/commands/voice/wake_command.cpp src/voice/wake_gate.cpp src/voice/voice_acceptance.cpp -o $taskWakeCommandExe
    if ($LASTEXITCODE -ne 0) { throw "Wake command native compilation failed." }
    & $taskWakeCommandExe
    if ($LASTEXITCODE -ne 0) { throw "Wake command native tests failed." }
    $taskRegionsExe = Join-Path $taskOut "display_regions_test.exe"
    & $Compiler @taskFlags test/native_recording/display_regions_test.cpp src/output/display_control.cpp test/native_recording/serial_text_stub.cpp @diagnosticSources -o $taskRegionsExe
    if ($LASTEXITCODE -ne 0) { throw "Display region native compilation failed." }
    & $taskRegionsExe
    if ($LASTEXITCODE -ne 0) { throw "Display region native tests failed." }
} finally {
    Pop-Location
}
