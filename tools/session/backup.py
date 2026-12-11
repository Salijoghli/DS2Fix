# python -I tools/session/backup.py : back up everything a test session can change, ONCE per session (before launch A).
#
# Picks the work dir (DS2_WORK, else a new build/session/session-<date>[-n], remembered in build/session/current for
# the other scripts) and writes <work>/backup/:
#   game/       DS2Fix.ini, DS2Fix.ini.bak, DS2Fix.log, every rotated DS2Fix.<n>.log, every DS2Fix_crash_<date>.dmp
#               (DS2Fix keeps the newest 5: a dump written in a test launch deletes the player's oldest one)
#   dirs/<label>/  full copies of: both save slot folders (Documents\My Games\Darksiders2\<id>, Steam userdata remote),
#               %LOCALAPPDATA%\Darksiders2 (options.dopt, controls), Documents\My Games\Darksiders2\DS2Fix backups
#   manifest.json  SHA-256 of every file above, dinput8.dll and DS2Fix_crash.dmp (checked, not restored), the game
#               folder's file list, the Desktop's *.zip list
# The gamelock: with DS2_LOCK_TAG set, takes it for that tag (re-entrant); refuses while another owner holds it (it
# would back up their session's state). Without a tag a free lock stays free (drv.launch takes it).
# Refuses while Darksiders2.exe runs, and when the work dir already has a backup (restore.py puts it back after each
# launch; a second backup would capture the session's own changes).
import datetime
import hashlib
import json
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drv  # noqa: E402

ROT = re.compile(r'^DS2Fix\.\d+\.log$', re.I)
DUMPS = re.compile(r'^DS2Fix_crash_.+\.dmp$', re.I)  # rotated crash dumps (newest 5 kept by DS2Fix)
GAME_FILES = ['DS2Fix.ini', 'DS2Fix.ini.bak', 'DS2Fix.log']
CHECK_ONLY = ['dinput8.dll', 'DS2Fix_crash.dmp']


def sha(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def tree_hashes(root):
    out = {}
    for d, _, files in os.walk(root):
        for n in files:
            p = os.path.join(d, n)
            out[os.path.relpath(p, root).replace('\\', '/')] = sha(p)
    return out


def mirrored_dirs():
    """(label, path) of every folder copied whole."""
    out = list(drv.save_dirs())
    if os.path.isdir(drv.LOCAL):
        out.append(('local', drv.LOCAL))
    if os.path.isdir(drv.SAVE_BACKUPS):
        out.append(('ds2fixbackups', drv.SAVE_BACKUPS))
    return out


def game_list():
    # drv.CANCEL_FLAG stays where it is (a launch the driver gave up on: a late start must still find it).
    return sorted(n for n in os.listdir(drv.G) if n != drv.CANCEL_FLAG)


def desktop_zips():
    try:
        return sorted(n for n in os.listdir(drv.DESKTOP) if n.lower().endswith('.zip'))
    except OSError:
        return []


def game_files():
    return [n for n in game_list() if n in GAME_FILES or ROT.match(n) or DUMPS.match(n)]


def main():
    if drv.running():
        sys.exit('GAME RUNNING: close it first (never back up or restore while it runs)')
    tag = drv.lock_tag()
    state, _, line = drv.lock_status(tag)
    if state == 'free' and tag:
        ok, line = drv.take_lock(tag)
        state = 'mine' if ok else 'held'
    if state not in ('free', 'mine'):
        sys.exit('REFUSED: %s. Wait for it (lock.py take <tag> --wait), or set DS2_LOCK_TAG to your tag.' % line)
    print(line)
    work = os.environ.get('DS2_WORK')
    if not work:
        base = os.path.join(drv.REPO, 'build', 'session', 'session-' + datetime.date.today().isoformat())
        work, n = base, 1
        while os.path.exists(os.path.join(work, 'backup', 'manifest.json')):
            n += 1
            work = '%s-%d' % (base, n)
    bk = os.path.join(work, 'backup')
    if os.path.exists(os.path.join(bk, 'manifest.json')):
        sys.exit('this work dir already has a backup (%s): back up once per session' % bk)
    if os.path.exists(bk):
        shutil.rmtree(bk)  # a half-made backup of an aborted run (no manifest)
    os.makedirs(os.path.join(bk, 'game'))
    os.makedirs(os.path.dirname(drv.CURRENT), exist_ok=True)
    with open(drv.CURRENT, 'w', encoding='utf-8') as f:
        f.write(os.path.abspath(work) + '\n')

    man = {'game_dir': drv.G, 'game_files': {}, 'check_only': {}, 'dirs': {}, 'game_list': game_list(),
           'desktop_zips': desktop_zips(), 'made': datetime.datetime.now().isoformat(timespec='seconds')}
    for n in game_files():
        src = os.path.join(drv.G, n)
        shutil.copy2(src, os.path.join(bk, 'game', n))
        man['game_files'][n] = sha(src)
    for n in CHECK_ONLY:
        p = os.path.join(drv.G, n)
        man['check_only'][n] = sha(p) if os.path.exists(p) else None
    for label, path in mirrored_dirs():
        dst = os.path.join(bk, 'dirs', label)
        shutil.copytree(path, dst)
        hashes = tree_hashes(path)
        if tree_hashes(dst) != hashes:
            sys.exit('COPY DIFFERS for %s: stop, nothing was launched' % label)
        man['dirs'][label] = {'path': path, 'files': hashes}
    with open(os.path.join(bk, 'manifest.json'), 'w', encoding='utf-8') as f:
        json.dump(man, f, indent=1)

    print('work dir:', os.path.abspath(work))
    print('shots:   ', os.environ.get('DS2_SHOTS') or os.path.join(drv.REPO, 'build', 'shots', os.path.basename(os.path.normpath(work))))
    print('game files: %s' % ', '.join(man['game_files']))
    for label, d in man['dirs'].items():
        print('%-14s %3d files  %s' % (label, len(d['files']), d['path'] if not label.startswith(('docs', 'steam')) else '(save slots)'))
    print('desktop zips: %d, game folder entries: %d' % (len(man['desktop_zips']), len(man['game_list'])))
    print('BACKUP OK')


if __name__ == '__main__':
    main()
