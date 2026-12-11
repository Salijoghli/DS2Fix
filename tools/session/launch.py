# python -I tools/session/launch.py [<until-regex>] [<timeout s>] : start the game through Steam and wait until the
# fresh DS2Fix.log matches (default "Menu: ready"). start.py does this plus the watcher and getting into the world.
# Exit codes: 0 ok, 1 timeout, 2 no game after 60 s (Cloud Conflict dialog?), 3 already running, 4 crash, 5 NO_LAUNCH,
# 6 the gamelock is another owner's (DS2_LOCK_TAG names yours; see lock.py).
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drv  # noqa: E402

sys.exit(drv.launch(sys.argv[1] if len(sys.argv) > 1 else r'Menu: ready',
                    float(sys.argv[2]) if len(sys.argv) > 2 else 240))
