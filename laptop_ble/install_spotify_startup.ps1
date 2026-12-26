# Register the same hidden launcher used by start_background.bat.
[CmdletBinding(DefaultParameterSetName='Install')]
param(
    [Parameter(ParameterSetName='Remove')][switch]$Remove,
    [Parameter(ParameterSetName='Install')][switch]$ShortcutOnly
)
$ErrorActionPreference = 'Stop'
$startup = [Environment]::GetFolderPath('Startup')
$link = Join-Path $startup 'VoiceCmd Spotify BLE.lnk'
if ($Remove) {
    if (Test-Path -LiteralPath $link) { Remove-Item -LiteralPath $link }
    Write-Output "Startup disabled: $link"
    return
}

$project = Split-Path -Parent $PSScriptRoot
$environment = Join-Path $project '.venv-spotify'
$python = Join-Path $environment 'Scripts\python.exe'
$launcher = Join-Path $PSScriptRoot 'start_hidden.vbs'
$hostExe = Join-Path $env:SystemRoot 'System32\wscript.exe'
foreach ($file in $hostExe, $launcher, (Join-Path $PSScriptRoot 'run_spotify_music.ps1'), (Join-Path $PSScriptRoot 'spotify_music.py')) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing launcher component: $file" }
}
if (-not $ShortcutOnly) {
    if (-not (Test-Path -LiteralPath $python)) {
        $basePython = Join-Path $env:USERPROFILE '.platformio\python3\python.exe'
        if (-not (Test-Path -LiteralPath $basePython)) { throw "Missing Python: $basePython" }
        & $basePython -m venv $environment
        if ($LASTEXITCODE -ne 0) { throw 'Could not create the Spotify Python environment.' }
    }
    & $python -m pip install -r (Join-Path $PSScriptRoot 'requirements_spotify.txt')
    if ($LASTEXITCODE -ne 0) { throw 'Could not install Spotify sender dependencies.' }
}
if (-not (Test-Path -LiteralPath $python)) { throw 'Run this installer without -ShortcutOnly to set up Python.' }

$shortcut = (New-Object -ComObject WScript.Shell).CreateShortcut($link)
$shortcut.TargetPath = $hostExe
$shortcut.Arguments = '//B //NoLogo "' + $launcher + '"'
$shortcut.WorkingDirectory = $PSScriptRoot
$shortcut.Description = 'Start the VoiceCmd Spotify BLE watchdog at sign-in'
$shortcut.Save()
Write-Output "Installed startup shortcut: $link"
