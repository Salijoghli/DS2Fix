# python -I tools/regress.py [--unit] [--game] [--changed [<base>]] [--dry-run] [--dll <path>] [--ini shipped|user]
#                            [--wait] [--no-menu] [--no-scene]
# python -I tools/regress.py --measure [<DS2Fix.log> ...]       probe durations from earlier runs' logs
# python -I tools/regress.py --replay <DS2Fix.log>              what the watcher would report for that log
#
# The regression suite (docs/regression.md): every confirmed fix has a check, and this runs them all. Run it after
# merges and before every release; a FAIL blocks the release.
#   unit  build/ds2fix_tests.exe (the doctests: most fixes are checked here, offline).
#   game  ONE launch with the session scripts (tools/session/): install the dll, backup.py, the shipped DS2Fix.ini
#         (default; --ini user keeps the player's), start.py R with the regression probes' flag files, the probes run
#         one after the other (delay= values computed from their measured durations, all in the first world's
#         meadow), then tools/modmenutest.ps1 -Attach (Mod Settings layout and tooltips) and the Samael intro (Esc
#         pauses in a scene, Space skips), close.py (exit check), restore.py R (must print ALL MATCH / SAME FILE SET /
#         BACKUPS SAME / SAME ZIPS), the dll that was installed before goes back. Never saves the game (the dev
#         toolkit's save guard is on from its first command).
# Default: both, every probe (the full run, ~7.5 min). --changed: only the probes the files changed since <base> need
# (or <A>..<B>: that range only; default base: the last full run's commit, build/session/last-full-regress.txt of the main checkout; else the merge
# base with origin/test/v05); unit tests always; docs only = unit only; a shared file (dllmain, limiter, menus, d3d9
# hook, startup) = the full run. --dry-run prints the plan (probes and why, flag files, timeline) and stops.
# --dll: the build to test (default: this checkout's build/dinput8.dll). --wait: wait for a running game to close
# instead of refusing (also for a gamelock another owner holds; the run takes the lock as DS2_LOCK_TAG or regress-<pid>).
# Time limit per probe: twice its measured duration (at least 30 s); no new line from it for 3 min = stuck. A stuck
# probe is a FAIL (STUCK, with its last line) and the run goes on.
# Prints one table of every check and writes it to <work>/regress.txt. Exit code: 0 all PASS, 1 any FAIL (or a check
# with no result), 2 no FAIL but a SKIP, 3 the game was running.
import datetime
import fnmatch
import glob
import hashlib
import math
import os
import re
import shutil
import subprocess
import sys
import time

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SESSION = os.path.join(REPO, 'tools', 'session')
PY = sys.executable

# --- the launch --------------------------------------------------------------------------------------------------
DEVTEST = 'delay=3\ngod=1\ngoto=Z1_OS_03/12956,-4499,13042\n'
# Startup probes: they run during the logos / title, before the gameplay probes, and cost no time. Always in a launch.
STARTUP = {
    'DS2Fix_diagtest': 'delay=0',  # header, report export, fake 12 s freeze (on the title) -> HANG
    'DS2Fix_introtest': '',        # startup frames: no logo frame or flash
}
STARTUP_RESULTS = [('IntroTest', 22), ('DiagTest', 61), ('DevTest', 38)]  # measured s from the log's first line

# The gameplay probes, in this order (probes that override the same settings or press keys never overlap). They read
# their flag file at launch only, so each one's delay= is computed: it starts GAP s after the one before is expected
# to end. `dur` = measured seconds from its first line to its RESULT (python -I tools/regress.py --measure: the runs
# of 2026-12-08 / 09, spread under 1 s; HudTest 75 s before its combo / mirror checks, 83 s since).
# `clock` = what its delay counts, as an offset (s) from Z, the moment the first gameplay probe's clock starts after
# the goto (= DevTest's RESULT - 1 s; measured in every run of 2026-12-08 / 09 to 0.1 s):
#   steady +2   gameplay with the HUD up, unbroken, for 2 + delay s (timing::Sustain; a menu or load restarts it)
#   played -3.1 gameplay time outside menus and loads, counted from the Continue (part of it before the goto)
#   pause 0     gameplay since it last left a menu / load (pausetest)
#   first -6.9  wall time since the first gameplay frame after the Continue (renametest)
CLOCK = {'steady': 2.0, 'played': -3.1, 'pause': 0.0, 'first': -6.9}
HUDSTART_OFF = -7.9  # HudStartTest's startcheck= counts from the first world entry (the Continue)
GAP = 6              # s between one probe's expected end and the next one's start (clock jitter was under 2 s)
FIRST = 5            # the first gameplay probe starts this long after Z (the meadow's streaming settles)


class Probe:
    def __init__(self, key, flag, body, clock, dur, result, why):
        self.key, self.flag, self.body, self.clock, self.dur, self.result, self.why = \
            key, flag, body, clock, dur, result, why


PROBES = [
    Probe('hudalways', 'DS2Fix_hudalwaystest', '', 'steady', 42, 'HudAlwaysTest',
          'HUD rows Always: health, potions, gilt stay up; fade again when off'),
    Probe('hudhide', 'DS2Fix_hudhidetest', '', 'steady', 12, 'HudHideTest',
          'H and the Hidden rows keep boss bar, potions, pips, overheat, Splitter prompt hidden'),
    Probe('bars', 'DS2Fix_barstest', 'lockon=0', 'played', 17, 'BarsTest', 'no black bars (lock-on, cutscene)'),
    Probe('hud', 'DS2Fix_hudtest', 'showall=1\nshot=1', 'steady', 83, 'HudTest',
          'every HUD preset x corner x scale on screen, where the logic puts it; HudStartTest (world entries, '
          'resolution changes)'),
    Probe('headpiece', 'DS2Fix_headpiecetest', 'quick=1', 'steady', 13, 'HeadPieceTest',
          'Hide head piece on / off on the Abyssal shoulders'),
    Probe('minimap', 'DS2Fix_minimaptest', 'sizes=2560x1080,3840x1080,1920x1200', 'played', 43, 'MinimapTest',
          'minimap markers at 21:9 / 32:9 / 16:10 (live resolution changes, sizes that fit the monitor)'),
    Probe('pause', 'DS2Fix_pausetest', '', 'pause', 18, 'PauseTest',
          'pause menu 7 openings: no row flicker, DS2Fix rows, the rows-missing fallback'),
    Probe('rename', 'DS2Fix_renametest', '', 'first', 32, 'RenameTest',
          'possessed weapon renaming (editor, names in item / grid / header, named once)'),
    Probe('chestbands', 'DS2Fix_chestbandstest', '', 'played', 3, 'ChestBandsTest',
          'chest tables in memory: 21-30 roll the 17-20 band, the rest as shipped'),
    # the virtual pad (DS2Fix_padtest at launch, Soul Splitter and Deathgrip given by the devtest): D-pad to Soul
    # Splitter, RT splits, RT rejoins, RT with another gear is the game's; then the keyboard round: use gear bound to
    # G for the round, the wheel to Soul Splitter, G splits / rejoins, middle click doesn't; back on
    # middle click, the wheel left to the game while its gear scroll is on it, middle click splits / rejoins; ends rejoined
    Probe('splitpad', 'DS2Fix_splitaimtest', 'pad=1\nkey=1\ntimeout=180', 'played', 50, 'SplitAimTest',
          'Soul Splitter on the controller and on a rebound gear key: D-pad / wheel select it, RT / the bound key '
          'split / rejoin (hidden from the game), RT with another gear is the game\'s'),
    # last: opens Vulgrim's shop directly in the meadow (no travel; go=1 would travel to him and talk)
    Probe('shop', 'DS2Fix_shoptest', 'keys=1\nwait=60', 'first', 25, 'ShopTest',
          'shop keys: Q / E switch Buy / Sell, A / D the categories (Vulgrim\'s shop), nothing with the switch off'),
]
BYKEY = {p.key: p for p in PROBES}
MENU_DUR, SCENE_DUR, LAUNCH_Z, CLOSE_DUR = 60, 27, 37, 6  # measured: modmenutest.ps1, Samael phase, launch -> Z, close
SAMAEL = ['level=30', 'goto=Z4_LD_08/5,6900,3470', 'flag=Z4_LD/Z4_LD_08_BossFightStarted=False', 'pos=5,6900,3470',
          'walk=5,5608,3460/3']
BAD_LINES = r'CRASH|NOT installed|NOT applied|Exception \(first chance\)|not valid|different game version'
RESULT = re.compile(r'\] (\w+): (?:FIGHT )?RESULT (?:(\w+) )?(PASS|FAIL|SKIP)\b ?(.*)')
LINE = re.compile(r'^\[(\d+):(\d+):(\d+(?:\.\d+)?)\] (\w+):(.*)')
IS_RESULT = re.compile(r'^ (?:FIGHT )?RESULT (?:\w+ )?(?:PASS|FAIL|SKIP)\b')
NOT_START = re.compile(r'probe on|first opening in|waiting for scene')
SILENT_MAX = 180  # s without a new line from a running probe = stuck

# --- which probes a change needs (--changed) ---------------------------------------------------------------------
# First match wins. 'FULL' = every probe (shared code); 'base' = a launch with only the startup probes, the goto and
# the log checks (startup log, load times, clean exit, restore); 'menu' = tools/modmenutest.ps1; 'scene' = the Samael
# intro (CutsceneTest, actor light row); '' = unit tests only. Probe sources are mapped from their #includes.
FILEMAP = [
    (['*.md', 'docs/*', 'LICENSE*', '.github/*', '.claude/*', '.gitignore', '.gitattributes'], '', 'docs / repo files'),
    (['tests/*'], '', 'unit tests (always run)'),
    (['src/dllmain.cpp', 'src/fixes/framelimiter.*', 'src/menu/menu.*', 'src/menu/native.*', 'src/d3d9hook.*',
      'src/fixes/gamestate.*', 'src/fixes/title.*', 'src/fixes/devtools.*', 'src/config.*', 'src/log.*',
      'src/memory.*', 'src/pattern.*', 'src/iat.*', 'src/input.*', 'src/proxy.cpp', 'src/gfx.*', 'src/timing.h',
      'src/probelogic.h', 'src/fixes/renderer.*', 'DS2Fix.ini'],
     'FULL', 'shared: startup, frame limiter, menus, D3D9 hook, game state, dev toolkit, config, probe helpers'),
    (['src/hudalwaystest.*'], 'hudalways', 'its probe'),
    (['src/hudhidetest.*', 'src/hudhidelogic.h'], 'hudhide', 'its probe'),
    (['src/hudtest.*', 'src/hudpresetlogic.h', 'src/hudstartlogic.h', 'src/presetlogic.h'], 'hud', 'its probe'),
    (['src/fixes/hud.*', 'src/fixes/uimemory.*', 'src/fixes/damagenumbers.*'],
     'hudalways hudhide hud minimap', 'the HUD (every HUD probe)'),
    (['src/barstest.*', 'src/blackbarslogic.h', 'src/fixes/blackbars.*'], 'bars', 'its probe'),
    (['src/fixes/camera.*'], 'bars scene', 'camera: bars, the scene'),
    (['src/headpiecetest.*', 'src/headpiecelogic.h', 'src/appearancelist.h', 'src/fixes/appearance.*'],
     'headpiece', 'its probe'),
    (['src/fixes/appearancemenu.*'], 'headpiece rename', 'appearance menu: head piece, rename popup'),
    (['src/minimaptest.*', 'src/minimaplogic.h', 'src/fixes/minimap.*', 'src/fixes/waypoint.*'], 'minimap',
     'its probe'),
    (['src/fixes/resolution.*', 'src/fixes/displaymode.*', 'src/fixes/borderless*'], 'minimap hud',
     'resolution changes: minimap, HudStartTest'),
    (['src/pausetest.*', 'src/pauserowslogic.h'], 'pause menu', 'its probe (+ the pause menu rows of the page tour)'),
    (['src/fixes/pausestill.*', 'src/pausestilllogic.h'], 'pause menu scene', 'the picture behind the pause menu'),
    (['src/renametest.*', 'src/renamelogic.h', 'src/fixes/rename.*', 'src/fixes/itemhelp.*', 'src/itemhelplogic.h',
      'src/fixes/sacrifice.*', 'src/fixes/navbar.*', 'src/navprompts.h', 'src/fixes/keybinds.*'], 'rename',
     'renaming / item panel text'),
    (['src/shoptest.*', 'src/shopkeyslogic.h', 'src/fixes/shop.*'], 'shop', 'the shop keys (shoptest keys=1)'),
    (['src/menu/modpage.*', 'src/modpagelogic.h', 'src/modpagetabs.h', 'src/settings.*', 'tools/modmenutest.ps1'],
     'menu', 'Mod Settings page'),
    (['src/cutscenetest.*', 'src/cutscenelogic.h', 'src/cutscenetimed.h', 'src/fixes/cutsceneskip.*',
      'src/fixes/actorlight.*', 'src/escguardlogic.h', 'src/esctap.h'], 'scene', 'scene skip / Esc in a scene'),
    (['src/introtest.*', 'src/fixes/introvideos.*', 'src/titlelogic.h', 'src/diagtest.*', 'src/diag/*',
      'src/diaglogic.h', 'src/crashlog.*', 'src/fixes/loadtimes.*', 'src/loadtimeslogic.h', 'src/fixes/savebackup.*',
      'src/savebackuplogic.h', 'src/patches.h', 'tools/regress.py', 'tools/session/*', 'tools/exitcheck.ps1',
      'CMakeLists.txt', 'build.bat', 'tools/patchcheck/*', 'tools/version.cmake'],
     'base', 'startup probes / log checks / the runner'),
    (['src/splitaimtest.*', 'src/splitterclicklogic.h', 'src/splitteraimlogic.h', 'src/fixes/gearscroll.*',
      'src/fixes/splitstore.*'], 'splitpad', 'Soul Splitter / gear switching (the controller and keyboard rounds)'),
    (['src/chestbandstest.*', 'src/chestbandslogic.h', 'src/fixes/chestbands.*'], 'chestbands', 'its probe'),
    (['src/*test.cpp', 'src/*test.h'], '', 'a probe not in the regression launch'),
    (['src/*'], 'base', 'no regression probe covers it: startup and log checks only'),
    (['tools/*'], '', 'a tool outside the launch'),
]


def classify(path):
    for pats, what, why in FILEMAP:
        if any(fnmatch.fnmatch(path, p) for p in pats):
            return what, why
    return 'base', 'not in the file map'


def git(*a):
    p = subprocess.run(['git', '-C', REPO] + list(a), capture_output=True, text=True)
    return p.returncode, p.stdout.strip()


def last_full_file():
    rc, common = git('rev-parse', '--path-format=absolute', '--git-common-dir')
    main = os.path.dirname(common) if rc == 0 and common else REPO
    return os.path.join(main, 'build', 'session', 'last-full-regress.txt')


def default_base():
    try:
        with open(last_full_file(), encoding='utf-8') as f:
            c = f.readline().split()[1]
        if git('cat-file', '-e', c + '^{commit}')[0] == 0:
            return c, 'the last full run (%s)' % last_full_file()
    except (OSError, IndexError):
        pass
    rc, mb = git('merge-base', 'HEAD', 'origin/test/v05')
    return (mb, 'the merge base with origin/test/v05') if rc == 0 else ('HEAD', 'HEAD (no origin/test/v05)')


def changed_files(base):
    """Files changed since `base` (committed and uncommitted, untracked included); `A..B` = only that range."""
    rng = base.split('..') if '..' in base else None
    rc, out = git('diff', '--name-only', *rng) if rng else git('diff', '--name-only', base)
    if rc:
        sys.exit('git diff %s failed' % base)
    files = set(out.splitlines())
    if not rng:
        files |= set(git('ls-files', '--others', '--exclude-standard')[1].splitlines())
    return sorted(f for f in files if f)


def select(files):
    """(set of parts, [(file, what, why)]). Parts: probe keys, 'base', 'menu', 'scene', 'FULL'."""
    parts, why = set(), []
    for f in files:
        what, reason = classify(f)
        why.append((f, what or 'unit only', reason))
        parts |= set(what.split())
    if 'FULL' in parts:
        return {'FULL'}, why
    return parts, why


def full_parts():
    return {p.key for p in PROBES} | {'base', 'menu', 'scene'}


# --- the plan ----------------------------------------------------------------------------------------------------
def plan(parts):
    """Gameplay probes back to back. Returns (flags {file: body}, timeline [(probe, start, end, delay)], extra)
    with times in s from Z; extra: hudstart (s from Z of its RESULT), menu, scene, end."""
    flags = dict(STARTUP)
    flags['DS2Fix_devtest'] = DEVTEST
    t, tl, hudstart = FIRST, [], None
    chosen = [p for p in PROBES if p.key in parts]
    for p in chosen:
        if p.key == 'rename' and 'hud' in parts:  # after HudStartTest's RESULT, which comes after the probes before
            hudstart = max(t - GAP + 3, FIRST + 5)
            t = max(t, hudstart + GAP)
        start = t
        delay = max(0, math.ceil(start - CLOCK[p.clock]))
        start = delay + CLOCK[p.clock]
        tl.append((p, start, start + p.dur, delay))
        flags[p.flag] = ('delay=%d\n' % delay) + p.body
        t = start + p.dur + GAP
    if 'splitpad' in parts:  # the virtual pad must be plugged in at launch; the gear it steps through
        flags['DS2Fix_padtest'] = ''
        flags['DS2Fix_devtest'] += 'gear=soulsplitter\ngear=deathgrip\n'
    if 'hud' in parts and hudstart is None:
        hudstart = max(t - GAP + 3, FIRST + 5)
    if hudstart is not None:
        sc = math.ceil(hudstart - HUDSTART_OFF)
        flags['DS2Fix_hudtest'] += '\nstartcheck=%d' % sc
        hudstart = sc + HUDSTART_OFF
    end = max([e for _, _, e, _ in tl] + [hudstart or 0, 0])
    menu = scene = None
    if 'menu' in parts:
        if 'pause' not in parts:
            flags['DS2Fix_pausetest'] = 'menu'  # native.cpp's test mode (modmenutest.ps1 needs it), a normal menu
        menu = (end + 1, end + 1 + MENU_DUR)
        end = menu[1]
    if 'scene' in parts:
        flags['DS2Fix_cutscenetest'] = 'scenes=1\nfirst=3'  # waits for the Samael intro the runner triggers
        scene = (end + 1, end + 1 + SCENE_DUR)
        end = scene[1]
    return flags, tl, {'hudstart': hudstart, 'menu': menu, 'scene': scene, 'end': end}


def expected_results(parts):
    names = [n for n, _ in STARTUP_RESULTS]
    names += [p.result for p in PROBES if p.key in parts]
    if 'hud' in parts:
        names.append('HudStartTest')
    if 'scene' in parts:
        names.append('CutsceneTest')
    return names


def print_plan(parts, flags, tl, extra):
    print('\nFlag files:')
    for n in sorted(flags):
        print('  %-22s %s' % (n, flags[n].strip().replace('\n', '; ') or '(empty)'))
    print('\nTimeline (s from the launch; Z = gameplay after the goto, ~%d s in):' % LAUNCH_Z)
    print('  %5s-%-5s startup: IntroTest, DiagTest (fake freeze on the title), DevTest (goto)' % (0, LAUNCH_Z))
    items = [(s, '  %5.0f-%-5.0f %-14s delay=%-4d limit %3.0f s  %s' % (LAUNCH_Z + s, LAUNCH_Z + e, p.result, d,
                                                                         limit(p.dur), p.why)) for p, s, e, d in tl]
    if extra['hudstart'] is not None:
        items.append((extra['hudstart'], '  %5.0f       HudStartTest RESULT (startcheck= from the first world entry)'
                      % (LAUNCH_Z + extra['hudstart'])))
    for _, text in sorted(items):
        print(text)
    if extra['menu']:
        print('  %5.0f-%-5.0f Mod Settings page (modmenutest.ps1 -Attach), limit %d s' % (
            LAUNCH_Z + extra['menu'][0], LAUNCH_Z + extra['menu'][1], limit(MENU_DUR)))
    if extra['scene']:
        print('  %5.0f-%-5.0f Samael intro (dev.py goto / flag / walk) -> CutsceneTest, limit %d s' % (
            LAUNCH_Z + extra['scene'][0], LAUNCH_Z + extra['scene'][1], limit(SCENE_DUR)))
    total = max(LAUNCH_Z + extra['end'], STARTUP_RESULTS[1][1]) + CLOSE_DUR  # DiagTest's RESULT comes at ~61 s
    print('  %5.0f       close, exit check, restore\nExpected game time: %d s (%.1f min)' % (total, total, total / 60))


def limit(dur):
    return max(2 * dur, 30)


# --- watching the log: time limits, stuck probes -----------------------------------------------------------------
def parse_lines(text):
    """[(t, name, rest, line)] with t = seconds of the day from the [hh:mm:ss.mmm] stamp."""
    out = []
    for line in text.splitlines():
        m = LINE.match(line)
        if not m:
            continue
        t = int(m.group(1)) * 3600 + int(m.group(2)) * 60 + float(m.group(3))
        out.append((t, m.group(4), m.group(5), line))
    for i in range(1, len(out)):  # past midnight
        if out[i][0] < out[i - 1][0] - 43200:
            out[i:] = [(t + 86400, n, r, l) for t, n, r, l in out[i:]]
    return out


class Watch:
    """Follows the log of a launch: when each probe started, its last line, its RESULT; marks a probe STUCK when it
    is past twice its measured duration (or never started), or silent for SILENT_MAX s. `now` = the log's clock."""

    def __init__(self, tl, hudstart, startup=True):
        self.t0 = None          # the log's first line
        self.z = None           # Z: DevTest's RESULT - 1 s
        self.tl = tl
        self.hudstart = hudstart
        self.st = {}            # name -> dict(first, last, lastline, result, resultline)
        self.stuck = {}         # name -> detail
        self.startup = startup
        self.n = 0

    def feed(self, lines):
        for t, name, rest, line in lines[self.n:]:
            if self.t0 is None:
                self.t0 = t
            res = bool(IS_RESULT.match(rest))
            if name == 'DevTest' and res and self.z is None:
                self.z = t - 1
            if not name.endswith('Test'):
                continue
            s = self.st.setdefault(name, {'first': None, 'last': None, 'lastline': '', 'result': None})
            if res and s['result'] is None:
                s['result'] = t
            if NOT_START.search(rest) and s['first'] is None:
                continue
            if s['first'] is None:
                s['first'] = t
            s['last'], s['lastline'] = t, line
        self.n = len(lines)

    def _mark(self, name, why):
        if name not in self.stuck:
            s = self.st.get(name, {})
            last = re.sub(r'^\[[\d:.]+\] ', '', s.get('lastline') or '')[:110]
            self.stuck[name] = '%s; last line: %s' % (why, last or 'none')
            print('STUCK %s: %s' % (name, self.stuck[name]), flush=True)

    def tick(self, now):
        if self.t0 is None:
            return
        if self.startup:
            for name, dur in STARTUP_RESULTS:
                s = self.st.get(name)
                if not (s and s['result']) and now > self.t0 + max(2 * dur, 60):
                    self._mark(name, 'no RESULT %d s after the launch (limit 2 x %d s)' % (now - self.t0, dur))
        if self.z is None and now > self.t0 + max(2 * STARTUP_RESULTS[-1][1], 60):
            self.z = self.t0 + LAUNCH_Z  # no DevTest RESULT: time the probes from the usual Z
        if self.z is None:
            return
        for p, start, end, _ in self.tl:
            s = self.st.get(p.result) or {'first': None, 'result': None, 'last': None}
            if s['result'] or p.result in self.stuck:
                continue
            if s['first'] is None:
                if now > self.z + start + 60:
                    self._mark(p.result, 'did not start (planned %.0f s after the goto, now %.0f)' % (start,
                                                                                                    now - self.z))
            elif now > s['first'] + limit(p.dur):
                self._mark(p.result, 'no RESULT within %d s (2 x its %d s)' % (limit(p.dur), p.dur))
            elif now - s['last'] > SILENT_MAX:
                self._mark(p.result, 'no new line for %d s' % (now - s['last']))
        if self.hudstart is not None:
            s = self.st.get('HudStartTest') or {'result': None}
            if not s['result'] and now > self.z + self.hudstart + 60:
                self._mark('HudStartTest', 'no RESULT 60 s after its planned time')

    def done(self, names):
        return all((self.st.get(n) or {}).get('result') or n in self.stuck for n in names)


# --- unit --------------------------------------------------------------------------------------------------------
rows = []  # (check, type, verdict, detail)


def row(check, kind, verdict, detail=''):
    rows.append((check, kind, verdict, detail.strip()[:160]))
    print('%-26s %-6s %-5s %s' % (check, kind, verdict, detail.strip()[:160]), flush=True)


def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        h.update(f.read())
    return h.hexdigest()


def run(args, timeout=None, env=None):
    try:
        p = subprocess.run(args, capture_output=True, text=True, errors='replace', timeout=timeout, env=env)
    except subprocess.TimeoutExpired as e:
        out = e.stdout or ''
        out = out.decode('utf-8', 'replace') if isinstance(out, bytes) else out
        return -9, out + '\nSTUCK: no end within %d s (killed)' % timeout
    return p.returncode, (p.stdout or '') + (p.stderr or '')


def unit():
    rc, out = run([PY, '-I', os.path.join(SESSION, 'test_lock.py')], timeout=120)
    row('Unit tests (gamelock)', 'unit', 'PASS' if rc == 0 else 'FAIL', out.strip().splitlines()[-1][:120] if out.strip() else '')
    exe = os.path.join(REPO, 'build', 'ds2fix_tests.exe')
    if not os.path.exists(exe):
        row('Unit tests (doctest)', 'unit', 'FAIL', 'build/ds2fix_tests.exe missing: run build.bat')
        return
    rc, out = run([exe, '--no-colors'], timeout=600)
    m = re.search(r'test cases:\s*(\d+)\s*\|\s*(\d+) passed\s*\|\s*(\d+) failed', out)
    a = re.search(r'assertions:\s*(\d+)\s*\|\s*(\d+) passed\s*\|\s*(\d+) failed', out)
    detail = ('%s test cases, %s failed; %s assertions' % (m.group(1), m.group(3), a.group(1))) if m and a else out[-200:]
    row('Unit tests (doctest)', 'unit', 'PASS' if rc == 0 and m and m.group(3) == '0' else 'FAIL', detail)
    if rc:
        fails = re.findall(r'TEST CASE:\s*(.*)', out)
        for f in sorted(set(fails))[:20]:
            row('  ' + f.strip()[:60], 'unit', 'FAIL')


# --- game --------------------------------------------------------------------------------------------------------
def game(args, parts):
    work = os.environ.get('DS2_WORK')
    if not work:
        base = os.path.join(REPO, 'build', 'session', 'regress-' + datetime.date.today().isoformat())
        work, k = base, 1
        while os.path.exists(work):
            k += 1
            work = '%s-%d' % (base, k)
        os.environ['DS2_WORK'] = work
    os.makedirs(work, exist_ok=True)
    sys.path.insert(0, SESSION)
    import drv  # noqa: E402  (reads DS2_WORK at import)

    # The gamelock before anything touches the game folder (the dll install): the caller's (DS2_LOCK_TAG), else
    # regress-<pid> held by this process for the whole run; start.py inherits the tag.
    tag = drv.lock_tag() or 'regress-%d' % os.getpid()
    took = drv.lock_status(tag)[0] != 'mine'  # held by another owner first (--wait) still means this run takes it
    while True:
        ok, line = drv.take_lock(tag, pid=None if drv.lock_tag() else os.getpid())
        if ok:
            break
        if '--wait' not in args:
            print('REFUSED: %s (or --wait)' % line)
            return 3
        print('waiting: %s' % line, flush=True)
        time.sleep(60)
    os.environ['DS2_LOCK_TAG'] = tag
    try:
        return game_locked(args, parts, work, drv)
    finally:
        if took:
            print(drv.release_lock(tag)[1])


def game_locked(args, parts, work, drv):
    if drv.running():
        if '--wait' not in args:
            print('Darksiders2.exe is running: close it first (or --wait)')
            return 3
        print('waiting for the running game to close ...', flush=True)
        while drv.running():
            time.sleep(20)
        time.sleep(5)
    flags, tl, extra = plan(parts)
    g = drv.G
    dll = args[args.index('--dll') + 1] if '--dll' in args else os.path.join(REPO, 'build', 'dinput8.dll')
    gdll = os.path.join(g, 'dinput8.dll')
    orig = os.path.join(work, 'dinput8.before.dll')
    shutil.copy2(gdll, orig)  # the build that was installed: back afterwards
    shutil.copy2(dll, gdll)
    print('installed %s (sha %s); the one before kept in %s' % (dll, sha(dll)[:12], orig), flush=True)
    watch = None
    try:
        rc, out = run([PY, '-I', os.path.join(SESSION, 'backup.py')])
        print(out.strip()[-400:])
        if rc:
            row('Session backup', 'game', 'FAIL', out.strip()[-160:])
            return 1
        if (args[args.index('--ini') + 1] if '--ini' in args else 'shipped') == 'shipped':
            shutil.copy2(os.path.join(REPO, 'DS2Fix.ini'), os.path.join(g, 'DS2Fix.ini'))  # restore.py puts theirs back
        for n, c in flags.items():
            with open(os.path.join(g, n), 'w') as f:
                f.write(c.rstrip('\n') + '\n')
        t0 = time.time()
        rc, out = run([PY, '-I', os.path.join(SESSION, 'start.py'), 'R'], timeout=600)
        print(out.strip()[-1200:], flush=True)
        if rc:
            row('Launch into the world', 'game', 'FAIL', 'start.py exit %d' % rc)
        else:
            row('Launch into the world', 'game', 'PASS', '%.0f s' % (time.time() - t0))
            watch = in_game(drv, parts, tl, extra)
    finally:
        finish(drv, gdll, orig, parts, watch, args)
    return 0


def now_of_day():
    n = datetime.datetime.now()
    return n.hour * 3600 + n.minute * 60 + n.second + n.microsecond / 1e6


def follow(drv, watch, names, until):
    """Feeds the log to the watch until every name has a RESULT (or is stuck), the game is gone or `until`."""
    while time.time() < until:
        lines = parse_lines(drv.logtext())
        watch.feed(lines)
        now = now_of_day()
        if lines and now < lines[0][0] - 43200:
            now += 86400
        watch.tick(now)
        if watch.done(names) or not drv.running():
            return
        time.sleep(1)


def in_game(drv, parts, tl, extra):
    watch = Watch(tl, extra['hudstart'])
    names = [n for n in expected_results(parts) if n != 'CutsceneTest']
    follow(drv, watch, names, time.time() + 2 * (extra['end'] + LAUNCH_Z) + 120)
    if not drv.running():
        return watch
    if 'menu' in parts:
        rc, out = run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
                       os.path.join(REPO, 'tools', 'modmenutest.ps1'), '-Attach', '-Label', 'R'],
                      timeout=limit(MENU_DUR))
        with open(os.path.join(drv.B, 'modmenutest.out'), 'w', encoding='utf-8') as f:
            f.write(out)
        last = [l for l in out.splitlines() if re.search(r'PASS|FAIL|STUCK', l)]
        row('Mod Settings page', 'game', 'PASS' if rc == 0 else 'FAIL',
            'modmenutest.ps1 -Attach: ' + (last[-1] if last else 'exit %d' % rc))
    if 'scene' in parts and drv.running():
        t1 = time.time()
        rc, out = run([PY, '-I', os.path.join(SESSION, 'dev.py')] + SAMAEL + ['--timeout', str(limit(SCENE_DUR))],
                      timeout=limit(SCENE_DUR) * 2)
        print(out.strip()[-600:], flush=True)
        follow(drv, watch, ['CutsceneTest'], max(t1 + limit(SCENE_DUR), time.time() + 30))
        if not (watch.st.get('CutsceneTest') or {}).get('result'):
            watch.stuck.setdefault('CutsceneTest', 'no RESULT within %d s of the Samael setup (dev.py exit %d)' %
                                   (limit(SCENE_DUR), rc))
    time.sleep(2)
    return watch


def finish(drv, gdll, orig, parts, watch, args):
    if drv.running():
        rc, out = run([PY, '-I', os.path.join(SESSION, 'close.py')], timeout=300)
        print(out.strip()[-600:], flush=True)
        row('Clean exit', 'game', 'PASS' if rc == 0 and 'FAIL' not in out else 'FAIL', out.strip().splitlines()[-1] if out.strip() else '')
    log = drv.logtext()
    report_probes(log, parts, watch.stuck if watch else {})
    bad = [l for l in log.splitlines() if re.search(BAD_LINES, l) and 'DiagTest' not in l]
    pat = re.search(r'patches: (\d+) found, (\d+) missing', log)
    row('Startup log', 'game', 'PASS' if pat and pat.group(2) == '0' and not bad else 'FAIL',
        (pat.group(0) if pat else 'no patches: line') + ('; ' + bad[0][:120] if bad else ''))
    # Sleep / wait timing only during loads: every load after the startup still names its wait call sites.
    detail = [l for l in log.splitlines() if 'LoadTimes:   files read:' in l]
    after = detail[1:]  # the first is the startup
    blind = [l for l in after if 'waits by call site: none' in l]
    row('Load times: call sites during loads', 'game', 'PASS' if after and not blind else 'FAIL',
        '%d loads after the startup, %d without wait call sites' % (len(after), len(blind)))
    # Actor light released once (the exit crash at +0x524B1F): Samael's level unloads lit door locks / keys.
    if 'Intro_Cine' in log:
        once = re.search(r'ActorLight: an actor.s light released once instead of twice.*', log)
        row('Actor light released once', 'game', 'PASS' if once else 'FAIL',
            once.group(0)[:120] if once else 'no "ActorLight: ... released once" line after the Samael level')
    if not drv.running():
        rc, out = run([PY, '-I', os.path.join(SESSION, 'restore.py'), 'R'], timeout=600)
        tail = [l for l in out.splitlines() if re.search(r'ALL MATCH|MISMATCH|FILE SET|BACKUPS|ZIPS', l)]
        print('\n'.join(tail), flush=True)
        row('Restore (hash check)', 'game', 'PASS' if rc == 0 else 'FAIL', ' / '.join(tail))
        shutil.copy2(orig, gdll)
        row('Installed dll put back', 'game', 'PASS' if sha(orig) == sha(gdll) else 'FAIL', sha(gdll)[:12])
    else:
        row('Restore (hash check)', 'game', 'FAIL', 'the game is still running: restore.py R and put %s back by hand' % orig)
    record_full(log, parts, args)


def report_probes(log, parts, stuck):
    names = expected_results(parts)
    hits = {}
    for m in RESULT.finditer(log):
        hits.setdefault(m.group(1), []).append(m)
    for name in names:
        if name in stuck:
            late = hits.get(name)
            row(name, 'probe', 'FAIL', 'STUCK: ' + stuck[name] +
                ('; RESULT %s came later' % late[0].group(3) if late else ''))
        elif name not in hits:
            row(name, 'probe', 'FAIL', 'no RESULT line (did not run or did not finish)')
    for m in RESULT.finditer(log):
        if m.group(1) in names and m.group(1) not in stuck:
            row(m.group(1) + (' ' + m.group(2) if m.group(2) else ''), 'probe', m.group(3), m.group(4))


def record_full(log, parts, args):
    """A full run with every check PASS: its build's commit becomes --changed's default base."""
    if parts != full_parts() or '--no-menu' in args or '--no-scene' in args:
        return
    if any(r[2] != 'PASS' for r in rows):
        return
    m = re.search(r'^DS2Fix +\S+ \(commit (\w+)', log, re.M)
    if not m:
        return
    with open(last_full_file(), 'w', encoding='utf-8') as f:
        f.write('commit %s\n%s full regression run, %d checks PASS (%s)\n' % (
            m.group(1), datetime.datetime.now().isoformat(timespec='seconds'), len(rows), os.environ.get('DS2_WORK')))
    print('recorded %s as the last full run (%s)' % (m.group(1), last_full_file()))


# --- measuring and replaying earlier runs' logs ------------------------------------------------------------------
def default_logs():
    rc, common = git('rev-parse', '--path-format=absolute', '--git-common-dir')
    main = os.path.dirname(common) if rc == 0 else REPO
    logs = sorted(glob.glob(os.path.join(main, 'build', 'session', 'regress-*', 'R', 'DS2Fix.log')),
                  key=os.path.getmtime)
    return logs[-4:]


def measure(logs):
    """Per probe: first line -> RESULT, and its clock offset from Z (s)."""
    for path in logs:
        with open(path, encoding='utf-8', errors='replace') as f:
            text = f.read()
        w = Watch([], None, startup=False)
        w.feed(parse_lines(text))
        print('== %s (Z = %.1f s after the first line)' % (path, (w.z - w.t0) if w.z else float('nan')))
        delays = probe_delays(text)
        for name, s in sorted(w.st.items(), key=lambda kv: kv[1]['first'] or 1e9):
            if s['first'] is None or s['result'] is None:
                continue
            off = ''
            p = next((p for p in PROBES if p.result == name), None)
            if p and w.z and name in delays:
                off = 'clock offset %+.1f (table %+.1f)' % (s['first'] - w.z - delays[name], CLOCK[p.clock])
            print('  %-14s start %6.1f  RESULT %6.1f  dur %5.1f %s  %s' % (
                name, s['first'] - w.t0, s['result'] - w.t0, s['result'] - s['first'],
                '(table %d)' % p.dur if p else '', off))


def probe_delays(text):
    """The delay each probe was launched with, from its 'probe on' line."""
    out = {}
    for m in re.finditer(r'\] (\w+): probe on\W.*?(?:delay|first|after) (\d+) s', text):
        out.setdefault(m.group(1), float(m.group(2)))
    return out


def replay(path):
    """Runs the watcher over a finished log with its own clock: the STUCK lines a live run would have printed."""
    with open(path, encoding='utf-8', errors='replace') as f:
        text = f.read()
    delays = probe_delays(text)
    tl = []
    for p in PROBES:
        if p.result in delays:
            s = delays[p.result] + CLOCK[p.clock]
            tl.append((p, s, s + p.dur, delays[p.result]))
    m = re.search(r'HudStartTest: probe on.*?RESULT (\d+) s', text)
    w = Watch(tl, (float(m.group(1)) + HUDSTART_OFF) if m else None)
    lines = parse_lines(text)
    for i in range(len(lines)):
        w.feed(lines[:i + 1])
        w.tick(lines[i][0])
    print('replayed %s: %d lines, Z %.1f s; probes %s' % (path, len(lines), w.z - w.t0 if w.z else -1,
                                                        ', '.join(p.result for p, _, _, _ in tl)))
    for name, s in w.st.items():
        if s['result']:
            print('  %-14s RESULT at %6.1f' % (name, s['result'] - w.t0))
    print('stuck: %s' % (w.stuck or 'none'))
    return w


KNOWN_FLAGS = {'--unit', '--game', '--changed', '--dry-run', '--dll', '--ini', '--measure', '--replay',
               '--no-menu', '--no-scene', '--wait'}


def main():
    args = sys.argv[1:]
    # An unknown option (or --help) must not start a game: print the usage line and stop.
    unknown = [a for a in args if a.startswith('-') and a not in KNOWN_FLAGS]
    if unknown:
        with open(__file__, encoding='utf-8') as f:
            print(f.readline().lstrip('# ').rstrip())
        print('unknown option(s): %s (nothing was run)' % ' '.join(unknown))
        sys.exit(2)
    if '--measure' in args:
        measure([a for a in args if not a.startswith('--')] or default_logs())
        return
    if '--replay' in args:
        replay(args[args.index('--replay') + 1])
        return
    parts = full_parts()
    if '--changed' in args:
        i = args.index('--changed')
        nxt = args[i + 1] if i + 1 < len(args) and not args[i + 1].startswith('--') else None
        base, src = (nxt, 'given') if nxt else default_base()
        files = changed_files(base)
        sel, why = select(files)
        print('Changed since %s (%s): %d file(s)' % (base if '..' in base else base[:12], src, len(files)))
        for f, what, reason in why:
            print('  %-40s -> %-28s %s' % (f, what, reason))
        parts = full_parts() if 'FULL' in sel else sel
        if parts and parts != full_parts():
            parts.add('base')
        print('Picked: %s' % ('the full run' if parts == full_parts() else
                              ', '.join(sorted(parts)) if parts else 'unit tests only (no file needs the game)'))
    if '--no-menu' in args:
        parts.discard('menu')
    if '--no-scene' in args:
        parts.discard('scene')
    do_unit = '--unit' in args or '--game' not in args
    do_game = ('--game' in args or '--unit' not in args) and bool(parts)
    if '--dry-run' in args:
        if do_game:
            print_plan(parts, *plan(parts))
            print('Results expected: %s' % ', '.join(expected_results(parts)))
        print('Unit tests: %s' % ('yes' if do_unit else 'no'))
        return
    t0 = time.time()
    if do_unit:
        unit()
    rc = 0
    if do_game:
        rc = game(args, parts)
    print('\n%-26s %-6s %-5s %s' % ('Check', 'Type', 'Result', 'Detail'))
    for r in rows:
        print('%-26s %-6s %-5s %s' % r)
    fails = sum(1 for r in rows if r[2] == 'FAIL')
    skips = sum(1 for r in rows if r[2] == 'SKIP')
    summary = '%d checks: %d PASS, %d FAIL, %d SKIP in %.0f s' % (len(rows), len(rows) - fails - skips, fails, skips,
                                                                time.time() - t0)
    print(summary)
    work = os.environ.get('DS2_WORK')
    if work and os.path.isdir(work):
        with open(os.path.join(work, 'regress.txt'), 'w', encoding='utf-8') as f:
            f.write('\n'.join('%s\t%s\t%s\t%s' % r for r in rows) + '\n' + summary + '\n')
    if rc == 3:
        sys.exit(3)
    sys.exit(1 if fails else 2 if skips else 0)


if __name__ == '__main__':
    main()
