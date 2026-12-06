# python -I tools/session/menu.py open|closed : press F2 until the DS2Fix menu is in that state (from the log's
# "Menu: opened/closed" lines). Close it before a probe presses keys in the game.
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drv  # noqa: E402

want = sys.argv[1] if len(sys.argv) > 1 else 'open'
ok = drv.menu(want)
print('menu', drv.menu_state())
sys.exit(0 if ok else 1)
