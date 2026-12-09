# python -I tools/regress.py [--unit] [--game] [--dll <path>] [--ini shipped|user] [--wait] [--no-menu] [--no-scene]
#
# The regression suite (docs/regression.md): every confirmed fix has a check, and this runs them all. Run it after
# merges and before every release; a FAIL blocks the release.
#   unit  build/ds2fix_tests.exe (the doctests: most fixes are checked here, offline).
#   game  ONE launch with the session scripts (tools/session/): install the dll, backup.py, the shipped DS2Fix.ini
#         (default; --ini user keeps the player's), start.py R with the regression probes' flag files, the probes run
#         one after the other (staggered delay= values, all in the first world's meadow), then tools/modmenutest.ps1
#         -Attach (Mod Settings layout and tooltips) and the Samael intro (Esc pauses in a scene, Space skips), close.py
#         (exit check), restore.py R (must print ALL MATCH / SAME FILE SET / BACKUPS SAME / SAME ZIPS), the dll that
#         was installed before goes back. Never saves the game (the dev toolkit's save guard is on from its first command).
# Default: both. --dll: the build to test (default: this checkout's build/dinput8.dll). --wait: wait for a running game
# to close instead of refusing. Takes about 10 minutes for the game part.
# Prints one table of every check and writes it to <work>/regress.txt. Exit code: 0 all PASS, 1 any FAIL (or a check
# with no result), 2 no FAIL but a SKIP, 3 the game was running.
import datetime
import glob
import hashlib
import os
import re
import shutil
import subprocess
import sys
import time

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SESSION = os.path.join(REPO, 'tools', 'session')
PY = sys.executable

# The launch: flag files written into the game folder before start.py. Delays are seconds of gameplay (see each
# probe's header); the order keeps probes that override the same settings or press keys apart.
DEVTEST = 'delay=3\ngod=1\ngoto=Z1_OS_03/12956,-4499,13042\n'
FLAGS = {
    'DS2Fix_diagtest': 'delay=0',                         # header, report export, fake 12 s freeze -> HANG
    'DS2Fix_introtest': '',                               # startup frames: no logo frame or flash
    'DS2Fix_hudalwaystest': 'delay=3',                    # ~42 s
    'DS2Fix_hudhidetest': 'delay=50',                     # ~10 s
    'DS2Fix_barstest': 'delay=65\nlockon=0',              # ~25 s
    'DS2Fix_hudtest': 'delay=95\nshowall=1\nshot=1',      # ~2 min; HudStartTest from launch, RESULT at 420 s
    'DS2Fix_headpiecetest': 'delay=225\nquick=1',         # ~15 s, Abyssal shoulders in memory, the hide on / off
    'DS2Fix_minimaptest': 'delay=260\nsizes=2560x1080,3840x1080,1920x1200',  # ~45 s, live resolution changes
    'DS2Fix_pausetest': 'delay=340',                      # Esc x7, ~40 s
    'DS2Fix_renametest': 'delay=430',                     # ~40 s, after HudStartTest's 420 s; counts from first gameplay
    'DS2Fix_cutscenetest': 'scenes=1\nfirst=3',           # waits for the Samael intro the runner triggers
}
# Expected RESULT lines: name in the log, seconds to wait for it (from the start of the game phase's wait).
EXPECT = [('DiagTest', 240), ('IntroTest', 240), ('DevTest', 300), ('HudAlwaysTest', 300),
          ('HudHideTest', 300), ('BarsTest', 360), ('HudTest', 600), ('HeadPieceTest', 600),
          ('MinimapTest', 650), ('HudStartTest', 760),
          ('PauseTest', 750), ('RenameTest', 800)]
SAMAEL = ['level=30', 'goto=Z4_LD_08/5,6900,3470', 'flag=Z4_LD/Z4_LD_08_BossFightStarted=False', 'pos=5,6900,3470',
          'walk=5,5608,3460/3']
BAD_LINES = r'CRASH|NOT installed|NOT applied|Exception \(first chance\)|not valid|different game version'
RESULT = re.compile(r'\] (\w+): (?:FIGHT )?RESULT (?:(\w+) )?(PASS|FAIL|SKIP)\b ?(.*)')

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
    p = subprocess.run(args, capture_output=True, text=True, errors='replace', timeout=timeout, env=env)
    return p.returncode, (p.stdout or '') + (p.stderr or '')


def unit():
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


def game(args):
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

    if drv.running():
        if '--wait' not in args:
            print('Darksiders2.exe is running: close it first (or --wait)')
            return 3
        print('waiting for the running game to close ...', flush=True)
        while drv.running():
            time.sleep(20)
        time.sleep(5)
    g = drv.G
    dll = args[args.index('--dll') + 1] if '--dll' in args else os.path.join(REPO, 'build', 'dinput8.dll')
    gdll = os.path.join(g, 'dinput8.dll')
    orig = os.path.join(work, 'dinput8.before.dll')
    shutil.copy2(gdll, orig)  # the build that was installed: back afterwards
    shutil.copy2(dll, gdll)
    print('installed %s (sha %s); the one before kept in %s' % (dll, sha(dll)[:12], orig), flush=True)
    try:
        rc, out = run([PY, '-I', os.path.join(SESSION, 'backup.py')])
        print(out.strip()[-400:])
        if rc:
            row('Session backup', 'game', 'FAIL', out.strip()[-160:])
            return 1
        if (args[args.index('--ini') + 1] if '--ini' in args else 'shipped') == 'shipped':
            shutil.copy2(os.path.join(REPO, 'DS2Fix.ini'), os.path.join(g, 'DS2Fix.ini'))  # restore.py puts theirs back
        with open(os.path.join(g, 'DS2Fix_devtest'), 'w') as f:
            f.write(DEVTEST)
        flags = dict(FLAGS)
        if '--no-scene' in args:
            flags.pop('DS2Fix_cutscenetest')
        for n, c in flags.items():
            with open(os.path.join(g, n), 'w') as f:
                f.write(c + '\n')
        t0 = time.time()
        rc, out = run([PY, '-I', os.path.join(SESSION, 'start.py'), 'R'], timeout=600)
        print(out.strip()[-1200:], flush=True)
        if rc:
            row('Launch into the world', 'game', 'FAIL', 'start.py exit %d' % rc)
        else:
            row('Launch into the world', 'game', 'PASS', '%.0f s' % (time.time() - t0))
            in_game(args, drv)
    finally:
        finish(drv, gdll, orig)
    return 0


def wait_result(drv, name, until):
    rx = re.compile(r'\] %s: (?:FIGHT )?RESULT ' % name)
    while time.time() < until:
        if rx.search(drv.logtext()):
            return True
        if not drv.running():
            return False
        time.sleep(1)
    return False


def in_game(args, drv):
    t0 = time.time()
    for name, tmo in EXPECT:
        if not wait_result(drv, name, t0 + tmo):
            print('%s: no RESULT line within %d s' % (name, tmo), flush=True)
        if not drv.running():
            return
    if '--no-menu' not in args:
        drv.focus()
        rc, out = run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
                       os.path.join(REPO, 'tools', 'modmenutest.ps1'), '-Attach', '-Label', 'R'], timeout=600)
        with open(os.path.join(drv.B, 'modmenutest.out'), 'w', encoding='utf-8') as f:
            f.write(out)
        last = [l for l in out.splitlines() if re.search(r'PASS|FAIL', l)]
        row('Mod Settings page', 'game', 'PASS' if rc == 0 else 'FAIL',
            'modmenutest.ps1 -Attach: ' + (last[-1] if last else 'exit %d' % rc))
    if '--no-scene' not in args and drv.running():
        rc, out = run([PY, '-I', os.path.join(SESSION, 'dev.py')] + SAMAEL, timeout=400)
        print(out.strip()[-600:], flush=True)
        drv.focus()
        if not wait_result(drv, 'CutsceneTest', time.time() + 90):
            print('CutsceneTest: no RESULT within 90 s of the walk into the trigger', flush=True)
    time.sleep(2)


def finish(drv, gdll, orig):
    if drv.running():
        rc, out = run([PY, '-I', os.path.join(SESSION, 'close.py')], timeout=300)
        print(out.strip()[-600:], flush=True)
        ec = re.search(r'exitcheck:? *(PASS|FAIL)|\b(PASS|FAIL)\b', out)
        row('Clean exit', 'game', 'PASS' if rc == 0 and 'FAIL' not in out else 'FAIL', out.strip().splitlines()[-1] if out.strip() else '')
    log = drv.logtext()
    for name, _ in EXPECT + ([('CutsceneTest', 0)] if 'DS2Fix_cutscenetest' in FLAGS else []):
        hits = [m for m in RESULT.finditer(log) if m.group(1) == name]
        if not hits:
            row(name, 'probe', 'FAIL', 'no RESULT line (did not run or did not finish)')
    for m in RESULT.finditer(log):
        if m.group(1) in [n for n, _ in EXPECT] or m.group(1) == 'CutsceneTest':
            row(m.group(1) + (' ' + m.group(2) if m.group(2) else ''), 'probe', m.group(3), m.group(4))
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


def main():
    args = sys.argv[1:]
    do_unit = '--unit' in args or '--game' not in args
    do_game = '--game' in args or '--unit' not in args
    t0 = time.time()
    if do_unit:
        unit()
    rc = 0
    if do_game:
        rc = game(args)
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
