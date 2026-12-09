# Fails if code outside src/input.cpp (and src/testinput.cpp, its test-session layer) reads keys, the mouse or the pad, or sends input, straight through Windows.
# Those calls bypass the "game window active" gate: input from other apps would reach DS2Fix features, and keys
# DS2Fix sends would land in the other app. Use input::KeyDown / PhysicalKeyDown / Send / ReadPad instead.
param([string]$Root = (Split-Path -Parent $PSScriptRoot))

$apis = 'GetAsyncKeyState|GetKeyState|GetKeyboardState|SendInput|keybd_event|mouse_event|' +
        'XInputGetState|XInputGetStateEx|GetCursorPos|GetDeviceState|GetDeviceData|GetRawInputData|GetRawInputBuffer'
$pattern = "\b($apis)\s*\(|`"($apis)`""
$allowed = @('input.cpp', 'testinput.cpp')  # testinput.cpp: the test session's input layer (testinput.h)

$hits = Get-ChildItem -Path (Join-Path $Root 'src') -Recurse -Include *.cpp, *.h |
    Where-Object { $allowed -notcontains $_.Name } |
    Select-String -Pattern $pattern -CaseSensitive |
    Where-Object { $_.Line.TrimStart() -notmatch '^//' }

if ($hits) {
    foreach ($h in $hits) {
        $rel = $h.Path.Substring($Root.Length).TrimStart('\', '/')
        Write-Host ("  {0}:{1}: {2}" -f $rel, $h.LineNumber, $h.Line.Trim())
    }
    Write-Host 'FAILED: direct Windows input calls outside src/input.cpp. Use input::KeyDown, input::PhysicalKeyDown,'
    Write-Host '        input::Send or input::ReadPad, so nothing reacts to (or types into) other apps.'
    exit 1
}
Write-Host 'Input check: ok'
