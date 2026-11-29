"""Analyses one M1 REAPER run (logs + renders copied from Documents\\SamplerDudu-M0). Usage:
   python3 analyse_m1.py <dir with logs/ and renders/>   -> prints a report and writes m1_reaper_report.md there."""
import glob, os, re, sys, datetime as dt
import numpy as np, soundfile as sf

D = sys.argv[1]; L = os.path.join(D, "logs"); RD = os.path.join(D, "renders")
out = []
def say(s=""): print(s); out.append(s)

def kv(line):
    return {k: v for k, v in re.findall(r"(\w+)=([-\w.\"]+)", line)}

# ---------- REAPER-side job logs
jobs = {}
for f in sorted(glob.glob(os.path.join(L, "reaper_m1_*.log"))):
    for line in open(f, encoding="utf-8", errors="replace"):
        m = re.match(r"(\S+) (\S+) (START|END) job=(\S+)", line)
        if m: jobs.setdefault(m.group(4), {})[m.group(3)] = dt.datetime.fromisoformat(m.group(1))
say("# M1 REAPER run – analysis")
say("Jobs: " + ", ".join(f"{k} {v.get('START')}–{v.get('END')}" for k, v in jobs.items()))
rlines = []
for f in sorted(glob.glob(os.path.join(L, "reaper_m1_*.log"))): rlines += open(f, encoding="utf-8", errors="replace").read().splitlines()
def rgrep(p): return [l for l in rlines if re.search(p, l)]

# ---------- plugin (test identity) logs: one file per instance
inst = []
for f in glob.glob(os.path.join(L, "m1_test_*.log")):
    lines = open(f, encoding="utf-8", errors="replace").read().splitlines()
    if not lines: continue
    t0 = dt.datetime.fromisoformat(lines[0].split(" ")[0][:19])
    final = [l for l in lines if " FINAL " in l]
    stats = [l for l in lines if " STATS " in l or " FINAL " in l]
    inst.append({"file": os.path.basename(f), "t0": t0, "lines": lines, "final": kv(final[-1]) if final else (kv(stats[-1]) if stats else {}), "stats": stats})
inst.sort(key=lambda i: i["t0"])
def in_job(name):
    j = jobs.get(name, {}); a, b = j.get("START"), j.get("END")
    if not a or not b: return []
    return [i for i in inst if a - dt.timedelta(seconds=1) <= i["t0"] <= b + dt.timedelta(seconds=1)]

say("\n## Scan / identity"); [say("    " + l.split(" ", 2)[2]) for l in rgrep(r"ADDFX|IOSIZE|IDENT|PARAM ")[:30]]
say("\n## T-ID-1 (automation follows parameter IDs)"); [say("    " + l.split(" ", 2)[2]) for l in rgrep(r"INDEX|PARMENV|ENVELOPE|VALUE|ERROR")]

say("\n## Recall (render before save vs after reopen with a different autoload kit)")
def load(name):
    fs = sorted(glob.glob(os.path.join(RD, name + "*.wav")))
    return (sf.read(fs[-1], dtype="float64")[0], fs[-1]) if fs else (None, None)
a, fa = load("m1_recall_A"); b, fb = load("m1_recall_B")
if a is not None and b is not None:
    n = min(len(a), len(b)); d = np.max(np.abs(a[:n] - b[:n])); pk = np.max(np.abs(a))
    say(f"    A peak {pk:.4f}, B peak {np.max(np.abs(b)):.4f}, max |A-B| = {d:.3e}  -> {'IDENTICAL' if d == 0 else 'DIFFERENT'} (24-bit renders)")
for i in in_job("m1_recall"): [say("    " + l) for l in i["lines"] if "EVENT setState" in l or "EVENT autoload" in l]

say("\n## T-DISC (REAPER)")
[say("    " + l.split(" ", 2)[2]) for l in rgrep(r"ACTION ")[:40] if "m1_disc" or True]
for i in in_job("m1_disc"):
    f = i["final"]; say(f"    instance {i['file']}: " + " ".join(f"{k}={f.get(k)}" for k in ["seeks", "loopWraps", "starts", "stops", "staleFades", "lifecycleClears", "bypassFades", "trackers", "chokes", "shortened", "hardCuts", "noteOns", "calls", "misses", "p99", "block"]))
    for l in i["stats"][:3]: say("      early: " + " ".join(f"{k}={kv(l).get(k)}" for k in ["seeks", "trackers", "chokes", "noteOns"]))

say("\n## CPU per 64-sample piece (test identity, offline render) and real-time playback")
for name in ["m1_perf", "m1_fade"]:
    for i in in_job(name):
        f = i["final"]
        say(f"    {name} {i['file']}: sub={f.get('sub')} subCalls={f.get('subCalls')} subMeanUs={f.get('subMeanUs')} subP99={f.get('subP99')}% subP999={f.get('subP999')}% subMaxUs={f.get('subMaxUs')} subMisses={f.get('subMisses')} | rt calls={f.get('calls')} offline={f.get('offlineCalls')} meanUs={f.get('meanUs')} p99={f.get('p99')}% maxUs={f.get('maxUs')} misses={f.get('misses')} block={f.get('block')} | voicesStarted={f.get('voicesStarted')} steals={f.get('steals')} trackers={f.get('trackers')} shortened={f.get('shortened')} overflowed={f.get('overflowed')} hardCuts={f.get('hardCuts')} maxTrackers={f.get('maxTrackers')}")
[say("    " + l.split(" ", 2)[2]) for l in rgrep(r"RENDER |B02 RESULT|RS5K|BENCH|AUTOLOAD|ACTION realtime|ACTION idle")]

say("\n## T-RAND-1 (REAPER renders)")
times = [float(x) for x in open(os.path.join(L, "m1_rand_times.txt"))] if os.path.exists(os.path.join(L, "m1_rand_times.txt")) else []
seqs = []
for f in sorted(glob.glob(os.path.join(RD, "m1_rand_*.wav"))):
    x, sr = sf.read(f, dtype="float64"); x = x[:, 0] if x.ndim > 1 else x
    # pad 0 (random) and pad 1 (round robin) play together; levels 0.1..0.4 each -> read the sum and decode later per pad
    seq = [round(float(np.median(x[int((t + 0.005) * sr): int((t + 0.015) * sr)])), 3) for t in times]
    seqs.append((os.path.basename(f), seq))
# decode: round robin (pad 1) plays 0.1, 0.2, 0.3, 0.4, ... from the render start; random (pad 0) = sum - rr
dec = []
for name, s in seqs:
    rnd = [int(round((v - 0.1 * ((k % 4) + 1)) / 0.1)) - 1 for k, v in enumerate(s)]
    ok_rr = all(0 <= r_ <= 3 for r_ in rnd)
    dec.append((name, rnd)); say(f"    {name}: random layer choices {''.join(str(r_) for r_ in rnd[:40])}...  decodable={ok_rr}  histogram={[rnd.count(q) for q in range(4)]}")
seqs = dec
if len(seqs) >= 2:
    ref = seqs[0][1]
    for name, s in seqs[1:]:
        same = sum(1 for a_, b_ in zip(ref, s) if abs(a_ - b_) < 0.002); say(f"    {name} vs {seqs[0][0]}: {same}/{len(ref)} identical")
open(os.path.join(D, "m1_reaper_report.md"), "w").write("\n".join(out) + "\n")
