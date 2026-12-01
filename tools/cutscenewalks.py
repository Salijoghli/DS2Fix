"""Scenes whose finish cancels a walk their start began (src/cutscenetimed.h, kWalks).

Usage: python -I tools/cutscenewalks.py     (reads media/worlds.bin read-only; prints the C++ table; ~30 s)

A level script (visscriptmodulesystem) whose CinematicModule's start output (0) goes straight to an aifollowpathmodule
with links on its arrival output (1), while its finish output (1) sets that same character's behavior or move state
(InvokeMethodModule setBehavior*, an AI behavior module, setcharactermovestate): when the scene ends before the walk
did, the finish cancels the walk and the arrival chain never runs (z3_Earth_Rm05_AngelBarrier_Cine: Uriel sent
ambient before she reached the barrier, which stayed up). Paths are single waypoints (the walk's end = its position).
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from collectibles import WORLDS, Bad, package, walk, worlds  # noqa: E402

BEHAVIOR = ("aifollowpathmodule", "aifollowmodule", "aiinteractmodule", "aibehaviormodule", "setcharactermovestate")


def describe(e):
    c = e["_cls"]
    if c == "DelayModule":
        return "%.2g s delay" % e.get("Delay", 0.0)
    if c == "InvokeMethodModule":
        return "%s.%s" % ("/".join(e.get("ObjectNames") or []), e.get("MethodName", ""))
    if c == "setcharactermovestate":
        return "%s move state '%s'" % (e.get("Character", ""), e.get("MoveState", ""))
    return c


def main():
    d = open(WORLDS, "rb").read()
    rows = []
    for w in worlds(d):
        if w["test"]:
            continue
        vsms, named = [], {}
        for off, _ in w["layers"]:
            try:
                p = package(d, off)
            except Bad:
                continue

            def f(o):
                if o.get("_cls") == "visscriptmodulesystem":
                    vsms.append(o)
                if o.get("Name") and "Position" in o:
                    named.setdefault(o["Name"], o)
            walk(p, f)
        for v in vsms:
            ents = {m["ID"]: m for m in v["ModuleSystem"].get("Entities") or [] if isinstance(m, dict) and "ID" in m}
            for m in ents.values():
                if m["_cls"] != "CinematicModule":
                    continue
                links = m.get("EventLinks") or []
                for (o, t, i) in links:
                    fp = ents.get(t)
                    if o != 0 or not fp or fp["_cls"] != "aifollowpathmodule":
                        continue
                    arrive = [l for l in fp.get("EventLinks") or [] if l[0] == 1]
                    if not arrive:
                        continue
                    who = fp.get("Character", "")

                    def cancels(e):
                        if e["_cls"] == "InvokeMethodModule":
                            return who in (e.get("ObjectNames") or []) and e.get("MethodName", "").startswith("setBehavior")
                        return e["_cls"] in BEHAVIOR and e.get("Character") == who
                    fin = [ents.get(t2) for (o2, t2, _) in links if o2 == 1]
                    if not any(e and cancels(e) for e in fin):
                        continue
                    wp = named.get(fp.get("Path"))
                    if not wp or wp["_cls"] != "waypoint":
                        print("// skipped %s: path %s is not a single waypoint" % (m["CinematicName"], fp.get("Path")))
                        continue
                    chain, todo, seen = [], list(arrive), set()
                    while todo and len(chain) < 8:
                        _, t2, _ = todo.pop(0)
                        if t2 in seen or t2 not in ents:
                            continue
                        seen.add(t2)
                        chain.append(describe(ents[t2]))
                        todo += ents[t2].get("EventLinks") or []
                    sig = fp.get("EventLinks") or []
                    rows.append((m["CinematicName"], i, who, fp["Path"], wp["Position"], sig, " -> ".join(chain)))
    for name, inp, who, path, pos, sig, chain in sorted(rows, key=lambda r: r[0].lower()):
        print('    // %s: %s' % (path, chain))
        print('    {"%s", %d, "%s", {%.1ff, %.1ff, %.1ff}, %d, {%s}},' % (
            name, inp, who, pos[0], pos[1], pos[2], len(sig), ", ".join("{%d, %d}" % (a, c) for a, _, c in sig)))


if __name__ == "__main__":
    main()
