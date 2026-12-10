#!/usr/bin/env python3
"""Compare nanodrc against KLayout on any layout + nanodrc rule deck

usage: klayout_compare.py path/to/nanodrc layout.gds deck.drc [--top CELL]
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile
import klayout.db as db

def parse_deck(path):
    layers, rules = {}, []
    for raw in open(path):
        line = raw.split("//")[0].split("#")[0].split()
        if not line:
            continue
        if line[0] == "layer":
            l, _, d = line[2].partition("/")
            layers[line[1]] = (int(l), int(d or 0))
        elif line[0] == "rule":
            rules.append(line[1:])
    return layers, rules



def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("nanodrc")
    ap.add_argument("gds")
    ap.add_argument("deck")
    ap.add_argument("--top")
    args = ap.parse_args()


    js = os.path.join(tempfile.mkdtemp(prefix="nanodrc_cmp_"), "out.json")
    cmd = [args.nanodrc, args.gds, args.deck, "-q", "--json", js] + (["--top", args.top] if args.top else [])
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode not in (0, 1):
        sys.exit(r.stderr)
    nd = {x["name"]: x for x in json.load(open(js))["rules"]}

    ly = db.Layout()
    ly.read(args.gds)
    top = ly.cell(args.top) if args.top else ly.top_cells()[0]
    dbu = ly.dbu

    layers, rules = parse_deck(args.deck)
    cache = {}


    def region(name):
        if name not in cache:
            reg = db.Region(top.begin_shapes_rec(ly.layer(*layers[name])))
            reg.merged_semantics = True
            cache[name] = reg
        return cache[name]

    def d(um):
        return int(round(float(um) / dbu))


    print(f"{'rule':<12}{'kind':<10}{'nanodrc':>9}{'klayout':>9}{'nd unmatched':>14}{'kl unmatched':>14}")
    
    bad = 0
    for rule in rules:
        name, kind = rule[0], rule[1]
        if kind == "width":
            items = [ep.bbox() for ep in region(rule[2]).width_check(d(rule[3]), False, db.Metrics.Projection).each()]
        elif kind == "space":
            metric = db.Metrics.Euclidian if len(rule) > 4 and rule[4] == "euclidean" else db.Metrics.Projection
            items = [ep.bbox() for ep in region(rule[2]).space_check(d(rule[3]), False, metric).each()]
        elif kind == "area":
            reg = region(rule[2]).dup()
            reg.min_coherence = True
            a = float(rule[3]) / (dbu * dbu)
            items = [p.bbox() for p in reg.merged().each() if p.area() < a]
        elif kind == "enclosure":
            inner, outer = region(rule[2]), region(rule[3])
            items = [p.bbox() for p in inner.not_inside(outer).each()]
            if float(rule[4]) > 0:
                items += [ep.bbox() for ep in outer.enclosing_check(inner, d(rule[4]), False, db.Metrics.Projection).each()]                                               
        else:

            continue

        kl = db.Region()

        for b in items:
            kl.insert(b.enlarged(1, 1))
        ours = []
        for v in nd[name]["violations"]:
            reg = db.Region()
            for b in v["region"]:
                reg.insert(db.Box(*[round(c / dbu) for c in b]).enlarged(1, 1))
            ours.append(reg)
        ours_all = db.Region()
        for o in ours:
            ours_all += o
        nd_un = sum(1 for o in ours if not o.interacting(kl).count())
        kl_un = sum(1 for b in items if not ours_all.interacting(db.Region(b.enlarged(1, 1))).count())
        bad += nd_un + kl_un
        print(f"{name:<12}{kind:<10}{len(ours):>9}{len(items):>9}{nd_un:>14}{kl_un:>14}")
    print("ALL LOCATIONS MATCH" if bad == 0 else f"{bad} unmatched findings")
    sys.exit(1 if bad else 0)



if __name__ == "__main__":
    main()