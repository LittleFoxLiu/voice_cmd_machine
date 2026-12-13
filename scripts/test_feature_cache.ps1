param([string]$Compiler = "g++")
$ErrorActionPreference = "Stop"
$taskRoot = Split-Path -Parent $PSScriptRoot
Push-Location -LiteralPath $taskRoot
try {
    $taskOut = Join-Path $taskRoot ".pio/native-feature-cache"
    New-Item -ItemType Directory -Path $taskOut -Force | Out-Null
    $taskExe = Join-Path $taskOut "feature_cache_test.exe"
    & $Compiler -std=c++17 -O2 -Wall -Wextra -Werror -pedantic -static-libgcc -static-libstdc++ -I include test/native_recording/feature_cache_test.cpp src/voice/voice_features.cpp src/voice/voice_feature_cache.cpp src/voice/voice_window.cpp -o $taskExe
    if ($LASTEXITCODE -ne 0) { throw "Feature cache native compilation failed." }
    & $taskExe
    if ($LASTEXITCODE -ne 0) { throw "Feature cache native tests failed." }
} finally { Pop-Location }
