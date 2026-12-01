"""Scripted flights the player rides (Bird actors on a path) and where a skip may jump them (src/ridelist.h).

Usage: python -I tools/rides.py [--header src/ridelist.h]     (reads worlds.bin and scripts.obsp read-only; ~30 s)

A ride is a Bird actor (native class Bird, scripts.obsp packages with a PathToFollowNames override, e.g.
griffon/griffon_ao) spawned by a level script's SpawnerEventModule. Once it grabs the player, its BirdFlight move state
flies it along the BezierCurve(s) named in PathToFollowNames with the player on its back; the level script drops the
player off from a trigger region near the path's end (Z3_AO_03_Dismount_Trg_01 -> the dismount cinematic ->
onDismountEvent). The skip moves the flight forward along its own path (BirdFlight distance) to shortly before the
first trigger-like object the path runs into after its start (script triggers, map / dust / kill triggers): every
trigger then still fires in order, by flying through it, so the level script sees the same ride end. Trigger volumes
are taken as boxes with Scale as half extents (conservative) grown by MARGIN.
"""
import argparse
import math
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from collectibles import OBSP, WORLDS, Bad, package, walk, worlds  # noqa: E402

START = 2000.0    # distance flown before a skip is offered (takeoff with the player)
MARGIN = 200.0    # added to each trigger's radius
LEAD = 2000.0     # the skip lands this far before the first trigger (a few seconds of flight: streaming catches up)
SAMPLES = 400     # per curve segment


def bird_classes():
    """{class path: [path names]} from scripts.obsp packages that override PathToFollowNames."""
    d = open(OBSP, "rb").read()
    out = {}
    for m in re.finditer(rb"PathToFollowNames", d):
        seg = d[max(0, m.start() - 200):m.start() + 600]
        cls = "?"
        for n in re.finditer(rb"(.{4})([a-z0-9_]+/[a-z0-9_]+)", seg[:200], re.S):
            if int.from_bytes(n.group(1), "little") == len(n.group(2)):
                cls = n.group(2).decode()
                break  # the package's own name comes first, then its parent's
        paths = []
        for n in re.finditer(rb"\x05\xff", seg[200:]):  # inline strings: u8 FF, u16 length, chars
            i = 200 + n.end()
            ln = int.from_bytes(seg[i:i + 2], "little")
            paths.append(seg[i + 2:i + 2 + ln].decode("latin-1"))
        out[cls] = paths
    return out


def bezier(c, T, t):
    P = c[0]
    return [(1 - t) ** 3 * P[0][k] + 3 * (1 - t) ** 2 * t * P[1][k] + 3 * (1 - t) * t * t * P[2][k] + t ** 3 * P[3][k]
            + T[k] for k in range(3)]


def inside(o, q):
    """q in the object's box (Scale as half extents, rotated by its yaw), grown by MARGIN; a sphere of radius |Scale|
    when it is also pitched or rolled."""
    sc = o.get("Scale") or (100.0, 100.0, 100.0)
    rx, ry, rz = o.get("Rotation") or (0.0, 0.0, 0.0)
    d = [q[k] - o["Position"][k] for k in range(3)]
    if abs(rx) > 0.01 or abs(ry) > 0.01:
        return math.hypot(*d) < math.hypot(*sc) + MARGIN
    a = math.radians(rz)
    lx = d[0] * math.cos(a) + d[1] * math.sin(a)
    ly = -d[0] * math.sin(a) + d[1] * math.cos(a)
    return abs(lx) <= sc[0] + MARGIN and abs(ly) <= sc[1] + MARGIN and abs(d[2]) <= sc[2] + MARGIN


def is_trigger(o):
    return "trigger" in o.get("_cls", "").lower()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--header")
    a = ap.parse_args()
    birds = bird_classes()
    d = open(WORLDS, "rb").read()
    rides = []
    for w in worlds(d):
        if w["test"]:
            continue
        objs, vsms = {}, []
        for off, _ in w["layers"]:
            try:
                p = package(d, off)
            except Bad:
                continue

            def f(o):
                if o.get("_cls") == "visscriptmodulesystem":
                    vsms.append(o)
                elif isinstance(o.get("Name"), str):
                    objs.setdefault(o["Name"], []).append(o)
            walk(p, f)
        trig_refs = {}
        for v in vsms:
            for m in v["ModuleSystem"].get("Entities") or []:
                if isinstance(m, dict) and m["_cls"] == "TriggerEventModule":
                    for n in m.get("WorldObjects") or []:
                        if n:
                            trig_refs.setdefault(n, v.get("Name"))
        for v in vsms:
            for m in v["ModuleSystem"].get("Entities") or []:
                if not isinstance(m, dict) or m["_cls"] != "SpawnerEventModule" or m.get("ClassToSpawn") not in birds:
                    continue
                for pname in birds[m["ClassToSpawn"]]:
                    cv = next((o for o in objs.get(pname, []) if o.get("_cls") == "BezierCurve"), None)
                    if not cv:
                        print("missing path", pname, file=sys.stderr)
                        continue
                    T = cv["Transform"][3][:3]
                    pts, acc = [], 0.0
                    for c in cv["SmoothCurves"]:
                        for i in range(SAMPLES):
                            pts.append((acc + c[2] * i / SAMPLES, bezier(c, T, i / SAMPLES)))
                        acc += c[2]
                    first = None
                    for n, o in ((n, o) for n, l in objs.items() for o in l):
                        if not is_trigger(o) or "Position" not in o:
                            continue
                        entry, was = None, False  # first time the path goes into it after START
                        for s, q in pts:
                            now = inside(o, q)
                            if now and not was and s > START:
                                entry = s
                                break
                            was = now
                        if entry is not None and (first is None or entry < first[0]):
                            first = (entry, n, o["_cls"], trig_refs.get(n, ""))
                    end = [n for n, l in objs.items() if any(is_trigger(o) for o in l) and trig_refs.get(n) == v.get("Name")]
                    skip_to = (first[0] - LEAD) if first else acc - LEAD
                    rides.append(dict(world=w["name"], vsm=v.get("Name"), cls=m["ClassToSpawn"], path=pname,
                                      length=cv["CurveLength"], skipTo=skip_to, first=first, end=end))
    for r in rides:
        print("%s %s %s: path %s %.1f, first trigger %s, skip to %.0f; ride end trigger(s) %s" % (
            r["world"], r["vsm"], r["cls"], r["path"], r["length"], r["first"], r["skipTo"], r["end"]))
    if a.header:
        with open(a.header, "w", newline="\n") as f:
            f.write("#pragma once\n// Generated from media/worlds.bin + scripts.obsp (tools/rides.py): scripted flights "
                    "the player rides (Bird\n// actors flying a BezierCurve), identified in game by their path's "
                    "length (BirdFlight state +0xE0).\n// skipTo: path distance a skip jumps the flight to, %.0f units "
                    "before the first trigger the path runs\n// into after its start, so every trigger on the way "
                    "(map, region name, the level script's dismount\n// trigger) still fires by flying through it. "
                    "Pure data, used by cutscenelogic.h.\n\nnamespace ridelist {\n\nstruct Ride {\n"
                    "    const char* path;     // BezierCurve name\n    float length;         // its CurveLength\n"
                    "    float skipTo;         // distance along it the skip jumps to\n"
                    "    const char* trigger;  // first trigger ahead of skipTo (logged)\n};\n\n"
                    "inline constexpr Ride kRides[] = {\n" % LEAD)
            for r in rides:
                f.write('    {"%s", %.4ff, %.1ff, "%s"},  // %s, %s (%s)\n' % (
                    r["path"], r["length"], r["skipTo"], r["first"][1] if r["first"] else "", r["world"], r["vsm"],
                    r["cls"]))
            f.write("};\n\n}  // namespace ridelist\n")


if __name__ == "__main__":
    main()
