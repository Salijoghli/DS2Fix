<#
.SYNOPSIS
  Checks the native Mod Settings page (the game's Options screen filled with DS2Fix's settings) from the pause menu
  and, optionally, from the title menu.

.DESCRIPTION
  Uses the pause menu test mode of src/menu/native.cpp: the flag file DS2Fix_pausetest must exist when the game starts
  (DS2Fix.log then has "Native menu TEST MODE"). With the content "modsettings" the pause menu opens with Mod Settings
  highlighted, the title menu's Mod Settings row is highlighted once, and the page itself (src/menu/modpage.cpp)
  shows each of its tabs in turn ("ModMenuTest: tab k/N ..." lines: rows on screen, columns, whether it scrolls, the
  tooltips, and "layout ok" when every row and heading read back from the movie is where the layout put it, on
  screen, inside the list area, on the grid (one slot each, the same Y lines in every column), not over each other,
  every row of a column with the same left and right edge, each heading at that edge right above a row, the pane shows
  nothing else, and the tooltip of the first, a middle and the last row is on screen, right on its row (its top on
  the row's top, its left edge 12 px in, moved up / in only to stay on screen) and draws letters (not boxes), the tab
  icon's tooltip above the icon; then "ModMenuTest: SHOT tab<k>", the screenshot; a tab that scrolls is then
  scrolled to its end and checked again: "... scrolled to the end ...", SHOT tab<k>_end), checks that every setting has a row ("ModMenuTest: N of N settings have a row", plus where the HUD
  layout preset row is) and then focuses the Skip intro logo videos row (General tab; the setting is only read at startup, so
  toggling it changes nothing in the session) and logs "ModMenuTest: READY to toggle" with the rows the arrow keys
  lead to from there.

  Pause section (needs the game in gameplay):
    1. Escape: the pause menu shows Mod Settings (screenshot modmenu_<Label>_pause).
    2. Space: the game's Options screen opens as the page ("Mod Settings: page built from the Options screen").
    3. A screenshot of every tab (modmenu_<Label>_tab<k>, and _tab<k>_end for a tab scrolled to its end) at its SHOT line.
    4. Space toggles the Skip intro logo videos checkbox: the log line "Mod Settings: 'Skip intro logo videos' = ..."
       must come and DS2Fix.ini [IntroVideos] Skip must have changed (screenshot modmenu_<Label>_toggled); Space again: it must be back, and
       DS2Fix.ini must hold the old value again and be byte-for-byte what it was before (SHA-256; DS2Fix keeps the
       file's "Key = value" formatting).
    5. Keys: Down then Up must move the focus to the next row and back to that row, and Right (or Left) to the row
       of the next (previous) column and back (DS2Fix moves the focus itself; in test mode each move logs
       "Mod Settings: <key> from '<row>' (column a) to '<row>' (column b)").
    6. Escape: "Mod Settings: page closed". The page goes back to the pause menu (seen in game, session 4), so the
       script waits for the pause menu to come back and presses Escape once more to resume the game; the section ends
       in gameplay, as it started.
  Title section (-Title, or a full run): needs the game at the title screen / title menu. Space is tapped until the
  title menu reports its Mod Settings row (highlighted by the test mode), then Space opens the page (screenshots of
  the menu and of the first tab), the tab tour runs to READY, Escape closes it and the title menu must come back with
  the row again. It ends at the title menu (Continue highlighted).

  Modes:
    -Attach           one section of a shared session: the game is in gameplay; runs the pause section only.
    -Attach -Title    the shared session is at the title menu (before 'ingame'); runs the title section only.
    -Attach -Vanilla  the same round trip through the game's own Options screen (flag "raw": the pause menu as the
                      game makes it, no DS2Fix rows): Escape, the Options row, Escape (Back), then Escape until the
                      game is back in gameplay and once more: does the pause menu open? Tells whether a pause menu
                      that doesn't open after the round trip is the game's own behaviour.
    (neither)         full run: backs up dinput8.dll, DS2Fix.ini and DS2Fix.log (SHA-256 checked on restore),
                      installs build\dinput8.dll with -Install, launches the game, runs the title section, gets in
                      game (play.ps1 ingame), runs the pause section, closes the game and restores the files.
  With -Attach the script writes "modsettings" into the flag file for its section and puts the old content back.

  Report: build\modmenutest\report.txt; screenshots in build\shots.
  Exit codes: 0 PASS, 1 FAIL, 3 the game was already running (full run only).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\modmenutest.ps1 -Install
  powershell -ExecutionPolicy Bypass -File tools\modmenutest.ps1 -Attach
  powershell -ExecutionPolicy Bypass -File tools\modmenutest.ps1 -Attach -Title
#>
param(
    [string]$GameDir = 'D:\steam\steamapps\common\Darksiders II Deathinitive Edition',
    [string]$Label = 'run',
    [switch]$Install,
    [switch]$Attach,
    [switch]$Title,
    [switch]$Vanilla
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$play = Join-Path $PSScriptRoot 'play.ps1'
$outDir = Join-Path $root 'build\modmenutest'
New-Item -ItemType Directory -Force $outDir | Out-Null
$log = Join-Path $GameDir 'DS2Fix.log'
$ini = Join-Path $GameDir 'DS2Fix.ini'
$flag = Join-Path $GameDir 'DS2Fix_pausetest'
$keep = @((Join-Path $GameDir 'dinput8.dll'), $ini, $log)

function Get-Game { Get-Process Darksiders2 -ErrorAction SilentlyContinue | Select-Object -First 1 }
function Get-Hash($p) { if (Test-Path $p) { (Get-FileHash $p -Algorithm SHA256).Hash } else { 'missing' } }
function Read-Log {
    if (-not (Test-Path $log)) { return '' }
    $fs = [System.IO.File]::Open($log, 'Open', 'Read', 'ReadWrite')
    try { (New-Object System.IO.StreamReader($fs)).ReadToEnd() } finally { $fs.Close() }
}
function Invoke-Play([string]$steps) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File $play -Steps $steps | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "play.ps1 '$steps' failed ($LASTEXITCODE)" }
}
function Shot([string]$name) { Invoke-Play "shot:modmenu_${Label}_$name" }
# [IntroVideos] Skip as written in DS2Fix.ini ('' if missing).
function Get-ToggleIni {
    $section = ''
    foreach ($line in (Get-Content $ini -ErrorAction SilentlyContinue)) {
        $t = ($line -replace ';.*$', '').Trim()
        if ($t -match '^\[(.+)\]$') { $section = $Matches[1]; continue }
        if ($section -eq 'IntroVideos' -and $t -match '^Skip\s*=\s*(.*)$') { return $Matches[1].Trim() }
    }
    return ''
}

$results = New-Object System.Collections.Generic.List[string]
$script:failed = $false
function Check([string]$name, [bool]$ok, [string]$detail = '') {
    $results.Add(('{0}  {1}{2}' -f $(if ($ok) { 'PASS' } else { 'FAIL' }), $name, $(if ($detail) { ": $detail" } else { '' })))
    if (-not $ok) { $script:failed = $true }
}
function Note([string]$text) { $results.Add("NOTE  $text") }

$script:mark = 0
function Set-Mark { $script:mark = (Read-Log).Length }
function New-Lines { $t = Read-Log; if ($script:mark -le $t.Length) { $t.Substring($script:mark) } else { $t } }
function Wait-Line([string]$rx, [double]$sec) {
    $deadline = (Get-Date).AddSeconds($sec)
    while ((Get-Date) -lt $deadline) {
        $m = [regex]::Match((New-Lines), $rx)
        if ($m.Success) { return $m }
        Start-Sleep -Milliseconds 250
    }
    return $null
}
function First-Line([string]$rx) {
    $l = (New-Lines) -split "`r?`n" | Where-Object { $_ -match $rx } | Select-Object -First 1
    if ($l) { $l.Trim() } else { '' }
}

# The page's tab tour: a screenshot of each tab, then the READY line. Returns the READY match (or $null).
function Watch-Tour([string]$prefix, [switch]$AllShots) {
    $m = Wait-Line 'ModMenuTest: tab 1/(\d+)' 15
    Check "$prefix tab tour started" ([bool]$m) $(if ($m) { $m.Value } else { 'no "ModMenuTest: tab 1/N" line within 15 s' })
    if (-not $m) { return $null }
    $count = [int]$m.Groups[1].Value
    for ($k = 1; $k -le $count; $k++) {
        $t = Wait-Line "ModMenuTest: tab $k/$count '([^']+)' shown: (\d+) rows, (\d+) on screen, (\d+) focusable, current tab (\d+), (\d+) column\(s\), scrolls (yes|no), tooltips (yes|no), layout ([^\r\n]*)" 10
        if (-not $t) { Check "$prefix tab $k shown" $false 'no line within 10 s'; continue }
        Check "$prefix tab $k '$($t.Groups[1].Value)'" (([int]$t.Groups[2].Value -gt 0) -and ([int]$t.Groups[3].Value -gt 0) -and ([int]$t.Groups[5].Value -eq $k)) $t.Value
        Check "$prefix tab $k layout" ($t.Groups[9].Value -eq 'ok') $t.Groups[9].Value
        # A tab that doesn't scroll shows all its rows.
        if ($t.Groups[7].Value -eq 'no') { Check "$prefix tab $k all rows on screen" ($t.Groups[2].Value -eq $t.Groups[3].Value) "$($t.Groups[3].Value) of $($t.Groups[2].Value)" }
        # The page holds the tab for the screenshot after its SHOT line.
        $s = Wait-Line "ModMenuTest: SHOT tab$k\r?\n" 5
        if ($AllShots -or $k -eq 1) { if ($s) { Shot "${prefix}_tab$k" } else { Check "$prefix tab $k SHOT line" $false 'no line within 5 s' } }
        # A tab that scrolls is then scrolled to its end (last row focused) and checked again.
        if ($t.Groups[7].Value -eq 'yes') {
            $e = Wait-Line "ModMenuTest: tab $k/$count '[^']+' scrolled to the end: ([^\r\n]*), layout ([^\r\n]*)" 8
            Check "$prefix tab $k scrolled to the end" ([bool]$e -and $e.Groups[2].Value -eq 'ok') $(if ($e) { $e.Value } else { 'no line within 8 s' })
            $s = Wait-Line "ModMenuTest: SHOT tab${k}_end" 5
            if ($AllShots -and $s) { Shot "${prefix}_tab${k}_end" }
        }
    }
    $all = Wait-Line 'ModMenuTest: (\d+) of (\d+) settings have a row([^\r\n]*)' 10
    Check "$prefix every setting has a row" ([bool]$all -and $all.Groups[1].Value -eq $all.Groups[2].Value) $(if ($all) { $all.Value } else { 'no line within 10 s' })
    Note (First-Line "ModMenuTest: 'HUD layout preset' row")
    $r = Wait-Line "ModMenuTest: READY to toggle 'Skip intro logo videos' \(tab (\d+) '[^']+', focused (\w+), DS2Fix.ini \[IntroVideos\] Skip = ([^)]*)\) column (\d+) of (\d+), keys: left (none|'[^']*'), right (none|'[^']*'), up (none|'[^']*'), down (none|'[^']*')(?:; slider targets: ([a-z ]+))?" 10
    Check "$prefix toggle row ready" ([bool]$r -and $r.Groups[2].Value -eq 'yes') $(if ($r) { $r.Value } else { 'no READY line within 10 s' })
    return $r
}

function Invoke-PauseSection {
    Set-Mark
    Invoke-Play 'key:Escape'
    $m = Wait-Line "Native menu: added 'Mod Settings' to the pause menu \(row (\d+) of (\d+)\)" 8
    Check 'pause menu row' ([bool]$m) $(if ($m) { $m.Value } else { 'no line within 8 s' })
    Check 'pause menu row highlighted (test mode)' ([bool](Wait-Line 'Native menu TEST: Mod Settings row preselected' 2))
    Start-Sleep -Milliseconds 1500
    Shot 'pause'
    Invoke-Play 'key:Space'
    $b = Wait-Line "Mod Settings: page built from the Options screen \(pause menu; window '([^']*)'\): (\d+) tabs, (\d+) rows([^\r\n]*)" 12
    Check 'page built' ([bool]$b -and $b.Groups[4].Value -eq '') $(if ($b) { $b.Value } else { 'no "page built" line within 12 s' })
    if (-not $b) { return }
    Note (First-Line 'Mod Settings: tab icons')
    Note (First-Line 'Mod Settings: header ')
    $r = Watch-Tour 'pause' -AllShots
    $init = First-Line 'Mod Settings: \d+ of \d+ rows initialised'
    Check 'rows initialised' ([bool]$init) $init
    if ($r) {
        $iniHash = Get-Hash $ini
        $before = Get-ToggleIni
        Check 'ini value read' ($before -ne '') "[IntroVideos] Skip = $before (DS2Fix.log: $($r.Groups[3].Value))"
        Start-Sleep -Milliseconds 800
        Invoke-Play 'key:Space'
        $c1 = Wait-Line "Mod Settings: 'Skip intro logo videos' = (On|Off) \(DS2Fix.ini \[IntroVideos\] Skip = (\d)\)" 6
        Start-Sleep -Milliseconds 500
        $mid = Get-ToggleIni
        Check 'checkbox toggled' ([bool]$c1 -and $mid -ne $before) $(if ($c1) { "$($c1.Value); ini now $mid (was $before)" } else { "no log line; ini $mid (was $before)" })
        Shot 'toggled'
        Set-Mark
        Invoke-Play 'key:Space'
        $c2 = Wait-Line "Mod Settings: 'Skip intro logo videos' = (On|Off) \(DS2Fix.ini \[IntroVideos\] Skip = (\d)\)" 6
        Start-Sleep -Milliseconds 500
        $after = Get-ToggleIni
        Check 'checkbox toggled back (value)' ([bool]$c2 -and $after -eq $before) $(if ($c2) { "$($c2.Value); ini now $after" } else { "no log line; ini $after" })
        Check 'DS2Fix.ini restored byte for byte' ((Get-Hash $ini) -eq $iniHash)
        Test-Keys $r
    }
    Invoke-Play 'key:Escape'
    Check 'page closed with Escape' ([bool](Wait-Line 'Mod Settings: page closed' 6))
    # Back from the page lands in the pause menu: wait for it, then resume the game.
    $back = Wait-Line "Native menu: added 'Mod Settings' to the pause menu" 10
    Check 'back in the pause menu' ([bool]$back)
    Start-Sleep -Seconds 2
    Shot 'after'
    if ($back) { Invoke-Play 'key:Escape;wait:2' }
    Test-PauseAgain 'after the Mod Settings round trip'
}

# The arrow keys on the page (focus on Skip intro logo videos; $r: the READY line with the keys' targets). Down / Up are exact
# opposites (reading order); Right / Left go to the nearest row of the column beside, and back.
function Test-Keys($r) {
    Note "keys from Skip intro logo videos (column $($r.Groups[4].Value) of $($r.Groups[5].Value)): left $($r.Groups[6].Value), right $($r.Groups[7].Value), up $($r.Groups[8].Value), down $($r.Groups[9].Value)"
    $pairs = @(@('Down', 'Up', 9), @('Up', 'Down', 8))
    # Left / Right only toward a checkbox / button row: on a slider the key back would change its value (run 34:
    # 'Carry-over chance' 10 -> 9 %), not move the focus.
    $sliders = if ($r.Groups[10].Success) { $r.Groups[10].Value.Trim() -split ' ' } else { @('left', 'right') }
    if ($r.Groups[7].Value -ne 'none' -and $sliders -notcontains 'right') { $pairs += , @('Right', 'Left', 7) }
    elseif ($r.Groups[6].Value -ne 'none' -and $sliders -notcontains 'left') { $pairs += , @('Left', 'Right', 6) }
    else { Note 'Left / Right not pressed: no checkbox / button row beside Skip intro logo videos (sliders keep Left / Right)' }
    $done = $false
    foreach ($p in $pairs) {
        $go, $back, $g = $p
        $to = $r.Groups[$g].Value
        if ($done -or $to -eq 'none') { continue }
        if ($go -eq 'Up' -and $r.Groups[9].Value -ne 'none') { continue }  # Down / Up already checked
        Set-Mark
        Invoke-Play "key:$go;wait:0.5"
        $m1 = Wait-Line "Mod Settings: $go from 'Skip intro logo videos' \(column (\d+)\) to $([regex]::Escape($to)) \(column (\d+)\)(, NOT focused)?" 4
        Check "key $go moves the focus to $to" ([bool]$m1 -and -not $m1.Groups[3].Value) $(if ($m1) { $m1.Value } else { 'no move line within 4 s' })
        if (-not $m1) { $done = $true; continue }
        if ($go -eq 'Right' -or $go -eq 'Left') {
            Check "key $go goes to another column" ($m1.Groups[1].Value -ne $m1.Groups[2].Value) $m1.Value
            Start-Sleep -Milliseconds 800
            Shot "key$go"
        }
        Set-Mark
        Invoke-Play "key:$back;wait:0.5"
        $m2 = Wait-Line "Mod Settings: $back from $([regex]::Escape($to)) \(column \d+\) to '([^']*)' \(column \d+\)" 4
        $ok = [bool]$m2 -and $m2.Groups[1].Value -eq 'Skip intro logo videos'
        if ($go -eq 'Down' -or $go -eq 'Up') {
            Check "key $back moves the focus back to Skip intro logo videos" $ok $(if ($m2) { $m2.Value } else { 'no move line within 4 s' })
        } else {
            Check "key $back moves the focus back" ([bool]$m2) $(if ($m2) { $m2.Value } else { 'no move line within 4 s' })
        }
        if (-not $ok) { $done = $true }
    }
}

# After a round trip through an Options screen: once in gameplay, Escape must open the pause menu again (session 5: it
# didn't). Logs the windows on the way. Ends in gameplay.
function Test-PauseAgain([string]$what) {
    $g = Wait-Line 'GameState: menu window: ui_hud/hud' 6
    Start-Sleep -Seconds 2
    Note (First-Line 'Mod Settings: 3 s after closing')
    Set-Mark
    Invoke-Play 'key:Escape'
    $p = Wait-Line 'Native menu: dialog ''.UI\.Paused''' 6
    Check "Esc opens the pause menu again $what" ([bool]$p) $(if ($p) { $p.Value } else { 'no pause menu line within 6 s' })
    Note ("windows: " + (((New-Lines) -split "`r?`n" | Where-Object { $_ -match 'GameState: (menu|overlay) window|FrameLimiter:' } | ForEach-Object { $_.Trim() }) -join ' | '))
    if ($p) { Start-Sleep -Seconds 1.5; Invoke-Play 'key:Escape;wait:2' }
}

# The same round trip through the game's own Options screen (pause menu flag "raw").
function Invoke-VanillaSection {
    Set-Content -Path $flag -Value 'raw' -NoNewline -Encoding ascii
    Set-Mark
    Invoke-Play 'key:Escape'
    $d = Wait-Line 'Native menu: dialog ''.UI\.Paused'':([^\r\n]*)' 8
    if (-not $d) { Check 'vanilla pause menu' $false 'no pause menu line'; return }
    $rows = [regex]::Matches($d.Groups[1].Value, '\[([^\]]*)\]') | ForEach-Object { $_.Groups[1].Value }
    $idx = [array]::IndexOf(@($rows), '$UI.PauseMenu.Options')
    Check 'vanilla pause menu has Options' ($idx -ge 0) ($rows -join ', ')
    if ($idx -lt 0) { Invoke-Play 'key:Escape'; return }
    Start-Sleep -Seconds 1.5
    for ($i = 0; $i -lt $idx; $i++) { Invoke-Play 'key:Down;wait:0.4' }
    Invoke-Play 'key:Space'
    Check 'vanilla Options opened' ([bool](Wait-Line 'GameState: menu window: ui_inventory/charactermenu_optionsfrompausemenu' 8))
    Start-Sleep -Seconds 2
    Invoke-Play 'key:Escape'
    $back = Wait-Line 'Native menu: dialog ''.UI\.Paused''' 8
    Note $(if ($back) { 'vanilla Back from Options: the pause menu came back' } else { 'vanilla Back from Options: no pause menu (gameplay?)' })
    Start-Sleep -Seconds 1.5
    if ($back) { Invoke-Play 'key:Escape;wait:2' }
    Test-PauseAgain 'after the game''s own Options round trip'
}

function Invoke-TitleSection {
    Set-Mark
    $m = $null
    for ($i = 0; $i -lt 10 -and -not $m; $i++) {
        $m = Wait-Line "Native menu: added 'Mod Settings' to the title menu \(row (\d+) of (\d+)([^)]*)\)" 3
        if (-not $m) { Invoke-Play 'key:Space' }
    }
    Check 'title menu row' ([bool]$m) $(if ($m) { $m.Value } else { 'no line after 10 Space presses' })
    if (-not $m) { return }
    Check 'title menu row highlighted (test mode)' ([bool](Wait-Line "Native menu TEST: title menu row 'Mod Settings' preselected" 2))
    Start-Sleep -Seconds 2
    Shot 'title'
    Invoke-Play 'key:Space'
    $c = Wait-Line "Native menu: title menu 'Mod Settings' chosen" 6
    Check 'title menu row chosen' ([bool]$c)
    $b = Wait-Line "Mod Settings: page built from the Options screen \(title menu; window '([^']*)'\): (\d+) tabs, (\d+) rows([^\r\n]*)" 12
    Check 'page built from the title menu' ([bool]$b -and $b.Groups[4].Value -eq '') $(if ($b) { $b.Value } else { 'no line within 12 s' })
    if ($b) { [void](Watch-Tour 'title') }
    Set-Mark
    Invoke-Play 'key:Escape'
    Check 'title page closed with Escape' ([bool](Wait-Line 'Mod Settings: page closed' 6))
    $back = Wait-Line "Native menu: added 'Mod Settings' to the title menu" 15
    Check 'title menu back with the row' ([bool]$back)
    Start-Sleep -Seconds 2
    Shot 'title_back'
}

if ($Attach) {
    if (-not (Get-Game)) { Write-Host 'The game is not running (-Attach needs a running session).'; exit 1 }
    $Install = $false
    $keep = @()
} elseif (Get-Game) { Write-Host 'The game is running; close it first.'; exit 3 }

$backups = @{}
foreach ($f in $keep) {
    if (Test-Path $f) { Copy-Item $f "$f.modmenutest-backup" -Force; $backups[$f] = Get-Hash $f }
}
$oldFlag = $null
$hadFlag = Test-Path $flag -PathType Leaf
if ($hadFlag) { $oldFlag = Get-Content $flag -Raw -ErrorAction SilentlyContinue }
$exit = 1
try {
    if ($Install) {
        $build = Join-Path $root 'build\dinput8.dll'
        if (-not (Test-Path $build)) { throw "no build at $build (run build.bat)" }
        Copy-Item $build (Join-Path $GameDir 'dinput8.dll') -Force
        Write-Host "installed $build"
    }
    Set-Content -Path $flag -Value 'modsettings' -NoNewline -Encoding ascii
    if (-not $Attach) {
        & powershell -NoProfile -ExecutionPolicy Bypass -File $play -RequireFresh -Steps 'launch;waitlog:Menu: ready' | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "launching the game did not work (play.ps1 exit $LASTEXITCODE)" }
    }
    # The test mode line comes a few seconds after "Menu: ready" (run35: ~2.5 s): wait for it, don't race it.
    $deadline = (Get-Date).AddSeconds(20)
    while (-not ((Read-Log) -match 'Native menu TEST MODE') -and (Get-Date) -lt $deadline -and (Get-Game)) {
        Start-Sleep -Milliseconds 250
    }
    if (-not ((Read-Log) -match 'Native menu TEST MODE')) {
        throw 'pause menu test mode is off: no "Native menu TEST MODE" line within 20 s (start the game with the DS2Fix_pausetest flag file present)'
    }
    if ($Attach) {
        if ($Title) { Invoke-TitleSection } elseif ($Vanilla) { Invoke-VanillaSection } else { Invoke-PauseSection }
    } else {
        Invoke-TitleSection
        Invoke-Play 'ingame;wait:2'
        Invoke-PauseSection
    }
    $bad = (New-Lines) -split "`r?`n" | Where-Object { $_ -match 'Mod Settings: .*(NOT|could not|not found|MISSING)|ModMenuTest: FAILED' }
    Check 'no failure line' (-not $bad) ($bad -join ' | ')
    $exit = if ($script:failed) { 1 } else { 0 }
} catch {
    Check 'run' $false $_.Exception.Message
    $exit = 1
} finally {
    if ($Attach) {
        if ($hadFlag) { Set-Content -Path $flag -Value $oldFlag -NoNewline -Encoding ascii }
    } else {
        if (Get-Game) { & powershell -NoProfile -ExecutionPolicy Bypass -File $play -Steps 'close' | Out-Null }
        $deadline = (Get-Date).AddSeconds(20)
        while ((Get-Game) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 500 }
        if (Test-Path $flag) { Remove-Item $flag -Force }
        if ($hadFlag) { Set-Content -Path $flag -Value $oldFlag -NoNewline -Encoding ascii }
        if (Test-Path $log) { Copy-Item $log (Join-Path $outDir 'DS2Fix_modmenutest.log') -Force }
        foreach ($f in $keep) {
            $b = "$f.modmenutest-backup"
            if ($backups.ContainsKey($f)) {
                Copy-Item $b $f -Force
                if ((Get-Hash $f) -ne $backups[$f]) { $results.Add("FAIL  restore mismatch: $f"); $exit = 1 }
                Remove-Item $b -Force
            }
        }
    }
    $report = Join-Path $outDir 'report.txt'
    $results | Set-Content -Path $report -Encoding utf8
    $results | ForEach-Object { Write-Host $_ }
    Write-Host $(if ($exit -eq 0) { 'RESULT: PASS' } else { 'RESULT: FAIL' })
}
exit $exit
