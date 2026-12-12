# python -I tools/session/f2bundle.py <phase>[,<phase>...] : the F2 Testing switch checks of work/f2bundle, scripted
# (start.py <tag> --menu first; DS2Fix_padtest at launch for the pad phases). Results: <work>/results.txt.
# Phases:
#   video     NG+ save at the title: Continue, then each key once during the opening story video (Esc, Space, pad
#             Start, Enter, left click, pad A), what it did; then drv.ingame() and the time to 'HUD: in world'
#   ingame    drv.ingame() only
#   swing     two swingtest rounds (DS2Fix_swingtest at launch, RN02a): animwindow=0 round, then animwindow=1 (dev
#             winhitch=150 set in DS2Fix_devtest: a long frame right before the hook release window)
#   guardpad  Esc / Start guard with the virtual pad's Start (Z2_MD2_Rm14 scene), pad A skip
#   guardkey  the same with the keyboard's Esc, Space skip
#   rail      Z2_MD2_Rm03 walkway rail camera (TrackCameraState), camera offset off / on
#   tpslash   Teleport Slash at the Z2_MD2_Rm14 mummies, locked on, Death raised by dz before the cast, off / on
import os
import re
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dev  # noqa: E402
import drv  # noqa: E402

OUT = os.path.join(drv.work_dir(), 'results.txt')
SCENE = 'Z2_MD2_Rm14_Cine'  # 8.0 s, Rm14's puzzle scene (its level script's follow-up does not run)
SCENE_LEN = 8.0
INTERESTING = re.compile(r'GameState: menu window|CutsceneSkip|Video|video|Intro|Bink|prompt|Paused|HUD: in world')


def out(line):
    print(line, flush=True)
    with open(OUT, 'a', encoding='utf-8') as f:
        f.write(line + '\n')


def mark():
    return len(drv.logtext())


def since(n0, rx=None):
    lines = drv.logtext()[n0:].splitlines()
    return [ln for ln in lines if rx is None or re.search(rx, ln)]


def devc(c, timeout=60):
    r = dev.run_one(c, timeout)
    if r:
        out('DEV %s -> %d' % (c.replace('\n', '; '), r))
    return r


def window():
    w = re.findall(r'GameState: menu window: (\S+)', drv.logtext())
    return w[-1] if w else ''


def unpause():
    for _ in range(3):
        time.sleep(0.4)
        if window() != 'ui_core/pausemenu':
            return
        drv.tap('esc', 120)
        time.sleep(1.0)
        if window() != 'ui_core/pausemenu':
            return
        drv.ptap('b')
        time.sleep(1.0)


# ---- the opening story video (NG+ save)
def video():
    t0 = time.time()
    while time.time() - t0 < 120:
        if window() == 'ui_core/videosubtitles':
            break
        if 'HUD: in world' in drv.logtext():
            out('video: SKIP no story video (in world already)')
            return
        drv.tap('space', 120)
        time.sleep(1.5)
    else:
        out('video: SKIP the video window never came')
        return
    time.sleep(3)
    drv.grab('V_video')
    keys = [('esc', lambda: drv.tap('esc', 120)), ('space', lambda: drv.tap('space', 120)),
            ('pad start', lambda: drv.ptap('start')), ('enter', lambda: drv.tap('enter', 120)),
            ('left click', lambda: drv.click('lmb')), ('pad a', lambda: drv.ptap('a'))]
    for name, press in keys:
        if window() != 'ui_core/videosubtitles':
            out('video: %s not tried: the video window is gone (window %s)' % (name, window()))
            continue
        n0 = mark()
        press()
        time.sleep(1.5)
        shot = 'V_' + name.replace(' ', '_')
        drv.grab(shot)
        lines = since(n0, INTERESTING)
        w = window()
        what = ('pause menu opened' if w == 'ui_core/pausemenu' else
                'video skipped / gone' if w != 'ui_core/videosubtitles' else
                'skip prompt' if any('prompt' in ln.lower() for ln in lines) else 'nothing in the log')
        out('video: %s -> %s (window %s; shot %s)' % (name, what, w, shot))
        for ln in lines[:12]:
            out('    ' + ln[:260])
        if w == 'ui_core/pausemenu':  # close it the way it opened, then on
            n1 = mark()
            press()
            time.sleep(1.5)
            out('video: %s again -> window %s %s' % (name, window(), since(n1, r'GameState: menu window')))
            if window() == 'ui_core/pausemenu':
                unpause()
        time.sleep(2.5)
    ingame()


def ingame():
    t0 = time.time()
    r = drv.ingame()
    out('ingame: %s after %.1f s (driver skip of the video included)' % ('in world' if r == 0 else 'FAILED %d' % r,
                                                                         time.time() - t0))


# ---- swing (animwindow)
def swing():
    content = open(os.path.join(drv.work_dir(), 'swingtest.txt'), encoding='utf-8').read()
    t0 = time.time()
    while time.time() - t0 < 90 and not re.search(r'SwingTest: starting', drv.logtext()):
        if window() == 'ui_core/infodialog':  # gear=deathgrip's new-item popup halts the game
            drv.tap('space', 120)
        time.sleep(1)
    for rnd, on in ((1, 0), (2, 1)):
        n0 = 0 if rnd == 1 else mark()
        if rnd == 2:
            devc('animwindow=%d' % on)
            with open(os.path.join(drv.G, 'DS2Fix_swingtest'), 'w', encoding='utf-8') as f:
                f.write(content)
        m = drv.wait_log(r'SwingTest: RESULT[^\n]*', 360, since=n0)
        lines = since(n0)
        hitches = [ln for ln in lines if 'AnimWindow: test hitch' in ln]
        crossed = [ln for ln in lines if 'stepped over in one frame' in ln]
        grabs = len([ln for ln in lines if "-> 'Traversal BeamNub Grab Ceiling'" in ln])
        exits = re.findall(r"'Traversal BeamNub Grab Ceiling' -> '([^']+)'", '\n'.join(lines))
        jumps = len([x for x in exits if 'CeilingJump' in x])
        out('swing round %d animwindow=%d: %s' % (rnd, on, m.group(0) if m else 'NO RESULT'))
        out('    grabs %d, released into CeilingJump %d, other exits %s, test hitches %d, crossings %d (%s)' % (
            grabs, jumps, [x for x in exits if 'CeilingJump' not in x], len(hitches), len(crossed),
            ', '.join(ln.split(': ', 1)[-1][-40:] for ln in crossed[:12])))
    devc('winhitch=0')


# ---- Esc / Start guard
def scene_start():
    n0 = mark()
    devc('scene=' + SCENE)
    m = drv.wait_log(r'CutsceneSkip: scene %s started[^\n]*' % SCENE, 10, since=n0)
    if not m:
        out('guard: scene did not start: %s' % since(n0, r'Dev:|CutsceneSkip')[-3:])
        return None, None
    hold = re.search(r'skippable from ([\d.]+) s', m.group(0))
    return time.time() - 0.3, float(hold.group(1)) if hold else 0.0


def guard_case(label, down, up, sw):
    devc('sw=endguard=%d' % sw)
    t0, _ = scene_start()
    if t0 is None:
        return
    time.sleep(max(0, t0 + SCENE_LEN - 2.5 - time.time()))
    down()
    time.sleep(max(0, t0 + SCENE_LEN + 1.5 - time.time()))
    n0 = mark()
    up()
    time.sleep(2.0)
    lines = since(n0, r'GameState: menu window|CutsceneSkip|kept')
    paused = window() == 'ui_core/pausemenu' or any('ui_core/pausemenu' in ln for ln in lines)
    drv.grab('G_%s_sw%d' % (label, sw))
    out('guard %s held across the scene end, switch %s: %s' % (label, 'on' if sw else 'off',
                                                                'PAUSE MENU opened' if paused else 'no pause menu'))
    for ln in lines[:6]:
        out('    ' + ln[:240])
    unpause()
    if sw:  # a fresh press afterwards must still pause
        time.sleep(1.5)
        n1 = mark()
        down()
        time.sleep(0.15)
        up()
        time.sleep(1.8)
        lines = since(n1, r'GameState: menu window|CutsceneSkip')
        paused = window() == 'ui_core/pausemenu' or any('ui_core/pausemenu' in ln for ln in lines)
        out('guard %s fresh press after the scene (switch on): %s' % (label, 'PAUSE MENU opened' if paused else 'NO pause menu'))
        for ln in lines[:4]:
            out('    ' + ln[:240])
        unpause()
    time.sleep(1.5)


def skip_case(label, press):
    devc('sw=endguard=1')
    t0, hold = scene_start()
    if t0 is None:
        return
    time.sleep(max(0, t0 + max(1.5, hold + 0.4) - time.time()))
    n0 = mark()
    press()
    m = drv.wait_log(r'CutsceneSkip: skipped[^\n]*', 4, since=n0)
    time.sleep(1.5)
    paused = any('ui_core/pausemenu' in ln for ln in since(n0))
    out('guard skip with %s: %s%s' % (label, m.group(0)[:200] if m else 'NOT skipped', '; PAUSE MENU opened' if paused else ''))
    unpause()
    time.sleep(max(0, t0 + SCENE_LEN + 1 - time.time()))


def guard(kind):
    devc('goto=Z2_MD2_Rm14/7088,-3326,-8270', 120)
    devc('heal')
    time.sleep(2)
    if kind == 'pad':
        dn, upf = (lambda: drv.pad('start')), (lambda: drv.pad(''))
        guard_case('padstart', dn, upf, 0)
        guard_case('padstart', dn, upf, 1)
        skip_case('pad A', lambda: drv.ptap('a'))
    dn, upf = (lambda: drv.kdown('esc')), (lambda: drv.kup('esc'))
    guard_case('esc', dn, upf, 0)
    guard_case('esc', dn, upf, 1)
    skip_case('Space', lambda: drv.tap('space', 120))
    devc('endguard')


# ---- rail camera
def camoff(tag):
    n0 = mark()
    devc('camoff')
    m = re.search(r'camoff: [^\n]*', drv.logtext()[n0:])
    out('rail %s: %s' % (tag, m.group(0) if m else '?'))


def rail():
    devc('goto=Z2_MD2_Rm03/6450,-6990,-6110', 120)
    devc('set=Camera/Height=28')
    devc('set=Camera/Side=20')
    devc('sw=railoffset=1')
    n0 = mark()
    hold = 'walk=6800,-6750,-6105/2.5'  # Death held at that spot (no ground under the walkway's camera path)
    seq = ['pos=6500,-6950,-6105', 'walk=6800,-6750,-6105/1.0', hold, 'camoff', 'sw=railoffset=0', hold, 'camoff',
           'sw=railoffset=1', hold, 'camoff', 'walk=6450,-6990,-6105/1.0', 'walk=6450,-6990,-6105/2.5', 'camoff']
    devc('camoff')
    devc('\n'.join(seq), 60)
    for ln in since(n0, r'camoff:|Camera: camera state|moving platform|lift ride|sw railoffset'):
        out('rail: ' + ln[:240])
    devc('set=Camera/Height=0')
    devc('set=Camera/Side=0')


# ---- Teleport Slash
def tpslash():
    devc('goto=Z2_MD2_Rm14/7088,-3326,-8270', 120)
    devc('give=death/skill_teleport_slash')
    devc('savepos=tp0')
    time.sleep(1.5)
    drv.grab('T_start')
    for rep in range(2):
        for sw in (1, 0):
            devc('sw=tpslash=%d' % sw)
            for dz in (0, 60, 80, 110):
                devc('placepos=tp0')
                devc('heal')
                time.sleep(0.8)
                drv.kdown('lshift')
                time.sleep(0.8)
                n0 = mark()
                devc('tpcast=%d\nwait=0.25\ntpup\nwait=1.5\ntpland' % dz)
                drv.kup('lshift')
                ts = since(n0, r'TpSlash:|tpland:|tpcast')
                out('tpslash rep %d switch %s dz %d:' % (rep + 1, 'on' if sw else 'off', dz))
                for ln in ts:
                    out('    ' + ln[:600])
                time.sleep(1.2)


PHASES = {'video': video, 'ingame': ingame, 'swing': swing, 'guardpad': lambda: guard('pad'),
          'guardkey': lambda: guard('key'), 'rail': rail, 'tpslash': tpslash}

if __name__ == '__main__':
    for ph in sys.argv[1].split(','):
        out('== %s %s' % (ph, time.strftime('%H:%M:%S')))
        try:
            PHASES[ph]()
        except Exception as e:  # noqa: BLE001
            out('phase %s: ERROR %r' % (ph, e))
        if not drv.running():
            out('GAME GONE')
            break
    out('== done %s' % time.strftime('%H:%M:%S'))
