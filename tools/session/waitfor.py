# python -I tools/session/waitfor.py <regex> [<timeout s>] [<since>] : wait until DS2Fix.log has a line matching
# <regex>, print the match. <since>: a character offset ("now" = only lines written from now on).
# Exit codes: 0 found, 1 timeout, 2 the game is gone.
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drv  # noqa: E402

rx = sys.argv[1]
tmo = float(sys.argv[2]) if len(sys.argv) > 2 else 120
since = sys.argv[3] if len(sys.argv) > 3 else '0'
since = len(drv.logtext()) if since == 'now' else int(since)
m = drv.wait_log(rx, tmo, since, poll=0.5)
if m:
    print(m.group(0)[:400])
    sys.exit(0)
print('GAME GONE' if not drv.running() else 'TIMEOUT')
sys.exit(2 if not drv.running() else 1)
