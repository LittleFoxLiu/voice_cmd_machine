param([string]$Compiler="g++",[string]$Python="python",[Parameter(Mandatory=$true)][string]$OutputDirectory)
$ErrorActionPreference="Stop"
$taskRoot=Split-Path -Parent $PSScriptRoot
Push-Location -LiteralPath $taskRoot
try {
    $taskOut=[System.IO.Path]::GetFullPath($OutputDirectory)
    New-Item -ItemType Directory -Path $taskOut -Force | Out-Null
    $taskFlags=@("-std=c++17","-O2","-Wall","-Wextra","-Werror","-pedantic","-static-libgcc","-static-libstdc++","-I","include","-I","test/native_recording")
    $taskDelivery=Join-Path $taskOut "delivery_test.exe"
    & $Compiler @taskFlags test/native_ble/delivery_test.cpp src/bluetooth/command_delivery.cpp src/bluetooth/light_protocol.cpp -o $taskDelivery
    if($LASTEXITCODE -ne 0){throw "Delivery compile failed"}
    & $taskDelivery
    if($LASTEXITCODE -ne 0){throw "Delivery tests failed"}
    $taskBridge=Join-Path $taskOut "bridge_test.exe"
    & $Compiler @taskFlags test/native_ble/bridge_test.cpp src/bluetooth/ble_bridge.cpp src/bluetooth/command_delivery.cpp src/bluetooth/light_protocol.cpp src/control/commands.cpp src/commands/bluetooth/ble_light.cpp src/commands/voice/recognized_voice.cpp test/native_recording/serial_text_stub.cpp src/diagnostics/error_manager.cpp src/diagnostics/error_messages.cpp -o $taskBridge
    if($LASTEXITCODE -ne 0){throw "Bridge compile failed"}
    & $taskBridge
    if($LASTEXITCODE -ne 0){throw "Bridge tests failed"}
    $taskReader=Join-Path $taskOut "protocol_reader.exe"
    & $Compiler @taskFlags test/native_ble/protocol_reader.cpp src/bluetooth/light_protocol.cpp -o $taskReader
    if($LASTEXITCODE -ne 0){throw "Protocol compile failed"}
    & $Python scripts/test_ble.py --reader $taskReader --output (Join-Path $taskOut "protocol_parity.json")
    if($LASTEXITCODE -ne 0){throw "Protocol parity failed"}
    & $Python -c "import unittest,sys; result=unittest.TextTestRunner(stream=sys.stdout,verbosity=1).run(unittest.defaultTestLoader.discover('test',pattern='test_ble_music.py')); sys.exit(not result.wasSuccessful())"
    if($LASTEXITCODE -ne 0){throw "Laptop sender tests failed"}
    Write-Output "PASS: BLE delivery, confirmation routing, reference packets and standalone music sender."
} finally {Pop-Location}
