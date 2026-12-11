<#
.SYNOPSIS
  Drives Darksiders II for automated testing: launch, send keys, take screenshots, close.

.DESCRIPTION
  Runs a small step script against the game. Steps are separated by ';':
    launch          start the game via Steam (if not running) and wait for the main menu (log: loading -> gameplay)
    wait:<sec>      sleep
    click:<x>,<y>   left-click at full-resolution screen coordinates (screenshots are half size)
    mmove:<dx>,<dy> relative mouse move (raw input; use this in game, e.g. for the DS2Fix menu)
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

  The game runs in the background: the user keeps using the PC. Nothing here brings the game to the front, sends
  real input (SendInput) or grabs the screen. Keys (as scan codes), mouse and screenshots are posted to the game
  window as the registered message "DS2Fix.TestInput" (layout: src\testinputlogic.h); DS2Fix's test input layer
  (src\testinput.h) feeds them to the game and answers a screenshot with the game's own picture. The layer is on in a
  test session only (a probe flag file DS2Fix_<name>test at launch): 'launch' writes a plain DS2Fix_devtest (god=1)
  when there is none and deletes it once the game is up.

  'launch' takes the gamelock (tools\session\lock.py) for DS2_LOCK_TAG, else as play-<PID> until 'close'; it fails
  while another owner holds the lock or build\session\NO_LAUNCH exists.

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
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern uint RegisterWindowMessageW(string name);
    [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint msg, UIntPtr wp, IntPtr lp);
    static readonly uint Msg = RegisterWindowMessageW("DS2Fix.TestInput");
    // DS2Fix's test input layer (src/testinputlogic.h): wParam = kind | SendInput dwFlags << 8 | data << 32,
    // lParam = x | y << 32. Kinds: 1 key (data: scan | vk << 16), 2 mouse (data: mouseData), 3 screenshot (data: id),
    // 4 cursor to screen x, y.
    public static bool Post(IntPtr h, uint kind, uint flags, uint data, int x, int y) {
        ulong wp = kind | ((ulong)(flags & 0xFFFFFF) << 8) | ((ulong)data << 32);
        long lp = (long)((ulong)(uint)x | ((ulong)(uint)y << 32));
        return PostMessageW(h, Msg, new UIntPtr(wp), new IntPtr(lp));
    }
    public const uint KEYEVENTF_EXTENDEDKEY = 1, KEYEVENTF_KEYUP = 2, KEYEVENTF_SCANCODE = 8;
    public static void Key(IntPtr h, ushort scan, bool extended, bool up) {
        Post(h, 1, KEYEVENTF_SCANCODE | (extended ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0), scan, 0, 0);
    }
    public static void Mouse(IntPtr h, uint flags, int dx, int dy, uint data) { Post(h, 2, flags, data, dx, dy); }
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

# The game window, to post DS2Fix's test input messages to (the game is never brought to the front).
function Get-GameWindow {
    $p = Get-Game
    if (-not $p) { throw 'game is not running' }
    $p.Refresh()
    $h = $p.MainWindowHandle
    if ($h -eq [IntPtr]::Zero) { throw 'game has no main window' }
    $h
}

function Send-Key([string]$name, [int]$holdMs = 60) {
    $h = Get-GameWindow
    if ($scan.ContainsKey($name)) { $code = $scan[$name]; $ext = $false }
    elseif ($extended.ContainsKey($name)) { $code = $extended[$name]; $ext = $true }
    else { throw "unknown key '$name'" }
    [Native]::Key($h, [uint16]$code, $ext, $false)
    Start-Sleep -Milliseconds $holdMs
    [Native]::Key($h, [uint16]$code, $ext, $true)
    Start-Sleep -Milliseconds 120
}

function Send-Mouse([uint32]$flags, [int]$dx = 0, [int]$dy = 0, [uint32]$data = 0) {
    [Native]::Mouse((Get-GameWindow), $flags, $dx, $dy, $data)
}

# The game's own picture (DS2Fix captures its back buffer at the next frame), half size: other windows in front of the
# game don't matter.
$shotDir = Join-Path $env:LOCALAPPDATA 'DS2Fix test shots'
function Save-Shot([string]$name) {
    $id = Get-Random -Minimum 1 -Maximum 2147483647
    $file = Join-Path $shotDir "$id.bmp"
    if (-not [Native]::Post((Get-GameWindow), 3, 0, [uint32]$id, 0, 0)) { throw 'screenshot request not posted' }
    $deadline = (Get-Date).AddSeconds(5)
    $bmp = $null
    while (-not $bmp -and (Get-Date) -lt $deadline) {
        Start-Sleep -Milliseconds 50
        if (Test-Path $file) { try { $bmp = [System.Drawing.Bitmap]::FromFile($file) } catch { $bmp = $null } }
    }
    if (-not $bmp) { throw 'no picture from the game in 5 s (DS2Fix not in a test session?)' }
    # Half size keeps files small enough to inspect quickly.
    $small = New-Object System.Drawing.Bitmap $bmp, ([int]($bmp.Width / 2)), ([int]($bmp.Height / 2))
    $path = Join-Path $shots "$name.png"
    $small.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose(); $small.Dispose()
    Remove-Item $file -ErrorAction SilentlyContinue
    Write-Host "shot: $path"
}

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
                # The test input layer needs a test session (a probe flag file at launch): a plain dev toolkit file
                # when there is none, deleted again once the game is up (the flags are read at launch).
                $tempFlag = $null
                if (-not (Get-ChildItem -LiteralPath $GameDir -File | Where-Object { $_.Name -match '^DS2Fix_\w+test$' })) {
                    $tempFlag = Join-Path $GameDir 'DS2Fix_devtest'
                    Set-Content -LiteralPath $tempFlag -Value 'god=1' -Encoding ascii
                    Write-Host 'no probe flag file: wrote DS2Fix_devtest (god=1) for the test input layer'
                }
                # The gamelock (tools/session/lock.py): the caller's tag (DS2_LOCK_TAG, e.g. gfxtest.ps1's), else
                # play-<PID>, held until the 'close' step. Refused: another owner holds it, or NO_LAUNCH exists.
                $lockTag = if ($env:DS2_LOCK_TAG) { $env:DS2_LOCK_TAG } else { "play-$PID" }
                $lockArgs = @('-I', (Join-Path $PSScriptRoot 'session\lock.py'), 'take', $lockTag, '--launch')
                if (-not $env:DS2_LOCK_TAG) { $lockArgs += @('--pid', "$PID") }
                $lockOut = & python @lockArgs
                if ($LASTEXITCODE -ne 0) {
                    if ($tempFlag) { Remove-Item -LiteralPath $tempFlag -ErrorAction SilentlyContinue }
                    throw "launch refused: $lockOut"
                }
                Write-Host $lockOut
                if (-not $env:DS2_LOCK_TAG) { $script:ownLock = $lockTag }
                $launchTime = Get-Date
                Start-Process 'steam://rungameid/388410'
                $deadline = $launchTime.AddSeconds(240)  # Steam can take minutes to start the game (2026-12-10: 3 min)
                try {
                    while ((Get-Date) -lt $deadline) {
                        Start-Sleep -Milliseconds 500
                        if ((Test-Path $log) -and (Get-Item $log).LastWriteTime -gt $launchTime -and (Read-Log) -match 'FrameLimiter: loading -> gameplay') { break }
                    }
                } finally {
                    if ($tempFlag) { Remove-Item -LiteralPath $tempFlag -ErrorAction SilentlyContinue }
                }
                if ((Get-Date) -ge $deadline) { throw 'main menu not reached in 240 s' }
                Start-Sleep -Seconds 2
            }
            'wait' { Start-Sleep -Milliseconds ([int]([double]$parts[1] * 1000)) }
            'key' { Send-Key $parts[1] }
            'hold' { Send-Key $parts[1] ([int]$parts[2]) }
            'drag' {
                # drag:dx,dy hold the left button while moving the mouse relatively, then release
                $xy = $parts[1] -split ','
                $dx = [int]$xy[0]; $dy = [int]$xy[1]; $steps = [Math]::Max(1, [int]([Math]::Max([Math]::Abs($dx), [Math]::Abs($dy)) / 10))
                Send-Mouse 0x0002; Start-Sleep -Milliseconds 100
                for ($k = 0; $k -lt $steps; $k++) { Send-Mouse 0x0001 ([int]($dx / $steps)) ([int]($dy / $steps)); Start-Sleep -Milliseconds 15 }
                Start-Sleep -Milliseconds 100
                Send-Mouse 0x0004; Start-Sleep -Milliseconds 150
            }
            'mmove' {
                # mmove:dx,dy relative mouse movement in small steps (raw input deltas)
                $xy = $parts[1] -split ','
                $dx = [int]$xy[0]; $dy = [int]$xy[1]; $steps = [Math]::Max(1, [int]([Math]::Max([Math]::Abs($dx), [Math]::Abs($dy)) / 20))
                for ($k = 0; $k -lt $steps; $k++) { Send-Mouse 0x0001 ([int]($dx / $steps)) ([int]($dy / $steps)); Start-Sleep -Milliseconds 10 }
                Start-Sleep -Milliseconds 150
            }
            'mmid' {
                Send-Mouse 0x0020; Start-Sleep -Milliseconds 80
                Send-Mouse 0x0040
            }
            'wheel' {
                # wheel:N scrolls N notches (positive = up/away), one notch at a time
                $n = [int]$parts[1]; $d = if ($n -lt 0) { [uint32]4294967176 } else { [uint32]120 }  # -120 as an unsigned DWORD
                for ($k = 0; $k -lt [Math]::Abs($n); $k++) { Send-Mouse 0x0800 0 0 $d; Start-Sleep -Milliseconds 150 }
            }
            'mclick' {
                Send-Mouse 0x0002; Start-Sleep -Milliseconds 80
                Send-Mouse 0x0004; Start-Sleep -Milliseconds 150
            }
            'click' {
                # click:x,y in full-resolution screen pixels (screenshots are half size: double their coords): the
                # game's cursor there (the test cursor; the Windows cursor stays where the user has it), left click
                $xy = $parts[1] -split ','
                [void][Native]::Post((Get-GameWindow), 4, 0, 0, [int]$xy[0], [int]$xy[1])
                Start-Sleep -Milliseconds 80
                Send-Mouse 0x0002; Start-Sleep -Milliseconds 80
                Send-Mouse 0x0004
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
                if ($script:ownLock) {
                    & python -I (Join-Path $PSScriptRoot 'session\lock.py') release $script:ownLock | Out-Host
                    $script:ownLock = $null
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
