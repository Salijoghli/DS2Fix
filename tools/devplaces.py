"""Places and scenes for the dev toolkit (F2 Dev tab, DS2Fix_devtest): writes src/devplaces_list.h.

Usage: python -I tools/devplaces.py [--header src/devplaces_list.h]     (reads media/worlds.bin read-only; ~30 s)

What it lists (worlds.bin, format notes in tools/collectibles.py):
    worlds     every non-test world with the name the game's scripts use for it (TeleportHelper.warpToMap's first
               argument: "World", "Z2_World", "DLC1_World", ... the file names are lower case)
    regions    every loadable level region (WorldRegionData with CanLoad not false): its spawn waypoint (a waypoint
               named "Start" in that region, else the first one named like a respawn / start point), the load region
               to arrive in (the region's "StartLoadRegion", else the load region nearest the spawn point) and the
               spawn point's position (else the centre of the region's cells)
    waypoints  every named waypoint object (where the level scripts put respawns, fast travel arrivals, walks) with its
               region and position: Death can be put there after arriving
    fast travel the map icons with fast travel data (FastTravelWorld / Region / SpawnPoint / LoadRegion), exactly what
               the game's own fast travel (MapMenu script -> TeleportHelper.warpToMap) passes
    scenes     every "cinematic" world object (a CinematicComponent holding a DSCinematic), with its region, length
               (the director's Length) and the level script (visscriptmodulesystem) whose CinematicModule plays it
"""
import argparse
import math
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from collectibles import WORLDS, Bad, package, walk, worlds  # noqa: E402

SKIP_WORLDS = {"ui_death", "shortcuts"}
SPAWNISH = re.compile(r"(?i)start|respawn|respwn|respwan|spawn|fasttravel|checkpoint")


def script_world(name):
    """'world' -> 'World', 'z2_world' -> 'Z2_World', 'dlc1_world' -> 'DLC1_World'."""
    if name == "world":
        return "World"
    pre, _, rest = name.partition("_")
    return pre.upper() + "_" + rest[:1].upper() + rest[1:]


def director_length(o):
    found = []

    def f(x):
        if isinstance(x, dict):
            if x.get("_cls") in ("DSCinematicDirector", "CinematicDirector") and "Length" in x:
                found.append(x["Length"])
            for v in x.values():
                f(v)
        elif isinstance(x, list):
            for v in x:
                f(v)
    f(o.get("Components"))
    return found[0] if found else 0.0


def load():
    d = open(WORLDS, "rb").read()
    out_worlds, regions, waypoints, fast, scenes = [], [], [], [], []
    for w in worlds(d):
        if w["test"] or w["name"] in SKIP_WORLDS:
            continue
        wi = len(out_worlds)
        out_worlds.append((w["name"], script_world(w["name"])))
        root = package(d, w["package"])
        rdata = {rd["ID"]: rd for rd in root["RegionData"]}
        cells, loadregs = {}, {}
        for off, _ in w["regions"]:
            try:
                g = package(d, off)
            except Bad:
                continue
            for c in g.get("Cells") or []:
                if isinstance(c, dict) and "Position" in c:
                    cells.setdefault(c.get("RegionID"), []).append(c["Position"])
            for lr in g.get("LoadRegions") or []:
                if isinstance(lr, dict) and lr.get("Name") and "Position" in lr:
                    loadregs.setdefault(lr.get("RegionID"), []).append((lr["Name"], lr["Position"]))
        wps, cines, vsm_of = [], [], {}
        for off, _ in w["layers"]:
            try:
                p = package(d, off)
            except Bad:
                continue

            def f(o):
                c = o.get("_cls", "")
                if c in ("waypoint", "spawnpoint") and o.get("Name") and "Position" in o and (
                        c == "waypoint" or o["Name"] == "Start"):
                    wps.append((o["Name"], o.get("RegionID"), o["Position"]))
                elif c == "cinematic" and o.get("Name") and "Position" in o:
                    cines.append((o["Name"], o.get("RegionID"), o["Position"], director_length(o)))
                elif c == "FastTravelTile" or "FastTravelWorld" in o:
                    if o.get("FastTravelWorld") and o.get("FastTravelRegion"):
                        fast.append((o.get("Name") or c, o["FastTravelWorld"], o["FastTravelRegion"],
                                     o.get("FastTravelSpawnPoint") or "", o.get("FastTravelLoadRegion") or ""))
                elif c == "visscriptmodulesystem":
                    for m in (o.get("ModuleSystem") or {}).get("Entities") or []:
                        if isinstance(m, dict) and m.get("_cls") == "CinematicModule" and m.get("CinematicName"):
                            vsm_of.setdefault(m["CinematicName"], o.get("Name", ""))
            walk(p, f)
        index = {}
        for rid, rd in sorted(rdata.items(), key=lambda kv: kv[1]["Name"].lower()):
            if rd.get("CanLoad") is False or rd["Name"] == "Global":
                continue
            mine = [x for x in wps if x[1] == rid]
            spawn = next((x for x in mine if x[0] == "Start"), None) or \
                next((x for x in mine if SPAWNISH.search(x[0])), None)
            pos = spawn[2] if spawn else None
            if pos is None and cells.get(rid):
                cs = cells[rid]
                pos = tuple(sum(c[i] for c in cs) / len(cs) for i in range(3))
            lrs = loadregs.get(rid, [])
            lr = next((x for x in lrs if x[0] == "StartLoadRegion"), None)
            if lr is None and lrs and pos:
                lr = min(lrs, key=lambda x: math.dist(x[1], pos))
            index[rid] = len(regions)
            regions.append((rd["Name"], wi, spawn[0] if spawn else "", lr[0] if lr else "", pos or (0.0, 0.0, 0.0),
                            pos is not None))
        for name, rid, pos in sorted(wps, key=lambda x: x[0].lower()):
            if rid in index:
                waypoints.append((name, index[rid], pos))
        for name, rid, pos, length in sorted(cines, key=lambda x: x[0].lower()):
            if rid in index:
                scenes.append((name, index[rid], pos, length, vsm_of.get(name, "")))
    return out_worlds, regions, waypoints, fast, scenes


def s(x):
    return '"' + x.replace("\\", "\\\\").replace('"', '\\"') + '"'


def f3(p):
    return "%.1ff, %.1ff, %.1ff" % tuple(p)


def write_header(path, data):
    ws, regions, waypoints, fast, scenes = data
    script_names = {w[1] for w in ws}
    L = ["#pragma once",
         "// Generated by tools/devplaces.py from media/worlds.bin (do not edit). Places and scenes for the dev toolkit",
         "// (src/fixes/devtools.cpp): worlds, loadable level regions with their spawn waypoint and load region, named",
         "// waypoints, the map's fast travel points and the scene (cinematic) objects.",
         "",
         "namespace devplaces {",
         "struct World {",
         "    const char* file;    // worlds.bin name",
         "    const char* script;  // the name the game's scripts use (TeleportHelper.warpToMap)",
         "};",
         "struct Region {",
         "    const char* name;",
         "    int world;           // index into kWorlds",
         "    const char* spawn;   // spawn waypoint (\"\" = none found)",
         "    const char* load;    // load region (\"\" = none found)",
         "    float pos[3];        // spawn point, else the centre of the region's cells",
         "    bool hasPos;",
         "};",
         "struct Waypoint {",
         "    const char* name;",
         "    int region;          // index into kRegions",
         "    float pos[3];",
         "};",
         "struct FastTravel {",
         "    const char* icon;    // the map icon object",
         "    const char* world, *region, *spawn, *load;  // what the game's fast travel passes",
         "};",
         "struct Scene {",
         "    const char* name;    // the cinematic object (a CinematicModule's CinematicName)",
         "    int region;",
         "    float pos[3];",
         "    float length;        // seconds (director Length), 0 = unknown",
         "    const char* script;  // level script (visscriptmodulesystem) that plays it, \"\" = none found",
         "};",
         "",
         "inline constexpr World kWorlds[] = {"]
    L += ["    {%s, %s}," % (s(a), s(b)) for a, b in ws]
    L += ["};", "", "inline constexpr Region kRegions[] = {"]
    L += ["    {%s, %d, %s, %s, {%s}, %s}," % (s(n), w, s(sp), s(lr), f3(p), "true" if hp else "false")
          for n, w, sp, lr, p, hp in regions]
    L += ["};", "", "inline constexpr Waypoint kWaypoints[] = {"]
    L += ["    {%s, %d, {%s}}," % (s(n), r, f3(p)) for n, r, p in waypoints]
    L += ["};", "", "inline constexpr FastTravel kFastTravel[] = {"]
    seen = set()
    for icon, w, r, sp, lr in sorted(fast, key=lambda x: (x[1], x[2], x[0])):
        if (icon, w, r) in seen:
            continue
        seen.add((icon, w, r))
        if w not in script_names:
            print("note: fast travel %s names world %s, not in the world list" % (icon, w))
        L.append("    {%s, %s, %s, %s, %s}," % (s(icon), s(w), s(r), s(sp), s(lr)))
    L += ["};", "", "inline constexpr Scene kScenes[] = {"]
    L += ["    {%s, %d, {%s}, %.2ff, %s}," % (s(n), r, f3(p), ln, s(v)) for n, r, p, ln, v in scenes]
    L += ["};", "}  // namespace devplaces", ""]
    with open(path, "w", newline="\n") as fh:
        fh.write("\n".join(L))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--header")
    a = ap.parse_args()
    data = load()
    ws, regions, waypoints, fast, scenes = data
    print("%d worlds, %d regions (%d without spawn waypoint, %d without load region), %d waypoints, "
          "%d fast travel points, %d scenes (%d with a level script)" % (
              len(ws), len(regions), sum(1 for r in regions if not r[2]), sum(1 for r in regions if not r[3]),
              len(waypoints), len(fast), len(scenes), sum(1 for x in scenes if x[4])))
    if a.header:
        write_header(a.header, data)


if __name__ == "__main__":
    main()
