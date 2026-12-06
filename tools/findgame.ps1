# Prints the path of Darksiders2.exe from the Steam install (any Steam library), or nothing if not found.
# Used by build.bat when no exe path is given, and as the default game / save folder of the test scripts:
#   -Dir    prints the game folder instead of the exe
#   -Saves  prints the Steam Cloud save folder (<Steam>\userdata\<id>\388410\remote; the first account that has one)
param([switch]$Dir, [switch]$Saves)
$ErrorActionPreference = 'SilentlyContinue'
$steam = (Get-ItemProperty 'HKCU:\Software\Valve\Steam').SteamPath
if (-not $steam) { $steam = (Get-ItemProperty 'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam').InstallPath }
if (-not $steam) { exit 0 }
if ($Saves) {
    $remote = Get-ChildItem (Join-Path $steam 'userdata\*\388410\remote') -Directory | Select-Object -First 1
    if ($remote) { Write-Output $remote.FullName }
    exit 0
}
$libs = @($steam)
$vdf = Join-Path $steam 'steamapps\libraryfolders.vdf'
if (Test-Path $vdf) {
    foreach ($m in [regex]::Matches((Get-Content $vdf -Raw), '"path"\s+"([^"]+)"')) {
        $libs += $m.Groups[1].Value -replace '\\\\', '\'
    }
}
foreach ($lib in $libs | Select-Object -Unique) {
    $exe = Join-Path $lib 'steamapps\common\Darksiders II Deathinitive Edition\Darksiders2.exe'
    if (Test-Path $exe) {
        if ($Dir) { Write-Output (Split-Path -Parent $exe) } else { Write-Output $exe }
        exit 0
    }
}
