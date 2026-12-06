"""List the collectibles placed in the game's levels (media/worlds.bin) and write the table DS2Fix's map icons use.

Usage: python -I tools/collectibles.py [--header src/fixes/collectibles_list.h] [--list]
       (reads worlds.bin and scripts.obsp read-only; prints totals per type, per map and per world; ~30 s)

What counts (classes of the objects placed in the levels; script data in scripts.obsp):
    page       itemactor_bookofthedead_page   (book_of_the_dead/item_bookofthedead_page)  save value PageGrabbed
    relic      itemactor_ostegothrelic_small / _medium / _large (Ostegoth's Lost Relics)  save value RelicGrabbed
    stonebite  stonebitea01 (blue) / a02 (gold) / a03 (red) (Blackroot's stones)       save value HitFlag
    gnome      gbl_statue_gn (Gnomad's statues)                                         save value Grabbed
    chest      every class deriving from base/basechest (normal, rare, Death Tomb, key and map chests; not weapon
               racks, which are breakables, nor the Tome)                               save value Triggered
    coin       itemactor_boatman_coin                                                   save value gotGrabbed
The save value is what the object's own script stores with setSaveValue once it is picked up / opened (and reads
back with getSaveValue to remove itself from the world); DS2Fix reads it live, see src/fixes/collectibles.cpp.
Test worlds (header flag 1) and the Crucible / main menu / shortcut worlds are left out.

worlds.bin format (reverse engineered):
    u16 version 3, u32 world count, then per world: u32 length + name, 8-byte hash, u32 offset + u32 size of the
    world package, u32 n + n x (offset, size) region packages, u32 n + n x (offset, size) layer packages, u8 test flag.
    Every package is a BOD object file: "BOD" FD, u16 4, u16 1, u32, u32, then the root object (u8 1, class name,
    u32 field count, fields). A name is u8 1 + 8-byte hash + u16 length + chars (added to the package's name pool)
    or u8 0 + u32 index into that pool. A field is a name + u8 type + value. Types: 02 int32, 03 float, 04 bool,
    05 inline string (u8 FF, u16 length, chars), 07 object (u32 id, u8 kind: 1 = class name, 4 = u32 template package
    + class name, 0 = reference only; then u32 field count + fields), 09 array (u32 n, u8 0 + typed elements, or u8 1
    + typed key/value pairs), 0B vector (u32 n + typed elements), 0F pooled string (a name), FC package reference
    (u32 + 8 bytes), FE null, FF object reference (u32 id). The name hash is the game's Name hash: a reflected CRC-64
    (polynomial 0xD0AB0F0002C00600, init and final xor all ones) of the case-sensitive string.
    The world package lists the regions (WorldRegionData: ID, Name); layer packages hold the objects (RegionLayer >
    WorldGroup > Objects), each with Position, ObjectID, RegionID and LayerID: the key of its save values.

Map placement: the map has one "map region" per dungeon or overworld (maptilemesh Region, e.g. Z1_OS, Z1_MD1) with
floors (Level, default 1). An object's map region and floor are taken from
    1. the map triggers named after its level region (setactivemaptrigger / revealmaptrigger "<region>_..."; their
       Region is the map the game switches to there), else a few known aliases, else the region name's prefix;
    2. the floor of the nearest map sample of that map region: the pathfinding traversal waypoints' MapWaypointComponent
       (Region, Level, Room; 3215 points) and the map triggers (distance with height weighted x3);
    3. a sample of another map region closer than 600 units overrides a prefix / alias guess.
Map regions without tiles can't be shown and are skipped in step 1. A dungeon's map is grouped on its overworld map
at its dungeonwaypoint icon (WaypointRegion = the dungeon's map region, Region = the overworld), or at the
maptileicon_dungeon2 entrance whose fast travel region lies in it.
"""
import argparse
import collections
import math
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gamedir import game_dir  # noqa: E402  (DS2_GAME, else the Steam libraries)
MEDIA = os.path.join(game_dir(), "media")
WORLDS = os.path.join(MEDIA, "worlds.bin")
OBSP = os.path.join(MEDIA, "scripts.obsp")
SKIP_WORLDS = {"z7_world", "ui_death", "shortcuts"}

# type, label, save value
TYPES = [
    ("page", "Book of the Dead pages", "PageGrabbed"),
    ("relic", "Lost Relics", "RelicGrabbed"),
    ("stonebite", "Stonebites", "HitFlag"),
    ("gnome", "Gnome statues", "Grabbed"),
    ("chest", "Chests", "Triggered"),
    ("coin", "Boatman coins", "gotGrabbed"),
]
TYPE_INDEX = {t[0]: i for i, t in enumerate(TYPES)}
# icon (C++ enum name) per class
ICONS = ["Page", "RelicSmall", "RelicMedium", "RelicLarge", "StoneBlue", "StoneGold", "StoneRed", "Gnome", "Chest",
         "Coin"]
CLASS_ICON = {
    "itemactor_bookofthedead_page": "Page",
    "itemactor_ostegothrelic_small": "RelicSmall",
    "itemactor_ostegothrelic_medium": "RelicMedium",
    "itemactor_ostegothrelic_large": "RelicLarge",
    "stonebitea01": "StoneBlue",
    "stonebitea02": "StoneGold",
    "stonebitea03": "StoneRed",
    "gbl_statue_gn": "Gnome",
    "itemactor_boatman_coin": "Coin",
}
# Level regions whose names don't lead to their map region.
ALIASES = {
    ("dlc1_world", "Cave"): "DLC_Cave",
    ("dlc1_world", "Crypt"): "DLC_Crypt",
    ("dlc1_world", "Spire"): "DLC_Spire",
    ("dlc2_world", "DLC2_SD"): "DLC60_SD_Dung",
    ("dlc2_world", "DLC2"): "DLC60_Dung",
    ("world", "Z1_Start"): "Z1_OS",
    ("z2_world", "Z2_TNS24"): "Z2_TNS",
    ("z2_world", "Z2_Town"): "Z2_Twn",
}


# ---- Name hash (the game's CRC-64, 0x1400C183C)

def _crc_table():
    t = []
    for i in range(256):
        c = i
        for _ in range(8):
            c = (c >> 1) ^ 0xD0AB0F0002C00600 if c & 1 else c >> 1
        t.append(c)
    return t


_CRC = _crc_table()


def name_hash(s):
    h = 0xFFFFFFFFFFFFFFFF
    for c in s.encode("latin1"):
        h = _CRC[(h ^ c) & 0xFF] ^ (h >> 8)
    return h ^ 0xFFFFFFFFFFFFFFFF


# ---- BOD packages

class Bad(Exception):
    pass


class Reader:
    def __init__(self, d, p):
        self.d, self.p, self.pool = d, p, []

    def u8(self):
        v = self.d[self.p]
        self.p += 1
        return v

    def u16(self):
        v = struct.unpack_from("<H", self.d, self.p)[0]
        self.p += 2
        return v

    def u32(self):
        v = struct.unpack_from("<I", self.d, self.p)[0]
        self.p += 4
        return v

    def name(self):
        f = self.u8()
        if f == 1:
            h = struct.unpack_from("<Q", self.d, self.p)[0]
            self.p += 8
            n = self.u16()
            s = self.d[self.p:self.p + n].decode("latin1")
            self.p += n
            if h != name_hash(s):
                raise Bad("name hash at %x" % self.p)
            self.pool.append(s)
            return s
        if f == 0:
            i = self.u32()
            if i >= len(self.pool):
                raise Bad("name index at %x" % self.p)
            return self.pool[i]
        raise Bad("name flag %d at %x" % (f, self.p - 1))

    def fields(self, o):
        n = self.u32()
        if n > 100000:
            raise Bad("field count at %x" % self.p)
        for _ in range(n):
            k = self.name()
            o[k] = self.value(self.u8())
        return o

    def obj(self):
        oid = self.u32()
        kind = self.u8()
        if kind == 0:
            return {"_ref": oid}
        pkg = self.u32() if kind == 4 else None
        if kind not in (1, 4):
            raise Bad("object kind %d at %x" % (kind, self.p - 1))
        return self.fields({"_id": oid, "_cls": self.name(), "_pkg": pkg})

    def value(self, t):
        if t == 2:
            v = struct.unpack_from("<i", self.d, self.p)[0]
            self.p += 4
            return v
        if t == 3:
            v = struct.unpack_from("<f", self.d, self.p)[0]
            self.p += 4
            return v
        if t == 4:
            return bool(self.u8())
        if t == 5:
            if self.u8() != 0xFF:
                raise Bad("string at %x" % self.p)
            n = self.u16()
            v = self.d[self.p:self.p + n].decode("latin1")
            self.p += n
            return v
        if t == 7:
            return self.obj()
        if t == 9:
            n, f = self.u32(), self.u8()
            if f == 1:
                return [(self.value(self.u8()), self.value(self.u8())) for _ in range(n)]
            if f != 0:
                raise Bad("array flag at %x" % self.p)
            return [self.value(self.u8()) for _ in range(n)]
        if t == 0x0B:
            return tuple(self.value(self.u8()) for _ in range(self.u32()))
        if t == 0x0F:
            return self.name()
        if t == 0xFE:
            return None
        if t == 0xFC:
            v = self.u32()
            self.p += 8
            return ("package", v)
        if t == 0xFF:
            return ("ref", self.u32())
        raise Bad("type %x at %x" % (t, self.p - 1))


def package(d, off):
    if d[off:off + 4] != b"BOD\xfd":
        raise Bad("no BOD package at %x" % off)
    r = Reader(d, off + 16)
    if r.u8() != 1:
        raise Bad("root kind at %x" % off)
    return r.fields({"_cls": r.name()})


def worlds(d):
    p = 2
    n = struct.unpack_from("<I", d, p)[0]
    p += 4
    out = []
    for _ in range(n):
        ln = struct.unpack_from("<I", d, p)[0]
        name = d[p + 4:p + 4 + ln].decode()
        p += 4 + ln + 8
        wo, ws = struct.unpack_from("<II", d, p)
        p += 8
        lists = []
        for _ in range(2):
            k = struct.unpack_from("<I", d, p)[0]
            p += 4
            lists.append([struct.unpack_from("<II", d, p + 8 * i) for i in range(k)])
            p += 8 * k
        test = d[p]
        p += 1
        out.append({"name": name, "package": wo, "regions": lists[0], "layers": lists[1], "test": test})
    return out


def walk(o, fn):
    if isinstance(o, dict):
        fn(o)
        for v in o.values():
            walk(v, fn)
    elif isinstance(o, (list, tuple)):
        for v in o:
            walk(v, fn)


# ---- scripts.obsp: class parents (as tools/scalingitems.py finds the packages)

def class_parents():
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from scalingitems import packages  # noqa: E402 (same folder)
    d = open(OBSP, "rb").read()
    par = {}
    for _, _, name, parent in packages(d):
        par.setdefault(name.split("/")[-1].lower(), parent)
    return par


def chest_classes(par):
    def is_chest(c):
        seen = set()
        while c and c not in seen:
            seen.add(c)
            p = par.get(c)
            if p is None:
                return False
            if p.lower() == "base/basechest":
                return True
            c = p.split("/")[-1].lower()
        return False
    return is_chest


# ---- extraction

def load():
    d = open(WORLDS, "rb").read()
    is_chest = chest_classes(class_parents())
    spots, samples, triggers, tiles, icons = [], [], [], collections.defaultdict(set), []
    rooms = {}  # (world, map region, Room) -> floor of that map tile
    room_samples = []  # (world, map region, floor, position, Room)
    for w in worlds(d):
        if w["test"] or w["name"] in SKIP_WORLDS:
            continue
        wn = w["name"]
        root = package(d, w["package"])
        regions = {rd["ID"]: rd["Name"] for rd in root["RegionData"]}
        for off, _ in w["regions"]:  # pathfinding waypoints with their map region and floor
            g = package(d, off)
            for wp in (g.get("PathfindingData") or {}).get("Waypoints") or []:
                if not isinstance(wp, dict) or "Position" not in wp:
                    continue
                for v in wp.values():
                    for x in v if isinstance(v, list) else [v]:
                        if isinstance(x, dict) and x.get("_cls") == "MapWaypointComponent" and x.get("Region"):
                            samples.append((wn, x["Region"], x.get("Level", 1), wp["Position"]))
                            if x.get("Room"):
                                room_samples.append((wn, x["Region"], x.get("Level", 1), wp["Position"], x["Room"]))
        for off, _ in w["layers"]:
            objs = []
            walk(package(d, off), lambda o: objs.append(o) if "_cls" in o and (
                ("Position" in o and "RegionID" in o) or o["_cls"].lower() == "maptilemesh") else None)
            for o in objs:
                cls = o["_cls"].lower()
                if cls == "maptilemesh" and o.get("Region"):
                    rooms[(wn, o["Region"], o.get("Room", 0))] = o.get("Level", 1)
                    if "Position" in o:
                        tiles[wn].add(o["Region"])
                    continue
                if o.get("Room") and o.get("Region") and "Position" in o:  # reveal triggers, map icons: room samples
                    room_samples.append((wn, o["Region"], o.get("Level", 1), o["Position"], o["Room"]))
                if cls in ("setactivemaptrigger", "revealmaptrigger") and o.get("Region"):
                    triggers.append((wn, o.get("Name", ""), o["Region"], o.get("Level", 1), o["Position"]))
                    samples.append((wn, o["Region"], o.get("Level", 1), o["Position"]))
                elif cls in ("maptileicon_dungeonwaypoint", "maptileicon_dungeon2"):
                    icons.append((wn, cls, o))
                kind = CLASS_ICON.get(cls)
                if kind is None and is_chest(cls):
                    kind = "Chest"
                if kind is None:
                    continue
                typ = {"Page": "page", "Gnome": "gnome", "Chest": "chest", "Coin": "coin"}.get(
                    kind, "relic" if kind.startswith("Relic") else "stonebite")
                comp = map_component(o)  # chests: the game's own chest map icon names the room
                if comp:
                    room_samples.append((wn, comp[0], comp[1], o["Position"], comp[2]))
                spots.append({"world": wn, "region": regions.get(o["RegionID"], "?"), "type": typ, "icon": kind,
                              "cls": o["_cls"], "name": o.get("Name", ""), "pos": o["Position"],
                              "region_id": o["RegionID"], "layer": o.get("LayerID", 0), "object": o["ObjectID"],
                              "comp": comp})
    for w in {t[0] for t in triggers}:  # a world without map tiles (the Crowfather's): its triggers' map regions
        if not tiles[w]:
            tiles[w] = {t[2] for t in triggers if t[0] == w}
    return spots, samples, triggers, tiles, icons, rooms, room_samples


def map_component(o):
    """(map region, floor, room) of the object's MapTileComponent (a chest's map icon), or None."""
    found = []

    def f(x):
        if isinstance(x, dict):
            if x.get("_cls", "").lower() == "maptilecomponent" and x.get("Region") and x.get("Room"):
                found.append((x["Region"], x.get("Level", 1), x["Room"]))
            for v in x.values():
                f(v)
        elif isinstance(x, list):
            for v in x:
                f(v)

    for k, v in o.items():
        if k != "_cls":
            f(v)
    if not found and o.get("MapRegion") and o.get("MapRoom"):
        found.append((o["MapRegion"], o.get("MapLevel", 1), o["MapRoom"]))
    return found[0] if found else None


def by_name(w, g, triggers, tiles):
    """Map region of level region g from its name: (region or None, how)."""
    c = collections.Counter(t[2] for t in triggers
                            if t[0] == w and t[1].lower().startswith(g.lower() + "_") and t[2] in tiles[w])
    if c:
        return c.most_common(1)[0][0], "trigger"
    parts = g.split("_")
    for k in range(len(parts), 0, -1):
        a = ALIASES.get((w, "_".join(parts[:k])))
        if a:
            return a, "alias"
    for k in range(len(parts), 0, -1):
        cand = "_".join(parts[:k]).lower()
        for r in tiles[w]:
            if r.lower() == cand:
                return r, "prefix"
    return None, "none"


def assign(spots, samples, triggers, tiles, rooms, room_samples):
    room_by_world = collections.defaultdict(list)
    for r in room_samples:
        room_by_world[r[0]].append(r)
    by_world = collections.defaultdict(list)
    for s in samples:
        if s[1] in tiles[s[0]]:
            by_world[s[0]].append(s)

    def dist(a, b):
        return math.sqrt((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2 + (3 * (a[2] - b[2])) ** 2)

    cache = {}
    for s in spots:
        w, p = s["world"], s["pos"]
        key = (w, s["region"])
        if key not in cache:
            cache[key] = by_name(w, s["region"], triggers, tiles)
        reg, how = cache[key]
        near = min(by_world[w], key=lambda x: dist(p, x[3]), default=None)
        if near is not None and (reg is None or (how != "trigger" and near[1] != reg and dist(p, near[3]) < 600)):
            reg, how = near[1], "sample"
        s["map"], s["how"] = reg, how
        same = [x for x in by_world[w] if x[1] == reg]
        best = min(same, key=lambda x: dist(p, x[3]), default=None)
        s["level"] = best[2] if best else 1
        s["sample_dist"] = dist(p, best[3]) if best else -1
        # Room (map tile) it lies in: the chest's own map icon's, else that of the nearest room sample of the map
        # region (pathfinding waypoints, reveal triggers, map icons, chests); the floor then is that tile's.
        comp = s.get("comp")
        if comp and (w, comp[0], comp[2]) in rooms:
            s["map"], s["how"], s["room"] = comp[0], "component", comp[2]
            s["room_dist"] = 0
        else:
            cand = [x for x in room_by_world[w] if x[1] == s["map"] and (w, x[1], x[4]) in rooms]
            near_r = min(cand, key=lambda x: dist(p, x[3]), default=None)
            s["room"] = near_r[4] if near_r else 0
            s["room_dist"] = dist(p, near_r[3]) if near_r else -1
        if s["room"]:
            s["level"] = rooms[(w, s["map"], s["room"])]


def groups(spots, icons, triggers, tiles):
    """map region -> (overworld map region, x, y) for dungeon maps shown as one group on their overworld."""
    out = {}
    for w, cls, o in icons:
        if cls == "maptileicon_dungeonwaypoint" and o.get("WaypointRegion") and o.get("Region"):
            out.setdefault((w, o["WaypointRegion"]), (o["Region"], o["Position"][0], o["Position"][1]))
    for w, cls, o in icons:
        if cls != "maptileicon_dungeon2" or not o.get("Region"):
            continue
        m = by_name(w, o.get("FastTravelRegion", ""), triggers, tiles)[0]
        if m and m != o["Region"] and m in tiles[w] and (w, m) not in out:
            out[(w, m)] = (o["Region"], o["Position"][0], o["Position"][1])
    # Other side maps (e.g. Z2_RN06A, an area off the overworld): grouped on their world's overworld at the middle
    # of their collectibles.
    parents = collections.defaultdict(collections.Counter)
    for (w, _), g in out.items():
        parents[w][g[0]] += 1
    for w, m in sorted({(s["world"], s["map"]) for s in spots}):
        if (w, m) in out or not parents[w] or m in parents[w]:
            continue
        pts = [s["pos"] for s in spots if s["world"] == w and s["map"] == m]
        out[(w, m)] = (parents[w].most_common(1)[0][0], sum(p[0] for p in pts) / len(pts),
                       sum(p[1] for p in pts) / len(pts))
    return out


# ---- output

def write_header(path, spots, grp):
    worlds_l = sorted({s["world"] for s in spots})
    maps = sorted({(s["world"], s["map"]) for s in spots} | {(w, g[0]) for (w, _), g in grp.items()})
    widx = {w: i for i, w in enumerate(worlds_l)}
    midx = {m: i for i, m in enumerate(maps)}
    L = []
    L.append("#pragma once")
    L.append("// GENERATED by tools/collectibles.py from media/worlds.bin and media/scripts.obsp - do not edit by hand.")
    L.append("// The collectibles placed in the game's levels, with the map region and floor they show on and the")
    L.append("// key of the save value their script sets once picked up / opened (see src/fixes/collectibles.cpp).")
    L.append("#include <cstdint>")
    L.append("")
    L.append("namespace fixes::collectibles::data {")
    L.append("enum Type : uint8_t { %s, kTypeCount };" % ", ".join("k" + t[0].capitalize() for t in TYPES))
    L.append("enum Icon : uint8_t { %s, kIconCount };" % ", ".join("kIcon" + i for i in ICONS))
    L.append("struct TypeInfo {")
    L.append("    const char* label;      // legend / panel text")
    L.append("    const char* saveValue;  // the save value the object's script sets")
    L.append("};")
    L.append("inline constexpr TypeInfo kTypes[kTypeCount] = {")
    for t in TYPES:
        L.append('    {"%s", "%s"},' % (t[1], t[2]))
    L.append("};")
    L.append("inline constexpr const char* kWorlds[] = {%s};" % ", ".join('"%s"' % w for w in worlds_l))
    L.append("struct MapRegion {")
    L.append("    const char* name;  // map region (MapTile Region)")
    L.append("    uint64_t hash;     // its Name hash")
    L.append("    uint8_t world;     // index into kWorlds")
    L.append("    int16_t parent;    // overworld map region it is grouped on (index into kMaps), -1 = none")
    L.append("    float x, y;        // the group's place on that overworld map (its dungeon icon)")
    L.append("};")
    L.append("inline constexpr MapRegion kMaps[] = {")
    for (w, m) in maps:
        g = grp.get((w, m))
        par = midx.get((w, g[0]), -1) if g else -1
        x, y = (g[1], g[2]) if g and par >= 0 else (0.0, 0.0)
        L.append('    {"%s", 0x%016XULL, %d, %d, %.1ff, %.1ff},' % (m, name_hash(m), widx[w], par, x, y))
    L.append("};")
    L.append("struct Spot {")
    L.append("    uint8_t type, icon, world;")
    L.append("    uint8_t map;      // index into kMaps")
    L.append("    int8_t level;     // map floor (of its room)")
    L.append("    uint16_t region;  // RegionID, LayerID, ObjectID: the key of the object's save values")
    L.append("    uint16_t layer;")
    L.append("    uint32_t object;")
    L.append("    uint16_t room;    // map room (MapTile Room) it lies in, 0 = unknown: shown once that tile is revealed")
    L.append("    float x, y, z;")
    L.append("};")
    L.append("inline constexpr Spot kSpots[] = {")
    for s in sorted(spots, key=lambda s: (TYPE_INDEX[s["type"]], s["world"], s["map"], s["region"], s["object"])):
        L.append("    {k%s, kIcon%s, %d, %d, %d, %d, %d, %d, %d, %.1ff, %.1ff, %.1ff},  // %s %s" % (
            s["type"].capitalize(), s["icon"], widx[s["world"]], midx[(s["world"], s["map"])], s["level"],
            s["region_id"], s["layer"], s["object"], s["room"], s["pos"][0], s["pos"][1], s["pos"][2], s["region"],
            s["name"]))
    L.append("};")
    L.append("}  // namespace fixes::collectibles::data")
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(L) + "\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--header", help="write the C++ table here")
    ap.add_argument("--list", action="store_true", help="list every collectible")
    a = ap.parse_args()
    spots, samples, triggers, tiles, icons, rooms, room_samples = load()
    assign(spots, samples, triggers, tiles, rooms, room_samples)
    missing = [s for s in spots if not s["map"]]
    if missing:
        for s in missing:
            print("NO MAP:", s["world"], s["region"], s["name"])
        sys.exit("some collectibles have no map region")
    grp = groups(spots, icons, triggers, tiles)

    print("Totals per type:")
    tot = collections.Counter(s["type"] for s in spots)
    for t in TYPES:
        sub = collections.Counter(s["icon"] for s in spots if s["type"] == t[0])
        print("  %-24s %4d   %s" % (t[1], tot[t[0]], ", ".join("%s %d" % kv for kv in sorted(sub.items()))))
    print("\nPer world:")
    for w in sorted({s["world"] for s in spots}):
        c = collections.Counter(s["type"] for s in spots if s["world"] == w)
        print("  %-11s %s" % (w, ", ".join("%s %d" % (t[0], c[t[0]]) for t in TYPES if c[t[0]])))
    print("\nPer map region (grouped on = shown as one group on that overworld map):")
    for w, m in sorted({(s["world"], s["map"]) for s in spots}):
        c = collections.Counter(s["type"] for s in spots if s["world"] == w and s["map"] == m)
        g = grp.get((w, m))
        print("  %-11s %-14s %-28s %s" % (w, m, ("grouped on %s" % g[0]) if g else "", ", ".join(
            "%s %d" % (t[0], c[t[0]]) for t in TYPES if c[t[0]])))
    how = collections.Counter(s["how"] for s in spots)
    print("\nMap region from: %s" % ", ".join("%s %d" % kv for kv in sorted(how.items())))
    far = [s for s in spots if s["sample_dist"] > 3000]
    print("Floor guessed from a sample farther than 3000 units: %d" % len(far))
    print("Without a map room (drawn whenever their floor shows): %d" % sum(1 for s in spots if not s["room"]))
    print("Room from the nearest room sample farther than 1500 units: %d" % sum(
        1 for s in spots if s["room_dist"] > 1500))
    if a.list:
        for s in sorted(spots, key=lambda s: (s["type"], s["world"], s["map"], s["region"])):
            print("%-9s %-10s %-14s L%-2d R%-5d %-16s %6d/%d/%-5d (%7.0f %7.0f %7.0f) %s" % (
                s["type"], s["world"], s["map"], s["level"], s["room"], s["region"], s["region_id"], s["layer"], s["object"],
                s["pos"][0], s["pos"][1], s["pos"][2], s["name"]))
    if a.header:
        write_header(a.header, spots, grp)
        print("\nwrote %s (%d collectibles)" % (a.header, len(spots)))


if __name__ == "__main__":
    main()
