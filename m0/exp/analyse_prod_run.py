"""Summarise a production-toolchain REAPER run (probe v2 logs). Usage: python3 analyse_prod_run.py <logs dir> [since HH:MM:SS]"""
import glob, os, re, sys, collections
d = sys.argv[1]; since = sys.argv[2] if len(sys.argv) > 2 else "00:00:00"
probes = []
for f in sorted(glob.glob(os.path.join(d, "DuduProbe*.log"))):
    L = open(f, errors="replace").read().splitlines()
    if not L or L[0][:8] < since: continue
    probes.append((L[0][:12], os.path.basename(f), L))
probes.sort()
print(f"probe instances since {since}: {len(probes)}")
gaps = collections.Counter(); over2 = 0; gap_total = 0; dropped = 0; tot = []
for t, name, L in probes:
    for l in L:
        m = re.search(r"CALLBACK_GAP_RATIO total=(\d+) over2WhilePlaying=(\d+) hist\(ratio:count\)=(.*)", l)
        if m:
            gap_total += int(m.group(1)); over2 += int(m.group(2))
            for kv in m.group(3).split():
                k, v = kv.split(":"); gaps[float(k)] += int(v)
        m = re.search(r"EVENTS droppedTotal=(\d+)", l)
        if m: dropped += int(m.group(1))
        m = re.search(r"TIMING_TOTAL mode=(\w+) calls=(\d+) p50us=(\d+) p99us=(\d+) p999us=(\d+) maxUs=([\d.]+) deadlineMisses=(\d+)", l)
        if m: tot.append((t, name, m.groups()))
print(f"\ncallback gaps (real-time): {gap_total} intervals; > 2 periods while playing: {over2}; dropped log events: {dropped}")
cum = 0
for k in sorted(gaps):
    cum += gaps[k]
    if k in (0.0, 0.25, 0.5, 0.75, 1.0, 1.25, 1.5, 2.0, 3.0, 5.0, 10.0, 20.0) or k == max(gaps):
        print(f"  ratio <= {k + 0.25:5.2f}: cumulative {100 * cum / max(1, gap_total):6.2f} %")
print(f"  largest gap bucket: {max(gaps) if gaps else 0} periods")
print("\nTIMING_TOTAL per instance (mode calls p50 p99 p99.9 max misses):")
for t, name, g in tot:
    print(" ", t, name[:30], *g)
