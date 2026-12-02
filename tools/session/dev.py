# python -I tools/session/dev.py "<command>" [<field y>] : type one dev toolkit command into F2 > Dev > Command and run
# it, print the Dev:/Where: lines it logged. F2 must be open on the Dev tab (menu.py open; the tab is remembered).
# Prefer a DS2Fix_devtest file at launch; this is for commands mid-session. Window pixels at 2560x1440: the command
# field at y 882 (pass another y when the tab is scrolled), field x 1000, Run button x 1642. The field is cleared
# first: after a goto, Enter in the overlay re-runs the previous command.
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drv  # noqa: E402

cmd = sys.argv[1]
y = float(sys.argv[2]) if len(sys.argv) > 2 else 882
n0 = len(drv.logtext())
drv.focus()
drv.menu_click(1000, y)
time.sleep(0.3)
drv.tap('end')
drv.kdown('lctrl')
drv.tap('a')
drv.kup('lctrl')
time.sleep(0.1)
drv.tap('backspace')
time.sleep(0.2)
drv.type_text(cmd)
time.sleep(0.3)
drv.grab(os.path.join(drv.B, 'cmdline.jpg'), half=True)  # what was typed, if the result looks wrong
drv.menu_click(1642, y)
time.sleep(2.0)
for line in drv.logtext()[n0:].splitlines():
    if 'Dev:' in line or 'Where:' in line:
        print(line[:300])
