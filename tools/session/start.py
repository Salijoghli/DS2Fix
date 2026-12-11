# python -I tools/session/start.py <tag> [--menu] : one launch of a session, up to the world (or the title menu).
#   Write the flag files (DS2Fix_devtest, DS2Fix_<probe>test) into the game folder first; without a DS2Fix_devtest a
#   plain "god=1" one is written; "listen=1" is added (dev.py's commands mid-session). Then: watcher (watch.py <tag>) in the background, launch through Steam, wait for
#   "Menu: ready", tap into the world (stop at the title menu with --menu, e.g. for modmenutest -Attach -Title),
#   screenshot <tag>_inworld, print the key log lines. The game keeps running: drive it, then close.py, restore.py.
# The gamelock: set DS2_LOCK_TAG to the tag you took it with (lock.py take <tag>); launch refuses (exit 6) a lock held
# by another owner, or held while no tag is given; a free lock is taken (release it after restore: lock.py release).
# Exit codes: 0 ok, 1 game already running or launch timeout, 2 no game (Cloud Conflict dialog?), 4 crash, 5 never got
# into the world or NO_LAUNCH, 6 the gamelock is another owner's.
import os
import re
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drv  # noqa: E402

KEY_LINES = r'Where:|Dev: |DevTest|patches:|Cloud|Conflict|RESULT|WARNING|ERROR|CRASH|NOT installed|NOT applied'


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    if not args:
        sys.exit('usage: start.py <launch tag, e.g. A> [--menu]')
    tag = args[0]
    to_menu = '--menu' in sys.argv
    if drv.running():
        print('GAME RUNNING: close it first')
        sys.exit(1)
    if not os.path.exists(os.path.join(drv.B, 'backup', 'manifest.json')):
        sys.exit('no backup in %s: run backup.py first (once per session)' % drv.B)
    drv.ensure_dirs()
    dt = os.path.join(drv.G, 'DS2Fix_devtest')
    if not os.path.exists(dt):
        with open(dt, 'w') as f:
            f.write('god=1\n')
    if 'listen=1' not in open(dt, encoding='utf-8', errors='replace').read().split():
        with open(dt, 'a') as f:  # dev.py sends mid-session commands through DS2Fix_devcmd
            f.write('\nlisten=1\n')
    flags = sorted(n for n in os.listdir(drv.G) if re.match(r'DS2Fix_\w+test$', n))
    for n in flags:
        print('%s: %s' % (n, open(os.path.join(drv.G, n), errors='replace').read().strip().replace('\n', '; ')[:300]))
    w = subprocess.Popen([sys.executable, '-I', os.path.join(drv.HERE, 'watch.py'), tag],
                         stdout=open(os.path.join(drv.B, 'watch_%s.out' % tag), 'w'), stderr=subprocess.STDOUT,
                         creationflags=0x00000008 | 0x00000200)  # DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP
    drv.note('launch %s: watcher pid %d, flags %s' % (tag, w.pid, ', '.join(flags)))
    r = drv.launch(r'Menu: ready', 240)
    if r == 3:
        sys.exit(1)
    if r:
        sys.exit(r)
    if not to_menu:
        r = drv.ingame()
        if r:
            sys.exit(r)
        time.sleep(4)
        drv.grab('%s_inworld' % tag)
    for line in drv.logtext().splitlines():
        if re.search(KEY_LINES, line):
            print(line[:300])


if __name__ == '__main__':
    main()
