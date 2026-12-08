# Shared helpers for the in-game test session scripts (tools/session/*.py): paths, input, window, screenshots, log.
# Run every script with `python -I` (isolated: no imports from the current folder); each one puts its own folder on
# sys.path to find this module.
#
# Paths (environment variables override the discovered defaults):
#   DS2_WORK   the session's work dir (backup, logs per launch, moved files, driver.log). Default: the dir the last
#              backup.py chose (build/session/current names it), else build/session/session-<date>.
#   DS2_SHOTS  screenshots. Default: build/shots/<name of the work dir>.
#   DS2_GAME   the game folder. Default: from Steam (registry + libraryfolders.vdf), as tools/findgame.ps1.
# The save folders (Documents\My Games\Darksiders2\<id>, <Steam>\userdata\<id>\388410\remote) are found by listing,
# so no Steam user id is written anywhere.
import ctypes
import datetime
import glob
import os
import re
import sys
import time
from ctypes import wintypes as W

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HERE = os.path.dirname(os.path.abspath(__file__))
CURRENT = os.path.join(REPO, 'build', 'session', 'current')  # one line: the work dir of the session in progress
APPID = '388410'

u = ctypes.windll.user32
_k32 = ctypes.windll.kernel32
try:
    u.SetProcessDPIAware()
except Exception:
    pass


# ---- paths
def _folder(csidl):
    buf = ctypes.create_unicode_buffer(520)
    ctypes.windll.shell32.SHGetFolderPathW(0, csidl, 0, 0, buf)
    return buf.value


def steam_dir():
    try:
        import winreg
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r'Software\Valve\Steam') as k:
            return os.path.normpath(winreg.QueryValueEx(k, 'SteamPath')[0])
    except OSError:
        return ''


def find_game():
    if os.environ.get('DS2_GAME'):
        return os.environ['DS2_GAME']
    steam = steam_dir()
    libs = [steam] if steam else []
    vdf = os.path.join(steam, 'steamapps', 'libraryfolders.vdf')
    if steam and os.path.exists(vdf):
        libs += [p.replace('\\\\', '\\') for p in re.findall(r'"path"\s+"([^"]+)"', open(vdf, encoding='utf-8', errors='replace').read())]
    for lib in libs:
        g = os.path.join(lib, 'steamapps', 'common', 'Darksiders II Deathinitive Edition')
        if os.path.exists(os.path.join(g, 'Darksiders2.exe')):
            return g
    sys.exit('drv: game folder not found (set DS2_GAME)')


def work_dir():
    if os.environ.get('DS2_WORK'):
        return os.environ['DS2_WORK']
    try:
        w = open(CURRENT, encoding='utf-8').read().strip()
        if w:
            return w
    except OSError:
        pass
    return os.path.join(REPO, 'build', 'session', 'session-' + datetime.date.today().isoformat())


G = find_game()
LOG = os.path.join(G, 'DS2Fix.log')
B = work_dir()
SHOTS = os.environ.get('DS2_SHOTS') or os.path.join(REPO, 'build', 'shots', os.path.basename(os.path.normpath(B)))
DOCS = _folder(5)                      # CSIDL_PERSONAL
DESKTOP = _folder(0x10)                # CSIDL_DESKTOPDIRECTORY
SAVE_ROOT = os.path.join(DOCS, 'My Games', 'Darksiders2')
SAVE_BACKUPS = os.path.join(SAVE_ROOT, 'DS2Fix backups')
LOCAL = os.path.join(os.environ.get('LOCALAPPDATA', ''), 'Darksiders2')  # options.dopt, controls.dcon


def save_dirs():
    """Every folder the game keeps the save slots in: (label, path). Labels have no user id in them."""
    out = []
    for d in sorted(glob.glob(os.path.join(SAVE_ROOT, '*'))):
        if os.path.isdir(d) and os.path.basename(d).isdigit():
            out.append(('docs%d' % len(out), d))
    n = 0
    steam = steam_dir()
    for d in sorted(glob.glob(os.path.join(steam, 'userdata', '*', APPID, 'remote'))) if steam else []:
        out.append(('steam%d' % n, d))
        n += 1
    return out


def ensure_dirs():
    os.makedirs(B, exist_ok=True)
    os.makedirs(SHOTS, exist_ok=True)


def now():
    return datetime.datetime.now().strftime('%H:%M:%S.%f')[:-3]


def note(*a):
    """Prints and appends to <work>/driver.log (the session's own timeline)."""
    s = now() + ' ' + ' '.join(str(x) for x in a)
    try:
        os.makedirs(B, exist_ok=True)
        with open(os.path.join(B, 'driver.log'), 'a', encoding='utf-8') as f:
            f.write(s + '\n')
    except OSError:
        pass
    print(s, flush=True)


# ---- keyboard / mouse (SendInput scan codes: DirectInput sees them)
class KI(ctypes.Structure):
    _fields_ = [('wVk', W.WORD), ('wScan', W.WORD), ('dwFlags', W.DWORD), ('time', W.DWORD), ('extra', ctypes.c_void_p)]


class INP(ctypes.Structure):
    _fields_ = [('type', W.DWORD), ('ki', KI), ('pad', ctypes.c_byte * 8)]


def _send(vk=0, sc=0, flags=0):
    i = INP()
    i.type = 1
    i.ki.wVk = vk
    i.ki.wScan = sc
    i.ki.dwFlags = flags
    u.SendInput(1, ctypes.byref(i), ctypes.sizeof(INP))


SC = {'esc': 0x01, 'enter': 0x1C, 'space': 0x39, 'tab': 0x0F, 'lshift': 0x2A, 'lctrl': 0x1D, 'alt': 0x38,
      'backspace': 0x0E, 'f1': 0x3B, 'f2': 0x3C, 'f3': 0x3D, 'f4': 0x3E, 'f5': 0x3F, 'f6': 0x40,
      '1': 0x02, '2': 0x03, '3': 0x04, '4': 0x05, '5': 0x06, '6': 0x07, '7': 0x08, '8': 0x09, '9': 0x0A, '0': 0x0B,
      'q': 0x10, 'w': 0x11, 'e': 0x12, 'r': 0x13, 't': 0x14, 'y': 0x15, 'u': 0x16, 'i': 0x17, 'o': 0x18, 'p': 0x19,
      'a': 0x1E, 's': 0x1F, 'd': 0x20, 'f': 0x21, 'g': 0x22, 'h': 0x23, 'j': 0x24, 'k': 0x25, 'l': 0x26,
      'z': 0x2C, 'x': 0x2D, 'c': 0x2E, 'v': 0x2F, 'b': 0x30, 'n': 0x31, 'm': 0x32}
EXT = {'up': 0x48, 'down': 0x50, 'left': 0x4B, 'right': 0x4D, 'home': 0x47, 'end': 0x4F, 'delete': 0x53,
       'pageup': 0x49, 'pagedown': 0x51}


def _key(k):
    k = k.lower()
    if k == 'escape':
        k = 'esc'
    if k not in SC and k not in EXT:
        raise ValueError('drv: unknown key ' + k)
    return k


def kdown(k):
    k = _key(k)
    _send(sc=EXT[k], flags=8 | 1) if k in EXT else _send(sc=SC[k], flags=8)


def kup(k):
    k = _key(k)
    _send(sc=EXT[k], flags=8 | 1 | 2) if k in EXT else _send(sc=SC[k], flags=8 | 2)


def tap(k, ms=80):
    """Press and hold for ms (the game must see the key down across frames), then release."""
    kdown(k)
    time.sleep(ms / 1000)
    kup(k)
    time.sleep(0.08)


BTN = {'lmb': (2, 4), 'rmb': (8, 0x10), 'mmb': (0x20, 0x40)}


def mdown(b):
    u.mouse_event(BTN[b][0], 0, 0, 0, 0)


def mup(b):
    u.mouse_event(BTN[b][1], 0, 0, 0, 0)


def click(b='lmb', ms=80):
    mdown(b)
    time.sleep(ms / 1000)
    mup(b)
    time.sleep(0.08)


def wheel(n):
    for _ in range(abs(n)):
        u.mouse_event(0x800, 0, 0, ctypes.c_uint32(120 if n > 0 else (-120) & 0xFFFFFFFF).value, 0)
        time.sleep(0.25)


def move(dx, dy, step=20, delay=0.01):
    """Relative mouse move in small steps (raw deltas: the game and the F2 overlay see them)."""
    n = max(1, int(max(abs(dx), abs(dy)) / step))
    ax = ay = 0
    for k in range(1, n + 1):
        tx, ty = int(round(dx * k / n)), int(round(dy * k / n))
        u.mouse_event(1, tx - ax, ty - ay, 0, 0)
        ax, ay = tx, ty
        time.sleep(delay)


def type_text(s):
    for ch in s:
        _send(sc=ord(ch), flags=4)  # KEYEVENTF_UNICODE
        _send(sc=ord(ch), flags=4 | 2)
        time.sleep(0.02)


# ---- the game window (Win32 only: tasklist from Python can hang)
_pidcache = {}


def _exe(pid):
    if pid in _pidcache:
        return _pidcache[pid]
    h = _k32.OpenProcess(0x1000, False, pid)  # PROCESS_QUERY_LIMITED_INFORMATION
    name = ''
    if h:
        buf = ctypes.create_unicode_buffer(520)
        n = W.DWORD(520)
        if _k32.QueryFullProcessImageNameW(h, 0, buf, ctypes.byref(n)):
            name = buf.value.lower()
        _k32.CloseHandle(h)
    _pidcache[pid] = name
    return name


def process_exe(pid):
    """Image path of a live process ('' if gone), uncached."""
    _pidcache.pop(pid, None)
    return _exe(pid)


def pids():
    out = set()

    @ctypes.WINFUNCTYPE(ctypes.c_bool, W.HWND, W.LPARAM)
    def cb(h, l):
        pid = W.DWORD()
        u.GetWindowThreadProcessId(h, ctypes.byref(pid))
        if _exe(pid.value).endswith('darksiders2.exe'):
            out.add(pid.value)
        return True

    u.EnumWindows(cb, 0)
    return out


def game_hwnd():
    """(window, client rect in screen coordinates) of the game's largest visible window, (None, None) if none."""
    ps = pids()
    best = [None, 0, None]

    @ctypes.WINFUNCTYPE(ctypes.c_bool, W.HWND, W.LPARAM)
    def cb(h, l):
        pid = W.DWORD()
        u.GetWindowThreadProcessId(h, ctypes.byref(pid))
        if pid.value in ps and u.IsWindowVisible(h):
            r = W.RECT()
            u.GetClientRect(h, ctypes.byref(r))
            a = r.right * r.bottom
            if a > best[1]:
                p = W.POINT(0, 0)
                u.ClientToScreen(h, ctypes.byref(p))
                best[:] = [h, a, (p.x, p.y, p.x + r.right, p.y + r.bottom)]
        return True

    u.EnumWindows(cb, 0)
    return best[0], best[2]


def running():
    return bool(pids())


def focus():
    """Brings the game window to the front. F24 (unbound) gives this process the last input; never Alt (it rolls)."""
    h, _ = game_hwnd()
    if not h:
        return False
    if u.GetForegroundWindow() != h:
        _send(vk=0x87)
        _send(vk=0x87, flags=2)
        u.SetForegroundWindow(h)
        time.sleep(0.3)
    return u.GetForegroundWindow() == h


def grab_image():
    from PIL import ImageGrab
    _, r = game_hwnd()
    r = r or (0, 0, u.GetSystemMetrics(0), u.GetSystemMetrics(1))
    vx, vy = u.GetSystemMetrics(76), u.GetSystemMetrics(77)
    return ImageGrab.grab(all_screens=True).convert('RGB').crop((r[0] - vx, r[1] - vy, r[2] - vx, r[3] - vy))


def grab(name, half=False, q=85):
    """Screenshot of the game's client area: <shots>/<name>.jpg (or an absolute path)."""
    ensure_dirs()
    im = grab_image()
    if half:
        im = im.resize((im.size[0] // 2, im.size[1] // 2))
    path = name if os.path.isabs(name) else os.path.join(SHOTS, name + '.jpg')
    im.save(path, 'JPEG', quality=q)
    return path


# ---- DS2Fix.log
def logtext():
    try:
        with open(LOG, 'r', encoding='utf-8', errors='replace') as f:
            return f.read()
    except OSError:
        return ''


def wait_log(rx, timeout=120, since=0, poll=0.25):
    """First match of rx in the log text after offset `since`, None on timeout or when the game is gone."""
    end = time.time() + timeout
    c = re.compile(rx)
    gone = 0
    while time.time() < end:
        m = c.search(logtext()[since:])
        if m:
            return m
        gone = gone + 1 if not running() else 0
        if gone > 8 / poll:
            return None
        time.sleep(poll)
    return None


# ---- start the game, get into the world
TEST_FPS = 60  # every test launch runs capped (less CPU / GPU heat); timings are game work inside the frame


def cap_fps(ini=None):
    """Sets [FrameLimiter] MaxFps to TEST_FPS when it is 0 (no cap) or higher. Only with a session backup in place, so
    restore.py puts the player's own ini back afterwards."""
    ini = ini or os.path.join(G, 'DS2Fix.ini')
    if not os.path.isdir(os.path.join(B, 'backup')) or not os.path.exists(ini):
        return
    b = open(ini, 'rb').read()
    m = re.search(rb'\[FrameLimiter\][^\[]*?^MaxFps\s*=\s*(\d+)', b, re.M)
    if not m or 0 < int(m.group(1)) <= TEST_FPS:
        return
    open(ini, 'wb').write(b[:m.start(1)] + str(TEST_FPS).encode() + b[m.end(1):])
    note('launch: MaxFps %s -> %d for the test' % (m.group(1).decode(), TEST_FPS))


def launch(until=r'Menu: ready', timeout=240):
    """Starts the game through Steam and waits until the fresh log matches `until`. Exit codes as launch.py."""
    if running():
        note('launch: the game is already running')
        return 3
    cap_fps()
    t0 = time.time()
    os.startfile('steam://rungameid/' + APPID)
    note('launch')
    rx = re.compile(until)
    seen = False
    while time.time() - t0 < timeout:
        time.sleep(1)
        r = running()
        seen |= r
        try:
            fresh = os.path.getmtime(LOG) > t0
        except OSError:
            fresh = False
        t = logtext() if fresh else ''
        if fresh and 'Crash dump written' in t:
            note('launch: CRASHED', [l for l in t.splitlines() if 'Exception' in l or 'Crash' in l][:3])
            return 4
        m = rx.search(t)
        if m:
            note('launch: %.1f s: %s' % (time.time() - t0, m.group(0)[:300]))
            return 0
        if time.time() - t0 > 60 and not r:  # Steam starts the exe twice; the first one exits early
            note('launch: no game after 60 s (Cloud Conflict dialog?) windows:', ascii(window_titles()[:20]))
            return 2
    note('launch: TIMEOUT; last lines:\n' + '\n'.join(logtext().splitlines()[-8:]))
    return 1


def window_titles():
    titles = []

    @ctypes.WINFUNCTYPE(ctypes.c_bool, W.HWND, W.LPARAM)
    def cb(h, l):
        if u.IsWindowVisible(h):
            b = ctypes.create_unicode_buffer(256)
            u.GetWindowTextW(h, b, 256)
            if b.value:
                titles.append(b.value)
        return True

    u.EnumWindows(cb, 0)
    return titles


def ingame(timeout=150):
    """Taps Space (intros, Continue, loading screen) only until DS2Fix logs 'HUD: in world'. 0 ok, 4 crash, 5 never."""
    t0 = time.time()
    last = 0
    while time.time() - t0 < timeout:
        t = logtext()
        if 'HUD: in world' in t:
            note('in world after %.0f s' % (time.time() - t0))
            return 0
        if 'Crash dump written' in t:
            note('ingame: CRASH')
            return 4
        if time.time() - last > 1.5:
            focus()
            tap('space', 120)
            last = time.time()
        time.sleep(0.2)
    note('ingame: never got into the world')
    return 5


# ---- the F2 overlay: its cursor moves by raw mouse deltas scaled by screen height / 1080 and starts at the centre.
def _speed():
    _, r = game_hwnd()
    return ((r[3] - r[1]) if r else u.GetSystemMetrics(1)) / 1080


def cursor_to(x, y):
    """Moves the F2 cursor to window pixel (x, y): first into the top-left corner, then out from there."""
    s = _speed()
    move(-4000, -4000, step=40)
    time.sleep(0.1)
    move(x / s, y / s, step=20)
    time.sleep(0.15)


def menu_click(x, y):
    cursor_to(x, y)
    click('lmb')
    time.sleep(0.2)


def menu_state():
    m = re.findall(r'Menu: (opened|closed)', logtext())
    return 'open' if m and m[-1] == 'opened' else 'closed'


def menu(want):
    """Presses F2 until the DS2Fix menu is 'open' or 'closed' (from the log's Menu: lines)."""
    for _ in range(4):
        if menu_state() == want:
            return True
        focus()
        tap('f2', 100)
        time.sleep(1.0)
    return menu_state() == want


def run_py(script, *args, **kw):
    """Runs another session script isolated (-I), like the README says."""
    import subprocess
    return subprocess.run([sys.executable, '-I', os.path.join(HERE, script)] + [str(a) for a in args], **kw)
