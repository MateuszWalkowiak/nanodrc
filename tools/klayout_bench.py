#!/usr/bin/env python3
"""Run the rules of rules/synthetic.drc with KLayout's Region API and report
time and violation counts

usage: klayout_bench.py layout.gds [--deep] [--threads N]
"""
import argparse
import time
import klayout.db as db


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("gds")
    ap.add_argument("--deep", action="store_true", help="hierarchical (deep) mode")
    ap.add_argument("--threads", type=int, default=1)
    args = ap.parse_args()

    t0 = time.perf_counter()
    ly = db.Layout()
    ly.read(args.gds)
    top = ly.top_cells()[0] if len(ly.top_cells()) == 1 else ly.cell("TOP")
    t_read = time.perf_counter() - t0


    dss = db.DeepShapeStore() if args.deep else None
    if dss:
        dss.threads = args.threads



    def region(l, d):
        it = top.begin_shapes_rec(ly.layer(l, d))
        r = db.Region(it, dss) if dss else db.Region(it)
        r.merged_semantics = True
        return r

    t0 = time.perf_counter()
    m1, via, m2 = region(68, 20), region(68, 44), region(69, 20)
    for r in (m1, via, m2):
        r.base_verbosity = 0
    euc = db.Metrics.Euclidian
    proj = db.Metrics.Projection

    counts = {}

    def timed(name, fn):
        t = time.perf_counter()
        res = fn()
        n = res.count() if hasattr(res, "count") else len(res)
        counts[name] = (n, time.perf_counter() - t)


    for name, r in (("M1", m1), ("M2", m2)):
        timed(f"{name}.W", lambda r=r: r.width_check(140, False, proj))
        timed(f"{name}.S", lambda r=r: r.space_check(140, False, euc))
        timed(f"{name}.A", lambda r=r: r.with_area(0, 83000, False))
    for name, r in (("V.M1", m1), ("V.M2", m2)):
        timed(name, lambda r=r: r.enclosing_check(via, 55, False, proj) + via.not_inside(r).edges().width_check(1))
    total = time.perf_counter() - t0


    print(f"KLayout {db.__version__ if hasattr(db, '__version__') else ''} {'deep' if args.deep else 'flat'} "
          f"mode, read {t_read:.2f}s, checks {total:.2f}s")
    for k, (n, t) in counts.items():
        print(f"  {k:<6} {n:>8} edge pairs / polygons   {t:7.2f}s")
        


if __name__ == "__main__":
    main()
