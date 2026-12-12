# Shared helpers for the in-game test session scripts (tools/session/*.py): paths, input, window, screenshots, log.
# Run every script with `python -I` (isolated: no imports from the current folder); each one puts its own folder on
# sys.path to find this module.
#
# The game runs in the background: the user keeps using the PC while a session runs. Nothing here brings the game to
# the front, sends real input (SendInput) or grabs the screen. Keys, mouse and screenshots go to DS2Fix's test input
# layer (src/testinput.h) as the registered window message "DS2Fix.TestInput" posted to the game window; DS2Fix turns
# them into the input the game reads and answers screenshot requests with the game's own picture. That layer is on in
# a test session only: a probe flag file (DS2Fix_<name>test) in the game folder at launch. launch() writes a plain
# DS2Fix_devtest (god=1) when there is none, and deletes it again once the game is up.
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


# ---- keyboard / mouse: messages to DS2Fix's test input layer (never SendInput: the game may be in the background)
# Message layout (src/testinputlogic.h): wParam = kind | SendInput dwFlags << 8 | data << 32; lParam = x | y << 32.
K_KEY, K_MOUSE, K_SHOT, K_CURSOR, K_PAD = 1, 2, 3, 4, 5
u.PostMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]
u.RegisterWindowMessageW.argtypes = [W.LPCWSTR]
u.RegisterWindowMessageW.restype = W.UINT
TEST_MSG = u.RegisterWindowMessageW('DS2Fix.TestInput')
_hwnd = [None, 0.0]


def _game_window():
    if _hwnd[0] and time.time() - _hwnd[1] < 2 and u.IsWindow(_hwnd[0]):
        return _hwnd[0]
    h, _ = game_hwnd()
    _hwnd[:] = [h, time.time()]
    return h


def post(kind, flags=0, data=0, x=0, y=0):
    """One message to the test input layer. False if there is no game window."""
    h = _game_window()
    if not h:
        return False
    wp = (kind & 0xFF) | (flags & 0xFFFFFF) << 8 | (data & 0xFFFFFFFF) << 32
    lp = (x & 0xFFFFFFFF) | (y & 0xFFFFFFFF) << 32
    if lp >= 1 << 63:
        lp -= 1 << 64
    return bool(u.PostMessageW(h, TEST_MSG, wp, lp))


def _send(vk=0, sc=0, flags=0):
    post(K_KEY, flags, (sc & 0xFFFF) | (vk & 0xFFFF) << 16)


def _mouse(flags, dx=0, dy=0, data=0):
    post(K_MOUSE, flags, data, dx, dy)


PAD_BUTTONS = {'up': 0x1, 'down': 0x2, 'left': 0x4, 'right': 0x8, 'start': 0x10, 'back': 0x20, 'ls': 0x40,
               'rs': 0x80, 'lb': 0x100, 'rb': 0x200, 'a': 0x1000, 'b': 0x2000, 'x': 0x4000, 'y': 0x8000}


def pad(spec=''):
    """The virtual pad's whole state (needs DS2Fix_padtest at launch). spec: '+'-joined buttons (a, b, x, y, lb, rb,
    start, back, ls, rs, up, down, left, right), triggers lt / rt (full) and sticks lx= / ly= / rx= / ry= in -1..1,
    e.g. 'a', 'lt', 'rx=1', 'lb+ly=-0.5'; '' or 'none' = at rest."""
    buttons, lt, rt, axes = 0, 0, 0, {'lx': 0, 'ly': 0, 'rx': 0, 'ry': 0}
    for part in spec.lower().replace(' ', '').split('+'):
        if not part or part == 'none':
            continue
        if '=' in part:
            k, v = part.split('=', 1)
            if k in axes:
                axes[k] = max(-32768, min(32767, int(round(float(v) * 32767))))
            elif k in ('lt', 'rt'):
                val = max(0, min(255, int(round(float(v) * 255))))
                lt, rt = (val, rt) if k == 'lt' else (lt, val)
            else:
                raise ValueError('drv.pad: unknown ' + k)
        elif part == 'lt':
            lt = 255
        elif part == 'rt':
            rt = 255
        elif part in PAD_BUTTONS:
            buttons |= PAD_BUTTONS[part]
        else:
            raise ValueError('drv.pad: unknown ' + part)
    data = buttons | lt << 16 | rt << 24
    x = (axes['lx'] & 0xFFFF) | (axes['ly'] & 0xFFFF) << 16
    y = (axes['rx'] & 0xFFFF) | (axes['ry'] & 0xFFFF) << 16
    post(K_PAD, 0, data, x, y)


def ptap(spec, ms=150):
    """Press a pad state for ms (held across frames), then back to rest."""
    pad(spec)
    time.sleep(ms / 1000)
    pad('')
    time.sleep(0.1)


def cursor_at(x, y):
    """The game's cursor (the test cursor while it is in the background) to screen pixel x, y."""
    post(K_CURSOR, 0, 0, int(x), int(y))


SC = {'esc': 0x01, 'enter': 0x1C, 'space': 0x39, 'tab': 0x0F, 'lshift': 0x2A, 'lctrl': 0x1D, 'alt': 0x38,
      'backspace': 0x0E, 'f1': 0x3B, 'f2': 0x3C, 'f3': 0x3D, 'f4': 0x3E, 'f5': 0x3F, 'f6': 0x40,
      '1': 0x02, '2': 0x03, '3': 0x04, '4': 0x05, '5': 0x06, '6': 0x07, '7': 0x08, '8': 0x09, '9': 0x0A, '0': 0x0B,
      'q': 0x10, 'w': 0x11, 'e': 0x12, 'r': 0x13, 't': 0x14, 'y': 0x15, 'u': 0x16, 'i': 0x17, 'o': 0x18, 'p': 0x19,
      'a': 0x1E, 's': 0x1F, 'd': 0x20, 'f': 0x21, 'g': 0x22, 'h': 0x23, 'j': 0x24, 'k': 0x25, 'l': 0x26,
      'z': 0x2C, 'x': 0x2D, 'c': 0x2E, 'v': 0x2F, 'b': 0x30, 'n': 0x31, 'm': 0x32,
      '-': 0x0C, '=': 0x0D, '[': 0x1A, ']': 0x1B, 'capslock': 0x3A}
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
    _mouse(BTN[b][0])


def mup(b):
    _mouse(BTN[b][1])


def click(b='lmb', ms=80):
    mdown(b)
    time.sleep(ms / 1000)
    mup(b)
    time.sleep(0.08)


def wheel(n):
    for _ in range(abs(n)):
        _mouse(0x800, data=120 if n > 0 else -120)
        time.sleep(0.25)


def move(dx, dy, step=20, delay=0.01):
    """Relative mouse move in small steps (raw deltas: the game and the F2 overlay see them)."""
    n = max(1, int(max(abs(dx), abs(dy)) / step))
    ax = ay = 0
    for k in range(1, n + 1):
        tx, ty = int(round(dx * k / n)), int(round(dy * k / n))
        _mouse(1, tx - ax, ty - ay)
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


# No focus(): the game stays in the background; never bring it to the front or call SetForegroundWindow in a test.
SHOT_DIR = os.path.join(os.environ.get('LOCALAPPDATA', ''), 'DS2Fix test shots')


def grab_image(timeout=5.0):
    """The game's own picture (its back buffer after DS2Fix's overlay, full resolution) as an RGB PIL image, taken by
    DS2Fix at the next frame: no screen grab, so other windows in front don't matter. Raises RuntimeError if no
    picture comes (no game, or not a test session)."""
    from PIL import Image
    import random
    sid = random.randrange(1, 1 << 31)
    path = os.path.join(SHOT_DIR, '%d.bmp' % sid)
    if not post(K_SHOT, 0, sid):
        raise RuntimeError('drv: no game window for a screenshot')
    end = time.time() + timeout
    while time.time() < end:
        if os.path.exists(path):
            try:
                with Image.open(path) as im:
                    out = im.convert('RGB')
                os.remove(path)
                return out
            except OSError:
                pass  # still being renamed into place
        time.sleep(0.03)
    raise RuntimeError('drv: no picture from the game in %.0f s (DS2Fix not in a test session?)' % timeout)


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


def probe_flags():
    return sorted(n for n in os.listdir(G) if re.match(r'DS2Fix_\w+test$', n, re.I))


CANCEL_FLAG = 'DS2Fix_cancelledlaunch'  # DS2Fix quits at startup while this is under 5 minutes old (dllmain.cpp)

# The gamelock (one game session or build at a time; lock.py): every checkout uses the main checkout's
# build/session/gamelock, with an owner file naming who holds it.
from lock import GAMELOCK, SESSION_DIR, lock_status, release_lock, take_lock  # noqa: E402,F401
# The user said "stop testing": while this file exists no launch happens, whoever asks (2026-12-11: messages to agents
# came too late and two test games still started).
NO_LAUNCH = os.path.join(SESSION_DIR, 'NO_LAUNCH')


def lock_tag():
    """The caller's lock tag: DS2_LOCK_TAG (set it on every session command, e.g. DS2_LOCK_TAG=ag-x start.py A)."""
    return os.environ.get('DS2_LOCK_TAG') or None


def launch(until=r'Menu: ready', timeout=240, tag=None):
    """Starts the game through Steam (in the background: it opens without the focus, behind the other windows) and
    waits until the fresh log matches `until`. Exit codes as launch.py (5: refused, NO_LAUNCH; 6: refused, the gamelock
    is another owner's). tag: the caller's lock tag (default DS2_LOCK_TAG). A free lock is taken for it (or for
    'launch-<work dir>' without a tag: release it with lock.py release after restore); a lock held by anyone else,
    or held while the caller names no tag, refuses (2026-12-11 03:22: a second agent's launch went ahead while
    another agent held the lock)."""
    if os.path.exists(NO_LAUNCH):
        note('launch: REFUSED: %s exists (the user stopped game tests)' % NO_LAUNCH)
        return 5
    tag = tag or lock_tag()
    state, _, line = lock_status(tag)
    if state == 'free':
        tag = tag or 'launch-' + os.path.basename(os.path.normpath(B))
        ok, line = take_lock(tag)
        if not ok:
            note('launch: REFUSED: %s' % line)
            return 6
        note('launch: took the gamelock as %r; release it after restore: python -I tools/session/lock.py release %s'
             % (tag, tag))
    elif state != 'mine':
        note('launch: REFUSED: %s%s' % (line, '' if tag else ' (no DS2_LOCK_TAG given: set it to the tag you took '
                                                               'the lock with)'))
        return 6
    if running():
        note('launch: the game is already running')
        return 3
    cap_fps()
    temp_flag = None
    if not probe_flags():  # the test input layer needs a test session: a plain dev toolkit file, gone once started
        temp_flag = os.path.join(G, 'DS2Fix_devtest')
        with open(temp_flag, 'w') as f:
            f.write('god=1\n')
        note('launch: no probe flag file: wrote DS2Fix_devtest (god=1) for the test input layer')
    try:
        return _launch(until, timeout)
    finally:
        if temp_flag:
            try:
                os.remove(temp_flag)
            except OSError:
                pass


def _launch(until, timeout):
    t0 = time.time()
    try:
        os.remove(os.path.join(G, CANCEL_FLAG))  # this launch is wanted
    except OSError:
        pass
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
    if not seen:
        # Never started within `timeout` (Steam's "Launching..." / "Running install script" took ~90 s on 2026-12-10,
        # longer than the old 60 s limit: the game then started after the driver had given up and was left running).
        # A game Steam still starts after this must not run on its own: DS2Fix quits at once when it finds this file
        # (ignored when older than 5 minutes, so a later real launch is never affected).
        with open(os.path.join(G, CANCEL_FLAG), 'w') as f:
            f.write('launch given up by the test driver at %s\n' % time.strftime('%Y-%m-%d %H:%M:%S'))
        note('launch: no game after %.0f s (Cloud Conflict dialog?); wrote %s so a late start quits; windows:'
             % (timeout, CANCEL_FLAG), ascii(window_titles()[:20]))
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
    video = False
    while time.time() - t0 < timeout:
        t = logtext()
        if 'HUD: in world' in t:
            note('in world after %.0f s' % (time.time() - t0))
            return 0
        if 'Crash dump written' in t:
            note('ingame: CRASH')
            return 4
        if time.time() - last > 1.5:
            wins = re.findall(r'GameState: menu window: (\S+)', t)
            if wins and wins[-1] == 'ui_core/videosubtitles':
                # A story video (NG+ / new game opening, ~2 min): Space doesn't skip it. The game's prompt: a
                # pad press shows Skip, B confirms (needs DS2Fix_padtest; keyboard keys do nothing there).
                if not video:
                    note('ingame: story video, skipping it')
                video = True
                # Pad A or Start shows the game's Skip prompt with a B icon (f2bundle 2026-12-12): B confirms.
                pad('a'); time.sleep(0.12); pad('')
                time.sleep(0.6)
                pad('b'); time.sleep(0.12); pad('')
            else:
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
        tap('f2', 100)
        time.sleep(1.0)
    return menu_state() == want


def run_py(script, *args, **kw):
    """Runs another session script isolated (-I), like the README says."""
    import subprocess
    return subprocess.run([sys.executable, '-I', os.path.join(HERE, script)] + [str(a) for a in args], **kw)
