<#
.SYNOPSIS
  Checks "Restart from checkpoint" in the pause menu: open the menu, choose the row, confirm, and see the game reload
  the last checkpoint and come back to gameplay.

.DESCRIPTION
  Uses the pause menu test mode of src/menu/native.cpp: flag file DS2Fix_pausetest (must exist when the game starts)
  with the content "restart" highlights the Restart row when the pause menu opens and preselects Yes in its
  confirmation. The script then sends Escape (pause menu), Space (choose the row: the game's Quit confirmation opens,
  retitled by DS2Fix), Space (Yes), and reads DS2Fix.log after its starting mark. PASS needs, in this order:

    1. Native menu: added 'Restart from checkpoint' to the pause menu
    2. Native menu: 'Restart from checkpoint' selected, asking with the game's Quit confirmation
    3. Native menu: confirmation title ... / confirmation text ... (the popup was retitled) and "confirmation shown",
       then "confirmation fitted (...)" (Yes / No moved up under the question, the frame shortened from below, with
       the gaps in the line); screenshot build\shots\restart_confirmation.png
    4. Restart from checkpoint: confirmed, player at <x, y, z>
    5. Save.loadContinueGame (...): load of save slot N queued
    6. Restart from checkpoint: script WindowManager.clearOverlayWindow(), setWindow("ui_core/loadingscreen") and
       setUITransition("ui_hud/hud", "Hud", 3) (as the game's in-game Load Game)
    7. after those, in any order: "load request taken by the save manager", "loading screen window",
       "game state switched", "new player object" (the level was loaded again)
    8. Restart from checkpoint: back in gameplay after ... s (new player object), player at <x, y, z>

  and no "Restart from checkpoint: FAILED" line. The "load state" lines in between show the load's state machine
  (save manager, game state, player, window) whenever it changes. The frame limiter's loading state is not checked:
  it doesn't come up for save loads (not for the main menu's load either). If the level is loaded but the game stays
  on the loading screen for 10 s (DS2Fix logs "not in gameplay yet"), the script presses Space once and notes it. The positions before and after are reported (after a reload Death is
  normally at the checkpoint, not where he stood). The save file is only read: its SHA-256 before and after is
  compared, and a change fails the check (DS2Fix never saves here; the game itself should not save on a load either).

  Before the restart, the game's own Quit confirmation is checked (flag content "quit": Quit Game highlighted, No
  preselected
  in the popup): Escape, Space opens the game's Quit confirmation, which must log "confirmation fitted (..., 2 rows)"
  (screenshot build\shots\quit_confirmation.png), then Escape backs out of it (Back = No; the game is never quit)
  and the pause menu must come back, and Escape resumes. If the pause menu doesn't come back the run stops there.

  -Attach runs it as one section of a longer session: the game is already in gameplay and was started with the flag
  file present (DS2Fix.log has "Native menu TEST MODE"). The script writes "restart" into the flag file for this
  section and puts the old content back afterwards. Nothing is launched, installed, closed or restored.
  Without -Attach it backs up dinput8.dll, DS2Fix.ini and DS2Fix.log (SHA-256 checked on restore), installs
  build\dinput8.dll with -Install, starts the game (play.ps1 launch; Menu: ready; ingame), runs the section, closes the
  game and restores the files.

  Report: build\restarttest\report.txt (and the run's log as build\restarttest\DS2Fix_restarttest.log without -Attach).
  Exit codes: 0 PASS, 1 FAIL, 3 the game was already running (nothing done; not with -Attach).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\restarttest.ps1 -Install
  powershell -ExecutionPolicy Bypass -File tools\restarttest.ps1 -Attach
#>
param(
    [string]$GameDir = 'D:\steam\steamapps\common\Darksiders II Deathinitive Edition',
    [string]$SaveDir = 'D:\steam\userdata\223282310\388410\remote',
    [switch]$Install,
    [switch]$Attach
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$play = Join-Path $PSScriptRoot 'play.ps1'
$outDir = Join-Path $root 'build\restarttest'
New-Item -ItemType Directory -Force $outDir | Out-Null
$log = Join-Path $GameDir 'DS2Fix.log'
$flag = Join-Path $GameDir 'DS2Fix_pausetest'
$keep = @((Join-Path $GameDir 'dinput8.dll'), (Join-Path $GameDir 'DS2Fix.ini'), $log)

function Get-Game { Get-Process Darksiders2 -ErrorAction SilentlyContinue | Select-Object -First 1 }
function Get-Hash($p) { if (Test-Path $p) { (Get-FileHash $p -Algorithm SHA256).Hash } else { 'missing' } }
function Read-Log {
    if (-not (Test-Path $log)) { return '' }
    $fs = [System.IO.File]::Open($log, 'Open', 'Read', 'ReadWrite')
    try { (New-Object System.IO.StreamReader($fs)).ReadToEnd() } finally { $fs.Close() }
}
function Invoke-Play([string]$steps) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $play -Steps $steps | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "play.ps1 '$steps' failed ($LASTEXITCODE)" }
}
$results = New-Object System.Collections.Generic.List[string]
$script:failed = $false
function Check([string]$name, [bool]$ok, [string]$detail = '') {
    $results.Add(('{0}  {1}{2}' -f $(if ($ok) { 'PASS' } else { 'FAIL' }), $name, $(if ($detail) { ": $detail" } else { '' })))
    if (-not $ok) { $script:failed = $true }
}
function Note([string]$text) { $results.Add("NOTE  $text") }

if ($Attach) {
    if (-not (Get-Game)) { Write-Host 'The game is not running (-Attach needs a running session).'; exit 1 }
    $Install = $false
    $keep = @()
} elseif (Get-Game) { Write-Host 'The game is running; close it first.'; exit 3 }

$backups = @{}
foreach ($f in $keep) {
    if (Test-Path $f) { Copy-Item $f "$f.restarttest-backup" -Force; $backups[$f] = Get-Hash $f }
}
$save = Join-Path $SaveDir 'dssave0.dsav'
$saveHash = Get-Hash $save
$oldFlag = $null
$hadFlag = Test-Path $flag -PathType Leaf
if ($hadFlag) { $oldFlag = Get-Content $flag -Raw -ErrorAction SilentlyContinue }
$exit = 1
try {
    if ($Install) {
        $build = Join-Path $root 'build\dinput8.dll'
        if (-not (Test-Path $build)) { throw "no build at $build (run build.bat)" }
        Copy-Item $build (Join-Path $GameDir 'dinput8.dll') -Force
        Write-Host "installed $build"
    }
    Set-Content -Path $flag -Value 'restart' -NoNewline -Encoding ascii
    if (-not $Attach) {
        & powershell -NoProfile -ExecutionPolicy Bypass -File $play -RequireFresh -Steps 'launch;waitlog:Menu: ready;ingame;wait:2' | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "getting into the game did not work (play.ps1 exit $LASTEXITCODE)" }
    }
    if (-not ((Read-Log) -match 'Native menu TEST MODE')) {
        throw 'pause menu test mode is off (start the game with the DS2Fix_pausetest flag file present)'
    }
    $script:mark = (Read-Log).Length
    function New-Lines { $t = Read-Log; if ($script:mark -le $t.Length) { $t.Substring($script:mark) } else { $t } }
    function Wait-Line([string]$rx, [double]$sec) {
        $deadline = (Get-Date).AddSeconds($sec)
        while ((Get-Date) -lt $deadline) {
            if ((New-Lines) -match $rx) { return $true }
            Start-Sleep -Milliseconds 250
        }
        return $false
    }

    # The game's own Quit confirmation, fitted like ours. Never quits: Esc backs out of it.
    Set-Content -Path $flag -Value 'quit' -NoNewline -Encoding ascii
    Invoke-Play 'key:Escape'
    $pm = Wait-Line "Native menu TEST: Quit Game row preselected" 8
    Check 'pause menu with Quit Game highlighted' $pm
    Start-Sleep -Seconds 1.5
    Invoke-Play 'key:Space'
    $qf = Wait-Line "Native menu: confirmation fitted \('[^']*', 2 rows\)" 8
    $qline = ((New-Lines) -split "`r?`n" | Where-Object { $_ -match 'confirmation fitted \(' } | Select-Object -Last 1)
    Check 'Quit confirmation fitted' $qf $(if ($qline) { $qline.Trim() } else { 'no "confirmation fitted" line within 8 s' })
    Check 'No preselected in the Quit confirmation' (Wait-Line 'game confirmation shown, No preselected' 2)
    Start-Sleep -Seconds 1
    & powershell -NoProfile -ExecutionPolicy Bypass -File $play -Steps 'shot:quit_confirmation' | Out-Host
    $script:mark = (Read-Log).Length
    Invoke-Play 'key:Escape'
    $back = Wait-Line "Native menu: dialog '.UI\.Paused'" 8
    Check 'Quit confirmation closed with Esc (pause menu back)' $back
    if (-not $back) { throw 'the Quit confirmation did not close; stopping before anything else is pressed' }
    Start-Sleep -Seconds 1.5
    Invoke-Play 'key:Escape'
    Start-Sleep -Seconds 2
    Set-Content -Path $flag -Value 'restart' -NoNewline -Encoding ascii
    $script:mark = (Read-Log).Length

    Invoke-Play 'key:Escape'
    $shown = Wait-Line "added 'Restart from checkpoint'|'Restart from checkpoint' left out" 8
    Start-Sleep -Seconds 1.5
    Invoke-Play 'key:Space'
    $asked = Wait-Line 'confirmation shown' 8
    Start-Sleep -Seconds 1
    # The confirmation as DS2Fix fits it (rows moved up under the one-line question, frame shortened from below).
    & powershell -NoProfile -ExecutionPolicy Bypass -File $play -Steps 'shot:restart_confirmation' | Out-Host
    Invoke-Play 'key:Space'
    $done = $false
    $pressed = $false
    $deadline = (Get-Date).AddSeconds(260)
    while ((Get-Date) -lt $deadline) {
        $t = New-Lines
        if ($t -match 'Restart from checkpoint: (back in gameplay|FAILED)') { $done = $true; break }
        if (-not $pressed -and $t -match 'not in gameplay yet') { Invoke-Play 'key:Space'; $pressed = $true }
        Start-Sleep -Milliseconds 500
    }
    Start-Sleep -Seconds 2
    $text = New-Lines
    $lines = $text -split "`r?`n"

    # Each expected line, in order.
    $pos = 0
    $steps = @(
        @('row added', "Native menu: added 'Restart from checkpoint' to the pause menu"),
        @('row chosen', "'Restart from checkpoint' selected, asking with the game's Quit confirmation"),
        @('confirmation retitled', 'Native menu: confirmation (title|text) '),
        @('confirmation shown', "'Restart from checkpoint' confirmation shown"),
        @('confirmation fitted', "Native menu: confirmation fitted \('Restart from checkpoint', 2 rows\): text \d+ px .* gap below the last row [\d.]+ \(pause menu [\d.]+\)"),
        @('confirmed', 'Restart from checkpoint: confirmed, player at'),
        @('load queued', 'Save\.loadContinueGame \(.*\): load of save slot -?\d+ queued'),
        @('overlay cleared', 'script WindowManager\.clearOverlayWindow\(\)$'),
        @('loading screen window', 'script WindowManager\.setWindow\("ui_core/loadingscreen"\)$'),
        @('UI transition', 'script WindowManager\.setUITransition\("ui_hud/hud", "Hud", 3\)$'),
        @('back in gameplay', 'Restart from checkpoint: back in gameplay after .*\(new player object\), player at -?\d')
    )
    foreach ($s in $steps) {
        $found = $null
        for ($i = $pos; $i -lt $lines.Count; $i++) { if ($lines[$i] -match $s[1]) { $found = $i; break } }
        if ($null -ne $found) { Check $s[0] $true $lines[$found].Trim(); $pos = $found + 1 }
        else { Check $s[0] $false "no line matching /$($s[1])/ after the previous step" }
    }
    foreach ($m in @(@('load request taken', 'load request taken by the save manager'),
                     @('loading screen window up', 'Restart from checkpoint: loading screen window'),
                     @('game state switched', 'Restart from checkpoint: game state switched'),
                     @('level loaded (new player object)', 'Restart from checkpoint: new player object'))) {
        $l = $lines | Where-Object { $_ -match $m[1] } | Select-Object -First 1
        Check $m[0] ([bool]$l) $(if ($l) { $l.Trim() } else { "no line matching /$($m[1])/" })
    }
    if ($pressed) { Note 'the level was loaded but the loading screen stayed up for 10 s; Space was pressed once' }
    $states = @($lines | Where-Object { $_ -match 'Restart from checkpoint: load state' }).Count
    Note "$states load state lines (the state machine) in DS2Fix.log"
    $fail = $lines | Where-Object { $_ -match 'Restart from checkpoint: FAILED|refused' }
    Check 'no failure line' (-not $fail) ($fail -join ' | ')
    if (-not $shown) { Note 'the pause menu did not report the row within 8 s' }
    if (-not $asked) { Note 'the confirmation was not reported within 8 s' }
    if (-not $done) { Note 'no end line within 260 s' }
    $before = [regex]::Match($text, 'confirmed, player at ([^\r\n]+)').Groups[1].Value
    $after = [regex]::Match($text, 'back in gameplay after .* player at ([^\r\n]+)').Groups[1].Value
    Note "player before: $before; after: $after"
    $saveAfter = Get-Hash $save
    Check 'save file unchanged' ($saveAfter -eq $saveHash) "$saveHash -> $saveAfter"
    $exit = if ($script:failed) { 1 } else { 0 }
} catch {
    Check 'run' $false $_.Exception.Message
    $exit = 1
} finally {
    if ($Attach) {
        if ($hadFlag) { Set-Content -Path $flag -Value $oldFlag -NoNewline -Encoding ascii }
    } else {
        if (Get-Game) { & powershell -NoProfile -ExecutionPolicy Bypass -File $play -Steps 'close' | Out-Null }
        $deadline = (Get-Date).AddSeconds(20)
        while ((Get-Game) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 500 }
        if (Test-Path $flag) { Remove-Item $flag -Force }
        if ($hadFlag) { Set-Content -Path $flag -Value $oldFlag -NoNewline -Encoding ascii }
        if (Test-Path $log) { Copy-Item $log (Join-Path $outDir 'DS2Fix_restarttest.log') -Force }
        foreach ($f in $keep) {
            $b = "$f.restarttest-backup"
            if ($backups.ContainsKey($f)) {
                Copy-Item $b $f -Force
                if ((Get-Hash $f) -ne $backups[$f]) { $results.Add("FAIL  restore mismatch: $f"); $exit = 1 }
                Remove-Item $b -Force
            }
        }
    }
    $report = Join-Path $outDir 'report.txt'
    $results | Set-Content -Path $report -Encoding utf8
    $results | ForEach-Object { Write-Host $_ }
    Write-Host $(if ($exit -eq 0) { 'RESULT: PASS' } else { 'RESULT: FAIL' })
}
exit $exit
