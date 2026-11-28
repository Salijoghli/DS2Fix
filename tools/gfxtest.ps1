<#
.SYNOPSIS
  Runs DS2Fix's in-game graphics self-test and prints its report.

.DESCRIPTION
  Creates the DS2Fix_gfxtest flag file, starts the game with tools\play.ps1 (launch; Menu: ready; ingame), waits for
  the DLL's "GfxTest: done" log line, closes the game and prints DS2Fix_gfxtest.txt. The DLL changes settings only in
  memory (DS2Fix.ini is never written) and deletes the flag file itself. Captures: <game>\DS2Fix_gfxtest_captures\*.bmp.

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
  checks each cascade's shadow box against its slice of the rendered view (share of the slice outside the box). Runs
  at the user's settings, then relaunches with [FOV] Scale = 1.0 for comparison (the ini is backed up and restored
  byte for byte, as for -ShadowSweep). Fails when the run at the user's settings fails.

  Exit codes: 0 = PASS, 1 = FAIL (or no report), 3 = the game was already running (nothing done).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\gfxtest.ps1 -Install
#>
param(
    [string]$GameDir = 'D:\steam\steamapps\common\Darksiders II Deathinitive Edition',
    [switch]$Install,
    [switch]$KeepBuild,
    [switch]$ShadowSweep,
    [switch]$Bisect,
    [switch]$Cascades,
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

function Get-Game { Get-Process Darksiders2 -ErrorAction SilentlyContinue | Select-Object -First 1 }
function Read-Log {
    if (-not (Test-Path $log)) { return '' }
    $fs = [System.IO.File]::Open($log, 'Open', 'Read', 'ReadWrite')
    try { (New-Object System.IO.StreamReader($fs)).ReadToEnd() } finally { $fs.Close() }
}

# One launch: flag file (content = mode), game start, wait for the done line, close. Returns the log text of the run.
function Invoke-Run([string]$mode) {
    if (Get-Game) { throw 'the game is running; close it first' }
    Remove-Item $report -ErrorAction SilentlyContinue
    Set-Content -Path $flag -Value $mode -NoNewline -Encoding ascii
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
    while ((Get-Date) -lt $deadline -and -not ((Read-Log) -match 'GfxTest: done') -and (Get-Game)) { Start-Sleep -Seconds 2 }
    $text = Read-Log
    & powershell -NoProfile -ExecutionPolicy Bypass -File $play -Steps 'close' | Out-Null
    if (Test-Path $flag -PathType Leaf) { Remove-Item $flag -Force }
    if (-not ($text -match 'GfxTest: done')) { throw 'the test never finished (no "GfxTest: done" in DS2Fix.log)' }
    return $text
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

if (Get-Game) { Write-Host 'The game is running; close it first.'; exit 3 }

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

    $text = Invoke-Run $(if ($Bisect) { 'bisect' } elseif ($Cascades) { 'cascades' } else { '' })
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
                    @('Camera', 'Height', '0'), @('Camera', 'Side', '0'), @('Camera', 'AimStrength', '100'), @('Camera', 'Shake', '100')))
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

    if ($Cascades) {
        $pick = { @(Get-Content $report | Where-Object { $_ -cmatch '^[A-Z-]+ +(Sun cascades|Camera orbit)' }) }
        $userLines = & $pick
        Copy-Item $ini $iniBackup -Force
        $iniSaved = $true
        Write-IniChanges @(, @('FOV', 'Scale', '1.0'))
        Write-Host '--- cascades relaunch: FOV x1.0'
        $t = Invoke-Run 'cascades'
        $fovLines = & $pick
        if ((Get-RunProblems $t).Count) { $problems += Get-RunProblems $t }
        Set-Content -Path $report -Value $main -NoNewline
        Add-Content -Path $report -Value ("`nSun cascades, user's settings vs FOV x1.0 (one launch each):`n" +
            ((@($userLines | ForEach-Object { "  user : $_" }) + @($fovLines | ForEach-Object { "  x1.0 : $_" })) -join "`n"))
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
    if (Test-Path $flag -PathType Leaf) { Remove-Item $flag -Force }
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
}
exit $exit
