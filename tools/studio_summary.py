#!/usr/bin/env python3
"""GPT-BETA-15: studio-driver evidence counted from the raw REAPER log only (no hand-typed totals).
usage: studio_summary.py <reaper_m1_suite_m1_driver.log>  -> markdown table + totals on stdout"""
import re, sys
from collections import OrderedDict
passes, cur, notopen = [], None, 0
for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
    m = re.search(r"DEVICE running=(\w+) mode=(.*?) out=(.*?) bsize=(\d+) srate=(\d+)", line)
    if m:
        cur = {"device": m.group(3).strip(), "running": m.group(1) == "true", "bsize": int(m.group(4)), "srate": int(m.group(5)), "rows": OrderedDict()}
        passes.append(cur); continue
    if "DEVICE NOT OPEN" in line: notopen += 1; continue
    m = re.search(r"XRUN scenario=(\S+) seconds=(\d+)(?: bsize=(\d+) srate=(\d+))? underruns=(\d+)", line)
    if m and cur is not None:
        cur["rows"][m.group(1)] = (int(m.group(2)), int(m.group(5)))
valid = [p for p in passes if p["running"] and p["rows"]]
scen = []
for p in valid:
    for s in p["rows"]:
        if s not in scen: scen.append(s)
print("| Scenario | " + " | ".join(f"Pass {i+1} ({p['bsize']} @ {p['srate']})" for i, p in enumerate(valid)) + " |")
print("|---|" + "---|" * len(valid))
for s in scen:
    print(f"| {s} | " + " | ".join((f"{p['rows'][s][1]} underruns / {p['rows'][s][0]} s" if s in p["rows"] else "–") for p in valid) + " |")
plugin = [(p, s) for p in valid for s in p["rows"] if s != "driver_only"]
drv = [(p, s) for p in valid for s in p["rows"] if s == "driver_only"]
print()
print(f"Device passes with the driver running: {len(valid)}; plugin-scenario measurements: {len(plugin)} "
      f"({sum(p['rows'][s][0] for p, s in plugin)} s, {sum(p['rows'][s][1] for p, s in plugin)} underruns); "
      f"driver-only checks: {len(drv)} ({sum(p['rows'][s][0] for p, s in drv)} s, {sum(p['rows'][s][1] for p, s in drv)} underruns); "
      f"earlier passes logged 'device not open' (nothing measured): {notopen}; buffer sizes granted: {sorted(set(p['bsize'] for p in valid))}")
