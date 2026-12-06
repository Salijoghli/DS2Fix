# python -I tools/session/pos.py : where Death is. Prints the log's last "Where:" line (written on every change of
# world / region / map area and after each dev travel), then opens F2 (Dev tab), crops its "Death:" line into
# <work>/pos.png (window pixels at 2560x1440) and closes F2 again.
import os
import re
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drv  # noqa: E402

w = [l for l in drv.logtext().splitlines() if 'Where:' in l]
print(w[-1][:300] if w else 'no Where: line yet')
if '--log' in sys.argv:
    sys.exit(0)
drv.menu('open')
time.sleep(0.4)
p = drv.grab(os.path.join(drv.B, 'pos_full.jpg'))
from PIL import Image  # noqa: E402
Image.open(p).crop((455, 290, 1300, 320)).save(os.path.join(drv.B, 'pos.png'))
print('F2 line:', os.path.join(drv.B, 'pos.png'))
drv.menu('closed')
