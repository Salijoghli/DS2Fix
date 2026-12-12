# python -I tools/session/watch.py <tag> : background watcher for one launch (start.py starts it).
#   - a screenshot at every probe "<Name>Test: SHOT <name>" line: <shots>/<tag>_<probe>_<name>.jpg
#   - a screenshot for every file put into <work>/snap/ (named after the file; the file is removed)
#   Screenshots are the game's own picture (drv.grab_image: DS2Fix captures it), so the game stays in the background
#   and other windows in front don't matter. It never brings the game to the front.
#   - exits on its own a few seconds after the game is gone; writes <work>/watcher_<tag>.pid (restore.py stops it)
import os
import queue
import re
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drv  # noqa: E402

# Seconds to wait after a SHOT line before grabbing, per probe (the frame the probe set up must be on screen).
DELAY = {'JumpTest': 0.0, 'JumpCamTest': 0.0, 'BarsTest': 0.8}
DEFAULT_DELAY = 0.5


def grab(saveq, name, what):
    try:
        saveq.put((name, drv.grab_image()))
        drv.note(what, name)
    except RuntimeError as e:
        drv.note(what, name, 'FAILED:', e)


def main():
    tag = sys.argv[1] if len(sys.argv) > 1 else 'X'
    drv.ensure_dirs()
    snapdir = os.path.join(drv.B, 'snap')
    os.makedirs(snapdir, exist_ok=True)
    with open(os.path.join(drv.B, 'watcher_%s.pid' % tag), 'w') as f:
        f.write(str(os.getpid()))
    rx = re.compile(r'(\w+Test): SHOT (\S+)')
    saveq = queue.Queue()

    def saver():
        while True:
            item = saveq.get()
            if item is None:
                return
            name, im = item
            p = os.path.join(drv.SHOTS, name + '.jpg')
            k = 1
            while os.path.exists(p):
                k += 1
                p = os.path.join(drv.SHOTS, '%s_%d.jpg' % (name, k))
            im.save(p, 'JPEG', quality=85)

    th = threading.Thread(target=saver, daemon=True)
    th.start()

    t_end = time.time() + 4 * 3600
    pos = 0
    buf = ''
    seen_game = False
    lastchk = 0
    t_start = time.time()
    while time.time() < t_end:
        try:
            with open(drv.LOG, 'rb') as f:
                f.seek(0, 2)
                if f.tell() < pos:  # a new launch started a new log
                    pos = 0
                f.seek(pos)
                data = f.read()
                pos += len(data)
            buf += data.decode('utf-8', 'replace')
        except OSError:
            pass
        lines = buf.split('\n')
        buf = lines[-1]
        for ln in lines[:-1]:
            m = rx.search(ln)
            if m and seen_game:
                d = DELAY.get(m.group(1), DEFAULT_DELAY)
                if d:
                    time.sleep(d)
                name = '%s_%s_%s' % (tag, m.group(1)[:-4].lower(), m.group(2))
                grab(saveq, name, 'shot')
        for fn in sorted(os.listdir(snapdir)):
            os.remove(os.path.join(snapdir, fn))
            grab(saveq, '%s_%s' % (tag, fn), 'snap')
        now = time.time()
        if now - lastchk > 3:
            lastchk = now
            if drv.running():
                if not seen_game:
                    # Only SHOT lines of this launch: skip what the log held before the game was seen.
                    seen_game = True
            elif seen_game:
                time.sleep(3)
                if not drv.running():
                    break
            elif now - t_start > 300:
                drv.note('watcher %s: no game within 5 minutes' % tag)
                break
        time.sleep(0.03)
    saveq.put(None)
    th.join()
    try:
        os.remove(os.path.join(drv.B, 'watcher_%s.pid' % tag))
    except OSError:
        pass
    drv.note('watcher exit', tag)


if __name__ == '__main__':
    main()
