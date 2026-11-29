<#
.SYNOPSIS
  Checks the armor and weapon appearance override: one armor slot and one weapon slot each show another look while
  the equipped item and Death's stats stay, with screenshots of Death before, with the override and after it is
  dropped.

.DESCRIPTION
  Uses the probe in src/appearancetest.cpp: flag file DS2Fix_appearancetest (must exist when the game starts; the DLL
  deletes it at startup). Once Death has been in gameplay for 2 s (plus the flag file's delay) the probe runs two
  rounds, an armor slot (default Chest) and a weapon slot (default Primary): it logs the equipped item, sets the
  override in memory only (DS2Fix.ini is never written), waits until the game shows the new look, checks the item and
  the stats, drops the override and waits for the old look. This script takes a screenshot of the screen at each
  "AppearanceTest: SHOT <slot>_<what>" line (build\appearancetest\<slot>_<what>.png) and reads DS2Fix.log after its
  starting mark. PASS needs, for each round the probe ran (a skipped round is named in the result):

    1. SHOT <slot>_before / _after / _restored, each followed by a screenshot
    2. AppearanceTest: RESULT PASS (the probe's own checks: same item equipped, same description and modifiers, a new
       visual made from the override's Visual name and on Death again, the override's asset loaded, Death's
       attributes unchanged, the old look back afterwards)
    3. "Appearance: <slot>: showing <look>" (DS2Fix's swap at createVisual) between SHOT <slot>_before and _after
    4. no "Appearance: ... not loaded" or exception line
    5. the save file unchanged (SHA-256 before and after)

  Each round's screenshots are compared (mean difference of the centre third, where Death stands): "after" should differ from
  "before" more than "restored" does. That comparison is a NOTE only (Death's idle animation and the camera move a
  little); look at the three pictures.

  -Attach runs it as one section of a longer session: the game is already running and was started with the flag file
  present (DS2Fix.log has "AppearanceTest: probe on"); the probe starts on its own in gameplay, so put its turn in the
  session with the flag file's delay=<seconds>. Nothing is launched, installed, closed or restored.
  Without -Attach it backs up dinput8.dll, DS2Fix.ini and DS2Fix.log (SHA-256 checked on restore), installs
  build\dinput8.dll with -Install, writes the flag file (-Slot / -Look), starts the game (play.ps1 launch; Menu: ready;
  ingame), runs the section, closes the game and restores the files.

  Needs: a save where Death wears armor and has a weapon equipped, standing in the open with the camera on him (no enemies near).
  Report: build\appearancetest\report.txt (and the run's log as build\appearancetest\DS2Fix_appearancetest.log
  without -Attach). Exit codes: 0 PASS, 1 FAIL, 2 SKIP (nothing to test), 3 the game was already running (not with
  -Attach).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\appearancetest.ps1 -Install
  powershell -ExecutionPolicy Bypass -File tools\appearancetest.ps1 -Install -Slot Shoulders -Look "Slayer A01"
  powershell -ExecutionPolicy Bypass -File tools\appearancetest.ps1 -Install -Weapon Secondary
  powershell -ExecutionPolicy Bypass -File tools\appearancetest.ps1 -Attach
#>
param(
    [string]$GameDir = 'D:\steam\steamapps\common\Darksiders II Deathinitive Edition',
    [string]$SaveDir = 'D:\steam\userdata\223282310\388410\remote',
    [ValidateSet('Shoulders', 'Chest', 'Gloves', 'Boots')] [string]$Slot = 'Chest',
    [string]$Look = '',
    [ValidateSet('Primary', 'Secondary')] [string]$Weapon = 'Primary',
    [string]$WeaponLook = '',
    [int]$TimeoutSec = 240,
    [switch]$Install,
    [switch]$Attach
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$root = Split-Path -Parent $PSScriptRoot
$play = Join-Path $PSScriptRoot 'play.ps1'
$outDir = Join-Path $root 'build\appearancetest'
New-Item -ItemType Directory -Force $outDir | Out-Null
$log = Join-Path $GameDir 'DS2Fix.log'
$flag = Join-Path $GameDir 'DS2Fix_appearancetest'
$keep = @((Join-Path $GameDir 'dinput8.dll'), (Join-Path $GameDir 'DS2Fix.ini'), $log)

function Get-Game { Get-Process Darksiders2 -ErrorAction SilentlyContinue | Select-Object -First 1 }
function Get-Hash($p) { if (Test-Path $p) { (Get-FileHash $p -Algorithm SHA256).Hash } else { 'missing' } }
function Read-Log {
    if (-not (Test-Path $log)) { return '' }
    $fs = [System.IO.File]::Open($log, 'Open', 'Read', 'ReadWrite')
    try { (New-Object System.IO.StreamReader($fs)).ReadToEnd() } finally { $fs.Close() }
}
function Save-Shot([string]$name) {
    $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
    $path = Join-Path $outDir "$name.png"
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
    return $path
}
# Mean absolute difference (0-255) of the centre third of two screenshots, sampled every 4th pixel.
function Get-Diff([string]$a, [string]$b) {
    $x = [System.Drawing.Bitmap]::FromFile($a); $y = [System.Drawing.Bitmap]::FromFile($b)
    try {
        $w = [Math]::Min($x.Width, $y.Width); $h = [Math]::Min($x.Height, $y.Height)
        $sum = 0.0; $n = 0
        for ($j = [int]($h / 3); $j -lt [int](2 * $h / 3); $j += 4) {
            for ($i = [int]($w / 3); $i -lt [int](2 * $w / 3); $i += 4) {
                $p = $x.GetPixel($i, $j); $q = $y.GetPixel($i, $j)
                $sum += ([Math]::Abs($p.R - $q.R) + [Math]::Abs($p.G - $q.G) + [Math]::Abs($p.B - $q.B)) / 3.0
                $n++
            }
        }
        return [Math]::Round($sum / [Math]::Max(1, $n), 2)
    } finally { $x.Dispose(); $y.Dispose() }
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
    if (Test-Path $f) { Copy-Item $f "$f.appearancetest-backup" -Force; $backups[$f] = Get-Hash $f }
}
$save = Join-Path $SaveDir 'dssave0.dsav'
$saveHash = Get-Hash $save
$exit = 1
$skipped = $false
try {
    if ($Install) {
        $build = Join-Path $root 'build\dinput8.dll'
        if (-not (Test-Path $build)) { throw "no build at $build (run build.bat)" }
        Copy-Item $build (Join-Path $GameDir 'dinput8.dll') -Force
        Write-Host "installed $build"
    }
    $mark = 0
    if ($Attach) {
        $text = Read-Log
        if ($text -notmatch 'AppearanceTest: probe on') {
            throw 'the appearance probe is off (start the game with the DS2Fix_appearancetest flag file present)'
        }
        # The probe may have started already: read from its "probe on" line.
        $mark = $text.LastIndexOf('AppearanceTest: probe on')
    } else {
        $content = "slot=$Slot"
        if ($Look) { $content += "`nlook=$Look" }
        $content += "`nweapon=$Weapon"
        if ($WeaponLook) { $content += "`nweaponlook=$WeaponLook" }
        Set-Content -Path $flag -Value $content -NoNewline -Encoding ascii
        & powershell -NoProfile -ExecutionPolicy Bypass -File $play -RequireFresh -Steps 'launch;waitlog:Menu: ready;ingame' | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "getting into the game did not work (play.ps1 exit $LASTEXITCODE)" }
    }
    function New-Lines { $t = Read-Log; if ($mark -le $t.Length) { $t.Substring($mark) } else { $t } }

    $shots = @{}
    $deadline = (Get-Date).AddSeconds($TimeoutSec)
    while ((Get-Date) -lt $deadline) {
        $t = New-Lines
        foreach ($m in [regex]::Matches($t, 'AppearanceTest: SHOT (\w+)')) {
            $name = $m.Groups[1].Value
            if (-not $shots.ContainsKey($name)) {
                Start-Sleep -Milliseconds 800  # let the frame with the new look reach the screen
                $shots[$name] = Save-Shot $name
                Write-Host "screenshot $name"
            }
        }
        if ($t -match 'AppearanceTest: RESULT') { break }
        Start-Sleep -Milliseconds 250
    }
    Start-Sleep -Seconds 1
    $text = New-Lines
    $lines = $text -split "`r?`n"
    $result = $lines | Where-Object { $_ -match 'AppearanceTest: RESULT' } | Select-Object -Last 1
    if (-not $result) {
        Check 'probe result' $false "no RESULT line within $TimeoutSec s"
    } elseif ($result -match 'RESULT SKIP') {
        $skipped = $true
        Note $result.Trim()
    } else {
        Check 'probe result' ($result -match 'RESULT PASS') $result.Trim()
    }
    foreach ($l in ($lines | Where-Object { $_ -match 'AppearanceTest: (check|slot|before|after|restored|assets|look|override)' })) {
        Note $l.Trim()
    }
    if (-not $skipped) {
        $rounds = @($shots.Keys | Where-Object { $_ -match '_before$' } | ForEach-Object { $_ -replace '_before$', '' })
        Check 'a round ran' ($rounds.Count -gt 0) ("rounds: " + ($rounds -join ', '))
        foreach ($r in $rounds) {
            foreach ($n in 'before', 'after', 'restored') {
                $k = "${r}_$n"
                Check "screenshot $k" ($shots.ContainsKey($k)) $(if ($shots.ContainsKey($k)) { $shots[$k] } else { 'not taken' })
            }
            $iBefore = [Array]::FindIndex($lines, [Predicate[string]] { param($x) $x -match "AppearanceTest: SHOT ${r}_before" })
            $iAfter = [Array]::FindIndex($lines, [Predicate[string]] { param($x) $x -match "AppearanceTest: SHOT ${r}_after" })
            $swap = $null
            if ($iBefore -ge 0 -and $iAfter -gt $iBefore) {
                $swap = $lines[$iBefore..$iAfter] | Where-Object { $_ -match 'Appearance: [\w ]+: showing ' } | Select-Object -First 1
            }
            $detail = if ($swap) { $swap.Trim() } else { "no 'Appearance: <slot>: showing' line between SHOT ${r}_before and ${r}_after" }
            Check "$r swap logged at createVisual" ([bool]$swap) $detail
            if ($shots.ContainsKey("${r}_before") -and $shots.ContainsKey("${r}_after") -and $shots.ContainsKey("${r}_restored")) {
                $dAfter = Get-Diff $shots["${r}_before"] $shots["${r}_after"]
                $dRestored = Get-Diff $shots["${r}_before"] $shots["${r}_restored"]
                Note "$r screen difference (centre third, 0-255): before->after $dAfter, before->restored $dRestored (after should be the larger; Death's idle animation adds some)"
            }
        }
        $bad = $lines | Where-Object { $_ -match 'Appearance: .*(not loaded|exception|NOT available|not found)' }
        Check 'no failure line' (-not $bad) ($bad -join ' | ')
    }
    $saveAfter = Get-Hash $save
    Check 'save file unchanged' ($saveAfter -eq $saveHash) "$saveHash -> $saveAfter"
    $exit = if ($script:failed) { 1 } elseif ($skipped) { 2 } else { 0 }
} catch {
    Check 'run' $false $_.Exception.Message
    $exit = 1
} finally {
    if (-not $Attach) {
        if (Get-Game) { & powershell -NoProfile -ExecutionPolicy Bypass -File $play -Steps 'close' | Out-Null }
        $deadline = (Get-Date).AddSeconds(20)
        while ((Get-Game) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 500 }
        if (Test-Path $flag) { Remove-Item $flag -Force }
        if (Test-Path $log) { Copy-Item $log (Join-Path $outDir 'DS2Fix_appearancetest.log') -Force }
        foreach ($f in $keep) {
            $b = "$f.appearancetest-backup"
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
    Write-Host $(switch ($exit) { 0 { 'RESULT: PASS' } 2 { 'RESULT: SKIP' } default { 'RESULT: FAIL' } })
}
exit $exit
