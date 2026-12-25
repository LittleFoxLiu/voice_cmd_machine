# Starts the Spotify BLE sender in the signed-in user's desktop session.
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$python = Join-Path $project '.venv-spotify\Scripts\python.exe'
$sender = Join-Path $PSScriptRoot 'spotify_music.py'
$logDirectory = Join-Path $env:LOCALAPPDATA 'VoiceCmdMachine'
$log = Join-Path $logDirectory 'spotify_music.log'
New-Item -ItemType Directory -Path $logDirectory -Force | Out-Null
if (-not (Test-Path -LiteralPath $python)) {
    "[$(Get-Date -Format o)] Missing Spotify Python environment: $python" | Out-File -FilePath $log -Append -Encoding utf8
    exit 1
}
while ($true) {
    if ((Test-Path -LiteralPath $log) -and (Get-Item -LiteralPath $log).Length -gt 1MB) {
        Move-Item -LiteralPath $log -Destination (Join-Path $logDirectory 'spotify_music.previous.log') -Force
    }
    "[$(Get-Date -Format o)] Starting Spotify BLE sender." | Out-File -FilePath $log -Append -Encoding utf8
    & $python $sender *>> $log
    "[$(Get-Date -Format o)] Sender exited with code $LASTEXITCODE; retrying in 10 seconds." | Out-File -FilePath $log -Append -Encoding utf8
    Start-Sleep -Seconds 10
}
