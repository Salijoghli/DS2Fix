<#
.SYNOPSIS
  The compile step of build.bat: refuses while the game runs, and lets only one DS2Fix build (any worktree)
  compile at a time, so parallel agents don't overheat the machine.
  Exit 3 = Darksiders2.exe is running (nothing built).
#>
param([Parameter(Mandatory)][string]$BuildDir, [int]$Jobs = 6)
$ErrorActionPreference = 'Stop'
if (Get-Process Darksiders2 -ErrorAction SilentlyContinue) {
    Write-Host "Darksiders2.exe is running: not building (no builds while the game runs). Commit and build later."
    exit 3
}
# A named mutex is released by Windows when its owner dies, so a killed build never leaves a stale lock.
$m = New-Object System.Threading.Mutex($false, 'Global\DS2FixBuild')
$got = $false
try { $got = $m.WaitOne(0) } catch [System.Threading.AbandonedMutexException] { $got = $true }
if (-not $got) {
    Write-Host "Another DS2Fix build is compiling; waiting for it to finish..."
    try { [void]$m.WaitOne() } catch [System.Threading.AbandonedMutexException] {}
}
try {
    if (Get-Process Darksiders2 -ErrorAction SilentlyContinue) {
        Write-Host "Darksiders2.exe started while waiting: not building."
        exit 3
    }
    $global:LASTEXITCODE = 1
    try { & cmake --build $BuildDir -j $Jobs } catch { Write-Host $_; exit 1 }
    exit $LASTEXITCODE
} finally {
    $m.ReleaseMutex()
}
