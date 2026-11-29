"""List how many items each gear category holds in a Darksiders II Deathinitive Edition save (dssaveN.dsav).

Usage: python tools/saveinventory.py SAVE.dsav [SAVE2.dsav ...]

Read only; never writes. Shows, for Death's seven gear containers, the item count next to the NumSlots value the
save stores, and flags categories above the game's 21 (from [Inventory] SlotsPerCategory in DS2Fix).

Format (Darksiders2.exe v1.0 Steam; writer 0x1402C56B0, reader 0x1402C5A6C), inside the player data (see
tools/savelevel.py): u32 container count, then per container
    name (u16 length + chars, or u16 0x100 + index for a string written before), u32 NumSlots, u32 item count,
    then the items (variable length).
The reader rebuilds each container with the saved NumSlots and appends every saved item without a slot check, so a
save with more than 21 items in a category loads in the unmodified game too; only new pickups are refused there
(count >= NumSlots) until the category is below 21 again. Items whose +0x314 / +0x318 fields are set are not saved
(the writer subtracts them from the count).
"""
import struct
import sys

BAGS = ["PrimaryWeapon", "SecondaryWeapon", "Shoulder", "BodyArmor", "Gauntlet", "Boot", "Talisman"]
GAME_SLOTS = 21


def find_container(d, name):
    """(NumSlots, count) of the container written with an inline name, or None."""
    pat = struct.pack("<H", len(name)) + name.encode()
    p = 0
    while True:
        p = d.find(pat, p)
        if p < 0:
            return None
        o = p + len(pat)
        if o + 8 <= len(d):
            slots, count = struct.unpack_from("<II", d, o)
            if 0 < slots <= 1000 and count <= 10000:
                return slots, count
        p += 1


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    for path in sys.argv[1:]:
        d = open(path, "rb").read()
        if d[:4] != b"DSAV":
            print(f"{path}: not a DSAV file")
            continue
        print(path)
        for name in BAGS:
            r = find_container(d, name)
            if r is None:
                print(f"  {name:<16} not found")
                continue
            slots, count = r
            note = f"  over the game's {GAME_SLOTS}: needs DS2Fix to pick up more here" if count > GAME_SLOTS else ""
            print(f"  {name:<16} {count:>3} items  (saved NumSlots {slots}){note}")


if __name__ == "__main__":
    main()
