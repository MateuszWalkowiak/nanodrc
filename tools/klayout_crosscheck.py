#!/usr/bin/env python3
"""Cross-check nanodrc against KLayout's DRC engine on random layouts.

usage: klayout_crosscheck.py path/to/nanodrc [--seeds N] [--shapes N]
"""
import argparse
import json
import os
import random
import subprocess
import sys
import tempfile

import klayout.db as db

DECK = """
layer m1  68/20
layer via 68/44
rule W  width     m1 0.14
rule S  space     m1 0.14
rule A  area      m1 0.083
rule E  enclosure via m1 0.055
"""

W, S, A, E = 140, 140, 83000, 55



def make_layout(seed, n, path, extent=60000):
    rnd = random.Random(seed)
    ly = db.Layout()
    ly.dbu = 0.001
    top = ly.create_cell("TOP")
    m1 = ly.layer(68, 20)
    via = ly.layer(68, 44)
    for i in range(n):
        x, y = rnd.randrange(0, extent, 10), rnd.randrange(0, extent, 10)
        long_, short = rnd.randrange(100, 3000, 10), rnd.randrange(60, 400, 10)
        w, h = (long_, short) if i % 2 else (short, long_)
        top.shapes(m1).insert(db.Box(x, y, x + w, y + h))
        if i % 17 == 0:
            g = rnd.randrange(60, 300, 10)
            pts = [db.Point(x, y), db.Point(x + 900, y), db.Point(x + 900, y + 900), db.Point(x + 450 + g // 2, y + 900),
                   db.Point(x + 450 + g // 2, y + 300), db.Point(x + 450 - g // 2, y + 300),
                   db.Point(x + 450 - g // 2, y + 900), db.Point(x, y + 900)]
            top.shapes(m1).insert(db.Polygon(pts))
    cells = set()
    for _ in range(n // 3):
        gx, gy = rnd.randrange(0, extent // 600), rnd.randrange(0, extent // 600)
        if (gx, gy) in cells:
            continue
        cells.add((gx, gy))
        x, y = gx * 600 + rnd.randrange(0, 300, 5), gy * 600 + rnd.randrange(0, 300, 5)
        top.shapes(via).insert(db.Box(x, y, x + 150, y + 150))
    ly.write(path)
    return ly



def nanodrc_regions(exe, gds, deck, extra):
    js = gds + ".json"
    r = subprocess.run([exe, gds, deck, "-q", "--json", js] + extra, capture_output=True, text=True)
    if r.returncode not in (0, 1):
        sys.exit(f"nanodrc failed: {r.stderr}")
    data = json.load(open(js))
    out = {}
    for rule in data["rules"]:
        polys = []
        for v in rule["violations"]:
            reg = db.Region()
            for b in v["region"]:
                reg.insert(db.Box(*[round(c * 1000) for c in b]))
            polys.append(reg)
        out[rule["name"]] = polys
    return out



def union(regions):
    u = db.Region()
    for r in regions:
        u += r
    return u.merged()


def main():

    ap = argparse.ArgumentParser()
    ap.add_argument("nanodrc")
    ap.add_argument("--seeds", type=int, default=10)
    ap.add_argument("--shapes", type=int, default=3000)
    args = ap.parse_args()


    tmp = tempfile.mkdtemp(prefix="nanodrc_xcheck_")
    deck = os.path.join(tmp, "deck.drc")
    open(deck, "w").write(DECK)
    proj = db.Metrics.Projection
    failures = 0
    totals = {"W": 0, "S": 0, "A": 0, "E": 0}

    for seed in range(1, args.seeds + 1):
        gds = os.path.join(tmp, f"rand{seed}.gds")
        ly = make_layout(seed, args.shapes, gds)
        top = ly.top_cell()
        m1 = db.Region(top.begin_shapes_rec(ly.layer(68, 20)))
        m1.merged_semantics = True
        vias = db.Region(top.begin_shapes_rec(ly.layer(68, 44)))

        kl_w = m1.width_check(W, False, proj).polygons()
        kl_s = m1.space_check(S, False, proj).polygons()
        m1c = m1.dup()
        m1c.min_coherence = True
        kl_a = [p for p in m1c.merged().each() if p.area() < A]
        enc_pairs = m1.enclosing_check(vias, E, False, proj)
        flagged_kl = set()
        via_boxes = [p.bbox() for p in vias.each()]
        outside = vias.not_inside(m1)

        for p in outside.each():
            flagged_kl.add((p.bbox().left, p.bbox().bottom))
        for ep in enc_pairs.each():
            e = ep.second
            for vb in via_boxes:
                if vb.enlarged(1, 1).contains(e.p1) and vb.enlarged(1, 1).contains(e.p2):
                    flagged_kl.add((vb.left, vb.bottom))

        for mode, extra in (("flat", ["--flat"]), ("tiled", ["--tile", "2"])):
            nd = nanodrc_regions(args.nanodrc, gds, deck, extra)
            uw, us = union(nd["W"]), union(nd["S"])
            kw, ks = kl_w.merged(), kl_s.merged()
            xw = (uw - kw).area() + ((kw - uw) & m1).area()
            xs = (us - ks).area() + ((ks - us) - m1).area()
            art = ((kw - uw) - m1).area() + ((ks - us) & m1).area()
            nd_a = sorted(r.bbox().to_s() for r in nd["A"])
            kl_a_s = sorted(p.bbox().to_s() for p in kl_a)
            flagged_nd = set()

            for r in nd["E"]:
                for vb in via_boxes:
                    if r.interacting(db.Region(vb.enlarged(E, E))).count() and \
                            not r.inside(db.Region(vb.enlarged(E + 1, E + 1))).is_empty():
                        flagged_nd.add((vb.left, vb.bottom))
            ok = xw == 0 and xs == 0 and nd_a == kl_a_s and flagged_nd == flagged_kl
            status = "OK  " if ok else "FAIL"

            if not ok:
                failures += 1
            print(f"{status} seed={seed:<3} {mode:<5} width diff={xw} ({len(nd['W'])} viol)  "
                  f"space diff={xs} ({len(nd['S'])} viol)  area nanodrc={len(nd_a)} klayout={len(kl_a_s)}  "
                  f"enclosure nanodrc={len(flagged_nd)} klayout={len(flagged_kl)}"
                  + (f"  [shielding artifact {art} dbu^2]" if art else ""))
            if mode == "flat":
                totals["W"] += len(nd["W"])
                totals["S"] += len(nd["S"])
                totals["A"] += len(nd_a)
                totals["E"] += len(flagged_nd)



    gen = os.path.join(os.path.dirname(args.nanodrc), "nanodrc-gen")
    if os.path.exists(gen):
        synth = os.path.join(tmp, "synth.gds")
        subprocess.run([gen, synth, "--blocks", "6", "6", "--defects", "2"], check=True, capture_output=True)
        flat = os.path.join(tmp, "synth_flat.gds")
        sdeck = os.path.join(tmp, "synth.drc")

        open(sdeck, "w").write("layer m1 68/20\nlayer via 68/44\nlayer m2 69/20\n"
                               "rule a width m1 0.1\nrule b width via 0.1\nrule c width m2 0.1\n")
        
        subprocess.run([args.nanodrc, synth, sdeck, "-q", "--dump-flat", flat], capture_output=True)
        ref, ours = db.Layout(), db.Layout()
        ref.read(synth)
        ours.read(flat)

        for l, d in ((68, 20), (68, 44), (69, 20)):
            a = db.Region(ref.top_cells()[0].begin_shapes_rec(ref.layer(l, d)))
            b = db.Region(ours.top_cells()[0].begin_shapes_rec(ours.layer(l, d)))
            x = (a ^ b).area()
            if x:
                failures += 1

            print(f"{'OK  ' if x == 0 else 'FAIL'} flatten parity layer {l}/{d}: {b.count()} boxes, "
                  f"area {b.area()} dbu^2, xor vs KLayout {x}")

    print(f"\nchecked violations (flat): width {totals['W']}, space {totals['S']}, area {totals['A']}, "
          f"enclosure {totals['E']} vias")
    print("ALL MATCH" if failures == 0 else f"{failures} MISMATCHES")

    sys.exit(1 if failures else 0)



if __name__ == "__main__":
    main()