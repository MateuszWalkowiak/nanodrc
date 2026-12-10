#!/usr/bin/env python3
import argparse
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

LAYOUTS = {
    "hier": (["--blocks", "100", "100", "--defects", "10"], "1x1 mm, arrayed blocks (hierarchical)"),
    "flat": (["--blocks", "60", "60", "--defects", "4", "--unique"], "0.6x0.6 mm, every block unique (flat)"),
}


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode not in (0, 1):
        sys.exit(f"command failed: {' '.join(cmd)}\n{r.stderr}")
    return r


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default=os.path.join(ROOT, "build"))
    ap.add_argument("--threads", default=None, help="comma separated, default 1..nproc (powers of two)")
    ap.add_argument("--out", default=os.path.join(ROOT, "bench", "out"))
    ap.add_argument("--klayout", action="store_true")
    args = ap.parse_args()

    n = os.cpu_count() or 1
    threads = [int(t) for t in args.threads.split(",")] if args.threads else \
        sorted({1, n} | {2 ** k for k in range(1, 8) if 2 ** k < n})
    os.makedirs(args.out, exist_ok=True)
    deck = os.path.join(ROOT, "rules", "synthetic.drc")
    gen = os.path.join(args.build, "nanodrc-gen")
    drc = os.path.join(args.build, "nanodrc")

    print(f"| layout | boxes | threads | flatten | check | total | violations |")
    print(f"|---|---:|---:|---:|---:|---:|---|")
    for name, (gargs, desc) in LAYOUTS.items():
        gds = os.path.join(args.out, name + ".gds")
        truth_path = os.path.join(args.out, name + "_truth.json")
        if not os.path.exists(gds):
            run([gen, gds, *gargs, "--truth", truth_path])
        truth = json.load(open(truth_path))
        for t in threads:
            js = os.path.join(args.out, f"{name}_{t}.json")
            r = run([drc, gds, deck, "-q", "-j", str(t), "--json", js, "--profile"])
            prof = dict(re.findall(r"^\s+(\w+)\s+([0-9.e+-]+) s", r.stderr, re.M))
            rep = json.load(open(js))
            got = {x["name"]: x["count"] for x in rep["rules"]}
            ok = all(got.get(k, 0) == v for k, v in truth.items())
            total = float(prof["read"]) + float(prof["flatten"]) + float(prof["check"])
            print(f"| {desc} | {rep['stats']['boxes']:,} | {t} | {float(prof['flatten']):.2f} s | "
                  f"{float(prof['check']):.2f} s | {total:.2f} s | "
                  f"{sum(got.values())} {'= ground truth' if ok else '!= ground truth ' + str(truth)} |")

    if args.klayout:
        print()
        for name, (_, desc) in LAYOUTS.items():
            gds = os.path.join(args.out, name + ".gds")
            for mode in ([], ["--deep", "--threads", str(n)]):
                r = run([sys.executable, os.path.join(ROOT, "tools", "klayout_bench.py"), gds, *mode])
                line = [l for l in r.stdout.splitlines() if l.startswith("KLayout")][0]
                print(f"{desc}: {line}")


if __name__ == "__main__":
    main()
