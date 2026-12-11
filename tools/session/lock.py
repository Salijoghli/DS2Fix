# python -I tools/session/lock.py take|release|status|break <tag> [--wait <s>] [--pid <pid>] [--launch] : the gamelock.
#
# One game session or build at a time, across agents and worktrees. The lock is the folder build/session/gamelock in
# the MAIN checkout (worktrees share it) with an owner file inside, owner.json: the tag, the PID that will release it,
# that process's creation time, when it was taken, the worktree and the command. Take it before a launch AND a build,
# release it after restore / after the build:
#   python -I tools/session/lock.py take ag-loadfast && cmd //c "<wt>/build.bat" > build/tmp/build.log 2>&1;
#   python -I tools/session/lock.py release ag-loadfast
#   DS2_LOCK_TAG=ag-loadfast python -I tools/session/start.py A     # drv.launch() checks the lock is ag-loadfast's
#
#   take <tag>     exit 0: taken, or already held by <tag> (re-entrant); 1: held by another owner (printed).
#                  --wait <s>: retry every 60 s up to <s> s (run it in the background, never a tight loop).
#                  --launch: for a game launch (play.ps1): exit 5 while build/session/NO_LAUNCH exists (the user
#                  stopped game tests), nothing taken.
#   release <tag>  exit 0: released, or no lock; 1: held by another owner (left alone).
#   status [<tag>] exit 0: free or held by <tag>; 1: held by another owner. STALE is printed when breakable.
#   break          removes the lock ONLY when it is stale: its owner process is gone (or it has no owner file and no
#                  Darksiders2.exe runs) and it is older than STALE_MIN minutes. Logged to gamelock-broken.log.
#                  Never done automatically: a stale lock is reported, a person or agent breaks it on purpose.
# The PID recorded is the first long-lived ancestor of this process (Claude Code, a terminal), not the short shell
# command that ran lock.py; scripts that hold the lock for their own lifetime pass --pid (regress.py, gfxtest.ps1).
# Exit 2: usage. Also imported by drv.py (take_lock / release_lock / lock_status).
import ctypes
import datetime
import json
import os
import sys
import time
from ctypes import wintypes as W

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
_MAIN = REPO if not os.path.basename(REPO).startswith('DS2Fix-wt-') else os.path.join(os.path.dirname(REPO), 'DS2Fix')
SESSION_DIR = os.path.join(_MAIN, 'build', 'session')
GAMELOCK = os.path.join(SESSION_DIR, 'gamelock')
OWNER = 'owner.json'
BROKEN_LOG = os.path.join(SESSION_DIR, 'gamelock-broken.log')
NO_LAUNCH = os.path.join(SESSION_DIR, 'NO_LAUNCH')  # the user said "stop testing": no launch while it exists
STALE_MIN = 20  # a lock whose owner process is gone becomes breakable after this many minutes

# Processes that only run a command: the owner PID is the first ancestor not among them.
TRANSIENT = {'python.exe', 'python3.exe', 'pythonw.exe', 'py.exe', 'bash.exe', 'sh.exe', 'cmd.exe', 'powershell.exe',
             'pwsh.exe', 'conhost.exe', 'git.exe', 'env.exe', 'timeout.exe', 'winpty-agent.exe', 'mintty.exe',
             'openconsole.exe', 'uv.exe'}


# ---- pure logic (doctests: python -I -m doctest tools/session/lock.py, or tools/session/test_lock.py)
def classify(owner, my_tag, now, alive, game_running=False, stale_min=STALE_MIN):
    """What a lock means for `my_tag`. owner: None (no lock) or the owner dict (a lock without an owner file:
    {'tag': None, 'taken': <dir mtime>}); alive: whether the owner process still runs (None: unknown).
    Returns 'free', 'mine', 'held' or 'stale' (held by another owner, breakable on purpose).

    >>> classify(None, 'a', 1000, None)
    'free'
    >>> classify({'tag': 'a', 'taken': 0}, 'a', 99999, False)
    'mine'
    >>> classify({'tag': 'a', 'taken': 0}, 'b', 60, True)
    'held'
    >>> classify({'tag': 'a', 'taken': 0}, None, 60, True)   # no tag never owns a lock
    'held'
    >>> classify({'tag': 'a', 'taken': 0}, 'b', 19 * 60, False)   # owner gone but too young
    'held'
    >>> classify({'tag': 'a', 'taken': 0}, 'b', 21 * 60, False)
    'stale'
    >>> classify({'tag': 'a', 'taken': 0}, 'b', 9e9, True)    # old but its process runs: held
    'held'
    >>> classify({'tag': None, 'taken': 0}, 'b', 21 * 60, None)            # raw mkdir, nothing running
    'stale'
    >>> classify({'tag': None, 'taken': 0}, 'b', 21 * 60, None, True)      # raw mkdir, a game runs
    'held'
    >>> classify({'tag': None, 'taken': 0}, None, 60, None)
    'held'
    """
    if owner is None:
        return 'free'
    if my_tag and owner.get('tag') == my_tag:
        return 'mine'
    old = now - float(owner.get('taken') or 0) > stale_min * 60
    if owner.get('tag') is None:  # no owner file (a raw mkdir): only the game's absence says it's over
        gone = not game_running
    else:
        gone = alive is False
    return 'stale' if old and gone else 'held'


def describe(owner, state, now):
    """One line about the lock.

    >>> describe(None, 'free', 0)
    'gamelock: free'
    >>> o = {'tag': 'x', 'pid': 5, 'exe': 'claude.exe', 'taken': 0, 'worktree': 'D:/w', 'when': '04:18:19'}
    >>> describe(o, 'held', 125 * 60)
    "gamelock: held by 'x' (pid 5 claude.exe, since 04:18:19, 125 min, D:/w)"
    >>> describe({'tag': None, 'taken': 0, 'text': 'loadfast agent'}, 'stale', 1800)
    "gamelock: held without an owner file (raw mkdir: 'loadfast agent'), 30 min; STALE: break it with lock.py break"
    """
    if owner is None:
        return 'gamelock: free'
    mins = int((now - float(owner.get('taken') or 0)) // 60)
    if owner.get('tag') is None:
        s = 'gamelock: held without an owner file (raw mkdir%s), %d min' % (
            (": '%s'" % owner['text']) if owner.get('text') else '', mins)
    else:
        s = "gamelock: held by '%s'%s (pid %s %s, since %s, %d min, %s)" % (
            owner['tag'], ' (yours)' if state == 'mine' else '', owner.get('pid'), owner.get('exe', '?'),
            owner.get('when', '?'), mins, owner.get('worktree', '?'))
    if state == 'stale':
        s += '; STALE: break it with lock.py break'
    return s


def pick_owner_pid(chain):
    """chain: [(pid, exe), ...] from this process up to the root. The first long-lived one.

    >>> pick_owner_pid([(9, 'python.exe'), (8, 'bash.exe'), (7, 'bash.exe'), (6, 'claude.exe'), (1, 'explorer.exe')])
    6
    >>> pick_owner_pid([(9, 'python.exe'), (8, 'cmd.exe')])
    8
    >>> pick_owner_pid([(9, 'Python.EXE'), (4, 'WindowsTerminal.exe')])
    4
    """
    for pid, exe in chain:
        if exe.lower() not in TRANSIENT:
            return pid
    return chain[-1][0]


# ---- processes (Windows)
class _PE(ctypes.Structure):
    _fields_ = [('dwSize', W.DWORD), ('cntUsage', W.DWORD), ('th32ProcessID', W.DWORD),
                ('th32DefaultHeapID', ctypes.c_size_t), ('th32ModuleID', W.DWORD), ('cntThreads', W.DWORD),
                ('th32ParentProcessID', W.DWORD), ('pcPriClassBase', ctypes.c_long), ('dwFlags', W.DWORD),
                ('szExeFile', ctypes.c_wchar * 260)]


_k32 = ctypes.windll.kernel32
_k32.CreateToolhelp32Snapshot.restype = W.HANDLE
_k32.OpenProcess.restype = W.HANDLE


def processes():
    """{pid: (parent pid, exe name)}"""
    out = {}
    snap = _k32.CreateToolhelp32Snapshot(2, 0)  # TH32CS_SNAPPROCESS
    if not snap or snap == W.HANDLE(-1).value:
        return out
    try:
        e = _PE()
        e.dwSize = ctypes.sizeof(_PE)
        ok = _k32.Process32FirstW(snap, ctypes.byref(e))
        while ok:
            out[e.th32ProcessID] = (e.th32ParentProcessID, e.szExeFile)
            ok = _k32.Process32NextW(snap, ctypes.byref(e))
    finally:
        _k32.CloseHandle(snap)
    return out


def created(pid):
    """The process's creation time (FILETIME as int), None when it doesn't run (or can't be opened)."""
    h = _k32.OpenProcess(0x1000, False, pid)  # PROCESS_QUERY_LIMITED_INFORMATION
    if not h:
        return None
    try:
        code = W.DWORD()
        if not _k32.GetExitCodeProcess(h, ctypes.byref(code)) or code.value != 259:  # STILL_ACTIVE
            return None
        c, x, k, u = W.FILETIME(), W.FILETIME(), W.FILETIME(), W.FILETIME()
        if not _k32.GetProcessTimes(h, ctypes.byref(c), ctypes.byref(x), ctypes.byref(k), ctypes.byref(u)):
            return None
        return (c.dwHighDateTime << 32) | c.dwLowDateTime
    finally:
        _k32.CloseHandle(h)


def ancestors(pid=None):
    """[(pid, exe)] from pid (default: this process) to the root; stops at a reused parent PID."""
    procs = processes()
    pid = pid or os.getpid()
    chain, seen = [], set()
    while pid in procs and pid not in seen:
        seen.add(pid)
        parent, exe = procs[pid]
        chain.append((pid, exe))
        if parent in procs and (created(parent) or 0) > (created(pid) or 1 << 62):
            break  # the parent PID belongs to a newer process: the real parent is gone
        pid = parent
    return chain or [(os.getpid(), 'python.exe')]


def alive(owner):
    """Whether the owner process still runs (same PID and creation time). None: no PID recorded."""
    if not owner or not owner.get('pid'):
        return None
    c = created(int(owner['pid']))
    return c is not None and (not owner.get('created') or c == owner['created'])


def game_running():
    return any(exe.lower() == 'darksiders2.exe' for _, exe in processes().values())


# ---- the lock
def read_owner():
    """None when there is no lock; else the owner dict (tag None for a lock without an owner file)."""
    if not os.path.isdir(GAMELOCK):
        return None
    try:
        with open(os.path.join(GAMELOCK, OWNER), encoding='utf-8') as f:
            return json.load(f)
    except (OSError, ValueError):
        pass
    try:
        taken = os.path.getmtime(GAMELOCK)
    except OSError:
        return None  # released meanwhile
    text = ''
    try:
        for n in os.listdir(GAMELOCK):
            p = os.path.join(GAMELOCK, n)
            if os.path.isfile(p):
                text = open(p, encoding='utf-8', errors='replace').read().strip()[:80]
                break
    except OSError:
        pass
    return {'tag': None, 'taken': taken, 'text': text}


def lock_status(tag=None):
    """(state, owner, line): state as classify()."""
    o = read_owner()
    now = time.time()
    st = classify(o, tag, now, alive(o) if o and o.get('tag') else None,
                  game_running() if o and o.get('tag') is None else False)
    return st, o, describe(o, st, now)


def take_lock(tag, pid=None):
    """Takes the gamelock for `tag` (re-entrant for the same tag). pid: the process that will release it (default:
    the first long-lived ancestor). Returns (True, line) or (False, line about the holder)."""
    if not tag:
        return False, 'take_lock: a tag is needed'
    try:
        os.makedirs(SESSION_DIR, exist_ok=True)
        os.mkdir(GAMELOCK)
    except FileExistsError:
        st, o, line = lock_status(tag)
        if st == 'mine':
            return True, line
        if o is not None and o.get('tag') is None and time.time() - float(o.get('taken') or 0) < 5:
            time.sleep(1)  # another taker between its mkdir and its owner file
            st, o, line = lock_status(tag)
            if st == 'mine':
                return True, line
        return False, line
    except OSError as e:
        return False, 'take_lock: %s' % e
    if pid:
        pid, exe = int(pid), dict(ancestors(int(pid))).get(int(pid), '?')
    else:
        pid, exe = pick_owner_pid_exe(ancestors())
    now = time.time()
    owner = {'tag': tag, 'pid': pid, 'exe': exe, 'created': created(pid), 'taken': now,
             'when': datetime.datetime.fromtimestamp(now).strftime('%Y-%m-%d %H:%M:%S'),
             'worktree': REPO, 'cwd': os.getcwd(), 'cmd': ' '.join(sys.argv)[:200]}
    tmp = os.path.join(GAMELOCK, OWNER + '.tmp')
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump(owner, f, indent=1)
    os.replace(tmp, os.path.join(GAMELOCK, OWNER))
    return True, describe(owner, 'mine', now)


def pick_owner_pid_exe(chain):
    pid = pick_owner_pid(chain)
    return pid, dict(chain)[pid]


def _remove():
    for n in os.listdir(GAMELOCK):
        os.remove(os.path.join(GAMELOCK, n))
    os.rmdir(GAMELOCK)


def release_lock(tag):
    """Releases the lock if `tag` holds it. Returns (True, line) also when there was no lock; (False, line) when
    another owner holds it (left alone)."""
    st, o, line = lock_status(tag)
    if st == 'free':
        return True, 'gamelock: free (nothing to release)'
    if st != 'mine':
        return False, line
    _remove()
    return True, "gamelock: released by '%s'" % tag


def break_lock():
    """Removes a STALE lock (never a held one). Returns (True, line) or (False, line)."""
    st, o, line = lock_status(None)
    if st == 'free':
        return True, 'gamelock: free (nothing to break)'
    if st != 'stale':
        return False, line + ' (not stale: not broken)'
    _remove()
    with open(BROKEN_LOG, 'a', encoding='utf-8') as f:
        f.write('%s broke %s\n' % (datetime.datetime.now().isoformat(timespec='seconds'), json.dumps(o)))
    return True, 'gamelock: BROKEN (%s)' % line


def main(argv):
    args, opt, it = [], {}, iter(argv)
    for a in it:
        if a in ('--wait', '--pid'):
            opt[a] = next(it, '0')
        elif a == '--launch':
            opt[a] = True
        else:
            args.append(a)
    if not args or args[0] not in ('take', 'release', 'status', 'break') or \
            (args[0] in ('take', 'release') and len(args) < 2):
        print('usage: lock.py take|release|status|break <tag> [--wait <s>] [--pid <pid>] [--launch]')
        return 2
    cmd, tag = args[0], (args[1] if len(args) > 1 else None)
    if cmd == 'take':
        if opt.get('--launch') and os.path.exists(NO_LAUNCH):
            print('REFUSED: %s exists (the user stopped game tests)' % NO_LAUNCH)
            return 5
        deadline = time.time() + float(opt.get('--wait', 0))
        while True:
            ok, line = take_lock(tag, opt.get('--pid'))
            if ok or time.time() >= deadline:
                break
            print(line + ' (waiting)', flush=True)
            time.sleep(min(60, max(1, deadline - time.time())))
        print(line)
        return 0 if ok else 1
    if cmd == 'release':
        ok, line = release_lock(tag)
    elif cmd == 'break':
        ok, line = break_lock()
    else:
        st, o, line = lock_status(tag)
        ok = st in ('free', 'mine')
    print(line)
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
