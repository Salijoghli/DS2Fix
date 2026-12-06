# python -I tools/session/ingame.py : from the title, tap Space (intros, Continue, loading screen) only until DS2Fix logs
# "HUD: in world"; never blind taps (Space in the world is jump). Exit codes: 0 in world, 4 crash, 5 never got there.
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drv  # noqa: E402

sys.exit(drv.ingame())
