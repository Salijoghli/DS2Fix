<#
.SYNOPSIS
  Checks that the last game run in a DS2Fix.log closed cleanly.

.DESCRIPTION
  After the game was closed normally (not killed), the log of that run must have "DS2Fix: the game is closing",
  then "DS2Fix: closed cleanly" (written after DS2Fix's static teardown: hooks put back, threads, buffers), and
  no crash or exception line after "the game is closing". A crash on the way out (for example a hook restoring
  code in a module the game already unloaded) logs CRASH and never reaches the last line.

  The diagnostics probe (flag file DS2Fix_diagtest) adds a hook in steamclient64.dll, which the game unloads
  before DS2Fix's teardown, so a run with it covers that case; the smoke test runs this check after closing.

  Exit codes: 0 = PASS, 1 = FAIL, 2 = no log.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\exitcheck.ps1
  powershell -ExecutionPolicy Bypass -File tools\exitcheck.ps1 -Log path\to\testsession_A.log
#>
param(
    [string]$Log = 'E:\Steam\steamapps\common\Darksiders II Deathinitive Edition\DS2Fix.log'
)

if (-not (Test-Path $Log)) { Write-Host "FAIL: no log at $Log"; exit 2 }
$fs = [System.IO.File]::Open($Log, 'Open', 'Read', 'ReadWrite')
try { $text = (New-Object System.IO.StreamReader($fs)).ReadToEnd() } finally { $fs.Close() }
$lines = @($text -split "`r?`n" | Where-Object { $_ })

# The last run in the file (a test session log may hold several, each starting with "DS2Fix loaded").
$closing = -1
for ($i = $lines.Count - 1; $i -ge 0; $i--) {
    if ($lines[$i] -match 'DS2Fix: the game is closing') { $closing = $i; break }
    if ($lines[$i] -match '\] DS2Fix loaded$') { break }
}
if ($closing -lt 0) {
    Write-Host 'FAIL: no "the game is closing" line in the last run (still running, killed, or crashed before)'
    exit 1
}

$after = @($lines[$closing..($lines.Count - 1)])
Write-Host '--- exit lines ---'
$after | ForEach-Object { Write-Host $_ }
Write-Host '---'

# Only events logged after the closing line count: a line's own text (right after its time stamp) starts with them.
# The run summary under "the game is closing" repeats earlier errors and warnings indented ("  error:   [time] ...",
# e.g. the diagnostics probe's own HANG test); those are not new.
$bad = @($after | Where-Object { $_ -cmatch '^\[[0-9:.]+\] (ERROR: |WARNING: )?(CRASH:|HANG:|Exception \(first chance\))' })
$clean = @($after | Where-Object { $_ -match '\] DS2Fix: closed cleanly$' })
if ($bad.Count) {
    Write-Host 'FAIL: the exit logged a problem'
    $bad | Select-Object -First 3 | ForEach-Object { Write-Host "  $_" }
    exit 1
}
if (-not $clean.Count) {
    Write-Host 'FAIL: no "DS2Fix: closed cleanly" line after "the game is closing" (the teardown did not finish)'
    exit 1
}
Write-Host 'PASS: the game closed cleanly (no crash after "the game is closing", teardown finished)'
exit 0
