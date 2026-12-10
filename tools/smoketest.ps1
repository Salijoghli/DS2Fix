<#
.SYNOPSIS
  Launches Darksiders II, waits until the main menu is reached, closes the game and checks DS2Fix.log.

.DESCRIPTION
  "Main menu reached" = the frame limiter logged the end of the first loading screen (loading -> gameplay),
  plus a few seconds to settle. The log is then checked for lines every working build must produce and for
  lines that indicate a problem. Prints the relevant log lines and PASS/FAIL.

  Exit codes: 0 = PASS, 1 = FAIL, 2 = timed out / game exited early, 3 = game already running.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\smoketest.ps1 -Install
#>
param(
    # Copy build\dinput8.dll into the game folder first (and DS2Fix.ini if the game has none).
    [switch]$Install,
    [string]$GameDir = (& "$PSScriptRoot\findgame.ps1" -Dir),
    [int]$TimeoutSec = 120,
    # Seconds to stay at the main menu before closing.
    [int]$SettleSec = 5,
    # Extra regexes that must appear in the log (in addition to the defaults below).
    [string[]]$Expect = @()
)

$ErrorActionPreference = 'Stop'
# With `powershell -File`, -Expect 'a','b' arrives as one string "a,b"; split it back into patterns.
$Expect = @($Expect | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
$root = Split-Path -Parent $PSScriptRoot
$log = Join-Path $GameDir 'DS2Fix.log'

# Lines every working build must log.
$required = @(
    'DS2Fix loaded',
    'Borderless: installed',
    'Borderless: game window .* created',
    'D3D9: device created .* windowed',
    'Menu: ready',
    'WorldMap: installed',
    'Waypoint: installed',
    'Minimap: installed',
    'DamageNumbers: guard damagenumbers\.addDamageIndicator',
    'DamageNumbers: guard damagenumbers\.AttachMovie',
    'DamageNumbers: guard damagenumbers\._parent',
    'DamageNumbers: guard damagenumbers\.evict',
    'FrameLimiter: hooked at',
    'FrameLimiter: loading -> gameplay',
    'IntroVideos: installed',
    'RadialMenu: installed',
    'GearScroll: installed',
    'MenuStuck: installed',
    'ChestBands: installed',
    'MenuScroll: installed',
    'FOV: ',
    'Camera: installed',
    'KeyMove: keyboard move stick hooked at',
    'HUD: hooked at',
    'Shadows: hooked at',
    'Lighting: hooked at',
    'ActorLight: installed'
) + $Expect

# Lines that mean something is wrong. Matched case-sensitively, so "Crash logger installed" doesn't trip "CRASH:".
$forbidden = @('CRASH:', 'HANG:', 'ERROR:', 'WARNING:', 'Exception \(first chance\)', 'not found', 'failed', 'NOT applied', 'is not valid', 'different game version')

function Read-Log {
    if (-not (Test-Path $log)) { return '' }
    $fs = [System.IO.File]::Open($log, 'Open', 'Read', 'ReadWrite')
    try { (New-Object System.IO.StreamReader($fs)).ReadToEnd() } finally { $fs.Close() }
}

if (Get-Process Darksiders2 -ErrorAction SilentlyContinue) {
    Write-Host 'Darksiders2.exe is already running; not starting a second instance.'
    exit 3
}

if ($Install) {
    Copy-Item (Join-Path $root 'build\dinput8.dll') $GameDir -Force
    if (-not (Test-Path (Join-Path $GameDir 'DS2Fix.ini'))) { Copy-Item (Join-Path $root 'DS2Fix.ini') $GameDir }
    Write-Host 'Installed build\dinput8.dll'
}

$start = Get-Date
Write-Host "Launching via Steam at $($start.ToString('HH:mm:ss'))..."
Start-Process 'steam://rungameid/388410'

$proc = $null
$ready = $false
$deadline = $start.AddSeconds($TimeoutSec)
while ((Get-Date) -lt $deadline) {
    Start-Sleep -Milliseconds 500
    if (-not $proc) { $proc = Get-Process Darksiders2 -ErrorAction SilentlyContinue | Select-Object -First 1 }
    elseif ($proc.HasExited) { break }
    if ((Test-Path $log) -and (Get-Item $log).LastWriteTime -gt $start) {
        if ((Read-Log) -match 'FrameLimiter: loading -> gameplay') { $ready = $true; break }
    }
}

$exitedEarly = $proc -and $proc.HasExited
if ($ready) {
    Write-Host "Main menu reached after $([int]((Get-Date) - $start).TotalSeconds) s; settling $SettleSec s"
    Start-Sleep -Seconds $SettleSec
}

# Close: ask nicely, then force.
$killed = $false
if ($proc -and -not $proc.HasExited) {
    [void]$proc.CloseMainWindow()
    if (-not $proc.WaitForExit(10000)) {
        Stop-Process -Id $proc.Id -Force
        $killed = $true
        Write-Host 'Game did not close in 10 s; killed.'
    }
}

$text = Read-Log
$lines = $text -split "`r?`n" | Where-Object { $_ }
Write-Host ''
Write-Host '--- DS2Fix.log (DamageNumbers guard lines omitted) ---'
$lines | Where-Object { $_ -notmatch 'DamageNumbers: guard' } | ForEach-Object { Write-Host $_ }
Write-Host '---'

if (-not $ready) {
    if ($exitedEarly) { Write-Host 'FAIL: the game exited before reaching the main menu.' }
    elseif (-not $proc) { Write-Host 'FAIL: the game process never started (is Steam running?).' }
    else { Write-Host "FAIL: main menu not reached within $TimeoutSec s." }
    exit 2
}

$failures = @()
foreach ($r in $required) { if ($text -notmatch $r) { $failures += "missing: $r" } }
foreach ($f in $forbidden) {
    $hit = $lines | Where-Object { $_ -cmatch $f } | Select-Object -First 1
    if ($hit) { $failures += "problem: $hit" }
}
# The exit: "the game is closing", DS2Fix's teardown finished ("closed cleanly"), no crash on the way out.
if ($killed) { $failures += 'exit: the game did not close in 10 s (killed)' }
else {
    & (Join-Path $PSScriptRoot 'exitcheck.ps1') -Log $log
    if ($LASTEXITCODE -ne 0) { $failures += 'exit: not clean (tools\exitcheck.ps1 for the lines)' }
}

if ($failures.Count) {
    Write-Host 'FAIL'
    $failures | ForEach-Object { Write-Host "  $_" }
    exit 1
}
Write-Host "PASS: all $($required.Count) expected log lines present, no problems logged."
exit 0
