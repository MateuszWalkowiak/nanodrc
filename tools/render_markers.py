#!/usr/bin/env python3
"""Render layout + nanodrc violation markers to PNG with KLayout's renderer.

usage:
  render_markers.py layout.gds markers.gds out.png --box X1 Y1 X2 Y2 [--size 800]
  render_markers.py layout.gds markers.gds out.png --tiles "x,y,label;x,y,label;..." --half 1.2

--box renders one view (um). --tiles renders a row of square views centred at
the given points (half-width --half um), each labelled, into one image.
Markers come from `nanodrc --markers` (layer 1000 + rule index).
"""
import argparse
import os
import tempfile

import klayout.db as db
import klayout.lay as lay
from PIL import Image, ImageDraw, ImageFont

STYLE = [
    (65, 20, 0x6dbf6d, 0x3c8c3c, 5),   #diff
    (66, 20, 0xe05050, 0xb03030, 9),   #poly
    (67, 20, 0xb38ce6, 0x7a52b3, 7),   #li1
    (68, 20, 0x5b8fd9, 0x2f5fa8, 9),   #met1
    (69, 20, 0xe0a040, 0xa86e10, 10),  #met2
    (68, 44, 0x202020, 0x000000, 0),   #via
    (67, 44, 0x404040, 0x000000, 1),   #mcon
]


def render(layout, markers, out, box, size):

    v = lay.LayoutView()
    v.set_config("background-color", "#ffffff")
    v.set_config("grid-visible", "false")
    v.set_config("text-visible", "false")
    v.set_config("cell-box-visible", "false")
    c0 = v.load_layout(layout, True)
    c1 = v.load_layout(markers, True)
    v.max_hier()
    v.clear_layers()

    for l, d, fill, frame, dither in STYLE:
        p = lay.LayerPropertiesNode()
        p.source = f"{l}/{d}@{c0 + 1}"
        p.fill_color, p.frame_color, p.dither_pattern = fill, frame, dither
        v.insert_layer(v.end_layers(), p)

    for k in range(32):
        p = lay.LayerPropertiesNode()
        p.source = f"{1000 + k}/0@{c1 + 1}"
        p.fill_color, p.frame_color, p.dither_pattern, p.width = 0xff2020, 0xff0000, 2, 3
        p.transparent = False
        v.insert_layer(v.end_layers(), p)

    v.zoom_box(db.DBox(*box))
    v.save_image(out, size, size)



def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("layout")
    ap.add_argument("markers")
    ap.add_argument("out")
    ap.add_argument("--box", type=float, nargs=4)
    ap.add_argument("--tiles")
    ap.add_argument("--half", type=float, default=1.2)
    ap.add_argument("--size", type=int, default=420)
    args = ap.parse_args()

    if args.box:
        render(args.layout, args.markers, args.out, args.box, args.size)

        return
    
    tiles = [t.split(",") for t in args.tiles.split(";")]
    tmp = tempfile.mkdtemp()
    imgs = []
    
    for i, (x, y, label) in enumerate(tiles):
        x, y, h = float(x), float(y), args.half
        p = os.path.join(tmp, f"t{i}.png")
        render(args.layout, args.markers, p, (x - h, y - h, x + h, y + h), args.size)
        im = Image.open(p).convert("RGB")
        canvas = Image.new("RGB", (im.width, im.height + 34), "white")
        canvas.paste(im, (0, 34))
        dr = ImageDraw.Draw(canvas)
        try:
            font = ImageFont.truetype("DejaVuSans.ttf", 18)
        except OSError:
            font = ImageFont.load_default()
        dr.text((10, 7), label, fill="black", font=font)
        imgs.append(canvas)
    pad = 8
    W = sum(i.width for i in imgs) + pad * (len(imgs) + 1)
    H = max(i.height for i in imgs) + 2 * pad
    sheet = Image.new("RGB", (W, H), "#e8e8e8")
    x = pad
    for im in imgs:
        sheet.paste(im, (x, pad))
        x += im.width + pad
    sheet.save(args.out)


if __name__ == "__main__":
    main()
