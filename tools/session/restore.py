# python -I tools/session/restore.py <tag> : after each launch (game closed), keep its logs and put everything back.
#
#   1. stops this session's watchers (<work>/watcher_*.pid, python processes only)
#   2. keeps the launch's DS2Fix.log and rotated logs in <work>/<tag>/
#   3. MOVES (never deletes) what the launch added into <work>/<tag>/new/: game folder files that weren't there
#      (flag files, dumps, devpositions, extra rotated logs), new save slots, new DS2Fix backups, new
#      DS2Fix_report_*.zip on the Desktop
#   4. copies back DS2Fix.ini / .bak / .log / rotated logs and every file of the copied folders (save slots,
#      %LOCALAPPDATA%\Darksiders2, DS2Fix backups) whose hash changed or that went missing
#   5. checks, and prints one line each: ALL MATCH (every backed-up file, dinput8.dll, DS2Fix_crash.dmp),
#      SAME FILE SET (game folder), BACKUPS SAME (every copied folder), SAME ZIPS (Desktop)
# Exit code 0 only when all four hold. Refuses while Darksiders2.exe runs.
import ctypes
import glob
import json
import zipfile
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drv  # noqa: E402
from backup import ROT, desktop_zips, game_list, sha, tree_hashes  # noqa: E402


def move_aside(src, dst_dir):
    os.makedirs(dst_dir, exist_ok=True)
    dst = os.path.join(dst_dir, os.path.basename(src))
    k = 1
    while os.path.exists(dst):
        k += 1
        dst = os.path.join(dst_dir, '%s.%d' % (os.path.basename(src), k))
    shutil.move(src, dst)
    print('moved', os.path.basename(src), '->', os.path.relpath(dst, drv.B))


def kill_watchers():
    for pf in glob.glob(os.path.join(drv.B, 'watcher_*.pid')):
        try:
            pid = int(open(pf).read().strip())
        except (OSError, ValueError):
            pid = 0
        exe = drv.process_exe(pid) if pid else ''
        if exe and os.path.basename(exe).startswith('python'):
            h = ctypes.windll.kernel32.OpenProcess(1, False, pid)  # PROCESS_TERMINATE
            if h:
                ctypes.windll.kernel32.TerminateProcess(h, 1)
                ctypes.windll.kernel32.CloseHandle(h)
                print('stopped watcher', pid)
        os.remove(pf)


def user_export(path):
    """A report the user exported (F2 / Mod Settings) while playing in the test's game, not a test's: its DS2Fix.log
    has no DiagTest line (the diagtest probe) and no 'Dev: report:' line (the dev command report=prompt)."""
    try:
        with zipfile.ZipFile(path) as z:
            log = z.read('DS2Fix.log').decode('utf-8', 'replace')
    except Exception:
        return False
    return 'DiagTest:' not in log and 'Dev: report:' not in log


def main():
    if len(sys.argv) < 2:
        sys.exit('usage: restore.py <launch tag, e.g. A>')
    tag = sys.argv[1]
    if drv.running():
        sys.exit('GAME RUNNING: close it first (close.py)')
    bk = os.path.join(drv.B, 'backup')
    try:
        man = json.load(open(os.path.join(bk, 'manifest.json'), encoding='utf-8'))
    except OSError:
        sys.exit('no backup in %s (run backup.py before the first launch)' % drv.B)
    G = man['game_dir']
    out = os.path.join(drv.B, tag)
    new = os.path.join(out, 'new')
    os.makedirs(out, exist_ok=True)
    kill_watchers()

    # 2. this launch's logs
    for n in os.listdir(G):
        if n == 'DS2Fix.log' or ROT.match(n):
            shutil.copy2(os.path.join(G, n), os.path.join(out, n))

    # 3. new things, moved aside
    before = set(man['game_list'])
    for n in game_list():
        if n not in before:
            p = os.path.join(G, n)
            if os.path.isfile(p):
                move_aside(p, os.path.join(new, 'game'))
            else:
                print('NEW FOLDER in the game folder (left there):', n)
    for label, d in man['dirs'].items():
        known = set(d['files'])
        for rel in tree_hashes(d['path']) if os.path.isdir(d['path']) else {}:
            if rel not in known:
                move_aside(os.path.join(d['path'], rel), os.path.join(new, label, os.path.dirname(rel)))
    if 'ds2fixbackups' not in man['dirs'] and os.path.isdir(drv.SAVE_BACKUPS):
        move_aside(drv.SAVE_BACKUPS, new)  # the folder itself is new
    zips_before = set(man['desktop_zips'])
    user_zips = set()
    for n in desktop_zips():
        if n not in zips_before:
            if n.startswith('DS2Fix_report_') and not user_export(os.path.join(drv.DESKTOP, n)):
                move_aside(os.path.join(drv.DESKTOP, n), os.path.join(new, 'desktop'))
            elif n.startswith('DS2Fix_report_'):
                # The user played in the test's game and exported a report (2026-12-09): it stays on the Desktop,
                # a copy goes to the work dir. Tell the coordinator: it is a user report to read.
                os.makedirs(os.path.join(new, 'desktop'), exist_ok=True)
                shutil.copy2(os.path.join(drv.DESKTOP, n), os.path.join(new, 'desktop', n))
                user_zips.add(n)
                print('USER EXPORT (the user played in this session; kept on the Desktop, read it):', n)
            else:
                print('NEW ZIP on the Desktop, not ours (left there):', n)

    # 4. put back
    for n, h in man['game_files'].items():
        p = os.path.join(G, n)
        if not os.path.exists(p) or sha(p) != h:
            shutil.copy2(os.path.join(bk, 'game', n), p)
    for label, d in man['dirs'].items():
        for rel, h in d['files'].items():
            p = os.path.join(d['path'], rel)
            if not os.path.exists(p) or sha(p) != h:
                os.makedirs(os.path.dirname(p), exist_ok=True)
                shutil.copy2(os.path.join(bk, 'dirs', label, rel), p)
                print('restored', label, rel)

    # 5. check
    ok = True
    bad = []
    for n, h in list(man['game_files'].items()) + list(man['check_only'].items()):
        p = os.path.join(G, n)
        now = sha(p) if os.path.exists(p) else None
        if now != h:
            bad.append(n)
    for label, d in man['dirs'].items():
        if (tree_hashes(d['path']) if os.path.isdir(d['path']) else {}) != d['files'] and not label == 'ds2fixbackups':
            bad.append(label)
    print('ALL MATCH' if not bad else 'MISMATCH: ' + ', '.join(bad))
    ok &= not bad
    now_list = game_list()
    same = now_list == man['game_list']
    print('SAME FILE SET' if same else 'FILE SET DIFFERS: added %s, missing %s' % (
        sorted(set(now_list) - before), sorted(before - set(now_list))))
    ok &= same
    d = man['dirs'].get('ds2fixbackups')
    if d:
        same = tree_hashes(d['path']) == d['files']
        print('BACKUPS SAME' if same else 'BACKUPS DIFFER')
        ok &= same
    else:
        print('BACKUPS SAME (no DS2Fix backups folder before or after)' if not os.path.isdir(drv.SAVE_BACKUPS)
              else 'BACKUPS DIFFER: the folder is new')
        ok &= not os.path.isdir(drv.SAVE_BACKUPS)
    zips = [z for z in desktop_zips() if z not in user_zips]
    print('SAME ZIPS' + (' (plus %d user export(s), kept)' % len(user_zips) if user_zips else '')
          if zips == man['desktop_zips'] else 'ZIPS DIFFER: %s' % sorted(set(zips) ^ zips_before))
    ok &= zips == man['desktop_zips']
    drv.note('restore %s: %s' % (tag, 'OK' if ok else 'PROBLEMS (see above)'))
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
