<#
.SYNOPSIS
  Runs DS2Fix's in-game graphics self-test and prints its report.

.DESCRIPTION
  Creates the DS2Fix_gfxtest flag file, starts the game with tools\play.ps1 (launch; Menu: ready; ingame), waits for
  the DLL's "GfxTest: done" log line, closes the game and prints DS2Fix_gfxtest.txt. The DLL changes settings only in
  memory (DS2Fix.ini is never written) and deletes the flag file itself. Captures: <game>\DS2Fix_gfxtest_captures\*.bmp.

  Besides one case per setting value (DS2Fix's ambient occlusion and the game's SSAO override included: the picture
  must change and come back; the occlusion line also names the depth buffer found and its encoding, and fails if light sources (the brightest 2 %
  of pixels) lose more than 10 % or the whole frame more than 15 % of its brightness), the run applies
  every graphics preset (Original .. Ultra+) the way the preset does, checks that each module then reports that
  preset's values and that the menu shows that preset, that one changed value shows Custom, and compares the Original
  and Ultra+ pictures (preset_*.bmp).

  -Install copies build\dinput8.dll into the game folder first (the game's current dinput8.dll is kept as
  dinput8.dll.gfxtest-backup and put back at the end unless -KeepBuild).

  -ShadowSweep also relaunches the game once per other shadow resolution (Game, 2048, 4096, 8192), since that setting
  needs a restart. For those launches only, [Shadows] Resolution in DS2Fix.ini is changed; the ini is backed up first
  and restored byte for byte afterwards (also when the script is interrupted). Each adds shadows_<res>.bmp (and a
  native-resolution _crop) to the captures, taken from the same spot, and turns the view all the way round:
  shadows_<res>_yaw<angle>.bmp per angle. Game runs first; every other resolution is compared with it at the same
  angle, and large areas that go black only with the override fail the sweep.

  -Bisect hunts the sun-shadow black-out instead of running the normal test: the DLL orbits the camera round Death
  (mouse look), finds angles where large parts of the scene go black (bisect_<res>_user_<angle>.bmp per angle), and
  orbits those angles again with one DS2Fix feature at a time back at the game's behaviour (StableLights off, FOV
  x1.0, DrawDistance x1.0, PostFX defaults, camera offsets defaults, then all together; bisect_<res>_off<n>_*.bmp).
  If the black-out was found, the game is relaunched with [Shadows] Resolution = Game (restart-only), and if it
  stays through everything, once more with all of those features at their defaults in DS2Fix.ini. The ini is backed
  up and restored byte for byte, as for -ShadowSweep.

  -Cascades checks only the sun shadow cascades: the DLL orbits the camera round Death (mouse look) and at every angle
  checks each cascade's shadow box against its slice of the rendered view (share of the slice outside the box), and
  the sun shadow share of the scene against a frame without sun shadows (no caster in range) plus a frame with the
  cascades' near plane pulled back ("Sun shadow at every camera angle": fails on a sudden drop between neighbouring
  angles or casters clipped by the near plane; near_*_rendered / _pulled / _unlit.bmp per angle). Runs
  at the player's settings, then orbits again in the same launch with FOV x1.0 applied live for comparison (x1.0-*
  lines, not counted). Fails when the run at the player's settings fails.

  -Places runs the whole test once per place in one launch: the DLL puts Death there with the dev toolkit (saves
  blocked for the session, god mode, then the place's commands, e.g. goto=Z1_OS_01), waits for the travel, then runs
  every case there. Give a file (one "place=<name>[ shadow]: <commands>" line each, '#' comments; "default" =
  tools\gfxplaces.txt) or the lines themselves. A "shadow" place runs only the baseline and Death's shadow check.
  Captures go to one folder per place; DS2Fix_gfxtest_results.tsv has one line per verdict (place, status, check).
  With -Bisect or -Cascades, -Places gives the spot for the orbit instead: the first place's commands go into a
  DS2Fix_devtest flag file (god=1 first) and the orbit starts after 45 s of play there.
  -OrbitExtra adds words to the orbit's flag file: "mount" (orbit on Despair, the horse camera), "nearpull=<units>"
  (-Cascades: how far the near plane fix pulls the sun cascades' near plane back; default to the shadow camera).

  -Renderers DirectX9,Vulkan repeats the run (one launch each) with [Graphics] Renderer set for that launch only (the
  DS2Fix_dxvktest flag file's renderer=, never written to DS2Fix.ini) and checks which d3d9.dll drew it.

  With -Places or -Renderers each launch's report, results, captures, log, a stability.txt (crash / hang / device
  lines, long frames, DXVK errors, new dump files, per place) and the DXVK log go to -OutDir (default
  build\shots\gfx-places-<date>)\<renderer>, DS2Fix.ini is backed up and restored byte for byte, and
  tools\gfxsheets.py then makes contact sheets per place and the setting x place matrix (matrix.txt).

  Exit codes: 0 = PASS, 1 = FAIL (or no report), 3 = the game was already running or the gamelock is another
  owner's (nothing done).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\gfxtest.ps1 -Install
#>
param(
    [string]$GameDir = (& "$PSScriptRoot\findgame.ps1" -Dir),
    [switch]$Install,
    [switch]$KeepBuild,
    [switch]$ShadowSweep,
    [switch]$Bisect,
    [switch]$Cascades,
    [string[]]$Places,
    [string[]]$Renderers,
    [string]$OutDir,
    [string]$OrbitExtra = '',
    [int]$TimeoutSec = 600
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$play = Join-Path $PSScriptRoot 'play.ps1'
$log = Join-Path $GameDir 'DS2Fix.log'
$flag = Join-Path $GameDir 'DS2Fix_gfxtest'
$report = Join-Path $GameDir 'DS2Fix_gfxtest.txt'
$ini = Join-Path $GameDir 'DS2Fix.ini'
$dll = Join-Path $GameDir 'dinput8.dll'
$dllBackup = "$dll.gfxtest-backup"
$iniBackup = "$ini.gfxtest-backup"
$results = Join-Path $GameDir 'DS2Fix_gfxtest_results.tsv'
$dxvkFlag = Join-Path $GameDir 'DS2Fix_dxvktest'
$captures = Join-Path $GameDir 'DS2Fix_gfxtest_captures'

function Get-Game { Get-Process Darksiders2 -ErrorAction SilentlyContinue | Select-Object -First 1 }
function Read-Log {
    if (-not (Test-Path $log)) { return '' }
    $fs = [System.IO.File]::Open($log, 'Open', 'Read', 'ReadWrite')
    try { (New-Object System.IO.StreamReader($fs)).ReadToEnd() } finally { $fs.Close() }
}

# One launch: flag file (content = mode), game start, wait for the done line, close. Returns the log text of the run.
# $renderer: [Graphics] Renderer for this launch only (DS2Fix_dxvktest flag file), '' = as configured.
function Invoke-Run([string]$mode, [string]$renderer = '') {
    if (Get-Game) { throw 'the game is running; close it first' }
    Remove-Item $report, $results -ErrorAction SilentlyContinue
    if ($script:orbitPlace) {
        Set-Content -Path (Join-Path $GameDir 'DS2Fix_devtest') -Value ("god=1;" + $script:orbitPlace) -NoNewline -Encoding ascii
        $mode += ' delay=45'
    }
    Set-Content -Path $flag -Value $mode -NoNewline -Encoding ascii
    if ($renderer) { Set-Content -Path $dxvkFlag -Value "renderer=$renderer" -NoNewline -Encoding ascii }
    & powershell -NoProfile -ExecutionPolicy Bypass -File $play -RequireFresh -Steps 'launch;waitlog:Menu: ready;ingame' | Out-Host
    $code = $LASTEXITCODE
    if ($code -ne 0) {
        & powershell -NoProfile -ExecutionPolicy Bypass -File $play -Steps 'close' | Out-Null
        if (Test-Path $flag -PathType Leaf) { Remove-Item $flag -Force }
        throw "getting into the game did not work (play.ps1 exit $code)"
    }
    # The test itself waits for ~6 s of gameplay, then takes about two minutes (the camera turn is the second). Nothing
    # is pressed meanwhile.
    $deadline = (Get-Date).AddSeconds($TimeoutSec)
    $script:runNote = ''
    $lastLen = -1; $lastGrow = Get-Date
    while ((Get-Date) -lt $deadline -and (Get-Game)) {
        $t = Read-Log
        if ($t -match 'GfxTest: done') { break }
        # A hang: the game is there but logs nothing for 120 s (the test logs at least every place and case).
        if ($t.Length -ne $lastLen) { $lastLen = $t.Length; $lastGrow = Get-Date }
        elseif (((Get-Date) - $lastGrow).TotalSeconds -gt 120) { $script:runNote = 'HANG: DS2Fix.log did not grow for 120 s'; break }
        Start-Sleep -Seconds 2
    }
    $text = Read-Log
    if (-not $script:runNote -and -not (Get-Game) -and -not ($text -match 'GfxTest: done')) { $script:runNote = 'the game exited during the test (crash?)' }
    if (-not $script:runNote -and -not ($text -match 'GfxTest: done')) { $script:runNote = "timeout after $TimeoutSec s" }
    & powershell -NoProfile -ExecutionPolicy Bypass -File $play -Steps 'close' | Out-Null
    foreach ($f in $flag, $dxvkFlag) { if (Test-Path $f -PathType Leaf) { Remove-Item $f -Force } }
    if (-not ($text -match 'GfxTest: done')) { throw "the test never finished (no 'GfxTest: done' in DS2Fix.log): $script:runNote" }
    return $text
}

# The place lines for the flag file: a file (or "default" = tools\gfxplaces.txt), or the lines themselves.
function Get-PlaceLines([string[]]$spec) {
    if (-not $spec) { return @() }
    $lines = @()
    foreach ($s in $spec) {
        $file = if ($s -eq 'default') { Join-Path $PSScriptRoot 'gfxplaces.txt' } else { $s }
        if (Test-Path $file -PathType Leaf) { $lines += Get-Content $file } else { $lines += $s }
    }
    @($lines | ForEach-Object { $_.Trim() } | Where-Object { $_ -and -not $_.StartsWith('#') } |
        ForEach-Object { if ($_ -like 'place=*') { $_ } else { "place=$_" } })
}

# What the launch logged about stability, per place, plus the DXVK log's errors and new dump files.
function Get-Stability([string]$text, [datetime]$since) {
    $out = New-Object System.Collections.Generic.List[string]
    $place = '(before the first place)'
    foreach ($l in ($text -split "`n")) {
        if ($l -match 'GfxTest: place \d+/\d+ (\S+):') { $place = $Matches[1] }
        if ($l -cmatch 'CRASH|HANG|Hang over|watchdog|device reset|device lost|DEVICELOST|D3DERR|Exception \(first chance\)|GfxTest: long frame|GfxTest: place|DxvkTest:|D3D9: device from|D3D9: Direct3DCreate9|Renderer:|GfxTest: done|NOT applied') {
            $out.Add("[$place] $($l.TrimEnd())")
        }
    }
    $dxvkLog = Join-Path $GameDir 'DS2Fix\dxvk\Darksiders2_d3d9.log'
    if ((Test-Path $dxvkLog) -and (Get-Item $dxvkLog).LastWriteTime -ge $since) {
        $errs = @(Get-Content $dxvkLog | Where-Object { $_ -match '^(err|warn):' })
        $out.Add("DXVK log: $($errs.Count) err/warn line(s)")
        $errs | Select-Object -First 40 | ForEach-Object { $out.Add("  $_") }
    }
    foreach ($d in Get-ChildItem $GameDir -Filter '*.dmp' -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $since }) {
        $out.Add("dump written: $($d.Name) at $($d.LastWriteTime)")
    }
    $out
}

# Writes DS2Fix.ini as the backup with some values changed: @(@('Section','Key','Value'), ...).
function Write-IniChanges($changes) {
    $lines = @(Get-Content $iniBackup)
    $out = New-Object System.Collections.Generic.List[string]
    $sec = ''; $done = @{}
    foreach ($l in $lines) {
        if ($l -match '^\s*\[(.+)\]') { $sec = $Matches[1] }
        $hit = $null
        foreach ($c in $changes) { if ($sec -eq $c[0] -and $l -match ('^\s*' + [regex]::Escape($c[1]) + '\s*=')) { $hit = $c } }
        if ($hit) { $out.Add("$($hit[1]) = $($hit[2])"); $done["$($hit[0]).$($hit[1])"] = $true } else { $out.Add($l) }
    }
    foreach ($c in $changes) { if (-not $done["$($c[0]).$($c[1])"]) { $out.Add("[$($c[0])]"); $out.Add("$($c[1]) = $($c[2])") } }
    [System.IO.File]::WriteAllLines($ini, [string[]]$out)
}

# Problems logged while the test ran (between its start and done lines).
function Get-RunProblems([string]$text) {
    $start = $text.IndexOf('GfxTest: start'); $end = $text.IndexOf('GfxTest: done')
    if ($start -lt 0 -or $end -lt $start) { return @() }
    $part = $text.Substring($start, $end - $start)
    @($part -split "`n" | Where-Object { $_ -cmatch 'CRASH:|Exception \(first chance\)' })
}

# powershell -File passes "DirectX9,Vulkan" as one string.
$Renderers = @($Renderers | ForEach-Object { $_ -split "," } | ForEach-Object { $_.Trim() } | Where-Object { $_ })
$placeLines = @(Get-PlaceLines $Places)
$script:orbitPlace = ''

if (Get-Game) { Write-Host 'The game is running; close it first.'; exit 3 }

# The gamelock for the whole run, every relaunch included (tools\session\lock.py): the caller's DS2_LOCK_TAG, else
# gfxtest-<PID>, released at the end. play.ps1's launches inherit the tag.
$lockPy = Join-Path $PSScriptRoot 'session\lock.py'
$ownLock = $null
if (-not $env:DS2_LOCK_TAG) { $env:DS2_LOCK_TAG = "gfxtest-$PID"; $ownLock = $env:DS2_LOCK_TAG }
$lockArgs = @('-I', $lockPy, 'take', $env:DS2_LOCK_TAG, '--launch')
if ($ownLock) { $lockArgs += @('--pid', "$PID") }
$lockOut = & python @lockArgs
if ($LASTEXITCODE -ne 0) { Write-Host "gfxtest refused: $lockOut"; exit 3 }
Write-Host $lockOut

$installed = $false
$iniSaved = $false
$exit = 1
try {
    if ($Install) {
        $build = Join-Path $root 'build\dinput8.dll'
        if (-not (Test-Path $build)) { throw "no build at $build (run build.bat)" }
        if ((Test-Path $dll) -and -not (Test-Path $dllBackup)) { Copy-Item $dll $dllBackup }
        Copy-Item $build $dll -Force
        $installed = $true
        Write-Host "installed $build"
    }

    if (($placeLines.Count -and -not ($Bisect -or $Cascades)) -or $Renderers) {
        # Places / renderers: one launch per renderer, every place in it; everything kept in -OutDir.
        Copy-Item $ini $iniBackup -Force
        $iniSaved = $true
        $iniHash = (Get-FileHash $ini -Algorithm SHA256).Hash
        if (-not $OutDir) { $OutDir = Join-Path $root ('build\shots\gfx-places-' + (Get-Date -Format 'yyyyMMdd-HHmm')) }
        New-Item -ItemType Directory -Force $OutDir | Out-Null
        if ($placeLines.Count) { $TimeoutSec = [Math]::Max($TimeoutSec, 300 + 600 * $placeLines.Count) }
        $ok = $true
        $mode = ($placeLines -join "`n")
        foreach ($r in $(if ($Renderers) { $Renderers } else { @('') })) {
            $name = if ($r) { $r } else { 'as-configured' }
            $dest = Join-Path $OutDir $name
            New-Item -ItemType Directory -Force $dest | Out-Null
            if (Test-Path $captures) { Remove-Item $captures -Recurse -Force }
            Write-Host "--- renderer $name, $($placeLines.Count) place(s)"
            $since = Get-Date
            $text = ''
            try { $text = Invoke-Run $mode $r } catch { $ok = $false; Write-Host "  $($_.Exception.Message)"; $text = Read-Log }
            $stab = @(Get-Stability $text $since)
            if ($script:runNote) { $stab = @("RUN: $script:runNote") + $stab }
            if ($r -and -not ($text -match 'DxvkTest: RESULT PASS')) { $ok = $false; $stab = @("RENDERER: no 'DxvkTest: RESULT PASS' for $r") + $stab }
            Set-Content -Path (Join-Path $dest 'stability.txt') -Value ($stab -join "`r`n")
            foreach ($f in $report, $results) { if (Test-Path $f) { Move-Item $f $dest -Force } }
            if (Test-Path $captures) { Move-Item $captures (Join-Path $dest 'captures') -Force }
            $dxvkLog = Join-Path $GameDir 'DS2Fix\dxvk\Darksiders2_d3d9.log'
            if ((Test-Path $dxvkLog) -and (Get-Item $dxvkLog).LastWriteTime -ge $since) { Copy-Item $dxvkLog $dest }
            foreach ($d in Get-ChildItem $GameDir -Filter '*.dmp' | Where-Object { $_.LastWriteTime -ge $since }) { Move-Item $d.FullName $dest -Force }
            # The whole log after the close (the run's text was read before it), and whether the game closed cleanly.
            $destLog = Join-Path $dest 'DS2Fix.log'
            Set-Content -Path $destLog -Value (Read-Log) -NoNewline
            $exitOut = & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'exitcheck.ps1') -Log $destLog
            $exitCode = $LASTEXITCODE
            Add-Content -Path (Join-Path $dest 'stability.txt') -Value ("exitcheck: exit $exitCode" + [Environment]::NewLine + (($exitOut | Out-String).Trim()))
            Write-Host "  exitcheck: exit $exitCode $(($exitOut | Select-Object -Last 1))"
            if ($exitCode -ne 0) { $ok = $false }
            $rep = Join-Path $dest 'DS2Fix_gfxtest.txt'
            if (-not (Test-Path $rep) -or -not ((Get-Content $rep -Raw) -match 'Result: PASS')) { $ok = $false }
            if ((Get-RunProblems $text).Count) { $ok = $false }
            if (Test-Path $rep) { Write-Host ((Get-Content $rep | Select-Object -First 2) -join "`n") }
            $stab | Where-Object { $_ -notmatch 'GfxTest: place|D3D9: |DxvkTest: (?!RESULT)' } | Select-Object -First 30 | ForEach-Object { Write-Host "  $_" }
        }
        $py = Get-Command python -ErrorAction SilentlyContinue
        if ($py) { & $py.Source -I (Join-Path $PSScriptRoot 'gfxsheets.py') $OutDir | Out-Host }
        Copy-Item $iniBackup $ini -Force
        if ((Get-FileHash $ini -Algorithm SHA256).Hash -ne $iniHash) { $ok = $false; Write-Host 'DS2Fix.ini NOT restored byte for byte' }
        Write-Host "Results: $OutDir"
        Write-Host ($(if ($ok) { 'GFXTEST PASSED' } else { 'GFXTEST FAILED' }))
        $exit = if ($ok) { 0 } else { 1 }
        exit $exit  # the finally block below still runs
    }

    # -Bisect / -Cascades with -Places: those modes orbit where Death stands, so the first place's commands go into a
    # DS2Fix_devtest flag file (god mode, saves blocked, the travel) and the orbit starts after 45 s of play there.
    $orbitMode = $(if ($Bisect) { 'bisect' } elseif ($Cascades) { 'cascades fov1' } else { '' })
    if ($orbitMode -and $OrbitExtra) { $orbitMode += " $OrbitExtra" }
    if ($orbitMode -and $placeLines.Count) {
        $script:orbitPlace = ($placeLines[0] -replace '^place=[^:]*:', '').Trim()
        Write-Host "orbit at $($placeLines[0])"
    }
    $text = Invoke-Run $orbitMode
    $problems = Get-RunProblems $text
    if (-not (Test-Path $report)) { throw 'no DS2Fix_gfxtest.txt written' }
    $main = Get-Content $report -Raw
    $ok = $main -match 'Result: PASS' -and $problems.Count -eq 0

    if ($Bisect -and $main -match 'BISECT: black-out at') {
        Copy-Item $ini $iniBackup -Force
        $iniSaved = $true
        $extra = @()
        $relaunches = @(@('shadow resolution Game', @(@('Shadows', 'Resolution', 'Game'))))
        if ($main -match 'BISECT RESULT: the black-out stays') {
            $relaunches += , @('every feature at its default, shadow resolution Game', @(
                    @('Shadows', 'Resolution', 'Game'), @('Lighting', 'StableLights', '0'), @('FOV', 'Scale', '1.0'),
                    @('Graphics', 'DrawDistance', '1.0'), @('PostFX', 'DepthOfField', '1.0'), @('PostFX', 'Bloom', '1.0'),
                    @('PostFX', 'FilmGrain', '0'), @('PostFX', 'Sharpen', '0'), @('PostFX', 'ColorGrading', '1'),
                    @('PostFX', 'GodRays', '1'), @('PostFX', 'HeatHaze', '1'), @('Camera', 'Distance', '1.0'),
                    @('Camera', 'Height', '0'), @('Camera', 'Side', '0'), @('Camera', 'Shake', '100')))
        }
        foreach ($r in $relaunches) {
            Write-IniChanges $r[1]
            Write-Host "--- bisect relaunch: $($r[0])"
            $t = Invoke-Run 'bisect-baseline'
            $line = (Get-Content $report | Where-Object { $_ -cmatch '^[A-Z-]+ +Shadow black-out' } | Select-Object -First 1)
            $extra += "$($r[0]) : $line"
            if ((Get-RunProblems $t).Count) { $problems += Get-RunProblems $t }
            # Black-out in every relaunch too: nothing DS2Fix switches makes a difference.
            if ($r[0] -like 'every feature*' -and $line -match '^FAIL') { $extra += '  -> the black-out stays with every DS2Fix feature at its default: likely the game itself' }
        }
        Set-Content -Path $report -Value $main -NoNewline
        Add-Content -Path $report -Value ("`nBisect relaunches:`n" + (($extra | ForEach-Object { "  $_" }) -join "`n"))
        $main = Get-Content $report -Raw
    }

    $sweep = @()
    if ($ShadowSweep) {
        Copy-Item $ini $iniBackup -Force
        $iniSaved = $true
        $orig = (Get-Content $ini) -join "`n"
        foreach ($res in 'Game', '2048', '4096', '8192') {
            # Rewrite only the Resolution line of the [Shadows] section.
            $lines = Get-Content $iniBackup
            $sec = ''; $done = $false
            $out = foreach ($l in $lines) {
                if ($l -match '^\s*\[(.+)\]') { $sec = $Matches[1] }
                if ($sec -eq 'Shadows' -and $l -match '^\s*Resolution\s*=') { "Resolution = $res"; $done = $true } else { $l }
            }
            if (-not $done) { $out = @($out) + '[Shadows]' + "Resolution = $res" }
            [System.IO.File]::WriteAllLines($ini, [string[]]$out)
            Write-Host "--- shadow resolution $res"
            $t = Invoke-Run 'shadows'
            # The state line, and the camera turn compared with the Game launch at every angle.
            $lines = @(Get-Content $report | Where-Object { $_ -cmatch '^[A-Z-]+ +(Shadows\.Resolution|Camera orbit)' })
            foreach ($line in $lines) { $sweep += "$res : $line" }
            if (-not $lines.Count -or ($lines | Where-Object { $_ -match '^(FAIL|WARN)' })) { $ok = $false }
            if ((Get-RunProblems $t).Count) { $ok = $false; $problems += Get-RunProblems $t }
        }
        # The main report was overwritten by the sweep launches: put it back.
        Set-Content -Path $report -Value $main -NoNewline
    }

    Write-Host ''
    Write-Host $main
    if ($sweep) {
        Write-Host 'Shadow resolution sweep (one launch each):'
        $sweep | ForEach-Object { Write-Host "  $_" }
        Add-Content -Path $report -Value ("`nShadow resolution sweep (one launch each):`n" + (($sweep | ForEach-Object { "  $_" }) -join "`n"))
    }
    if ($problems.Count) {
        Write-Host 'Logged during the test:'
        $problems | ForEach-Object { Write-Host "  $_" }
    }
    Write-Host ''
    Write-Host ("Report: $report")
    Write-Host ("Captures: " + (Join-Path $GameDir 'DS2Fix_gfxtest_captures'))
    Write-Host ($(if ($ok) { 'GFXTEST PASSED' } else { 'GFXTEST FAILED' }))
    $exit = if ($ok) { 0 } else { 1 }
} catch {
    Write-Host "GFXTEST FAILED: $($_.Exception.Message)"
    $exit = 1
} finally {
    foreach ($f in $flag, $dxvkFlag) { if (Test-Path $f -PathType Leaf) { Remove-Item $f -Force } }
    if ($iniSaved) {
        if (Get-Game) { & powershell -NoProfile -ExecutionPolicy Bypass -File $play -Steps 'close' | Out-Null }
        Copy-Item $iniBackup $ini -Force
        Remove-Item $iniBackup
        Write-Host 'DS2Fix.ini restored'
    }
    if ($installed -and -not $KeepBuild -and (Test-Path $dllBackup)) {
        if (Get-Game) { & powershell -NoProfile -ExecutionPolicy Bypass -File $play -Steps 'close' | Out-Null }
        Copy-Item $dllBackup $dll -Force
        Remove-Item $dllBackup
        Write-Host 'previous dinput8.dll restored'
    }
    if ($ownLock) { & python -I $lockPy release $ownLock | Out-Host }
}
exit $exit
