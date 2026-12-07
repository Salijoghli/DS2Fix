# python -I tools/session/do.py "<step>; <step>; ..." : drive the running game (start.py left it in the world).
# Steps:
#   focus | unpause (Esc if the pause menu is up) | key:<k> | hold:<k>,<ms> | kdown:<k> | kup:<k> | wheel:<n>
#   click:[lmb|rmb|mmb] | mdown:<b> | mup:<b> | move:<dx>,<dy>      (keys: see drv.SC / drv.EXT, e.g. space, esc, o)
#   phover:<x>,<y> (the same without the click: rest the mouse there, e.g. for a tooltip)
#   pclick:<x>,<y> (the game's own menus: the Windows cursor to window pixel x,y, left click; e.g. the O menu's map tab
#   at 640,234 and inventory at 456,234 at 2560x1440)
#   wait:<s> (keeps the window in front) | waitlog:<regex> (120 s, only lines from now on)
#   shot:<name> (<shots>/<name>.jpg) | half:<name> (<work>/<name>.jpg, half size)
#   aim:<name>,<s> (hold Q for s seconds, screenshot, release) | raim:<name>,<s> (the same with the right mouse button)
#   f2:open|closed | mclick:<x>,<y> | cursor:<x>,<y> (F2 overlay, window pixels) | type:<text>
#   dev:<command> (one dev toolkit command through dev.py: the DS2Fix_devcmd file, no F2 clicks)
# Every step is logged to <work>/driver.log; the last game menu window is printed at the end.
import os
import re
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drv  # noqa: E402


def last_window():
    w = re.findall(r'GameState: menu window: ([^\n]*)', drv.logtext())
    return w[-1].strip() if w else ''


def unpause():
    drv.focus()
    time.sleep(0.3)
    if last_window() == 'ui_core/pausemenu':
        drv.tap('esc')
        time.sleep(1.0)
        drv.note('unpause: esc pressed, window now', last_window())


def xy(arg):
    x, y = arg.split(',')
    return float(x), float(y)


def run(step):
    op, _, arg = step.partition(':')
    drv.note('>', step)
    if op == 'focus':
        drv.note('focus', drv.focus())
    elif op == 'unpause':
        unpause()
    elif op == 'shot':
        drv.note(drv.grab(arg))
    elif op == 'half':
        drv.note(drv.grab(os.path.join(drv.B, arg + '.jpg'), half=True))
    elif op == 'key':
        drv.focus()
        drv.tap(arg)
    elif op == 'hold':
        k, ms = arg.split(',')
        drv.focus()
        drv.tap(k, int(ms))
    elif op == 'kdown':
        drv.focus()
        drv.kdown(arg)
    elif op == 'kup':
        drv.kup(arg)
    elif op == 'wheel':
        drv.focus()
        drv.wheel(int(arg))
    elif op == 'click':
        drv.focus()
        drv.click(arg or 'lmb')
    elif op == 'mdown':
        drv.focus()
        drv.mdown(arg)
    elif op == 'mup':
        drv.mup(arg)
    elif op == 'move':
        dx, dy = xy(arg)
        drv.focus()
        drv.move(int(dx), int(dy))
    elif op in ('aim', 'raim'):
        name, secs = arg.split(',')
        drv.focus()
        drv.kdown('q') if op == 'aim' else drv.mdown('rmb')
        time.sleep(float(secs))
        drv.grab(name)
        drv.kup('q') if op == 'aim' else drv.mup('rmb')
        time.sleep(0.6)
    elif op == 'wait':
        end = time.time() + float(arg)
        while time.time() < end:
            drv.focus()
            time.sleep(0.5)
    elif op == 'waitlog':
        m = drv.wait_log(arg, 120, since=len(drv.logtext()))
        drv.note('waitlog', m.group(0)[:300] if m else 'TIMEOUT')
    elif op == 'f2':
        drv.note('f2', drv.menu(arg or 'open'))
    elif op == 'pclick':
        x, y = xy(arg)
        drv.focus()
        _, r = drv.game_hwnd()
        drv.u.SetCursorPos(int((r[0] if r else 0) + x), int((r[1] if r else 0) + y))
        time.sleep(0.15)
        drv.click('lmb')
    elif op == 'phover':
        x, y = xy(arg)
        drv.focus()
        _, r = drv.game_hwnd()
        drv.u.SetCursorPos(int((r[0] if r else 0) + x), int((r[1] if r else 0) + y))
        time.sleep(0.1)
        drv.move(2, 0, step=1)
    elif op == 'mclick':
        drv.focus()
        drv.menu_click(*xy(arg))
    elif op == 'cursor':
        drv.focus()
        drv.cursor_to(*xy(arg))
    elif op == 'type':
        drv.focus()
        drv.type_text(arg)
    elif op == 'dev':
        drv.run_py('dev.py', arg)
    else:
        drv.note('unknown step', step)
        return False
    return True


ok = all([run(s.strip()) for s in sys.argv[1].split(';') if s.strip()])
drv.note('window', last_window())
sys.exit(0 if ok else 1)
