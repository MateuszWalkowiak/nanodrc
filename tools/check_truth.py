#!/usr/bin/env python3
"""Compare a nanodrc JSON report with the ground truth written by nanodrc-gen

usage: check_truth.py report.json truth.json
"""
import json
import sys

rep = {r["name"]: r["count"] for r in json.load(open(sys.argv[1]))["rules"]}
truth = json.load(open(sys.argv[2]))
bad = {k: (rep.get(k, 0), v) for k, v in truth.items() if rep.get(k, 0) != v}
for k, v in truth.items():
    print(f"{k:<6} expected {v:>4}  found {rep.get(k, 0):>4}")
if bad:
    sys.exit(f"MISMATCH: {bad}")
print("all rules match the ground truth")
