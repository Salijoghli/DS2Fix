<#
.SYNOPSIS
  Drives Darksiders II for automated testing: launch, send keys, take screenshots, close.

.DESCRIPTION
  Runs a small step script against the game. Steps are separated by ';':
    launch          start the game via Steam (if not running) and wait for the main menu (log: loading -> gameplay)
    wait:<sec>      sleep
    click:<x>,<y>   left-click at full-resolution screen coordinates (screenshots are half size)
    mmove:<dx>,<dy> relative mouse move (seen by DirectInput; use this in game, e.g. for the DS2Fix menu)
    mclick          left-click at the current position
    drag:<dx>,<dy>  hold the left button, move the mouse relatively, release
    mmid            middle-click at the current position
    wheel:<n>       scroll the mouse wheel n notches (positive = up/away, negative = down)
    key:<name>      tap a key (Enter, Escape, Space, Up, Down, Left, Right, W, A, S, D, E, Q, Tab, F1..F12, ...)
    hold:<name>:<ms> hold a key for <ms> milliseconds
    shot:<name>     save a screenshot to build\shots\<name>.png
    ingame          after launch: tap Space through menus/loading until the log says 'HUD: in world'
                    (skips an opening cutscene too), then stop. Use it once, right after launch.
    waitlog:<regex> wait (up to 120 s) until DS2Fix.log has a line matching <regex> after launch
    close           close the game (gracefully, then forced)

  Keys are sent as hardware scan codes with SendInput, which DirectInput picks up. The game window must be
  in the foreground; the script brings it there before each key.

  Exit codes: 0 ok, 1 a step failed, 3 game already running when 'launch' was requested with -RequireFresh.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\play.ps1 -Steps "launch;shot:menu;key:Enter;wait:2;shot:menu2;close"
#>
param(
    [Parameter(Mandatory)] [string]$Steps,
    [string]$GameDir = '',
    [switch]$RequireFresh
)
# Not as the parameter's default: with a Mandatory parameter, Windows PowerShell 5.1 (build 26100) leaves
# $PSScriptRoot empty while it evaluates the other parameters' defaults (session 2026-12-06).
if (-not $GameDir) { $GameDir = & "$PSScriptRoot\findgame.ps1" -Dir }

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$shots = Join-Path $root 'build\shots'
New-Item -ItemType Directory -Force $shots | Out-Null
$log = Join-Path $GameDir 'DS2Fix.log'

Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class Native {
    [StructLayout(LayoutKind.Sequential)] public struct KEYBDINPUT { public ushort wVk; public ushort wScan; public uint dwFlags; public uint time; public IntPtr dwExtraInfo; }
    [StructLayout(LayoutKind.Explicit, Size = 40)] public struct INPUT { [FieldOffset(0)] public uint type; [FieldOffset(8)] public KEYBDINPUT ki; }
    [DllImport("user32.dll", SetLastError = true)] public static extern uint SendInput(uint n, INPUT[] inputs, int size);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, IntPtr extra);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, IntPtr extra);
    public static void Click(int x, int y) {
        SetCursorPos(x, y);
        System.Threading.Thread.Sleep(80);
        mouse_event(0x0002, 0, 0, 0, IntPtr.Zero);  // left down
        System.Threading.Thread.Sleep(80);
        mouse_event(0x0004, 0, 0, 0, IntPtr.Zero);  // left up
    }
    public const uint KEYEVENTF_EXTENDEDKEY = 1, KEYEVENTF_KEYUP = 2, KEYEVENTF_SCANCODE = 8;
    public static void Key(ushort scan, bool extended, bool up) {
        var i = new INPUT[1];
        i[0].type = 1;
        i[0].ki.wScan = scan;
        i[0].ki.dwFlags = KEYEVENTF_SCANCODE | (extended ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
        SendInput(1, i, Marshal.SizeOf(typeof(INPUT)));
    }
}
'@

# Set-1 scan codes; E0-prefixed keys are marked extended.
$scan = @{
    Escape = 0x01; Enter = 0x1C; Space = 0x39; Tab = 0x0F; Backspace = 0x0E; LShift = 0x2A; LCtrl = 0x1D
    Q = 0x10; W = 0x11; E = 0x12; R = 0x13; T = 0x14; Y = 0x15; U = 0x16; I = 0x17; O = 0x18; P = 0x19
    A = 0x1E; S = 0x1F; D = 0x20; F = 0x21; G = 0x22; H = 0x23; J = 0x24; K = 0x25; L = 0x26
    Z = 0x2C; X = 0x2D; C = 0x2E; V = 0x2F; B = 0x30; N = 0x31; M = 0x32
    '1' = 0x02; '2' = 0x03; '3' = 0x04; '4' = 0x05
    F1 = 0x3B; F2 = 0x3C; F3 = 0x3D; F4 = 0x3E; F5 = 0x3F; F6 = 0x40; F7 = 0x41; F8 = 0x42; F9 = 0x43; F10 = 0x44; F11 = 0x57; F12 = 0x58
}
$extended = @{ Up = 0x48; Down = 0x50; Left = 0x4B; Right = 0x4D; PageUp = 0x49; PageDown = 0x51; Home = 0x47; End = 0x4F; Insert = 0x52; Delete = 0x53 }

function Get-Game { Get-Process Darksiders2 -ErrorAction SilentlyContinue | Select-Object -First 1 }

function Read-Log {
    if (-not (Test-Path $log)) { return '' }
    $fs = [System.IO.File]::Open($log, 'Open', 'Read', 'ReadWrite')
    try { (New-Object System.IO.StreamReader($fs)).ReadToEnd() } finally { $fs.Close() }
}

function Focus-Game {
    $p = Get-Game
    if (-not $p) { throw 'game is not running' }
    $p.Refresh()
    $h = $p.MainWindowHandle
    if ($h -eq [IntPtr]::Zero) { throw 'game has no main window' }
    if ([Native]::GetForegroundWindow() -ne $h) {
        # Alt tap lets SetForegroundWindow succeed from a background process.
        [Native]::keybd_event(0x12, 0, 0, [IntPtr]::Zero); [Native]::keybd_event(0x12, 0, 2, [IntPtr]::Zero)
        [void][Native]::ShowWindow($h, 9)
        [void][Native]::SetForegroundWindow($h)
        Start-Sleep -Milliseconds 300
    }
}

function Send-Key([string]$name, [int]$holdMs = 60) {
    Focus-Game
    if ($scan.ContainsKey($name)) { $code = $scan[$name]; $ext = $false }
    elseif ($extended.ContainsKey($name)) { $code = $extended[$name]; $ext = $true }
    else { throw "unknown key '$name'" }
    [Native]::Key([uint16]$code, $ext, $false)
    Start-Sleep -Milliseconds $holdMs
    [Native]::Key([uint16]$code, $ext, $true)
    Start-Sleep -Milliseconds 120
}

function Save-Shot([string]$name) {
    Focus-Game
    $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
    # Half size keeps files small enough to inspect quickly.
    $small = New-Object System.Drawing.Bitmap $bmp, ([int]($b.Width / 2)), ([int]($b.Height / 2))
    $path = Join-Path $shots "$name.png"
    $small.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose(); $small.Dispose()
    Write-Host "shot: $path"
}
Add-Type -AssemblyName System.Windows.Forms

$launchTime = $null
foreach ($raw in $Steps -split ';') {
    $step = $raw.Trim()
    if (-not $step) { continue }
    $parts = $step -split ':', 3
    Write-Host "> $step"
    try {
        switch ($parts[0]) {
            'launch' {
                if (Get-Game) {
                    if ($RequireFresh) { Write-Host 'game already running'; exit 3 }
                    Write-Host 'game already running, attaching'
                    break
                }
                $launchTime = Get-Date
                Start-Process 'steam://rungameid/388410'
                $deadline = $launchTime.AddSeconds(120)
                while ((Get-Date) -lt $deadline) {
                    Start-Sleep -Milliseconds 500
                    if ((Test-Path $log) -and (Get-Item $log).LastWriteTime -gt $launchTime -and (Read-Log) -match 'FrameLimiter: loading -> gameplay') { break }
                }
                if ((Get-Date) -ge $deadline) { throw 'main menu not reached in 120 s' }
                Start-Sleep -Seconds 2
            }
            'wait' { Start-Sleep -Milliseconds ([int]([double]$parts[1] * 1000)) }
            'key' { Send-Key $parts[1] }
            'hold' { Send-Key $parts[1] ([int]$parts[2]) }
            'drag' {
                # drag:dx,dy hold the left button while moving the mouse relatively, then release
                Focus-Game
                $xy = $parts[1] -split ','
                $dx = [int]$xy[0]; $dy = [int]$xy[1]; $steps = [Math]::Max(1, [int]([Math]::Max([Math]::Abs($dx), [Math]::Abs($dy)) / 10))
                [Native]::mouse_event(0x0002, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 100
                for ($k = 0; $k -lt $steps; $k++) { [Native]::mouse_event(0x0001, [int]($dx / $steps), [int]($dy / $steps), 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 15 }
                Start-Sleep -Milliseconds 100
                [Native]::mouse_event(0x0004, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 150
            }
            'mmove' {
                # mmove:dx,dy relative mouse movement in small steps (what DirectInput sees)
                Focus-Game
                $xy = $parts[1] -split ','
                $dx = [int]$xy[0]; $dy = [int]$xy[1]; $steps = [Math]::Max(1, [int]([Math]::Max([Math]::Abs($dx), [Math]::Abs($dy)) / 20))
                for ($k = 0; $k -lt $steps; $k++) { [Native]::mouse_event(0x0001, [int]($dx / $steps), [int]($dy / $steps), 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 10 }
                Start-Sleep -Milliseconds 150
            }
            'mmid' {
                [Native]::mouse_event(0x0020, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 80
                [Native]::mouse_event(0x0040, 0, 0, 0, [IntPtr]::Zero)
            }
            'wheel' {
                # wheel:N scrolls N notches (positive = up/away), one notch at a time
                $n = [int]$parts[1]; $d = if ($n -lt 0) { [uint32]4294967176 } else { [uint32]120 }  # -120 as an unsigned DWORD
                for ($k = 0; $k -lt [Math]::Abs($n); $k++) { [Native]::mouse_event(0x0800, 0, 0, $d, [IntPtr]::Zero); Start-Sleep -Milliseconds 150 }
            }
            'mclick' {
                Focus-Game
                [Native]::mouse_event(0x0002, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 80
                [Native]::mouse_event(0x0004, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 150
            }
            'click' {
                # click:x,y in full-resolution screen pixels (screenshots are half size: double their coords)
                Focus-Game
                $xy = $parts[1] -split ','
                [Native]::Click([int]$xy[0], [int]$xy[1])
                Start-Sleep -Milliseconds 150
            }
            'shot' { Save-Shot $parts[1] }
            'waitlog' {
                $rx = ($step -split ':', 2)[1]
                $deadline = (Get-Date).AddSeconds(120)
                while ((Get-Date) -lt $deadline -and -not ((Read-Log) -match $rx)) { Start-Sleep -Milliseconds 500 }
                if (-not ((Read-Log) -match $rx)) { throw "log never matched '$rx'" }
            }
            'ingame' {
                # Get from the main menu into the world. Taps Space (skips intros, picks Continue, skips the
                # loading screen) only until DS2Fix logs 'HUD: in world', then stops: Space in the world is jump.
                # If the save opens on a cutscene, taps Space until the gameplay camera is back (max 30 s).
                # A missing game process just means wait: Steam starts the exe twice.
                function New-Lines { $t = Read-Log; if ($script:logMark -le $t.Length) { $t.Substring($script:logMark) } else { $t } }
                $script:logMark = 0
                $deadline = (Get-Date).AddSeconds(120)
                while (-not ((Read-Log) -match 'HUD: in world')) {
                    if ((Get-Date) -gt $deadline) { throw "never got into the world (no 'HUD: in world' in the log)" }
                    if (Get-Game) { try { Send-Key 'Space' } catch { } }
                    Start-Sleep -Milliseconds 1500
                }
                $t = Read-Log; $script:logMark = $t.LastIndexOf('HUD: in world')
                Start-Sleep -Seconds 3
                $cut = (Get-Date).AddSeconds(30)
                while ((New-Lines) -match 'cinematic camera' -and -not ((New-Lines) -match 'gameplay camera') -and (Get-Date) -lt $cut) {
                    try { Send-Key 'Space' } catch { }
                    Start-Sleep -Milliseconds 1500
                }
                Write-Host 'in world'
                Start-Sleep -Seconds 1
            }
            'close' {
                $p = Get-Game
                if ($p) {
                    [void]$p.CloseMainWindow()
                    if (-not $p.WaitForExit(10000)) { Stop-Process -Id $p.Id -Force; Write-Host 'killed' }
                }
            }
            default { throw "unknown step '$step'" }
        }
    } catch {
        Write-Host "FAILED at '$step': $($_.Exception.Message)"
        exit 1
    }
}
Write-Host 'done'
exit 0
