# python -I tools/session/dev.py "<command>" ["<command>" ...] [--timeout <s>] : run dev toolkit commands mid-session,
# one at a time, and print the Dev:/Where: lines each one logged.
#
# No clicking: the commands go through the file DS2Fix_devcmd in the game folder, which the dev toolkit reads when the
# launch's DS2Fix_devtest had `listen=1` (start.py adds it; the log says "Dev: listening for commands in
# DS2Fix_devcmd"). Each command is written on its own and the script waits for "Dev: DS2Fix_devcmd done" before the
# next. A ';'-joined argument is split into its commands. (Typing into F2 > Dev > Command is not used any more: F2
# reopens on the tab it was left on, and in run35 the click meant for the command field moved the Graphics tab's
# Ambient occlusion slider, which F2 then saved into DS2Fix.ini.)
#
# Exit codes: 0 every command ran without a failure, 1 a command logged a failure, 2 no listener in this launch or a
# command was not taken / not finished within the timeout (default 240 s each: a goto or boss can take a while).
import os
import re
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drv  # noqa: E402

LISTEN = 'Dev: listening for commands in DS2Fix_devcmd'
DONE = re.compile(r'Dev: DS2Fix_devcmd done \((\d+) command\(s\), (\d+) failure\(s\)\)')


def commands(argv):
    out = []
    for a in argv:
        for part in re.split(r'[;\r\n]+', a):
            part = part.strip()
            if part:
                out.append(part)
    return out


def run_one(cmd, timeout):
    path = os.path.join(drv.G, 'DS2Fix_devcmd')
    t0 = time.time()
    while os.path.exists(path):  # an earlier command not taken yet
        if time.time() - t0 > 15:
            print('DS2Fix_devcmd from before is still there: the gameplay HUD is not up (menu, pause, loading?)')
            return 2
        time.sleep(0.25)
    n0 = len(drv.logtext())
    tmp = path + '.tmp'
    with open(tmp, 'w', encoding='utf-8') as f:
        f.write(cmd + '\n')
    os.replace(tmp, path)  # whole file at once: the game never reads half a command
    drv.note('dev: %s' % cmd)
    t0 = time.time()
    taken = False
    while time.time() - t0 < timeout:
        new = drv.logtext()[n0:]
        m = DONE.search(new)
        if m:
            for line in new.splitlines():
                if ('Dev:' in line or 'Where:' in line) and 'DS2Fix_devcmd' not in line:
                    print(line[:300])
            print('%s -> %s' % (cmd, 'ok' if m.group(2) == '0' else 'FAILED'))
            return 0 if m.group(2) == '0' else 1
        if not taken and not os.path.exists(path):
            taken = True
        if not taken and time.time() - t0 > 15:
            print('%s: not taken within 15 s: the gameplay HUD is not up (close menus / the pause menu)' % cmd)
            try:
                os.remove(path)
            except OSError:
                pass
            return 2
        if not drv.running():
            print('%s: the game is gone' % cmd)
            return 2
        time.sleep(0.25)
    print('%s: no "DS2Fix_devcmd done" within %d s (still running? see the log)' % (cmd, timeout))
    return 2


def main():
    argv = sys.argv[1:]
    timeout = 240
    if '--timeout' in argv:
        i = argv.index('--timeout')
        timeout = float(argv[i + 1])
        del argv[i:i + 2]
    cmds = commands(argv)
    if not cmds:
        sys.exit('usage: dev.py "<command>" ["<command>" ...] [--timeout <s>]')
    if LISTEN not in drv.logtext():
        print('this launch does not listen for DS2Fix_devcmd: put a line "listen=1" into DS2Fix_devtest before the '
              'launch (start.py adds it) - or use the commands in DS2Fix_devtest at launch')
        sys.exit(2)
    worst = 0
    for c in cmds:
        r = run_one(c, timeout)
        worst = max(worst, r)
        if r == 2:
            break
    sys.exit(worst)


if __name__ == '__main__':
    main()
