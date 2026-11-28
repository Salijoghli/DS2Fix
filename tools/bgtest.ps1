<#
.SYNOPSIS
  Checks that Darksiders II keeps running while another window is active, and that it gets no input meanwhile.

.DESCRIPTION
  Creates the DS2Fix_bgtest flag file, starts the game with tools\play.ps1 (launch; Menu: ready; ingame) and drives
  it. The DLL (src/bgtest.cpp) logs a "BgTest:" sample four times a second: window active, pause count, world updates
  and simulated time (the game's own "world updates this frame" flag and frame dt), frames, presents, device resets,
  the player's position. The script switches windows and sends input, and judges the samples:

    1. foreground   the world runs; holding W moves Death (shows the position probe sees input)
    2. background   W is held when a helper window takes the focus and released there (no key may stay held);
                    then W, Space, mouse moves and a click are sent while the helper is active. The world must keep
                    running (simulated time ~ wall time, pause count unchanged), Death must not move, the game must
                    keep presenting with no device reset, the cursor must not be moved back or confined, and the
                    game's sound must keep playing (peak meter of its audio session, Windows Core Audio)
    3. back         the world runs; S moves Death (back towards the start spot)
    4. pause menu   Escape: paused (world stops); another window active meanwhile: still paused; back, Escape:
                    the world runs again
    5. minimized    the world keeps running (the game sleeps 50 ms per frame while minimized); restored: no reset

  Nothing is ever saved: Death only walks a few steps, and the game is closed from the window (no save on quit).
  The save file is only read (its SHA-256 before and after is reported).

  -Install copies build\dinput8.dll into the game folder first. The game's dinput8.dll, DS2Fix.ini and DS2Fix.log
  are copied aside before anything else and put back at the end, checked against their SHA-256. The run's
  DS2Fix.log is kept as build\bgtest\DS2Fix_bgtest.log, the report as build\bgtest\report.txt.

  -Baseline lets the game suspend itself on focus loss as it did before the fix (flag file content "baseline"), to
  show what the test measures without it. Expected result then: the world stops in the background.

  -Attach runs the checks as one section of a longer session: the game is already running in gameplay with the probe
  on (DS2Fix_bgtest flag file at launch), and the caller backs up, installs, closes and restores. Nothing is launched,
  closed, copied or restored, and the report goes to buildgtesteport.txt as usual.

  Exit codes: 0 = PASS, 1 = FAIL, 3 = the game was already running (nothing done; not with -Attach).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\bgtest.ps1 -Install
#>
param(
    [string]$GameDir = 'D:\steam\steamapps\common\Darksiders II Deathinitive Edition',
    [string]$SaveDir = 'D:\steam\userdata\223282310\388410\remote',
    [switch]$Install,
    [switch]$Baseline,
    [switch]$Attach
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$play = Join-Path $PSScriptRoot 'play.ps1'
$outDir = Join-Path $root 'build\bgtest'
New-Item -ItemType Directory -Force $outDir | Out-Null
$log = Join-Path $GameDir 'DS2Fix.log'
$flag = Join-Path $GameDir 'DS2Fix_bgtest'
$keep = @((Join-Path $GameDir 'dinput8.dll'), (Join-Path $GameDir 'DS2Fix.ini'), $log)

Add-Type -AssemblyName System.Windows.Forms
Add-Type @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
public static class BgNative {
    [StructLayout(LayoutKind.Sequential)] public struct KEYBDINPUT { public ushort wVk; public ushort wScan; public uint dwFlags; public uint time; public IntPtr dwExtraInfo; }
    [StructLayout(LayoutKind.Explicit, Size = 40)] public struct INPUT { [FieldOffset(0)] public uint type; [FieldOffset(8)] public KEYBDINPUT ki; }
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
    [DllImport("user32.dll")] public static extern uint SendInput(uint n, INPUT[] inputs, int size);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr h);
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, IntPtr extra);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, IntPtr extra);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern bool GetCursorPos(out POINT p);
    [DllImport("user32.dll")] public static extern bool GetClipCursor(out RECT r);
    [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
    public static void Key(ushort scan, bool up) {
        var i = new INPUT[1];
        i[0].type = 1;
        i[0].ki.wScan = scan;
        i[0].ki.dwFlags = 8u | (up ? 2u : 0u);  // KEYEVENTF_SCANCODE | KEYUP
        SendInput(1, i, Marshal.SizeOf(typeof(INPUT)));
    }
    public static void Foreground(IntPtr h) {
        if (GetForegroundWindow() == h) return;
        keybd_event(0x12, 0, 0, IntPtr.Zero); keybd_event(0x12, 0, 2, IntPtr.Zero);  // Alt tap: allowed to set the foreground
        SetForegroundWindow(h);
    }
}

// Peak meter of a process's audio sessions (Windows Core Audio).
[ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IMMDeviceEnumerator {
    int NotImpl1();
    [PreserveSig] int GetDefaultAudioEndpoint(int dataFlow, int role, out IMMDevice device);
}
[ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IMMDevice {
    [PreserveSig] int Activate(ref Guid iid, int clsCtx, IntPtr p, [MarshalAs(UnmanagedType.IUnknown)] out object o);
}
[ComImport, Guid("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IAudioSessionManager2 {
    int NotImpl1(); int NotImpl2();
    [PreserveSig] int GetSessionEnumerator(out IAudioSessionEnumerator e);
}
[ComImport, Guid("E2F5BB11-0570-40CA-ACDD-3AA01277DEE8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IAudioSessionEnumerator {
    [PreserveSig] int GetCount(out int n);
    [PreserveSig] int GetSession(int i, out IAudioSessionControl2 s);
}
[ComImport, Guid("bfb7ff88-7239-4fc9-8fa2-07c950be9c6d"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IAudioSessionControl2 {
    int N1(); int N2(); int N3(); int N4(); int N5(); int N6(); int N7(); int N8(); int N9();
    int N10(); int N11();
    [PreserveSig] int GetProcessId(out uint pid);
}
[ComImport, Guid("C02216F6-8C67-4B5B-9D00-D008E73E0064"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IAudioMeterInformation {
    [PreserveSig] int GetPeakValue(out float peak);
}
[ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class MMDeviceEnumerator { }
public static class BgAudio {
    // Highest peak over the process's sessions on the default output device, -1 if it has none.
    public static float Peak(uint pid) {
        var en = (IMMDeviceEnumerator)new MMDeviceEnumerator();
        IMMDevice dev;
        if (en.GetDefaultAudioEndpoint(0, 1, out dev) != 0) return -1;
        Guid iid = typeof(IAudioSessionManager2).GUID;
        object o;
        if (dev.Activate(ref iid, 23, IntPtr.Zero, out o) != 0) return -1;
        IAudioSessionEnumerator se;
        if (((IAudioSessionManager2)o).GetSessionEnumerator(out se) != 0) return -1;
        int n; se.GetCount(out n);
        float best = -1;
        for (int i = 0; i < n; i++) {
            IAudioSessionControl2 s; if (se.GetSession(i, out s) != 0) continue;
            uint p; if (s.GetProcessId(out p) != 0 || p != pid) continue;
            float v; if (((IAudioMeterInformation)s).GetPeakValue(out v) == 0 && v > best) best = v;
        }
        return best;
    }
}
'@

$scan = @{ W = 0x11; S = 0x1F; Space = 0x39; Escape = 0x01 }
function Get-Game { Get-Process Darksiders2 -ErrorAction SilentlyContinue | Select-Object -First 1 }
function Get-Hash($p) { if (Test-Path $p) { (Get-FileHash $p -Algorithm SHA256).Hash } else { 'missing' } }
function Read-Log {
    if (-not (Test-Path $log)) { return '' }
    $fs = [System.IO.File]::Open($log, 'Open', 'Read', 'ReadWrite')
    try { (New-Object System.IO.StreamReader($fs)).ReadToEnd() } finally { $fs.Close() }
}
function Key-Down($k) { [BgNative]::Key([uint16]$scan[$k], $false) }
function Key-Up($k) { [BgNative]::Key([uint16]$scan[$k], $true) }
function Tap($k) { Key-Down $k; Start-Sleep -Milliseconds 80; Key-Up $k; Start-Sleep -Milliseconds 150 }

# Latest probe sample (waits for one newer than the call).
function Get-Sample {
    $before = (Read-Log).Length
    $deadline = (Get-Date).AddSeconds(5)
    do {
        Start-Sleep -Milliseconds 300
        $t = Read-Log
        $lines = @($t.Substring([Math]::Min($before, $t.Length)) -split "`n" | Where-Object { $_ -match 'BgTest: t=' })
    } while (-not $lines.Count -and (Get-Date) -lt $deadline)
    if (-not $lines.Count) { throw 'no BgTest sample in DS2Fix.log' }
    $l = $lines[-1]
    $s = @{}
    foreach ($m in [regex]::Matches($l, '(\w+)=(\S+)')) { $s[$m.Groups[1].Value] = $m.Groups[2].Value }
    foreach ($k in 't', 'sim') { $s[$k] = [double]$s[$k] }
    foreach ($k in 'active', 'pause', 'world', 'frames', 'presents', 'resets', 'suspends') { $s[$k] = [long]$s[$k] }
    $s.havePos = -not $s.pos.StartsWith('none')
    $p = $s.pos -replace '^none:', '' -split ','
    $s.x = [double]$p[0]; $s.y = [double]$p[1]; $s.z = [double]$p[2]
    $s.line = $l.Trim()
    return $s
}
function Moved($a, $b) { [Math]::Sqrt([Math]::Pow($b.x - $a.x, 2) + [Math]::Pow($b.y - $a.y, 2) + [Math]::Pow($b.z - $a.z, 2)) }

# Audio peak of the game while sleeping $sec seconds: max and share of samples above silence.
function Watch-Audio([double]$sec) {
    $pid_ = (Get-Game).Id
    $vals = @()
    $end = (Get-Date).AddSeconds($sec)
    while ((Get-Date) -lt $end) {
        try { $vals += [BgAudio]::Peak([uint32]$pid_) } catch { $vals += -2 }
        Start-Sleep -Milliseconds 100
    }
    $ok = @($vals | Where-Object { $_ -ge 0 })
    if (-not $ok.Count) { return @{ max = -1; loud = 0; n = $vals.Count } }
    return @{ max = ($ok | Measure-Object -Maximum).Maximum; loud = @($ok | Where-Object { $_ -gt 0.001 }).Count / $ok.Count; n = $ok.Count }
}

$results = New-Object System.Collections.Generic.List[string]
$script:failed = $false
function Check([string]$name, [bool]$ok, [string]$detail) {
    $results.Add(('{0,-5} {1}: {2}' -f $(if ($ok) { 'PASS' } else { 'FAIL' }), $name, $detail))
    if (-not $ok) { $script:failed = $true }
}
function Note([string]$text) { $results.Add("NOTE  $text") }
# World progress between two samples: simulated seconds per wall second.
function Rate($a, $b) { $wall = $b.t - $a.t; if ($wall -le 0) { 0 } else { ($b.sim - $a.sim) / $wall } }
function Span($a, $b, $what) { '{0}: {1:N1} s wall, {2:N2} s simulated ({3:P0}), {4} world frames, {5} frames, {6} presents, pause {7}->{8}' -f $what, ($b.t - $a.t), ($b.sim - $a.sim), (Rate $a $b), ($b.world - $a.world), ($b.frames - $a.frames), ($b.presents - $a.presents), $a.pause, $b.pause }

if ($Attach) {
    if (-not (Get-Game)) { Write-Host 'The game is not running (-Attach needs a running session).'; exit 1 }
    $Install = $false
    $keep = @()
} elseif (Get-Game) { Write-Host 'The game is running; close it first.'; exit 3 }

# Back up what the run changes, with checksums.
$backups = @{}
foreach ($f in $keep) {
    if (Test-Path $f) { Copy-Item $f "$f.bgtest-backup" -Force; $backups[$f] = Get-Hash $f }
}
$save = Join-Path $SaveDir 'dssave0.dsav'
$saveHash = Get-Hash $save
$helper = $null
$exit = 1
try {
    if ($Install) {
        $build = Join-Path $root 'build\dinput8.dll'
        if (-not (Test-Path $build)) { throw "no build at $build (run build.bat)" }
        Copy-Item $build (Join-Path $GameDir 'dinput8.dll') -Force
        Write-Host "installed $build"
    }
    if (-not $Attach) {
        Set-Content -Path $flag -Value $(if ($Baseline) { 'baseline' } else { 'fix' }) -NoNewline -Encoding ascii
        & powershell -NoProfile -ExecutionPolicy Bypass -File $play -RequireFresh -Steps 'launch;waitlog:Menu: ready;ingame' | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "getting into the game did not work (play.ps1 exit $LASTEXITCODE)" }
    }
    $game = Get-Game
    $gh = $game.MainWindowHandle
    if (-not ((Read-Log) -match 'BgTest: probe on')) { throw 'the probe is not running (no "BgTest: probe on" in DS2Fix.log)' }
    [BgNative]::Foreground($gh); Start-Sleep -Seconds 3

    # Helper window in its own process (another app).
    $helperScript = Join-Path $outDir 'helper.ps1'
    Set-Content -Path $helperScript -Encoding ascii -Value @'
Add-Type -AssemblyName System.Windows.Forms
$f = New-Object System.Windows.Forms.Form
$f.Text = 'DS2Fix bgtest helper'; $f.Width = 420; $f.Height = 220; $f.StartPosition = 'Manual'; $f.Left = 60; $f.Top = 60
$t = New-Object System.Windows.Forms.TextBox; $t.Multiline = $true; $t.Dock = 'Fill'; $f.Controls.Add($t)
[void]$f.ShowDialog()
'@
    $helper = Start-Process powershell -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $helperScript -PassThru
    $deadline = (Get-Date).AddSeconds(20)
    while ((Get-Date) -lt $deadline) { $helper.Refresh(); if ($helper.MainWindowHandle -ne [IntPtr]::Zero) { break }; Start-Sleep -Milliseconds 200 }
    $hh = $helper.MainWindowHandle
    if ($hh -eq [IntPtr]::Zero) { throw 'helper window did not open' }
    [BgNative]::Foreground($gh); Start-Sleep -Seconds 2

    # 1. Foreground.
    $f0 = Get-Sample
    if (-not $f0.havePos) { Note "player position not readable: $($f0.line)" }
    $fa = Watch-Audio 4
    $f1 = Get-Sample
    Check 'foreground: world runs' ((Rate $f0 $f1) -gt 0.8 -and $f1.active -eq 1) (Span $f0 $f1 'foreground')
    Key-Down 'W'; Start-Sleep -Milliseconds 1500; Key-Up 'W'; Start-Sleep -Milliseconds 1500
    $f2 = Get-Sample
    $walk = Moved $f1 $f2
    Check 'foreground: W moves Death' ($walk -gt 50) ('moved {0:N1} units in 1.5 s of W' -f $walk)
    Note ('foreground sound: peak max {0:N3}, {1:P0} of {2} samples above silence' -f $fa.max, $fa.loud, $fa.n)

    # 2. Background: W held when the helper takes the focus, released there.
    Key-Down 'W'; Start-Sleep -Milliseconds 800
    [BgNative]::Foreground($hh); Start-Sleep -Milliseconds 400
    Key-Up 'W'
    $fgOk = [BgNative]::GetForegroundWindow() -eq $hh
    Start-Sleep -Milliseconds 1500   # Death stops (the game cleared its held keys)
    $b0 = Get-Sample
    Check 'background: helper window active' ($fgOk -and $b0.active -eq 0) "foreground is helper: $fgOk, probe active=$($b0.active)"
    # Input sent while the helper is active.
    Key-Down 'W'; Start-Sleep -Milliseconds 1500; Key-Up 'W'
    Tap 'Space'; Start-Sleep -Milliseconds 300; Tap 'Space'
    for ($k = 0; $k -lt 30; $k++) { [BgNative]::mouse_event(1, 20, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 10 }
    [BgNative]::SetCursorPos(200, 150) | Out-Null
    [BgNative]::mouse_event(2, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 80; [BgNative]::mouse_event(4, 0, 0, 0, [IntPtr]::Zero)
    # Cursor: put it somewhere over the game and see that nothing moves it back or confines it.
    [BgNative]::SetCursorPos(1500, 700) | Out-Null
    $ba = Watch-Audio 4
    $pt = New-Object BgNative+POINT; [BgNative]::GetCursorPos([ref]$pt) | Out-Null
    $clip = New-Object BgNative+RECT; [BgNative]::GetClipCursor([ref]$clip) | Out-Null
    $vw = [BgNative]::GetSystemMetrics(78); $vh = [BgNative]::GetSystemMetrics(79)
    $b1 = Get-Sample
    $bgMove = Moved $b0 $b1
    $rate = Rate $b0 $b1
    if ($Baseline) {
        Check 'baseline: world stops in the background' ($rate -lt 0.2) (Span $b0 $b1 'background')
    } else {
        Check 'background: world keeps running' ($rate -gt 0.8 -and $b1.pause -eq $f2.pause) (Span $b0 $b1 'background')
    }
    Check 'background: no input reaches the game' ($bgMove -lt 1 -and ($b1.active -eq 0)) ('Death moved {0:N2} units while W, Space x2, mouse moves and a click were sent (foreground W: {1:N1})' -f $bgMove, $walk)
    $stuck = Moved $f2 $b0
    Note ('W held across the switch, released in the background: Death moved {0:N1} units in the 0.8 s + switch, then {1:N2} more' -f $stuck, $bgMove)
    Check 'background: game keeps presenting, no device reset' (($b1.presents - $b0.presents) -gt 20 -and $b1.resets -eq $f0.resets) ("presents +$($b1.presents - $b0.presents), resets $($f0.resets)->$($b1.resets)")
    Check 'background: cursor free' ($pt.X -eq 1500 -and $pt.Y -eq 700 -and $clip.Left -le 0 -and $clip.Top -le 0 -and ($clip.Right - $clip.Left) -ge $vw -and ($clip.Bottom - $clip.Top) -ge $vh) ("cursor at $($pt.X),$($pt.Y) (put at 1500,700), clip $($clip.Left),$($clip.Top)-$($clip.Right),$($clip.Bottom), virtual screen ${vw}x${vh}")
    $soundOk = $fa.max -le 0.001 -or ($ba.max -gt 0.001 -and $ba.loud -gt 0.3)
    $soundText = 'background peak max {0:N3}, {1:P0} of {2} samples above silence (foreground {3:N3}, {4:P0})' -f $ba.max, $ba.loud, $ba.n, $fa.max, $fa.loud
    if ($Baseline) { Note "baseline sound: $soundText" } else { Check 'background: sound keeps playing' $soundOk $soundText }
    Note "skipped suspends so far: $($b1.suspends)"

    # 3. Back.
    [BgNative]::Foreground($gh); Start-Sleep -Milliseconds 1500
    $r0 = Get-Sample
    Start-Sleep -Seconds 3
    $r1 = Get-Sample
    Check 'back: world runs, window active' ((Rate $r0 $r1) -gt 0.8 -and $r1.active -eq 1 -and $r1.pause -eq 0) (Span $r0 $r1 'back')
    # S walks back towards the start spot.
    Key-Down 'S'; Start-Sleep -Milliseconds 1500; Key-Up 'S'; Start-Sleep -Milliseconds 1500
    $r2 = Get-Sample
    Check 'back: input works again (S moves Death)' ((Moved $r1 $r2) -gt 50) ('moved {0:N1} units' -f (Moved $r1 $r2))

    # 4. Pause menu.
    Tap 'Escape'; Start-Sleep -Seconds 2
    $p0 = Get-Sample; Start-Sleep -Seconds 2; $p1 = Get-Sample
    Check 'pause menu: paused' ($p1.pause -gt 0 -and ($p1.world - $p0.world) -eq 0) (Span $p0 $p1 'pause menu')
    [BgNative]::Foreground($hh); Start-Sleep -Seconds 1
    $p2 = Get-Sample; Start-Sleep -Seconds 3; $p3 = Get-Sample
    Check 'pause menu + background: still paused' ($p3.pause -gt 0 -and ($p3.world - $p2.world) -eq 0 -and $p3.active -eq 0) (Span $p2 $p3 'pause menu, background')
    [BgNative]::Foreground($gh); Start-Sleep -Milliseconds 1500
    Tap 'Escape'; Start-Sleep -Seconds 2
    $p4 = Get-Sample; Start-Sleep -Seconds 2; $p5 = Get-Sample
    Check 'pause menu closed: world runs' ((Rate $p4 $p5) -gt 0.8 -and $p5.pause -eq 0) (Span $p4 $p5 'after the pause menu')

    # 5. Minimized.
    # Judged from the last sample before minimizing to the first one after restoring: while minimized the game may
    # not tick often enough for a sample (Get-Sample gives up after 5 s).
    $m0 = Get-Sample
    [BgNative]::ShowWindow($gh, 6) | Out-Null; Start-Sleep -Milliseconds 500
    $iconic = [BgNative]::IsIconic($gh)
    $mWall = Get-Date; Start-Sleep -Seconds 5
    [BgNative]::ShowWindow($gh, 9) | Out-Null; [BgNative]::Foreground($gh)
    $m1 = Get-Sample
    $mSpan = (Span $m0 $m1 'before minimizing to after restoring') + (', minimized for {0:N1} s' -f ((Get-Date) - $mWall).TotalSeconds)
    if ($Baseline) { Note $mSpan }
    else { Check 'minimized: world keeps running' ((Rate $m0 $m1) -gt 0.8 -and $iconic) $mSpan }
    Start-Sleep -Seconds 2
    $m2 = Get-Sample; Start-Sleep -Seconds 3; $m3 = Get-Sample
    Check 'restored: world runs, presenting, no device reset' ((Rate $m2 $m3) -gt 0.8 -and ($m3.presents - $m2.presents) -gt 20 -and $m3.resets -eq $f0.resets -and $m3.active -eq 1) ((Span $m2 $m3 'restored') + ", resets $($f0.resets)->$($m3.resets)")

    $text = Read-Log
    $runText = $text.Substring([Math]::Max(0, $text.IndexOf('BgTest: probe on')))
    $focusLines = @($runText -split "`n" | Where-Object { $_ -match 'Background: ' } | ForEach-Object { $_.Trim() })
    $problems = @($runText -split "`n" | Where-Object { $_ -cmatch 'CRASH:|Exception \(first chance\)' })
    Check 'log: one line per focus change' ($focusLines.Count -ge 4) ("$($focusLines.Count) lines, first: $($focusLines | Select-Object -First 2)")
    Check 'log: no crash or exception' ($problems.Count -eq 0) ("$($problems.Count) lines")
    $exit = if ($script:failed) { 1 } else { 0 }
} catch {
    Check 'run' $false $_.Exception.Message
    $exit = 1
} finally {
    if ($helper -and -not $helper.HasExited) { Stop-Process -Id $helper.Id -Force -ErrorAction SilentlyContinue }
    foreach ($k in 'W', 'S', 'Space', 'Escape') { try { Key-Up $k } catch { } }
    if ((Get-Game) -and -not $Attach) { & powershell -NoProfile -ExecutionPolicy Bypass -File $play -Steps 'close' | Out-Null }
    if ((Test-Path $flag -PathType Leaf) -and -not $Attach) { Remove-Item $flag -Force }
    if (Test-Path $log) { Copy-Item $log (Join-Path $outDir 'DS2Fix_bgtest.log') -Force }
    foreach ($f in $keep) {
        $b = "$f.bgtest-backup"
        if (Test-Path $b) {
            Copy-Item $b $f -Force
            $h = Get-Hash $f
            if ($h -eq $backups[$f]) { Remove-Item $b; $results.Add("RESTORED $f (SHA-256 $h)") }
            else { $results.Add("RESTORE MISMATCH $f (kept $b)"); $exit = 1 }
        }
    }
    $saveAfter = Get-Hash $save
    if (-not $Attach) {
        $results.Add("SAVE $(if ($saveAfter -eq $saveHash) { 'unchanged' } else { 'CHANGED' }): $save (SHA-256 $saveAfter)")
        if ($saveAfter -ne $saveHash) { $exit = 1 }
    }
    $results.Add($(if ($exit -eq 0) { 'BGTEST PASSED' } else { 'BGTEST FAILED' }))
    $results | Set-Content (Join-Path $outDir 'report.txt')
    $results | ForEach-Object { Write-Host $_ }
}
exit $exit
