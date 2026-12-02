"""Scenes whose start chain sets Death's move state later than src/cutscenetimed.h (kScenes) says.

Usage: python -I tools/cutscenelate.py     (reads media/worlds.bin and src/cutscenetimed.h read-only; ~30 s)

kScenes was generated following only Delay chains from a CinematicModule's start output. The level scripts also hang
timed chains off other modules' outputs, most of all enablecharactercontrolmodule's third output (InputDisabled, fired
by the scene start's "control off"; scripts.obsp lists its events as Out, InputEnabled, InputDisabled). Z4_LD_08
Intro_Cine: start -> control off -> 5 s -> Death "Special - Walk Forward"; a skip at 3.3 s left Death walking after the
scene. This follows every module's first output (and all three of enablecharactercontrolmodule's) through Delay chains
and prints, per scene, the setcharactermovestate steps on Death that come after its kScenes time, and "HOLD: needs
<t>" when one of them puts Death in a hold state (cutscenelogic.h kHeldStates: the scripted walk, the cinematic idles)
or ends the hold he is in then: kScenes needs that time, or a skip leaves Death walking / frozen until it comes (the
safety net in cutsceneskip.cpp ends such a hold too). "idle only": the late steps only set an idle, harmless.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from collectibles import Bad, WORLDS, package, walk, worlds  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HELD = {"special - walk forward", "idle - cinematic", "special - idle no look",
        "special - idle look around (cinematic)", "special - idle", "special - scythe idle"}
STOP = {"TriggerEventModule", "CinematicModule", "gamepadlistener", "ExternalCallModule"}


def table():
    src = open(os.path.join(ROOT, "src", "cutscenetimed.h"), encoding="utf-8").read()
    return {n.lower(): float(t) for n, t in re.findall(r'\{"([^"]+)", ([0-9.]+)f\}', src)}


def lengths(d, ws):
    out = {}
    for w in ws:
        for off, _ in w["layers"]:
            try:
                p = package(d, off)
            except Bad:
                continue

            def f(o):
                if o.get("_cls") == "cinematic":
                    dirs = []
                    walk(o, lambda x: dirs.append(x) if x.get("_cls") == "DSCinematicDirector" else None)
                    if dirs:
                        out[o.get("Name")] = dirs[0].get("Length", 0.0)
            walk(p, f)
    return out


def main():
    d = open(WORLDS, "rb").read()
    ws = [w for w in worlds(d) if not w["test"]]
    known, lens = table(), lengths(d, ws)
    rows = {}
    for w in ws:
        for off, _ in w["layers"]:
            try:
                p = package(d, off)
            except Bad:
                continue
            vsms = []
            walk(p, lambda o: vsms.append(o) if o.get("_cls") == "visscriptmodulesystem" else None)
            for v in vsms:
                ents = {m["ID"]: m for m in v["ModuleSystem"].get("Entities") or [] if isinstance(m, dict) and "ID" in m}
                for m in ents.values():
                    if m["_cls"] != "CinematicModule":
                        continue
                    name = m.get("CinematicName", "")
                    steps, seen = [], set()
                    todo = [(t, i, 0.0, 0) for (o, t, i) in m.get("EventLinks") or [] if o == 0]
                    while todo:
                        t, inp, at, depth = todo.pop()
                        e = ents.get(t)
                        if not e or (t, inp) in seen or depth > 16:
                            continue
                        seen.add((t, inp))
                        c = e["_cls"]
                        if c == "DelayModule":
                            todo += [(t2, i2, at + float(e.get("Delay", 0.0)), depth + 1)
                                     for (o2, t2, i2) in e.get("EventLinks") or [] if o2 == 0]
                            continue
                        if c == "setcharactermovestate" and e.get("Character") == "Death":
                            steps.append((at, e.get("MoveState", "")))
                        if c in STOP:
                            continue
                        outs = {0, 1, 2} if c == "enablecharactercontrolmodule" else {0}
                        todo += [(t2, i2, at, depth + 1) for (o2, t2, i2) in e.get("EventLinks") or [] if o2 in outs]
                    have = known.get(name.lower(), 0.0)
                    late = sorted(s for s in steps if s[0] > max(have, 1.0) + 0.05)
                    if late:
                        # the time up to which a skip must wait: the last late step that puts Death in a hold or ends
                        # the hold he is in then (the state an earlier step set)
                        need, state = 0.0, ""
                        for at, st in sorted(steps):
                            if at > max(have, 1.0) + 0.05 and (st.lower() in HELD or state.lower() in HELD):
                                need = at
                            state = st
                        rows[name] = (have, late, need)
    for name in sorted(rows, key=str.lower):
        have, late, need = rows[name]
        print("%-44s length %5.1f  table %4.1f  %s  %s" % (
            name, lens.get(name, -1), have, ("HOLD: needs %.1f" % need) if need else "idle only",
            ", ".join("%.2f s '%s'" % s for s in late)))


if __name__ == "__main__":
    main()
