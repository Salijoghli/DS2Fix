# python -I tools/session/grid.py <out.jpg> <image or glob> ... [--cols N] [--width W] : contact sheet of screenshots,
# each labelled with its file name, to review many shots in one Read. Then crop details from the originals.
# Example: python -I tools/session/grid.py build/shots/session-x/A_sheet.jpg "build/shots/session-x/A_*.jpg"
import glob
import os
import sys

from PIL import Image, ImageDraw

args = sys.argv[1:]
cols, width = 3, 640
for flag in ('--cols', '--width'):
    if flag in args:
        i = args.index(flag)
        v = int(args[i + 1])
        del args[i:i + 2]
        cols, width = (v, width) if flag == '--cols' else (cols, v)
if len(args) < 2:
    sys.exit('usage: grid.py <out.jpg> <images or globs> [--cols N] [--width W]')
out = os.path.abspath(args[0])
files = []
for a in args[1:]:
    hits = sorted(glob.glob(a)) or ([a] if os.path.exists(a) else [])
    files += [f for f in hits if os.path.abspath(f) != out and f not in files]
if not files:
    sys.exit('no images')
ims = []
for f in files:
    im = Image.open(f).convert('RGB')
    h = round(im.size[1] * width / im.size[0])
    ims.append((os.path.basename(f), im.resize((width, h))))
cell_h = max(im.size[1] for _, im in ims) + 18
rows = (len(ims) + cols - 1) // cols
sheet = Image.new('RGB', (cols * width, rows * cell_h), (24, 24, 24))
d = ImageDraw.Draw(sheet)
for i, (name, im) in enumerate(ims):
    x, y = width * (i % cols), cell_h * (i // cols)
    sheet.paste(im, (x, y + 18))
    d.text((x + 4, y + 3), name, fill=(255, 230, 120))
sheet.save(out, quality=85)
print(out, '%d images' % len(ims))
