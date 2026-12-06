<#
.SYNOPSIS
  Saves a full-resolution screenshot of the primary screen to build\shots\<Name>.png, and nothing else: no key
  presses, no focus change, no game launch. Use it while the game is played ("take a screenshot now").
.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\shot.ps1 shadows_1
#>
param([Parameter(Mandatory)] [string]$Name)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$root = Split-Path -Parent $PSScriptRoot
$dir = Join-Path $root 'build\shots'
New-Item -ItemType Directory -Force $dir | Out-Null
$b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
$path = Join-Path $dir "$Name.png"
$bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
$g.Dispose(); $bmp.Dispose()
Write-Host "saved $path ($($b.Width)x$($b.Height))"
