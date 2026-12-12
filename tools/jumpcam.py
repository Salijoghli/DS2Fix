# python -I tools/jumpcam.py <DS2Fix_jumpcam.csv> [out.md]
#   Per-case numbers from jumpcamtest's camera rows (src/jumpcamtest.h): the rendered camera after the jump hold
#   (before the height / side offset) against Death's focus point, for each mode (off / hold).
#   rise       Death's highest point above where he stood (units)
#   camZ       camera height range over the case (units); camPitch pitch range (deg)
#   lagXY      range of the camera's horizontal distance to Death (units: how much it trails / catches up sideways)
#   stepZ/P    largest one-frame change of camera height / pitch; snaps = one-frame steps over 3 units or 1 deg that
#              are 3x the steps around them (fall: the teleport's first 0.3 s left out)
#   land       time Death touched down (s), catchup = time after it until the camera height above Death and the pitch
#              stay within 1 unit / 0.3 deg of their end values ("moving" = still moving at the end of the case)
#   shakeZ/P   largest deviation from a 7-frame running mean in the 0.6 s after landing (the landing shake)
#   frame      Death's place in the view, degrees above (+) / below the view centre: min..max
#   release    hold only: the landing (the hold's last end) and the rendered camera against the game's there
#              (offset Z units / P deg), catch = time until it stays within 2 units / 1 deg of the game's camera
#   stepAir    largest one-frame change of the rendered pitch / height from the start to landing
#   stepCatch  ... in the 1.5 s after landing (the catch-up; for off the game's own landing)
# --table: one line per case and mode for the report (landing offset, catch-up, biggest steps).
import csv
import math
import sys
from collections import OrderedDict, defaultdict


def mean(v):
    return sum(v) / len(v) if v else 0.0


def analyse(rows, case):
    t = [r['t'] for r in rows]
    hz = [r['hz'] for r in rows]
    hp = [r['hpitch'] for r in rows]
    fz = [r['fz'] for r in rows]
    n = len(rows)
    out = {}
    start = 0
    if case == 'fall':  # the teleport up: leave out its first frames
        start = next((i for i, x in enumerate(t) if x >= 0.3), 0)
    ground0 = mean(fz[:3])
    tail = [i for i in range(n) if t[i] >= t[-1] - 0.4]
    groundEnd = mean([fz[i] for i in tail])
    out['rise'] = max(fz[start:]) - ground0 if case != 'fall' else max(fz[start:]) - groundEnd
    out['camZ'] = max(hz[start:]) - min(hz[start:])
    out['camPitch'] = max(hp[start:]) - min(hp[start:])
    d = [math.hypot(r['hx'] - r['fx'], r['hy'] - r['fy']) for r in rows]
    out['lagXY'] = max(d[start:]) - min(d[start:])
    stepZ = [abs(hz[i] - hz[i - 1]) for i in range(1, n)]
    stepP = [abs(hp[i] - hp[i - 1]) for i in range(1, n)]
    out['stepZ'] = max(stepZ[start:] or [0])
    out['stepP'] = max(stepP[start:] or [0])
    snaps = []
    for steps, lim, what in ((stepZ, 3.0, 'z'), (stepP, 1.0, 'p')):
        for i in range(max(start, 1), len(steps)):
            around = steps[max(0, i - 5):i] + steps[i + 1:i + 6]
            ref = sorted(around)[len(around) // 2] if around else 0
            if steps[i] > lim and steps[i] > 3 * ref:
                snaps.append('%s%.1f@%.2f' % (what, steps[i], t[i + 1]))
    out['snaps'] = snaps
    # Landing: the end of the last stretch with Death above the ground he ends on.
    air = [fz[i] - groundEnd > 4 for i in range(n)]
    land = None
    for i in range(n - 1, start, -1):
        if air[i]:
            land = i + 1 if i + 1 < n else None
            break
    out['land'] = t[land] if land is not None else None
    rel = [hz[i] - fz[i] for i in range(n)]
    endRel, endP = mean([rel[i] for i in tail]), mean([hp[i] for i in tail])
    if land is not None:
        settled = None
        for i in range(n - 1, land - 1, -1):
            if abs(rel[i] - endRel) > 1.0 or abs(hp[i] - endP) > 0.3:
                settled = i + 1
                break
        if settled is None:
            settled = land
        # still moving at the end: the last 0.4 s change more than the limits
        tailMove = max(rel[i] for i in tail) - min(rel[i] for i in tail) > 1.0 or \
            max(hp[i] for i in tail) - min(hp[i] for i in tail) > 0.3
        out['catchup'] = 'moving' if tailMove else (t[settled] - t[land] if settled < n else 0.0)
        win = [i for i in range(n) if t[land] <= t[i] <= t[land] + 0.6]

        def hf(v):
            m = 0.0
            for i in win:
                a = v[max(0, i - 3):i + 4]
                m = max(m, abs(v[i] - mean(a)))
            return m
        out['shakeZ'] = hf(hz)
        out['shakeP'] = hf(hp)
        gz = [r['gz'] for r in rows]
        gp = [r['gpitch'] for r in rows]
        out['gameShakeZ'] = hf(gz)
        out['gameShakeP'] = hf(gp)
    fr = []
    for r in rows[start:]:
        h = max(1.0, math.hypot(r['fx'] - r['hx'], r['fy'] - r['hy']))
        fr.append(math.degrees(math.atan2(r['fz'] - r['hz'], h)) - r['hpitch'])
    out['frame'] = (min(fr), max(fr))
    # Release (hold): the last hold end.
    rl = None
    for i in range(1, n):
        if rows[i - 1]['holding'] and not rows[i]['holding']:
            rl = i
    li = rl if rl is not None else land
    if li is not None:
        gz = [r['gz'] for r in rows]
        gp = [r['gpitch'] for r in rows]
        out['offZ'] = hz[li] - gz[li] if rl is not None else 0.0
        out['offP'] = hp[li] - gp[li] if rl is not None else 0.0
        caught = t[li]
        for i in range(li, n):
            if abs(hz[i] - gz[i]) > 2.0 or abs(hp[i] - gp[i]) > 1.0:
                caught = t[i + 1] if i + 1 < n else None
        out['catch'] = None if caught is None else caught - t[li]
        a0 = max(start, 1)
        out['stepAirP'] = max([abs(hp[i] - hp[i - 1]) for i in range(a0, li)] or [0])
        out['stepAirZ'] = max([abs(hz[i] - hz[i - 1]) for i in range(a0, li)] or [0])
        win = [i for i in range(max(li, 1), n) if t[i] <= t[li] + 1.5]
        out['stepCatchP'] = max([abs(hp[i] - hp[i - 1]) for i in win] or [0])
        out['stepCatchZ'] = max([abs(hz[i] - hz[i - 1]) for i in win] or [0])
        out['li'] = t[li]
    out['held'] = sum(r['holding'] for r in rows)
    out['rel'] = sum(r['releasing'] for r in rows)
    out['dur'] = t[-1]
    return out


def fmt(o):
    land = '%.2f' % o['land'] if o['land'] is not None else '-'
    cu = o.get('catchup')
    cu = '-' if cu is None else cu if isinstance(cu, str) else '%.2f' % cu
    shake = '%.1f/%.2f (game %.1f/%.2f)' % (o['shakeZ'], o['shakeP'], o['gameShakeZ'], o['gameShakeP']) \
        if 'shakeZ' in o else '-'
    return ('rise %.0f, camZ %.1f, pitch %.1f, lagXY %.0f, step %.1f/%.2f, snaps %s, land %s, catchup %s, shake %s, '
            'frame %+.0f..%+.0f, held %d rel %d' % (
                o['rise'], o['camZ'], o['camPitch'], o['lagXY'], o['stepZ'], o['stepP'],
                ' '.join(o['snaps']) or '0', land, cu, shake, o['frame'][0], o['frame'][1], o['held'], o['rel']))


def row(case, mode, o):
    if 'li' not in o:
        return '| %s | %s | no landing | | | |' % (case, mode)
    cu = o['catch']
    cu = 'not within the case' if cu is None else '%.2f s' % cu
    return '| %s | %s | %+.1f u / %+.1f deg | %s | %.2f u / %.2f deg | %.2f u / %.2f deg |' % (
        case, mode, o['offZ'], o['offP'], cu, o['stepAirZ'], o['stepAirP'], o['stepCatchZ'], o['stepCatchP'])


def main():
    table = '--table' in sys.argv
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    path = args[0]
    groups = OrderedDict()
    with open(path, newline='') as f:
        for r in csv.DictReader(f):
            key = (r['rep'], r['mode'], r['case'])
            for k in r:
                if k not in ('rep', 'mode', 'case'):
                    r[k] = float(r[k])
            groups.setdefault(key, []).append(r)
    lines = []
    bycase = defaultdict(list)
    for (rep, mode, case), rows in groups.items():
        rows.sort(key=lambda r: r['t'])
        bycase[case].append((rep, mode, analyse(rows, case), rows))
    if table:
        lines.append('| case | mode | landing offset (rendered - game) | catch-up | biggest step in air | '
                     'biggest step after landing |')
        lines.append('|---|---|---|---|---|---|')
        for case, items in bycase.items():
            for rep, mode, o, _ in items:
                lines.append(row(case + ' r' + rep, mode, o))
        lines.append('')
    for case, items in bycase.items():
        lines.append('## %s' % case)
        for rep, mode, o, _ in items:
            lines.append('- r%s %-5s %s' % (rep, mode, fmt(o)))
        lines.append('')
    text = '\n'.join(lines)
    print(text)
    if len(args) > 1:
        with open(args[1], 'w') as f:
            f.write(text)


if __name__ == '__main__':
    main()
