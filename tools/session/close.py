# python -I tools/session/close.py : close the game the normal way (WM_CLOSE) and wait up to 120 s for it to exit,
# then check the exit (tools/exitcheck.ps1 reads "closed cleanly"). Exit codes: 0 closed, 1 still running.
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drv  # noqa: E402

h, _ = drv.game_hwnd()
if not h:
    print('not running')
    sys.exit(0)
drv.u.PostMessageW(h, 0x10, 0, 0)
drv.note('WM_CLOSE sent')
t0 = time.time()
while time.time() - t0 < 120:
    time.sleep(1)
    if not drv.running():
        time.sleep(2)
        if not drv.running():
            drv.note('exited after %.0f s' % (time.time() - t0))
            subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
                            os.path.join(drv.REPO, 'tools', 'exitcheck.ps1'), '-Log', drv.LOG])
            sys.exit(0)
print('STILL RUNNING after 120 s')
sys.exit(1)
