# python -I tools/session/test_lock.py : lock.py's doctests plus take / release / break on a temporary lock folder
# (never the real build/session/gamelock), and drv.launch's lock decision with the launch stubbed out (no game starts).
# Exit 0 when all pass. regress.py runs it with the unit tests.
import doctest
import json
import os
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lock  # noqa: E402

fails = []


def check(name, cond):
    if not cond:
        fails.append(name)
        print('FAIL', name)


def launch_checks(d):
    """drv.launch's lock decision, with Steam, the game and the log stubbed out (nothing starts)."""
    os.environ['DS2_WORK'] = os.path.join(d, 'work')
    os.environ.pop('DS2_LOCK_TAG', None)
    import drv
    calls = []
    drv._launch = lambda until, timeout: calls.append(1) or 0
    drv.running = lambda: False
    drv.cap_fps = lambda: None
    drv.probe_flags = lambda: ['DS2Fix_devtest']
    drv.note = lambda *a: None
    drv.NO_LAUNCH = os.path.join(d, 'NO_LAUNCH_drv')
    check('launch: free lock taken for the tag', drv.launch(tag='me') == 0 and lock.lock_status('me')[0] == 'mine')
    check('launch: own lock', drv.launch(tag='me') == 0 and len(calls) == 2)
    check('launch: another owner refused (6)', drv.launch(tag='other') == 6 and len(calls) == 2)
    check('launch: held, no tag refused (6)', drv.launch() == 6 and len(calls) == 2)
    os.environ['DS2_LOCK_TAG'] = 'me'
    check('launch: DS2_LOCK_TAG names the owner', drv.launch() == 0 and len(calls) == 3)
    del os.environ['DS2_LOCK_TAG']
    lock.release_lock('me')
    open(drv.NO_LAUNCH, 'w').close()
    check('launch: NO_LAUNCH refused (5), lock untouched', drv.launch(tag='me') == 5 and lock.read_owner() is None)
    os.remove(drv.NO_LAUNCH)


def main():
    r = doctest.testmod(lock)
    check('doctests (%d failed of %d)' % (r.failed, r.attempted), r.failed == 0)
    with tempfile.TemporaryDirectory() as d:
        lock.SESSION_DIR = d
        lock.GAMELOCK = os.path.join(d, 'gamelock')
        lock.BROKEN_LOG = os.path.join(d, 'gamelock-broken.log')

        check('free at start', lock.lock_status('a')[0] == 'free')
        ok, line = lock.take_lock('a')
        check('take a', ok)
        o = lock.read_owner()
        check('owner file: tag, pid, worktree, time',
              o['tag'] == 'a' and o['pid'] and o['worktree'] == lock.REPO and o['taken'] and o['created'])
        check('owner pid is a long-lived ancestor (alive)', lock.alive(o) is True)
        check('re-entrant for a', lock.take_lock('a')[0])
        check('b refused', not lock.take_lock('b')[0])
        check('status for b: held', lock.lock_status('b')[0] == 'held')
        check('status without tag: held', lock.lock_status(None)[0] == 'held')
        check('b cannot release', not lock.release_lock('b')[0] and os.path.isdir(lock.GAMELOCK))
        check('live owner: break refused', not lock.break_lock()[0] and os.path.isdir(lock.GAMELOCK))
        check('a releases', lock.release_lock('a')[0] and not os.path.exists(lock.GAMELOCK))
        check('release when free is ok', lock.release_lock('a')[0])

        # An owner process that is gone: a child python that exits at once.
        p = subprocess.Popen([sys.executable, '-c', 'pass'])
        p.wait()
        time.sleep(0.2)
        check('take for a dead pid', lock.take_lock('dead', pid=p.pid)[0])
        o = lock.read_owner()
        check('dead pid recorded', o and o['pid'] == p.pid)
        check('dead owner, young: held', lock.lock_status('b')[0] == 'held')
        check('young: break refused', not lock.break_lock()[0])
        o['taken'] -= (lock.STALE_MIN + 1) * 60
        with open(os.path.join(lock.GAMELOCK, lock.OWNER), 'w', encoding='utf-8') as f:
            json.dump(o, f)
        st, _, line = lock.lock_status('b')
        check('dead owner, old: stale', st == 'stale' and 'STALE' in line)
        check('b still cannot take a stale lock silently', not lock.take_lock('b')[0])
        check('break a stale lock', lock.break_lock()[0] and not os.path.exists(lock.GAMELOCK))
        check('break logged', 'dead' in open(lock.BROKEN_LOG, encoding='utf-8').read())

        # A raw mkdir (old callers): held, never mine.
        os.mkdir(lock.GAMELOCK)
        with open(os.path.join(lock.GAMELOCK, 'who'), 'w') as f:
            f.write('someone agent')
        st, o, line = lock.lock_status('someone')
        check('raw mkdir: held for any tag', st == 'held' and o['tag'] is None and 'someone agent' in line)
        check('raw mkdir: take refused', not lock.take_lock('x')[0])
        lock._remove()

        # The CLI.
        env = dict(os.environ)
        cli = [sys.executable, '-I', '-c',
               'import sys; sys.path.insert(0, %r); import lock; lock.SESSION_DIR = %r; lock.GAMELOCK = %r; '
               'sys.exit(lock.main(sys.argv[1:]))' % (os.path.dirname(os.path.abspath(lock.__file__)), d, lock.GAMELOCK)]
        rc = lambda *a: subprocess.run(cli + list(a), capture_output=True, text=True, env=env).returncode  # noqa: E731
        check('cli usage', rc() == 2 and rc('take') == 2)
        check('cli take', rc('take', 'c') == 0)
        check('cli take other', rc('take', 'd') == 1)
        check('cli status other', rc('status', 'd') == 1 and rc('status', 'c') == 0)
        check('cli release other', rc('release', 'd') == 1)
        check('cli release', rc('release', 'c') == 0 and rc('status') == 0)
        cli[3] = cli[3].replace('lock.GAMELOCK = ', 'lock.NO_LAUNCH = %r; lock.GAMELOCK = ' % os.path.join(d, 'NO_LAUNCH'))
        open(os.path.join(d, 'NO_LAUNCH'), 'w').close()
        check('cli take --launch refused under NO_LAUNCH', rc('take', 'e', '--launch') == 5 and rc('status') == 0)
        check('cli take (a build) under NO_LAUNCH', rc('take', 'e') == 0 and rc('release', 'e') == 0)
        launch_checks(d)
    print('test_lock: %s' % ('PASS' if not fails else 'FAIL: ' + ', '.join(fails)))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
