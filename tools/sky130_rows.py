#!/usr/bin/env python3
"""Build a placed standard-cell block from the SkyWater sky130_fd_sc_hd library

usage: sky130_rows.py <sky130_fd_sc_hd checkout> <out.gds> [--rows N] [--width UM] [--seed S]

Github to library:
  git clone --depth 1 --filter=blob:none --sparse \\
      https://github.com/google/skywater-pdk-libs-sky130_fd_sc_hd.git sky130_hd
  git -C sky130_hd sparse-checkout set --no-cone '/cells/*/*.gds'
"""
import argparse
import glob
import os
import random
import klayout.db as db

BOUNDARY = (236, 0)  
ROW_HEIGHT_UM = 2.72

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("lib")
    ap.add_argument("out")
    ap.add_argument("--rows", type=int, default=40)
    ap.add_argument("--width", type=float, default=200.0, help="row length in um")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--perturb", type=int, default=0, help="shift N random placed cells 0.05 um to the right (injects real DRC errors)")  
    ap.add_argument("--grid", action="store_true", help="place every cell type once, 3 um apart (no abutment) instead of rows")                    
    args = ap.parse_args()
    ly = db.Layout()
    files = sorted(glob.glob(os.path.join(args.lib, "cells", "*", "*.gds")))
    if not files:
        raise SystemExit(f"no GDS files under {args.lib}/cells")
    for f in files:
        ly.read(f)
    bl = ly.find_layer(*BOUNDARY)
    pool = []
    pool_placed = 0

    for c in ly.each_cell():
        if not c.name.startswith("sky130_fd_sc_hd__"):
            continue
        if "lsbuf" in c.name:
            continue 
        bb = c.bbox_per_layer(bl) if bl is not None else c.bbox()
        h = round(bb.height() * ly.dbu, 3)
        if bb.empty() or abs(h - ROW_HEIGHT_UM) > 1e-6:
            continue  
        pool.append((c, bb))
    rnd = random.Random(args.seed)
    top = ly.create_cell("ROWS")

    if args.grid:
        pool.sort(key=lambda cb: cb[0].name)
        gap = int(round(3.0 / ly.dbu))

        x = y = row_h_max = 0
        row_w = int(round(args.width / ly.dbu))
        for cell, bb in pool:
            if x + bb.width() > row_w:
                x, y = 0, y + row_h_max + gap
                row_h_max = 0
            top.insert(db.CellInstArray(cell.cell_index(), db.Trans(x - bb.left, y - bb.bottom)))
            x += bb.width() + gap
            row_h_max = max(row_h_max, bb.height())
        args.rows = 0
        pool_placed = len(pool)

    row_h = int(round(ROW_HEIGHT_UM / ly.dbu))
    row_w = int(round(args.width / ly.dbu))
    placed = pool_placed if args.grid else 0

    for r in range(args.rows):
        x = 0
        mirrored = r % 2 == 1
        while True:
            cell, bb = rnd.choice(pool)
            if x + bb.width() > row_w:
                break
            if mirrored: 
                t = db.Trans(db.Trans.M0, x - bb.left, (r + 1) * row_h + bb.bottom)
            else:
                t = db.Trans(db.Trans.R0, x - bb.left, r * row_h - bb.bottom)
            top.insert(db.CellInstArray(cell.cell_index(), t))
            x += bb.width()
            placed += 1


    if args.perturb:
        insts = list(top.each_inst())
        shift = int(round(0.05 / ly.dbu))
        
        for inst in rnd.sample(insts, min(args.perturb, len(insts))):
            inst.transform(db.Trans(shift, 0))

            print(f"  perturbed {ly.cell(inst.cell_index).name} at {inst.dbbox().left:.2f},{inst.dbbox().bottom:.2f} um")

    used = set(top.called_cells()) | {top.cell_index()}
    for c in list(ly.each_cell()):
        if c.cell_index() not in used:
            ly.delete_cell(c.cell_index())
    ly.write(args.out)
    print(f"wrote {args.out}: {placed} cells in {args.rows} rows of {args.width} um "
          f"({len(pool)} distinct single-height cell types available)")


if __name__ == "__main__":
    main()
