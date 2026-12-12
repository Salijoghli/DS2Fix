# python -I tools/session/polematrix.py <pole>[,<pole>...] [--moves m1,m2] [--devs kb,pad] [--modes 00,11] [--clip <move>]
# Pole moves x keyboard / virtual pad x dev polejump=<AB> modes on the running game (start.py left it in the world;
# DS2Fix_padtest at launch for the pad). Per trial: put Death on the pole (pos=, waits for 'PoleClimb Idle'), do the
# move (see act(); default MOVES), log the Traversal states that follow. A pair (00 then 11) that differs is re-run recorded (record.py) unless
# 11 gives JumpBack (the intended change: Jump alone, stick away + Jump). Results: <work>/polematrix.txt.
# Keyboard and pad need separate launches (with DS2Fix_padtest the game uses the pad map; keys don't move Death).
# --modes takes dev polejump values, e.g. 00,11 or 11/1000 (lead ms). Poles: rn1 / rn2 (RN02a pillars 1 / 2, needs Death in Z2_OS_RN02a), rm04 (intro pillar, Z0_CF_Rm04).
import math
import os
import re
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dev  # noqa: E402
import drv  # noqa: E402
import record  # noqa: E402

POLES = {
    'rn1': ('-8608,23328,1360', '-8651,21424,1474'),
    'rn2': ('-8608,25888,1500', '-8651,21424,1474'),
    'rm04': ('21568,4330,-10200', '21951,4058,-10960'),
}
MOVES = ['J', 'Jheld', 'AW', 'TO', 'SL', 'SR', 'AW+J', 'TO+J', 'SL+J', 'SR+J', 'AW>J:0.05', 'AW>J', 'SL>J', 'SR>J']
STATE = re.compile(r"Traversal: #\d+ \+[\d.]+ '([^']+)'")
OUT = os.path.join(drv.work_dir(), 'polematrix.txt')


def out(line):
    print(line, flush=True)
    with open(OUT, 'a', encoding='utf-8') as f:
        f.write(line + '\n')


def devcmd(c):
    if dev.run_one(c, 30) == 2:
        out('DEV FAIL ' + c)


def states_since(n0):
    return STATE.findall(drv.logtext()[n0:])


def on_pole():
    s = STATE.findall(drv.logtext()[-20000:])
    return bool(s) and 'PoleClimb' in s[-1] and 'JumpBack' not in s[-1]


def jump_off(dev_):
    devcmd('polejump=11')
    if dev_ == 'kb':
        drv.tap('space', 200)
    else:
        drv.ptap('a', 200)
    time.sleep(0.6)


def put_on(pole, dev_):
    grab, off = POLES[pole]
    time.sleep(0.3)
    t0 = time.time()
    while time.time() - t0 < 6:  # a fall into a kill region: let the reaper save finish, it teleports him later
        s = STATE.findall(drv.logtext()[-20000:])
        if not s or not s[-1].startswith('KillRegion'):
            break
        time.sleep(0.2)
    for attempt in range(3):
        if on_pole():  # a teleport doesn't take him off a pole: jump off with the help first
            jump_off(dev_)
        n1 = len(drv.logtext())
        devcmd('pos=' + off)  # the catch comes from the teleport's motion: never teleport onto the spot he is on
        t1 = time.time()  # stand there until the traversal chain ends (a chain logs 48 full lines at most)
        while time.time() - t1 < 5 and not re.search(r'chain #\d+ ended', drv.logtext()[n1:]):
            time.sleep(0.1)
        # the side he catches follows his facing: face one fixed way first, so 00 and 11 catch the same side
        ox, oy, oz = (int(c) for c in off.split(','))
        devcmd('face=%d,%d,%d' % (ox + 1000, oy, oz))
        n0 = len(drv.logtext())
        devcmd('pos=' + grab)
        t0 = time.time()
        while time.time() - t0 < 4:
            if 'PoleClimb Idle' in drv.logtext()[n0:]:
                time.sleep(0.25)
                return True
            time.sleep(0.1)
    return False


# Stick directions in the game's stick axes (x right, y back: W = (0, -1)). U/D/L/R are fixed; AW / TO / SL / SR are
# relative to the pole: away (behind Death, the JumpBack direction), toward, and the two sides, from the last
# 'PoleClimb Idle' line's facing and camera yaw (stick angle s = face + 180 - cam -> (-sin s, -cos s)).
FIXED = {'U': (0, -1), 'D': (0, 1), 'L': (-1, 0), 'R': (1, 0)}
REL = {'AW': 0, 'TO': 180, 'SL': 90, 'SR': -90}
IDLE = re.compile(r"'Traversal PoleClimb Idle' at .* face (-?\d+) cam (-?\d+)")


def away_angle():
    m = IDLE.findall(drv.logtext()[-30000:])
    if not m:
        return None
    face, cam = map(float, m[-1])
    return face + 180 - cam


def vec(d):
    if d in FIXED:
        return FIXED[d]
    s = away_angle()
    s = math.radians((s if s is not None else 0) + REL[d])
    return (-math.sin(s), -math.cos(s))


def keys_for(v):
    x, y = v
    k = []
    if x > 0.38: k.append('d')
    if x < -0.38: k.append('a')
    if y < -0.38: k.append('w')
    if y > 0.38: k.append('s')
    return k


def pad_axes(v):
    return 'lx=%.3f+ly=%.3f' % (v[0], -v[1])


def act(dev_, move):
    """J | Jheld | <dir> (hold 0.8 s) | <dir>+J (same frame) | <dir>>J[:<lead s>] (stick first, Jump lead s later,
    default 0.5)."""
    if move in ('J', 'Jheld'):
        hold = 0.15 if move == 'J' else 1.0
        if dev_ == 'kb':
            drv.kdown('space'); time.sleep(hold); drv.kup('space')
        else:
            drv.pad('a'); time.sleep(hold); drv.pad('none')
        return
    m = re.match(r'([A-Z]+)(?:(\+J)|>J(?::([\d.]+))?)?$', move)
    d, same, lead = m.group(1), m.group(2), m.group(3)
    jumpmove = same or '>J' in move
    lead = 0.0 if same else float(lead or 0.5)
    v = vec(d)
    ks = keys_for(v)
    def stick(on, jump):
        if dev_ == 'kb':
            return
        parts = ([pad_axes(v)] if on else []) + (['a'] if jump else [])
        drv.pad('+'.join(parts) or 'none')
    if not jumpmove:
        if dev_ == 'kb':
            for k in ks: drv.kdown(k)
            time.sleep(0.8)
            for k in ks: drv.kup(k)
        else:
            stick(True, False); time.sleep(0.8); stick(False, False)
        return
    if dev_ == 'kb':
        for k in ks: drv.kdown(k)
        if lead: time.sleep(lead)
        drv.kdown('space'); time.sleep(0.15); drv.kup('space'); time.sleep(0.3)
        for k in ks: drv.kup(k)
    else:
        if lead:
            stick(True, False); time.sleep(lead)
        stick(True, True); time.sleep(0.15); stick(True, False); time.sleep(0.3); stick(False, False)


def trial(pole, dev_, move, mode, rec=None):
    if not put_on(pole, dev_):
        return None
    devcmd('polejump=' + mode)
    if rec is not None:
        r = record.Recorder().start()
    n0 = len(drv.logtext())
    act(dev_, move)
    time.sleep(1.5)
    if rec is not None:
        rec.append((mode, r.stop()))
    text = drv.logtext()[n0:]
    s = STATE.findall(text)
    pj = re.findall(r'PoleJump: ([^\n]*)', text)
    return s, pj


def key(s):
    return ' > '.join(x.replace('Traversal ', '') for x in s[:3]) if s else '(none)'


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    opt = {sys.argv[i][2:]: sys.argv[i + 1] for i in range(1, len(sys.argv) - 1) if sys.argv[i].startswith('--')}
    poles = args[0].split(',')
    moves = opt.get('moves', ','.join(MOVES)).split(',')
    devs = opt.get('devs', 'kb,pad').split(',')
    modes = opt.get('modes', '00,11').split(',')
    clipmove = opt.get('clip', 'L>J')
    shots = drv.SHOT_DIR if hasattr(drv, 'SHOT_DIR') else drv.work_dir()
    vids = os.path.join(drv.work_dir(), 'clips')
    for pole in poles:
        for d in devs:
            for m in moves:
                want_clip = d == 'kb' and m == clipmove
                for attempt in range(2):
                    rec = [] if (want_clip or attempt) else None
                    res = {}
                    for mode in modes:
                        res[mode] = trial(pole, d, m, mode, rec)
                    ks = {mo: (key(r[0]) if r else 'NO POLE') for mo, r in res.items()}
                    same = len(set(ks.values())) == 1
                    intended = not same and '11' in ks and ks['11'].startswith('PoleClimb JumpBack')
                    verdict = 'PASS' if same else ('INTENDED' if intended else 'DIFF')
                    pjs = ' | '.join('%s: %s' % (mo, '; '.join(r[1]) if r else '') for mo, r in res.items() if r and r[1])
                    out('%s %s %-5s %-8s %s  %s' % (pole, d, m, verdict,
                                                   '  '.join('%s=[%s]' % kv for kv in ks.items()), pjs[:300]))
                    if rec:
                        name = '%s_%s_%s_%s%s.mp4' % (pole, d, m.replace('>', 'then').replace('+', 'with').replace(':', '_'),
                                                      verdict, '_rerun' if attempt else '')
                        parts = []
                        for mode, fr in rec:
                            parts.append(record.title('%s %s %s polejump=%s' % (pole, d, m, mode), ks.get(mode, ''), 0.8))
                            parts.append(record.resample(fr, 'polejump=%s  %s %s %s' % (mode, pole, d, m), ks.get(mode, '')))
                        record.write_video(os.path.join(vids, name), parts)
                        out('  clip ' + os.path.join(vids, name))
                    if verdict != 'DIFF' or attempt:
                        break
    devcmd('polejump=11')


if __name__ == '__main__':
    main()
