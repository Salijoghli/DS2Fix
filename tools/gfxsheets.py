"""Contact sheets and the setting x place matrix for a tools/gfxtest.ps1 -Places / -Renderers run.

Usage: python -I tools/gfxsheets.py <out dir>      (needs Pillow)

<out dir> holds one folder per renderer (DirectX9, Vulkan, as-configured), each with DS2Fix_gfxtest_results.tsv
(place, status, check per line), captures/<place>/*.bmp and stability.txt. Writes into <out dir>:
    matrix.txt                 per check, per place: the status per renderer (P PASS, F FAIL, W WARN, S STATE-ONLY)
    sheet_<renderer>_<place>.jpg   the place's key pictures with their file names (baseline, each value, the camera
                               turn's best angle per setting, Death's shadow found (red blocks), presets)
    compare_<place>.jpg        with two renderers: their baselines and presets side by side and the difference x4
    compare.txt                the numbers behind the comparison (mean difference, share of pixels clearly
                               different, near-black share per renderer)
"""
import os
import sys

from PIL import Image, ImageChops, ImageDraw, ImageStat

TILE_W = 480
COLS = 5
SHORT = {"PASS": "P", "FAIL": "F", "WARN": "W", "STATE-ONLY": "S"}


def renderers(out):
    return sorted(d for d in os.listdir(out) if os.path.isfile(os.path.join(out, d, "DS2Fix_gfxtest_results.tsv")))


def read_results(path):
    rows = []
    with open(path, encoding="utf-8", errors="replace") as f:
        next(f, None)
        for line in f:
            parts = line.rstrip("\n").split("\t")
            if len(parts) == 3:
                rows.append(parts)
    return rows


def matrix(out, rends):
    places, checks, cell = [], [], {}
    for r in rends:
        for place, status, check in read_results(os.path.join(out, r, "DS2Fix_gfxtest_results.tsv")):
            if place not in places:
                places.append(place)
            if check not in checks:
                checks.append(check)
            key = (check, place, r)
            # A check reported more than once at a place (e.g. a retried travel): keep the worst.
            order = ["PASS", "STATE-ONLY", "WARN", "FAIL"]
            old = cell.get(key)
            if old is None or order.index(status if status in order else "FAIL") > order.index(old if old in order else "FAIL"):
                cell[key] = status
    width = max([len(c) for c in checks] + [10])
    colw = max([len(p) for p in places] + [len("/".join("X" for _ in rends))]) + 2
    lines = ["Status per check and place (%s; P PASS, F FAIL, W WARN, S STATE-ONLY, - not run)" % " / ".join(rends), ""]
    lines.append(" " * width + "".join(p.rjust(colw) for p in places))
    for c in checks:
        vals = []
        for p in places:
            vals.append("/".join(SHORT.get(cell.get((c, p, r), ""), "-") for r in rends))
        lines.append(c.ljust(width) + "".join(v.rjust(colw) for v in vals))
    fails = [(c, p, r) for (c, p, r), s in cell.items() if s == "FAIL"]
    lines += ["", "FAIL: %d" % len(fails)] + ["  %s @ %s (%s)" % f for f in sorted(fails)]
    warns = [(c, p, r) for (c, p, r), s in cell.items() if s == "WARN"]
    lines += ["WARN: %d" % len(warns)] + ["  %s @ %s (%s)" % w for w in sorted(warns)]
    text = "\n".join(lines) + "\n"
    with open(os.path.join(out, "matrix.txt"), "w", encoding="utf-8") as f:
        f.write(text)
    return places, text


def key_pictures(folder):
    """The pictures worth a look, in a stable order."""
    names = sorted(n for n in os.listdir(folder) if n.lower().endswith(".bmp"))
    pick = []
    for n in names:
        base = n[:-4]
        if base.endswith(("_a_base", "_c_restored", "_a_base_crop", "_hud_a_base", "_hud_b_value")):
            continue
        if base.startswith("death_shadow") and not base.endswith("_found"):
            continue
        if base.startswith("preset_") and not base.startswith(("preset_Original", "preset_UltraPlus")):
            continue
        pick.append(n)
    return pick


def tile(path, label):
    im = Image.open(path).convert("RGB")
    h = int(im.height * TILE_W / im.width)
    im = im.resize((TILE_W, h))
    t = Image.new("RGB", (TILE_W, h + 18), (20, 20, 20))
    t.paste(im, (0, 18))
    ImageDraw.Draw(t).text((4, 3), label[:78], fill=(235, 235, 235))
    return t


def sheet(paths, out_path, title):
    if not paths:
        return False
    tiles = [tile(p, os.path.basename(p)[:-4]) for p in paths]
    rows = [tiles[i:i + COLS] for i in range(0, len(tiles), COLS)]
    row_h = [max(t.height for t in r) for r in rows]
    W, H = TILE_W * min(COLS, len(tiles)), 24 + sum(row_h)
    s = Image.new("RGB", (W, H), (0, 0, 0))
    ImageDraw.Draw(s).text((6, 6), title, fill=(255, 220, 120))
    y = 24
    for r, h in zip(rows, row_h):
        for i, t in enumerate(r):
            s.paste(t, (i * TILE_W, y))
        y += h
    s.save(out_path, quality=85)
    return True


def near_black(im):
    g = im.convert("L")
    hist = g.histogram()
    return 100.0 * sum(hist[:8]) / max(1, g.width * g.height)


def compare(out, rends, places):
    if len(rends) < 2:
        return ""
    a, b = rends[0], rends[1]
    lines = ["%s vs %s, same place and camera (Death's idle animation and particles differ anyway)" % (a, b)]
    for p in places:
        pairs = []
        for name in ("00_baseline", "preset_Original", "preset_UltraPlus"):
            pa = os.path.join(out, a, "captures", p, name + ".bmp")
            pb = os.path.join(out, b, "captures", p, name + ".bmp")
            if os.path.isfile(pa) and os.path.isfile(pb):
                pairs.append((name, pa, pb))
        if not pairs:
            lines.append("  %s: no pictures from both renderers" % p)
            continue
        tiles = []
        for name, pa, pb in pairs:
            ia, ib = Image.open(pa).convert("RGB"), Image.open(pb).convert("RGB")
            if ib.size != ia.size:
                ib = ib.resize(ia.size)
            d = ImageChops.difference(ia, ib)
            mean = sum(ImageStat.Stat(d).mean) / 3
            big = 100.0 * sum(d.convert("L").histogram()[24:]) / (ia.width * ia.height)
            lines.append("  %s %s: mean difference %.1f, %.1f%% of pixels differ by more than 24; near-black %.1f%% (%s) "
                         "vs %.1f%% (%s)" % (p, name, mean, big, near_black(ia), a, near_black(ib), b))
            tmp = os.path.join(out, "_diff.bmp")
            d.point(lambda v: min(255, v * 4)).save(tmp)
            tiles += [tile(pa, "%s %s" % (a, name)), tile(pb, "%s %s" % (b, name)), tile(tmp, "difference x4 " + name)]
            os.remove(tmp)
        W = TILE_W * 3
        H = 24 + sum(t.height for t in tiles[::3])
        s = Image.new("RGB", (W, H), (0, 0, 0))
        ImageDraw.Draw(s).text((6, 6), "%s: %s vs %s" % (p, a, b), fill=(255, 220, 120))
        y = 24
        for i in range(0, len(tiles), 3):
            for j in range(3):
                s.paste(tiles[i + j], (j * TILE_W, y))
            y += tiles[i].height
        s.save(os.path.join(out, "compare_%s.jpg" % p), quality=85)
    text = "\n".join(lines) + "\n"
    with open(os.path.join(out, "compare.txt"), "w", encoding="utf-8") as f:
        f.write(text)
    return text


def main():
    if len(sys.argv) != 2 or not os.path.isdir(sys.argv[1]):
        print(__doc__)
        return 2
    out = sys.argv[1]
    rends = renderers(out)
    if not rends:
        print("no DS2Fix_gfxtest_results.tsv under %s" % out)
        return 1
    places, text = matrix(out, rends)
    made = []
    for r in rends:
        for p in places:
            folder = os.path.join(out, r, "captures", p)
            if not os.path.isdir(folder):
                continue
            path = os.path.join(out, "sheet_%s_%s.jpg" % (r, p))
            if sheet([os.path.join(folder, n) for n in key_pictures(folder)], path, "%s - %s" % (r, p)):
                made.append(path)
    comp = compare(out, rends, places)
    print(text)
    if comp:
        print(comp)
    print("%d contact sheet(s) in %s" % (len(made), out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
