# Supervise the desktop-session Spotify sender. No firmware or radio work here.
param(
    [ValidateRange(30, 600)][int]$HeartbeatTimeoutSeconds = 60,
    [ValidateRange(1, 300)][int]$RestartDelaySeconds = 10
)
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$python = Join-Path $project '.venv-spotify\Scripts\python.exe'
$sender = Join-Path $PSScriptRoot 'spotify_music.py'
$logDirectory = Join-Path $env:LOCALAPPDATA 'VoiceCmdMachine'
$watchdogLog = Join-Path $logDirectory 'spotify_watchdog.log'
$stdoutLog = Join-Path $logDirectory 'spotify_music.log'
$stderrLog = Join-Path $logDirectory 'spotify_music.error.log'
$utf8 = New-Object System.Text.UTF8Encoding($false)

function Write-Watchdog([string]$Message) {
    try {
        [System.IO.Directory]::CreateDirectory($logDirectory) | Out-Null
        if ((Test-Path -LiteralPath $watchdogLog) -and (Get-Item -LiteralPath $watchdogLog).Length -gt 1MB) {
            Move-Item -LiteralPath $watchdogLog -Destination "$watchdogLog.previous" -Force
        }
        [System.IO.File]::AppendAllText($watchdogLog, "[$(Get-Date -Format o)] $Message`r`n", $utf8)
    } catch {
        # Losing a log must not disable process supervision.
        Write-Warning "Watchdog log unavailable: $($_.Exception.Message)" -WarningAction Continue
    }
}

function Stop-OwnedSender($Child) {
    if ($null -eq $Child -or $Child.HasExited) { return }
    # The venv Python launcher may own another Python process. Stop only this tree.
    $killer = Start-Process -FilePath (Join-Path $env:WINDIR 'System32\taskkill.exe') `
        -ArgumentList @('/PID', [string]$Child.Id, '/T', '/F') -WindowStyle Hidden -PassThru
    try {
        if (-not $killer.WaitForExit(10000)) { throw 'Sender termination timed out.' }
        if (-not $Child.WaitForExit(10000)) { throw 'Sender is still running; refusing to launch a duplicate.' }
    } finally { $killer.Dispose() }
}

# A second startup/manual invocation must not compete for the same BLE device.
$mutex = New-Object System.Threading.Mutex($false, 'Local\VoiceCmd.SpotifyWatchdog')
$ownsMutex = $false
$child = $null
$heartbeatPath = $null
try {
    try { $ownsMutex = $mutex.WaitOne(0) }
    catch [System.Threading.AbandonedMutexException] { $ownsMutex = $true }
    if (-not $ownsMutex) { return }
    Write-Watchdog "Watchdog started; heartbeat timeout=$HeartbeatTimeoutSeconds seconds."
    while ($true) {
        try {
            [System.IO.Directory]::CreateDirectory($logDirectory) | Out-Null
            if (-not (Test-Path -LiteralPath $python)) { throw "Missing Python environment: $python" }
            if (-not (Test-Path -LiteralPath $sender)) { throw "Missing sender script: $sender" }
            # Keep the preceding run's output. Python emits UTF-8 directly to these files.
            foreach ($outputLog in @($stdoutLog, $stderrLog)) {
                if (Test-Path -LiteralPath $outputLog) {
                    Move-Item -LiteralPath $outputLog -Destination "$outputLog.previous" -Force
                }
            }
            $heartbeatPath = Join-Path $logDirectory ("spotify-heartbeat-" + [guid]::NewGuid().ToString('N') + '.json')
            $arguments = '-X utf8 -u "' + $sender + '" --heartbeat-file "' + $heartbeatPath + '"'
            $child = Start-Process -FilePath $python -ArgumentList $arguments -WorkingDirectory $project `
                -WindowStyle Hidden -RedirectStandardOutput $stdoutLog -RedirectStandardError $stderrLog -PassThru
            Write-Watchdog "Sender started; process=$($child.Id)."
            $lastSequence = 0L
            $lastState = 'starting'
            $sinceProgress = [System.Diagnostics.Stopwatch]::StartNew()
            while (-not $child.WaitForExit(2000)) {
                try {
                    $pulse = Get-Content -LiteralPath $heartbeatPath -Raw -Encoding UTF8 | ConvertFrom-Json
                    if ([long]$pulse.sequence -gt $lastSequence) {
                        $lastSequence = [long]$pulse.sequence
                        $lastState = [string]$pulse.state
                        $sinceProgress.Restart()
                    }
                } catch {
                    # Missing/temporarily unreadable heartbeat is tolerated until timeout.
                }
                if ($sinceProgress.Elapsed.TotalSeconds -ge $HeartbeatTimeoutSeconds) {
                    Write-Watchdog "Heartbeat timeout; process=$($child.Id), last state=$lastState. Restarting."
                    break
                }
            }
            if ($child.HasExited) {
                Write-Watchdog "Sender exited; process=$($child.Id), code=$($child.ExitCode), last state=$lastState."
            }
        } catch {
            Write-Watchdog "Supervisor operation failed: $($_.Exception.Message)"
        } finally {
            # Never start another sender unless the previous one is stopped.
            if ($null -ne $child) {
                Stop-OwnedSender $child
                $child.Dispose()
                $child = $null
            }
            if ($heartbeatPath) {
                foreach ($temporary in @($heartbeatPath, [System.IO.Path]::ChangeExtension($heartbeatPath, '.tmp'))) {
                    Remove-Item -LiteralPath $temporary -Force -ErrorAction SilentlyContinue
                }
                $heartbeatPath = $null
            }
        }
        Write-Watchdog "Retrying in $RestartDelaySeconds seconds."
        Start-Sleep -Seconds $RestartDelaySeconds
    }
} catch {
    Write-Watchdog "Watchdog stopped: $($_.Exception.Message)"
    throw
} finally {
    try { Stop-OwnedSender $child }
    finally {
        if ($ownsMutex) { $mutex.ReleaseMutex() }
        $mutex.Dispose()
    }
}