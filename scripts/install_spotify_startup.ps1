# Install or remove the current user's sign-in shortcut for the Spotify BLE sender.
param([switch]$Remove)
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$startup = [Environment]::GetFolderPath('Startup')
$link = Join-Path $startup 'VoiceCmd Spotify BLE.lnk'
if ($Remove) {
    Remove-Item -LiteralPath $link -ErrorAction SilentlyContinue
    Write-Output "Removed startup shortcut: $link"
    exit 0
}
$basePython = Join-Path $env:USERPROFILE '.platformio\python3\python.exe'
if (-not (Test-Path -LiteralPath $basePython)) {
    throw "Python 3.11 was not found at $basePython. Install Python 3.11 or update this path."
}
$environment = Join-Path $project '.venv-spotify'
$python = Join-Path $environment 'Scripts\python.exe'
if (-not (Test-Path -LiteralPath $python)) {
    & $basePython -m venv $environment
    if ($LASTEXITCODE -ne 0) { throw 'Could not create the Spotify Python environment.' }
}
& $python -m pip install -r (Join-Path $PSScriptRoot 'requirements_spotify.txt')
if ($LASTEXITCODE -ne 0) { throw 'Could not install Spotify sender dependencies; startup was not registered.' }
$windowsPowerShell = Join-Path $env:WINDIR 'System32\WindowsPowerShell\v1.0\powershell.exe'
$runner = Join-Path $PSScriptRoot 'run_spotify_music.ps1'
$shortcut = (New-Object -ComObject WScript.Shell).CreateShortcut($link)
$shortcut.TargetPath = $windowsPowerShell
$shortcut.Arguments = '-NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File "' + $runner + '"'
$shortcut.WorkingDirectory = $project
$shortcut.Description = 'Start the VoiceCmd Spotify BLE sender at sign-in'
$shortcut.Save()
Write-Output "Installed startup shortcut: $link"
Write-Output "Sender log: $(Join-Path $env:LOCALAPPDATA 'VoiceCmdMachine\spotify_music.log')"
