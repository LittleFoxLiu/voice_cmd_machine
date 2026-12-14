param(
    [string]$ModelProject = (Join-Path $PSScriptRoot "../../voice_recog"),
    [string]$Artifacts = "",
    [string]$Environment = "adafruit_qtpy_esp32c3",
    [string]$PlatformIO = "$env:USERPROFILE/.platformio/penv/Scripts/platformio.exe"
)
$ErrorActionPreference = "Stop"
$taskRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
$taskModelRoot = (Resolve-Path -LiteralPath $ModelProject).Path
$taskPython = Join-Path $taskModelRoot ".venv/Scripts/python.exe"
$taskArtifacts = if (-not $Artifacts) {
    Join-Path $taskModelRoot "artifacts/smoke"
} elseif ([IO.Path]::IsPathRooted($Artifacts)) {
    $Artifacts
} else {
    Join-Path $taskModelRoot $Artifacts
}
$taskArtifacts = (Resolve-Path -LiteralPath $taskArtifacts).Path
$taskSource = Join-Path $taskRoot "src/voice/generated/voice_model_data.cpp"
$taskMetadata = Join-Path $taskRoot "src/voice/generated/model_metadata.json"
$taskSourceBackup = [IO.File]::ReadAllBytes($taskSource)
$taskHadMetadata = Test-Path -LiteralPath $taskMetadata
$taskMetadataBackup = if ($taskHadMetadata) { [IO.File]::ReadAllBytes($taskMetadata) } else { $null }
$taskLogRoot = Join-Path $taskRoot ".pio/verification"
New-Item -ItemType Directory -Path $taskLogRoot -Force | Out-Null
$taskBuildAttempted = $false
try {
    Push-Location -LiteralPath $taskModelRoot
    try {
        & $taskPython -B -m voice_recog install --artifacts $taskArtifacts --esp-project $taskRoot --allow-smoke
        if ($LASTEXITCODE -ne 0) { throw "Synthetic model import failed. Regenerate historical models with the current quantizer or pass -Artifacts." }
    } finally { Pop-Location }
    Push-Location -LiteralPath $taskRoot
    try {
        $taskBuildAttempted = $true
        & $PlatformIO run -e $Environment 2>&1 | Tee-Object -FilePath (Join-Path $taskLogRoot "model-import.log")
        if ($LASTEXITCODE -ne 0) { throw "Firmware build with generated model failed." }
    } finally { Pop-Location }
} finally {
    # Restore only the exact generated files this test temporarily replaced.
    [IO.File]::WriteAllBytes($taskSource, $taskSourceBackup)
    if ($taskHadMetadata) {
        [IO.File]::WriteAllBytes($taskMetadata, $taskMetadataBackup)
    } elseif (Test-Path -LiteralPath $taskMetadata) {
        Remove-Item -LiteralPath $taskMetadata
    }
    if ($taskBuildAttempted) {
        Push-Location -LiteralPath $taskRoot
        try {
            & $PlatformIO run -e $Environment 2>&1 | Tee-Object -FilePath (Join-Path $taskLogRoot "restored-build.log")
            if ($LASTEXITCODE -ne 0) { throw "Original model source restored, but rebuilding it failed." }
        } finally { Pop-Location }
    }
}
Write-Output "PASS: generated int8 model compiles for ESP32-C3; original model files and firmware build restored. No upload performed."
