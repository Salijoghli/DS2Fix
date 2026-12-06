"""List the items that keep scaling with Death's level, from media/scripts.obsp, and write the C++ list DS2Fix uses.

Usage: python tools/scalingitems.py [--header src/fixes/scalingitems_list.h]
       (reads the game's scripts.obsp read-only; prints a Markdown table; ~2 s)

What makes an item scale (docs/development.md, "Items that scale with Death's level"): there is no item flag.
A few item script classes copy the player's level into the item themselves:
    onAttach:  this.Level = getPlayer().Level (or MainPlayer.Level);
               for (mod in this.Modifiers) mod.Level = this.Level + mod.LevelOffset;
and armor/armor_abyssal_base does the same again in an onLevelUp handler (MainPlayer.attachEventHandler(this)).
onAttach runs whenever the item object is set up (picked up, given, and every time a save is loaded), so these items
are put back to Death's current level each time; with onLevelUp also right at a level up.
Everything else is levelled once: loot is rolled at the player's level when it drops (ItemDesc UseGeneratedLevel),
SetToDeathsLevelOnPickup copies Death's level once on pickup (onPickup 0x1405C27E4), legendaries keep their template
Level.

How: every package (string table; header hash(name) u32 hash(short name) hash(parent class)) is scanned for that
bytecode pattern, "this" . "Level" assigned from "getPlayer()" / "MainPlayer" . "Level". Classes inheriting from a
scaling class scale too. Only item packages (weapons/, armor/, items/) count; Death's own internal weapons (kick,
reaper form) do the same but are not inventory items.
"""
import argparse
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gamedir import game_dir  # noqa: E402  (DS2_GAME, else the Steam libraries)
OBSP = os.path.join(game_dir(), "media", "scripts.obsp")

# this.Level = <getPlayer() | MainPlayer>.Level, as the compiled script stores it: member names are inline strings
# (hash bytes, name, NUL) in evaluation order.
LEVEL_COPY = re.compile(rb"this\x00.{2,14}?Level\x00.{0,30}?(?:getPlayer|MainPlayer)\x00.{0,20}?Level\x00", re.S)
ITEM_PREFIXES = ("weapons/", "armor/", "items/")


def string_table(d, p):
    """Strings and hash -> string of the package table at p, and the offset after it."""
    t, h = [], {}
    while p + 12 <= len(d):
        n = struct.unpack_from("<I", d, p + 8)[0]
        if n == 0:
            if d[p:p + 8] != bytes(8):
                break
            t.append("")
            p += 12
            continue
        s = d[p + 12:p + 12 + n]
        if n >= 600 or len(s) < n or not all(32 <= c < 127 for c in s):
            break
        t.append(s.decode())
        h[d[p:p + 8]] = t[-1]
        p += 12 + n
    return t, h, p


def packages(d):
    """[(start, table end, name, parent)] for every package whose header names itself (as obspdump.py finds them)."""
    out = []
    skip = 0  # end of the last string table parsed: names inside it are table entries, not package starts
    # A package starts with its own name: 8-byte hash, u32 length, "dir/name". Candidates: a "dir/name" string
    # preceded by its length.
    # (The match may run into the next entry's hash bytes, so the length is only checked against it.)
    for m in re.finditer(rb"[a-z0-9_]{1,64}/[A-Za-z0-9_]{1,128}", d):
        p = m.start() - 12
        if p < skip or p < 0:
            continue
        n = struct.unpack_from("<I", d, p + 8)[0]
        if n > m.end() - m.start() or b"/" not in d[m.start():m.start() + n]:
            continue
        t, h, te = string_table(d, p)
        skip = te
        if len(t) < 3 or te + 28 > len(d):
            continue
        name = h.get(d[te:te + 8])
        if name != t[0]:
            continue
        out.append((p, te, name, h.get(d[te + 20:te + 28], "")))
    return out


def analyse(d):
    pk = packages(d)
    info = {}
    for i, (ts, te, name, parent) in enumerate(pk):
        end = pk[i + 1][0] if i + 1 < len(pk) else len(d)
        body = d[ts:end]
        info.setdefault(name, {
            "parent": parent,
            "copies": bool(LEVEL_COPY.search(body)),
            # A method name in the package's string table (length-prefixed, no NUL after it).
            "levelup": b"onLevelUp" in body,
            "title": "",
        })
        it = info[name]
        if not it["title"]:
            # The item's own Description key, e.g. $Item.Weapons.Legendary.Scythe.ChaosFang(.Description).
            m = re.search(rb"\$Items?\.[A-Za-z0-9_.]+?(?=\.Description)", body)
            if m:
                it["title"] = m.group().decode()

    def chain(n):
        out = []
        while n and n in info and n not in out:
            out.append(n)
            n = info[n]["parent"]
        return out

    rows = []
    for name, it in info.items():
        if not name.startswith(ITEM_PREFIXES):
            continue
        c = chain(name)
        src = next((x for x in c if info[x]["copies"]), None)
        if not src:
            continue
        levelup = any(info[x]["levelup"] and info[x]["copies"] for x in c)
        rows.append((name, src, levelup, it["title"], c))
    rows.sort()
    return rows


def kind_of(name):
    if name.startswith("armor/"):
        return "armor"
    if name.startswith("items/talisman"):
        return "talisman"
    if name.startswith("weapons/"):
        return "weapon"
    return "item"


def readable(title, name):
    """'Chaos Fang' from '$Item.Weapons.Legendary.Scythe.ChaosFang' (the item's Description key without
    '.Description'), 'Abyssal Body' from '$Items.Armor.PreOrder.Abyssal.Body'; else the class name."""
    parts = [p for p in title.split(".") if p]
    if not parts:
        return name.split("/")[-1]
    words = parts[-2:] if name.startswith("armor/") else parts[-1:]
    return " ".join(re.sub(r"(?<=[a-z])(?=[A-Z])", " ", w) for w in words)


HEADER = """\
#pragma once
// GENERATED by tools/scalingitems.py from media/scripts.obsp - do not edit by hand.
// Item script classes that set the item to Death's level themselves (onAttach, some also onLevelUp), so the item
// keeps following Death's level. See docs/development.md, "Items that scale with Death's level".

namespace fixes::scalingitems {{
struct ScalingClass {{
    const char* name;  // script class name, as the item object's class reports it
    bool onLevelUp;    // also re-levelled right at a level up (else on the next load)
}};
inline constexpr ScalingClass kScalingClasses[] = {{
{rows}
}};
}}  // namespace fixes::scalingitems
"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--header", help="write the C++ list to this path")
    ap.add_argument("--obsp", default=OBSP)
    a = ap.parse_args()
    d = open(a.obsp, "rb").read()
    rows = analyse(d)
    print("| Item | Class | Type | Re-levelled |")
    print("|---|---|---|---|")
    for name, src, levelup, title, c in rows:
        abstract = not title
        shown = readable(title, name) + (" (base class)" if abstract else "")
        how = "on load and at level up" if levelup else "on load (pickup, save load)"
        via = "" if src == name else f" (from `{src}`)"
        print(f"| {shown} | `{name}`{via} | {kind_of(name)} | {how} |")
    if a.header:
        body = "\n".join(f'    {{"{name}", {"true" if levelup else "false"}}},' for name, _, levelup, _, _ in rows)
        with open(a.header, "w", newline="\n") as f:
            f.write(HEADER.format(rows=body))
        print(f"\nwrote {a.header} ({len(rows)} classes)", file=sys.stderr)


if __name__ == "__main__":
    main()
