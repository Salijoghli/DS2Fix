<#
.SYNOPSIS
  Background screenshot hotkey: each press of the hotkey (default Home) saves a full-resolution screenshot of the primary screen
  to build\shots\<Prefix>_<n>.png. Nothing is sent to the game. Lets the player capture without leaving the game.
  Stops after -Minutes (default 30).
.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\shotkey.ps1 -Prefix shadow
#>
param([string]$Prefix = 'key', [int]$Minutes = 30, [int]$Vk = 0x24)  # 0x24 = Home
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @'
using System.Runtime.InteropServices;
public static class KeyState { [DllImport("user32.dll")] public static extern short GetAsyncKeyState(int vk); }
'@
$root = Split-Path -Parent $PSScriptRoot
$dir = Join-Path $root 'build\shots'
New-Item -ItemType Directory -Force $dir | Out-Null
$n = 1
while (Test-Path (Join-Path $dir "${Prefix}_$n.png")) { $n++ }
$deadline = (Get-Date).AddMinutes($Minutes)
$was = $false
Write-Host "watching the hotkey until $($deadline.ToString('HH:mm'))"
while ((Get-Date) -lt $deadline) {
    $down = ([KeyState]::GetAsyncKeyState($Vk) -band 0x8000) -ne 0
    if ($down -and -not $was) {
        $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
        $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
        $path = Join-Path $dir "${Prefix}_$n.png"
        $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
        $g.Dispose(); $bmp.Dispose()
        Write-Host "$(Get-Date -Format HH:mm:ss) saved $path"
        $n++
    }
    $was = $down
    Start-Sleep -Milliseconds 30
}
