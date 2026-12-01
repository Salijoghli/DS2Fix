<#
.SYNOPSIS
  Screenshots the pause menu with different row counts (test mode of src/menu/native.cpp).

.DESCRIPTION
  Backs up dinput8.dll, DS2Fix.ini and DS2Fix.log in the game folder (SHA-256 checked on restore), installs
  build\dinput8.dll (or -Dll), creates the flag file DS2Fix_pausetest, starts the game with tools\play.ps1
  (launch; Menu: ready; ingame), then for each mode writes it into the flag file, opens the pause menu (Escape), takes a
  full-resolution screenshot build\shots\pause_<Label>_<mode>.png and closes the menu again. Modes: raw (the game's
  menu, untouched), normal (the game's 5 rows + Restart, Photo mode when available, Mod Settings: up to 8 rows),
  3 (Resume, Mod Settings, Quit, as in a cutscene), 4 (Resume, Restart, Photo mode, Options, Mod Settings, Quit).
  For row labels, actions and layout with 6..8 rows checked in the log, use the flag file's "delay=<s>" probe
  (src/pausetest.h) instead. Then closes the game, deletes the flag file, keeps the run's log as
  build\shots\pause_<Label>.log and restores the three files. Nothing is chosen in the menu; the game is never saved.

  Exit codes: 0 ok, 1 failed, 3 the game was already running (nothing done).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\pausetest.ps1 -Label after
#>
param(
    [string]$Label = 'run',
    [string]$Dll,
    [string[]]$Modes = @('raw', 'normal', '3', '4'),
    [string]$GameDir = 'E:\Steam\steamapps\common\Darksiders II Deathinitive Edition'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$play = Join-Path $PSScriptRoot 'play.ps1'
$shot = Join-Path $PSScriptRoot 'shot.ps1'
$shots = Join-Path $root 'build\shots'
$backup = Join-Path $root 'build\tmp\pausetest-backup'
$flag = Join-Path $GameDir 'DS2Fix_pausetest'
if (-not $Dll) { $Dll = Join-Path $root 'build\dinput8.dll' }
New-Item -ItemType Directory -Force $shots, $backup | Out-Null

function Get-Game { Get-Process Darksiders2 -ErrorAction SilentlyContinue | Select-Object -First 1 }
function Invoke-Play([string]$steps) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $play -Steps $steps | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "play.ps1 '$steps' failed ($LASTEXITCODE)" }
}

if (Get-Game) { Write-Host 'The game is running; close it first.'; exit 3 }
if (-not (Test-Path $Dll)) { Write-Host "no build at $Dll"; exit 1 }

$files = 'dinput8.dll', 'DS2Fix.ini', 'DS2Fix.log'
$hashes = @{}
foreach ($f in $files) {
    $src = Join-Path $GameDir $f
    if (Test-Path $src) {
        Copy-Item $src (Join-Path $backup $f) -Force
        $hashes[$f] = (Get-FileHash $src -Algorithm SHA256).Hash
        if ((Get-FileHash (Join-Path $backup $f) -Algorithm SHA256).Hash -ne $hashes[$f]) { throw "backup of $f differs" }
    }
}
Write-Host "backed up: $($hashes.Keys -join ', ')"

$exit = 1
try {
    Copy-Item $Dll (Join-Path $GameDir 'dinput8.dll') -Force
    Set-Content -Path $flag -Value $Modes[0] -NoNewline -Encoding ascii
    Invoke-Play 'launch;waitlog:Menu: ready;ingame;wait:2'
    foreach ($m in $Modes) {
        Set-Content -Path $flag -Value $m -NoNewline -Encoding ascii
        Invoke-Play 'key:Escape;wait:2.5'
        & powershell -NoProfile -ExecutionPolicy Bypass -File $shot "pause_${Label}_$m" | Out-Host
        Invoke-Play 'key:Escape;wait:2'
    }
    $exit = 0
} catch {
    Write-Host "FAILED: $($_.Exception.Message)"
} finally {
    if (Get-Game) { & powershell -NoProfile -ExecutionPolicy Bypass -File $play -Steps 'close' | Out-Host }
    $deadline = (Get-Date).AddSeconds(20)
    while ((Get-Game) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 500 }
    if (Test-Path $flag) { Remove-Item $flag -Force }
    $log = Join-Path $GameDir 'DS2Fix.log'
    if (Test-Path $log) { Copy-Item $log (Join-Path $shots "pause_$Label.log") -Force }
    foreach ($f in $files) {
        $dst = Join-Path $GameDir $f
        if ($hashes.ContainsKey($f)) {
            Copy-Item (Join-Path $backup $f) $dst -Force
            if ((Get-FileHash $dst -Algorithm SHA256).Hash -ne $hashes[$f]) { Write-Host "RESTORE MISMATCH: $f"; $exit = 1 }
            else { Write-Host "restored $f (hash ok)" }
        } elseif (Test-Path $dst) { Remove-Item $dst -Force }
    }
}
exit $exit
