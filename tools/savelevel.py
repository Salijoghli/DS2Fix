"""Set Death's level in a Darksiders II Deathinitive Edition save (dssaveN.dsav) to a lower (or higher) level.

Usage: python tools/savelevel.py IN.dsav LEVEL OUT.dsav [--obsp PATH]

Writes a new file; never touches IN (OUT must be a different, not yet existing path). Close the game first and keep
a backup of the original save (Steam Cloud mirrors the save folder).

Format (reverse engineered from Darksiders2.exe v1.0 Steam; writer 0x1402C4C64, reader 0x1402C534C):
  "DSAV", u8 byte-order flag (0 = little endian), u32 version 0x8000000D, then the save header (0x1403C6978):
    u8 6, u8, 3 x bool, u8 0, then u32 fields; at file offsets
      0x1B  header+0x24  XP into the current level (Player XP; addExperience subtracts the requirement on level up)
      0x1F  header+0x28  XP the current level needs (ExperienceRequired of the level, shown on the load screen)
      0x23  header+0x2C  level (attribute 1; on load copied to Death+0xA4, the value vfunc 0x250 returns)
  then the player data (0x1403C7F90), which starts with u32 15 and a fresh interned-string table (u16 length +
  chars, or u16 0x100 + index for a string written before), a list of 5-string load points, i32, string, then
    +0x30 gilt, +0x34 ?, +0x38 health (int), +0x3C wrath (float), +0x40 reaper energy (float),
    +0x44 unspent skill points, +0x48 bonus skill points (addBonusSkillPoints; quest rewards).
  The skills are inventory items in the "Skills" container; the byte after each item's name is its level
  (skill rank). death/flipkick_weapon (Death's kick) carries the player's level the same way.
  There is no checksum or size field: the buffer is written to disk as is (0x1409E1520) and the reader only checks
  the magic and version.

Level rules (from the exe): a level up adds 1 unspent skill point; the respec (respecializeSkills, 0x1404A70DC)
sets unspent = (level - 1) + bonus. So lowering the level by n removes n unspent points; the script refuses when
fewer are left and says how many ranks the in-game respec must give back first. Base stats (health, wrath,
strength, ...) are not stored: the game recomputes them from the level (FloatTable in scripts.obsp: Level,
ExperienceRequired, Health, Wrath, AltFormEnergy, ...). The stored current health and wrath are capped at the
target level's base values so they never exceed the new maximum.
"""
import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gamedir import game_dir  # noqa: E402  (DS2_GAME, else the Steam libraries)
DEFAULT_OBSP = os.path.join(game_dir(), "media", "scripts.obsp")
VERSION = 0x8000000D
OFF_XP, OFF_XPREQ, OFF_LEVEL = 0x1B, 0x1F, 0x23
KICK = b"death/flipkick_weapon"


class SaveError(Exception):
    pass


def u32(d, o):
    return struct.unpack_from("<I", d, o)[0]


def i32(d, o):
    return struct.unpack_from("<i", d, o)[0]


def f32(d, o):
    return struct.unpack_from("<f", d, o)[0]


# ---- level table (scripts.obsp FloatTable with columns Level, ExperienceRequired, Health, Wrath, ...)

def level_table(path):
    d = open(path, "rb").read()
    want = [b"Level", b"ExperienceRequired", b"Health", b"Wrath", b"AltFormEnergy"]
    p = 0
    while True:
        p = d.find(b"ColumnNames", p + 1)
        if p < 0:
            raise SaveError("player level table not found in " + path)
        # ColumnNames, u8 9 (array), u32 count, u8 0, then strings: u8 0x0F, u8 1, hash8, u16 len, chars
        ncol = u32(d, p + 12)
        q, names = p + 17, []
        while len(names) < len(want) and d[q:q + 2] == b"\x0f\x01":
            n = struct.unpack_from("<H", d, q + 10)[0]
            names.append(d[q + 12:q + 12 + n])
            q += 12 + n
        if names != want:
            continue
        # rows: FloatTableRow objects, each "Row" = u8 9, u32 ncol, u8 0, ncol x (u8 3, f32); row i is level i
        start = d.rfind(b"FloatTable\x03", 0, p)
        pat = b"\x09" + struct.pack("<I", ncol) + b"\x00"
        rows, r = [], start
        while True:
            r = d.find(pat, r, p)
            if r < 0:
                break
            q, row = r + 6, []
            for _ in range(ncol):
                if d[q] != 3:
                    raise SaveError("unexpected level table layout")
                row.append(f32(d, q + 1))
                q += 5
            rows.append(row)
            r = q
        table = {int(row[0]): {"xp": int(row[1]), "health": row[2], "wrath": row[3]} for row in rows if row[0] >= 1}
        if not table:
            raise SaveError("empty level table")
        return table


# ---- save parsing

class Strings:
    def __init__(self, d):
        self.d, self.t = d, []

    def read(self, o):
        v = struct.unpack_from("<H", self.d, o)[0]
        if v >= 0x100:
            i = v - 0x100
            if i >= len(self.t):
                raise SaveError(f"bad string reference at {o:#x}")
            return self.t[i], o + 2
        s = self.d[o + 2:o + 2 + v]
        if not all(32 <= c < 127 for c in s):
            raise SaveError(f"bad string at {o:#x}")
        self.t.append(s)
        return s, o + 2 + v


def find_player_data(d):
    """Offset of player data +0x30 (gilt). The player data starts with u32 15 and its own string table."""
    for p in range(0x2F, 0x2000):
        if u32(d, p) != 15:
            continue
        try:
            st = Strings(d)
            _, o = st.read(p + 4)
            n = u32(d, o)
            if n > 64:
                continue
            o += 4
            for _ in range(n * 5):
                _, o = st.read(o)
            o += 4  # i32
            _, o = st.read(o)
        except (SaveError, struct.error):
            continue
        avail, bonus = i32(d, o + 0x14), i32(d, o + 0x18)
        if 0 <= avail < 1000 and 0 <= bonus < 1000 and 0 <= i32(d, o) < 100000000:
            return o
    raise SaveError("player data not found")


def find_item_level(d, name):
    """Offsets of the level byte after each length-prefixed item name (inline, not back-referenced)."""
    out, pat, p = [], struct.pack("<H", len(name)) + name, 0
    while True:
        p = d.find(pat, p)
        if p < 0:
            return out
        out.append(p + len(pat))
        p += 1


def skills(d):
    """[(name, rank)] from the "Skills" inventory container, or None if it doesn't parse."""
    p = d.find(b"\x06\x00Skills")
    if p < 0:
        return None
    o = p + 8
    if u32(d, o) != 1000:
        return None
    n, o, out = u32(d, o + 4), o + 8, []
    for _ in range(n):
        ln = struct.unpack_from("<H", d, o)[0]
        if ln >= 0x100:  # back-referenced name: can't resolve without the whole string table
            return None
        name = d[o + 2:o + 2 + ln]
        if b"skill" not in name:
            return None
        out.append((name.decode(), d[o + 2 + ln]))
        o += 2 + ln + 1 + 28
    return out


def parse(d):
    if d[:4] != b"DSAV":
        raise SaveError("not a DSAV file")
    if d[4] != 0:
        raise SaveError("big-endian save (console?) not supported")
    if u32(d, 5) != VERSION or d[9] != 6:
        raise SaveError(f"unsupported save version {u32(d, 5):#x}")
    pd = find_player_data(d)
    s = {
        "level": i32(d, OFF_LEVEL), "xp": i32(d, OFF_XP), "xpreq": i32(d, OFF_XPREQ), "pd": pd,
        "gilt": i32(d, pd), "health": i32(d, pd + 8), "wrath": f32(d, pd + 0xC), "reaper": f32(d, pd + 0x10),
        "avail": i32(d, pd + 0x14), "bonus": i32(d, pd + 0x18), "skills": skills(d),
        "kick": find_item_level(d, KICK),
    }
    s["kicklv"] = [d[o] for o in s["kick"]]
    s["total"] = s["level"] - 1 + s["bonus"]
    s["spent"] = s["total"] - s["avail"]
    return s


def show(tag, s):
    print(f"{tag}: level {s['level']}, XP {s['xp']} / {s['xpreq']}, skill points unspent {s['avail']} "
          f"(total {s['total']} = level-1 + bonus {s['bonus']}, spent {s['spent']}), health {s['health']}, "
          f"wrath {s['wrath']:g}, reaper {s['reaper']:g}, gilt {s['gilt']}, "
          f"kick weapon level {','.join(str(v) for v in s['kicklv'])}")


def main():
    ap = argparse.ArgumentParser(description="Set Death's level in a Darksiders II DE save (writes a new file).")
    ap.add_argument("save")
    ap.add_argument("level", type=int)
    ap.add_argument("out")
    ap.add_argument("--obsp", default=DEFAULT_OBSP, help="game's media/scripts.obsp (level table)")
    a = ap.parse_args()

    if os.path.exists(a.out) and os.path.samefile(a.save, a.out):
        sys.exit("refusing: output is the input file")
    if os.path.exists(a.out):
        sys.exit(f"refusing: {a.out} exists")
    try:
        d = open(a.save, "rb").read()
        s = parse(d)
        table = level_table(a.obsp)
    except SaveError as e:
        sys.exit(f"error: {e}")

    show("input ", s)
    cur, tgt = s["level"], a.level
    if cur not in table or table[cur]["xp"] != s["xpreq"]:
        sys.exit(f"error: the save's XP requirement {s['xpreq']} doesn't match the level table for level {cur}; "
                 "unknown save layout, nothing written")
    if tgt not in table:
        sys.exit(f"error: level must be {min(table)}..{max(table)}")
    if tgt > 30:
        print("warning: above 30 is past the first playthrough's cap")
    sk = s["skills"]
    if sk is not None:
        ranks = sum(r for _, r in sk)
        print(f"skills: {len(sk)} learned, ranks {ranks}" +
              ("" if ranks == s["spent"] else f" (!= spent {s['spent']} from the point counters)"))

    new_avail = s["avail"] - (cur - tgt)
    if new_avail < 0:
        print(f"refusing: level {tgt} grants {tgt - 1 + s['bonus']} skill points but {s['spent']} are spent; "
              f"respec in game (or give back {-new_avail} rank{'s' if -new_avail != 1 else ''}) first, save, then "
              f"run this again. Lowest level possible now: {cur - s['avail']}.")
        sys.exit(2)

    out = bytearray(d)
    pd = s["pd"]
    struct.pack_into("<i", out, OFF_LEVEL, tgt)
    struct.pack_into("<i", out, OFF_XP, 0)
    struct.pack_into("<i", out, OFF_XPREQ, table[tgt]["xp"])
    struct.pack_into("<i", out, pd + 0x14, new_avail)
    struct.pack_into("<i", out, pd + 8, min(s["health"], int(table[tgt]["health"])))
    struct.pack_into("<f", out, pd + 0xC, min(s["wrath"], table[tgt]["wrath"]))
    for o in s["kick"]:
        if d[o] == cur:
            out[o] = tgt

    t = parse(bytes(out))
    for k in ("gilt", "bonus", "spent", "reaper"):
        if t[k] != s[k]:
            sys.exit(f"internal error: {k} changed, nothing written")
    if t["pd"] != pd or len(out) != len(d):
        sys.exit("internal error: layout changed, nothing written")
    with open(a.out, "xb") as f:
        f.write(out)
    show("output", t)
    print(f"wrote {a.out} ({sum(x != y for x, y in zip(d, out))} bytes changed)")


if __name__ == "__main__":
    main()
