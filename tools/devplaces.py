"""Places and scenes for the dev toolkit (F2 Dev tab, DS2Fix_devtest): writes src/devplaces_list.h.

Usage: python -I tools/devplaces.py [--header src/devplaces_list.h] [--bosses]
       (reads media/worlds.bin read-only; ~30 s; --bosses prints each boss's start chain)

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
    bosses     the fights of BOSSES (a boss = a class whose script calls registerBoss: the HUD's boss bar). From the
               SpawnMonsterEventModule that spawns the boss's spawn point, back through the level scripts' links
               (VisScriptCallModule -> ExternalCallModule, a cinematic's VisScriptTrack -> the CinematicModule that
               plays it) to what starts the fight: a trigger region Death walks into (TriggerEventModule), an event on
               an object (AttachEventModule, e.g. a door's onInteractive), the region's load (StartModule), or an
               external call nothing in the level scripts makes (a script or a menu does). Along that chain: the save
               flags it checks (SaveDataModule output 0 = the flag has the value, 1 = it hasn't; debug cutscene
               switches left out) and the objectives; the flags / objectives that enable the trigger or listener; the
               first external call after the start (the toolkit calls it directly when the start did nothing); the
               flags the boss's death sets (named like dead / defeat / killed / complete / played ...: cleared). The
               spot where Death waits: the nearest waypoint outside the trigger, else beside it away from the boss
               (near the boss for a fight that starts by itself); the region to travel to: that waypoint's. The
               Crucible's flags are its progress and are left out (its floors start from their call).
"""
import argparse
import collections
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


# Bosses: key, label, world, the boss's spawn point (class from it). Several fights a class has: the spawn point picks.
BOSSES = [
    ("guardian", "The Guardian", "world", "ConstructBossSpawn"),
    ("gharn", "Gharn", "world", "Z1_MD1_RM09_ENC01_Gharn"),
    ("mossnoss", "Moss Noss (Z1_MD2_Rm17)", "world", "MossNossSpawn"),
    ("hulk", "Construct Hulk (Z1_MD3_Rm13)", "world", "Z1_MD3_Rm13_Construct_Hulk_Spn_01"),
    ("ghorn", "Ghorn (Z1_SD2_Rm09)", "world", "Z1_SD2_Rm09_ENC01_Spawner_02"),
    ("foundry", "Corrupted construct (Foundry, Z1_LD_Rm12)", "world", "CC_Spawn"),
    ("bheithir", "Bheithir", "world", "Z1_OS_08_BN_LavaNoss"),
    ("gorewood", "Gorewood", "world", "Z1_06_BN_MGolem_Spn_01"),
    ("bumble", "Ice bone giant (Z0_CF_Rm05)", "z0_world", "Z0_CF_Rm05_BoneGiantIce_Spn_01"),
    ("deadlord", "Dead Lord (Z2_MD2_Rm11)", "z2_world", "Z2_MD2_Rm12_DeadLord_SPN_01"),
    ("skellington", "Sir Skellington and the bone giant (Z2_MD3_Rm11)", "z2_world",
     "Z2_MD3_RM11_ENC_Sir_Skellington_01"),
    ("arbiter", "Soul Arbiter (Z2_MD5_Rm11)", "z2_world", "Z2_MD5_Rm11_Enc_Arbiter_Spn_01"),
    ("wailinghost", "The Wailing Host", "z2_world", "Z2_LD_RM09_ENC_BOSS"),
    ("achidna", "Achidna", "z2_world", "SpiderLord_Spawn"),
    ("argul", "Argul", "z2_world", "Z2_Crypt_07_SpnPnt_IceNoss"),
    ("scribe", "The Scribe", "z3_world", "Z3_LD_Rm15_ScribeBoss"),
    ("archon", "The Archon", "z3_world", "Z3_AO_02_Archon_Spawn"),
    ("samael", "Samael", "z4_world", "Samael_Spawn01"),
    ("absalom", "Absalom", "z5_world", "Absolom_Spawn"),
    ("icedragon", "Ice dragon (Argul's Tomb DLC)", "dlc1_world", "spawnpoint_icedragon"),
    ("frostjuggernaut", "Frost juggernaut (Argul's Tomb DLC)", "dlc1_world", "DLC1_Crypt_Rm12_Juggernaut_Spawner"),
    ("madsmith", "Mad Smith (Abyssal Forge DLC)", "dlc2_world", "MadSmithCombat_Spawner"),
    ("forge", "The forge boss (Abyssal Forge DLC)", "dlc2_world", "DLC60_Rm13_Boss_Spawner"),
    ("belial", "Belial (Demon Lord Belial DLC)", "dlc3_world", "spawnpoint_Belial"),
    ("warmaster", "Legion captain (Demon Lord Belial DLC)", "dlc3_world", "DLC90_Rm15_LegionCaptain"),
    ("wickedk", "Wicked K (Crucible)", "z7_world", "CR_FL101_Killington_Spawn"),
    ("crucible015", "Crucible floor 15 (construct champion)", "z7_world", "CR_FL015_Spawn_01"),
    ("crucible024", "Crucible floor 24 (construct champion and Ghorn)", "z7_world", "CR_FL024_Spawn_01"),
    ("crucible045", "Crucible floor 45 (bone giant)", "z7_world", "CR_FL045_Spawn_01"),
    ("crucible075", "Crucible floor 75 (undead guardian)", "z7_world", "CR_FL075_Spawn_01"),
    ("crucible100", "Crucible floor 100 (Absalom)", "z7_world", "CR_FL100_Spawn_01"),
]
# Where the data alone picks the wrong start.
OVERRIDES = {
    # The platform's trigger is off until the centre scene ran; the Crucible's Wicked K choice calls this.
    "wickedk": {"kind": "call", "call": ("CR_Main_Killington_VSM", "CR_FightKillingtonManual")},
    # The waypoint nearest the boss is a point on its flight path above the lava: wait on the bridge's respawn point.
    "bheithir": {"wait": "BridgeRespawn"},
}
ROOTS = ("TriggerEventModule", "AttachEventModule", "StartModule")
# Flags a boss's death sets that are worth clearing (the arena's own load checks read them); debug switches skipped.
DEFEAT = re.compile(r"(?i)dead|defeat|kill|complete|played|done|boss|revealed")
DEBUG = re.compile(r"(?i)_PlayOne$|PlayAll$|_Test$")


def load_bosses(regions, waypoints, world_list):
    """The BOSSES rows (see the module docstring); regions / waypoints / worlds as load() returns them."""
    d = open(WORLDS, "rb").read()
    by_world = collections.defaultdict(list)
    for b in BOSSES:
        by_world[b[2]].append(b)
    world_files = [x[0] for x in world_list]
    rows = {}
    for w in worlds(d):
        if w["name"] not in by_world or w["test"]:
            continue
        wi = world_files.index(w["name"])
        vsms, objs, cine_calls = {}, {}, collections.defaultdict(list)
        for off, _ in w["layers"]:
            try:
                p = package(d, off)
            except Bad:
                continue

            def f(o):
                c = o.get("_cls")
                if c == "visscriptmodulesystem" and o.get("Name"):
                    vsms[o["Name"]] = {m["ID"]: m for m in (o.get("ModuleSystem") or {}).get("Entities") or []
                                       if isinstance(m, dict) and "ID" in m}
                    return
                if o.get("Name") and "Position" in o:
                    objs.setdefault(o["Name"], o)
                if c == "cinematic" and o.get("Name"):
                    def g(x):  # a cinematic's VisScriptTrack calls a level script's external call at a time
                        if x.get("WorldObjectName") and x.get("Tracks"):
                            for t in x["Tracks"]:
                                if isinstance(t, dict) and t.get("_cls") == "VisScriptTrack":
                                    for _, ev in t.get("Triggers") or []:
                                        cine_calls[(x["WorldObjectName"], ev)].append(o["Name"])
                    walk(o, g)
            walk(p, f)
        rev, calls, cine_mods = collections.defaultdict(list), collections.defaultdict(list), collections.defaultdict(list)
        for vn, ents in vsms.items():
            for i, m in ents.items():
                for (o, t, inp) in m.get("EventLinks") or []:
                    rev[(vn, t)].append((vn, i, o, inp))
                if m["_cls"] == "VisScriptCallModule":
                    calls[(m.get("VisualScriptSystemName") or vn, m.get("ExternalCallName"))].append((vn, i))
                if m["_cls"] == "CinematicModule" and m.get("CinematicName"):
                    cine_mods[m["CinematicName"]].append((vn, i))

        def flag_rows(m):
            for fi in m.get("FlagInfoList") or []:
                yield (fi.get("FlagWorld") or "", fi.get("FlagLevel") or "", fi.get("FlagName") or "",
                       fi.get("FlagValue") or "True")

        def preds(node):
            vn, mid = node
            m = vsms[vn][mid]
            if m["_cls"] in ROOTS:
                return []
            res = []
            for (sv, si, o, inp) in rev.get(node, []):
                if inp != 0 and m["_cls"] in ("SpawnMonsterEventModule", "SaveDataModule", "objectivecheckstatusmodule",
                                              "CinematicModule", "DelayModule"):
                    continue  # stop / set / disable inputs
                sm = vsms[sv][si]
                if sm["_cls"] == "SaveDataModule" and (o > 1 or o == 0 and any(DEBUG.search(r[2]) for r in flag_rows(sm))):
                    continue  # after a set (output 3), or only with a debug cutscene switch on
                res.append(((sv, si), o))
            if m["_cls"] == "ExternalCallModule":
                ev = m.get("EventName")
                res += [((cv, ci), -1) for cv, ci in calls.get((vn, ev), [])]
                for cine in cine_calls.get((vn, ev), []):
                    res += [((cv, ci), 0) for cv, ci in cine_mods.get(cine, [])]
            return res

        def wanted(out, value):
            """The value to write so a check takes output `out` (0 = the flag has the value, 1 = it doesn't)."""
            if out == 0:
                return value
            return "False" if value.lower() == "true" else "True"

        def forward_sets(start):
            seen, q, res = {start}, [start], []
            while q:
                vn, mid = q.pop()
                m = vsms[vn][mid]
                nxt = [(vn, t, inp) for (o, t, inp) in m.get("EventLinks") or []]
                if m["_cls"] == "VisScriptCallModule":
                    tv = m.get("VisualScriptSystemName") or vn
                    nxt += [(tv, i, 0) for i, e in vsms.get(tv, {}).items()
                            if e["_cls"] == "ExternalCallModule" and e.get("EventName") == m.get("ExternalCallName")]
                for (tv, t, inp) in nxt:
                    if (tv, t) in seen or t not in vsms.get(tv, {}):
                        continue
                    seen.add((tv, t))
                    e = vsms[tv][t]
                    if e["_cls"] == "SaveDataModule" and inp == 1:
                        res += [r for r in flag_rows(e) if r[3].lower() == "true" and DEFEAT.search(r[2])
                                and not DEBUG.search(r[2])]
                    q.append((tv, t))
            return res

        for key, label, _, spname in by_world[w["name"]]:
            sp = objs.get(spname)
            if not sp:
                raise SystemExit("boss %s: no spawn point %s in %s" % (key, spname, w["name"]))
            spawns = [(vn, i) for vn, ents in vsms.items() for i, m in ents.items()
                      if m["_cls"] == "SpawnMonsterEventModule" and (
                          (m.get("EncounterName") and m["EncounterName"] == sp.get("EncounterName"))
                          or spname in (m.get("SpawnPoints") or []))]
            best = None
            for s0 in spawns:
                par, q = {s0: None}, collections.deque([s0])
                while q:
                    cur = q.popleft()
                    c = vsms[cur[0]][cur[1]]["_cls"]
                    rank = {"TriggerEventModule": 0, "AttachEventModule": 1, "StartModule": 3}.get(c)
                    if rank is None and not preds(cur):
                        rank = 2 if c == "ExternalCallModule" else 4  # called from a script or a menu / dead end
                    if rank is not None:
                        path, n = [], cur
                        while n:
                            path.append((n, par[n][1] if par[n] else None))
                            n = par[n][0] if par[n] else None
                        cand = (rank, len(path), path, s0)
                        if best is None or cand[:2] < best[:2]:
                            best = cand
                    for (pn, o) in preds(cur):
                        if pn not in par:
                            par[pn] = (cur, o)
                            q.append(pn)
            if not best:
                raise SystemExit("boss %s: no start found" % key)
            rank, _, path, s0 = best
            root = path[0][0]
            rm = vsms[root[0]][root[1]]
            # path[k] = (node, output of that node taken towards the spawn), root first
            flags, objectives, call = [], [], None
            for k, (node, o) in enumerate(path):
                m = vsms[node[0]][node[1]]
                if m["_cls"] == "SaveDataModule" and o in (0, 1):
                    flags += [(fw, fl, fn, wanted(o, v)) for fw, fl, fn, v in flag_rows(m) if not DEBUG.search(fn)]
                if m["_cls"] == "objectivecheckstatusmodule":
                    objectives.append((m.get("QuestID") or "", m.get("ObjectiveID") or "", m.get("Status", -1), o == 0))
                if call is None and (k > 0 or rank >= 2) and m["_cls"] == "ExternalCallModule":
                    call = (node[0], m.get("EventName"))
            if rm["_cls"] in ("TriggerEventModule", "AttachEventModule"):
                for (sv, si, o, inp) in rev.get(root, []):  # what enables the trigger / listener (its input 0)
                    sm = vsms[sv][si]
                    if inp == 0 and sm["_cls"] == "SaveDataModule" and o in (0, 1):
                        flags += [(fw, fl, fn, wanted(o, v)) for fw, fl, fn, v in flag_rows(sm)]
                    if inp == 0 and sm["_cls"] == "objectivecheckstatusmodule":
                        objectives.append((sm.get("QuestID") or "", sm.get("ObjectiveID") or "", sm.get("Status", -1),
                                           o == 0))
            flags += [(fw, fl, fn, "False") for fw, fl, fn, _ in forward_sets(s0)]
            seen_f, fl_rows = set(), []
            for fw, fl, fn, v in flags:
                if (fw, fl, fn) not in seen_f:
                    seen_f.add((fw, fl, fn))
                    fl_rows.append((fw or script_world(w["name"]), fl, fn, v))
            boss_pos = tuple(sp["Position"])
            obj, event, at, kind, half = "", "", boss_pos, "load", 0.0
            if rm["_cls"] == "TriggerEventModule":
                names = [t for t in rm.get("WorldObjects") or [] if t and t in objs]
                if names:
                    t = objs[names[0]]
                    obj, at, kind = names[0], tuple(t["Position"]), "trigger"
                    half = max(t.get("Scale", (0.0, 0.0, 0.0))[:2]) / 2
            elif rm["_cls"] == "AttachEventModule":
                names = [t for t in rm.get("ObjectNames") or [] if t]
                evs = rm.get("EventNames") or []
                o = path[0][1]
                obj, kind = names[0], "event"
                event = evs[o] if o is not None and 0 <= o < len(evs) else (evs[0] if evs else "")
                if obj in objs:
                    at = tuple(objs[obj]["Position"])
            if kind == "load" and call:
                kind = "call"  # a debug / autostart script calls it on load: call it after arriving
            ov = OVERRIDES.get(key, {})
            kind, call = ov.get("kind", kind), ov.get("call", call)
            if w["name"] == "z7_world":
                fl_rows = []  # the Crucible's flags are its progress: left alone, the floors start from their call
            if kind == "event" and math.dist(at, boss_pos) > 5000:
                at = boss_pos  # an event on a character that follows Death (Karn): wait near the boss
            # Where Death waits: the nearest waypoint outside the trigger (within 2500), else beside it away from the
            # boss; for a fight that starts on its own (load, call), the waypoint nearest the boss.
            mine = [wp for wp in waypoints if regions[wp[1]][1] == wi and "cutscene" not in regions[wp[1]][0].lower()]
            if kind in ("load", "call"):
                cands = [(math.dist(wp[2], boss_pos), wp) for wp in mine]
            else:
                cands = [(math.dist(wp[2], at), wp) for wp in mine
                         if math.dist(wp[2][:2], at[:2]) > half + 150 and math.dist(wp[2], at) < 2500]
            fixed = [wp for wp in mine if wp[0] == ov.get("wait")]
            if fixed:
                spot = tuple(fixed[0][2])
            elif cands:
                spot = tuple(min(cands, key=lambda c: c[0])[1][2])
            else:
                dx, dy = at[0] - boss_pos[0], at[1] - boss_pos[1]
                n = math.hypot(dx, dy) or 1.0
                spot = (at[0] + dx / n * (half + 300), at[1] + dy / n * (half + 300), at[2])
            near = min(mine, key=lambda wp: math.dist(wp[2], spot))  # travel: the region of the waypoint nearest it
            rows[key] = dict(key=key, label=label, cls=sp.get("ClassToSpawn", ""), world=wi, region=near[1],
                             spot=spot, kind=kind, obj=obj, event=event, at=at, call=call or ("", ""),
                             boss=boss_pos, flags=fl_rows, objectives=objectives, path=path, vsms=vsms)
    missing = [b[0] for b in BOSSES if b[0] not in rows]
    if missing:
        raise SystemExit("bosses not found: %s" % missing)
    return [rows[b[0]] for b in BOSSES]


def describe_path(b):
    """The start chain of a boss row, one line per module (for --bosses)."""
    out = []
    for (vn, mid), o in b["path"]:
        m = b["vsms"][vn][mid]
        c = m["_cls"]
        extra = m.get("Comment") or m.get("EventName") or m.get("CinematicName") or m.get("EncounterName") or ""
        if c == "SaveDataModule":
            extra = ", ".join("%s/%s=%s" % (fi.get("FlagLevel"), fi.get("FlagName"), fi.get("FlagValue", "True"))
                              for fi in m.get("FlagInfoList") or [])
        if c == "TriggerEventModule":
            extra = ", ".join(x for x in m.get("WorldObjects") or [] if x)
        if c == "VisScriptCallModule":
            extra = "%s/%s" % (m.get("VisualScriptSystemName"), m.get("ExternalCallName"))
        out.append("    %s [%s] %s%s %s" % (vn, mid, c, " out%d" % o if o is not None and o >= 0 else "", extra))
    return out


def s(x):
    return '"' + x.replace("\\", "\\\\").replace('"', '\\"') + '"'


def f3(p):
    return "%.1ff, %.1ff, %.1ff" % tuple(p)


def write_header(path, data, bosses):
    ws, regions, waypoints, fast, scenes = data
    script_names = {w[1] for w in ws}
    L = ["#pragma once",
         "// Generated by tools/devplaces.py from media/worlds.bin (do not edit). Places and scenes for the dev toolkit",
         "// (src/fixes/devtools.cpp): worlds, loadable level regions with their spawn waypoint and load region, named",
         "// waypoints, the map's fast travel points, the scene (cinematic) objects and the boss fights.",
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
         "// A boss fight (boss=<key>): how the level scripts start it (tools/devplaces.py, bosses).",
         "struct Boss {",
         "    const char* key;     // boss=<key>",
         "    const char* label;",
         "    const char* cls;     // the boss's class (its spawn point's ClassToSpawn)",
         "    int world;           // index into kWorlds",
         "    int region;          // index into kRegions: travel there",
         "    float spot[3];       // where Death waits before the start",
         "    const char* kind;    // \"trigger\" (Death is put inside the trigger region), \"event\" (executeEvent on the",
         "                         // object), \"load\" (the region's load spawns it), \"call\" (the external call)",
         "    const char* object;  // the trigger region / the object of the event (\"\" = none)",
         "    const char* event;   // the event (kind event)",
         "    float at[3];         // the trigger's / object's position",
         "    const char* callScript, *callName;  // the first external call after the start (\"\" = none)",
         "    float boss[3];       // the boss's spawn point",
         "};",
         "// A save flag the start depends on, with the value that lets the fight start (gates and defeat flags).",
         "struct BossFlag {",
         "    int boss;            // index into kBosses",
         "    const char* world;   // the flag's world (\"Global\" or the boss's world)",
         "    const char* level, *flag, *value;  // level \"\" = the module names none",
         "};",
         "// An objective the start checks (logged, not changed).",
         "struct BossObjective {",
         "    int boss;",
         "    const char* quest, *objective;",
         "    int status;          // the status checked for (-1 = the module's default)",
         "    bool equal;          // the start needs that status (false: needs another)",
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
    L += ["};", "", "inline constexpr Boss kBosses[] = {"]
    for b in bosses:
        L.append("    {%s, %s, %s, %d, %d, {%s}, %s, %s, %s, {%s}, %s, %s, {%s}}," % (
            s(b["key"]), s(b["label"]), s(b["cls"]), b["world"], b["region"], f3(b["spot"]), s(b["kind"]),
            s(b["obj"]), s(b["event"]), f3(b["at"]), s(b["call"][0]), s(b["call"][1]), f3(b["boss"])))
    L += ["};", "", "inline constexpr BossFlag kBossFlags[] = {"]
    L += ["    {%d, %s, %s, %s, %s}," % (i, s(fw), s(fl), s(fn), s(v))
          for i, b in enumerate(bosses) for fw, fl, fn, v in b["flags"]]
    L += ["};", "", "inline constexpr BossObjective kBossObjectives[] = {"]
    L += ["    {%d, %s, %s, %d, %s}," % (i, s(q), s(o), st, "true" if eq else "false")
          for i, b in enumerate(bosses) for q, o, st, eq in b["objectives"]]
    L += ["};", "}  // namespace devplaces", ""]
    with open(path, "w", newline="\n") as fh:
        fh.write("\n".join(L))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--header")
    ap.add_argument("--bosses", action="store_true")
    a = ap.parse_args()
    data = load()
    ws, regions, waypoints, fast, scenes = data
    bosses = load_bosses(regions, waypoints, ws)
    for b in bosses:
        print("boss %-16s %-8s %s%s%s, %d flag(s), travel %s" % (
            b["key"], b["kind"], b["obj"] or "-", " / " + b["event"] if b["event"] else "",
            ", call " + "/".join(b["call"]) if b["call"][0] else "", len(b["flags"]), regions[b["region"]][0]))
        if a.bosses:
            print("\n".join(describe_path(b)))
    print("%d worlds, %d regions (%d without spawn waypoint, %d without load region), %d waypoints, "
          "%d fast travel points, %d scenes (%d with a level script)" % (
              len(ws), len(regions), sum(1 for r in regions if not r[2]), sum(1 for r in regions if not r[3]),
              len(waypoints), len(fast), len(scenes), sum(1 for x in scenes if x[4])))
    if a.header:
        write_header(a.header, data, bosses)


if __name__ == "__main__":
    main()
