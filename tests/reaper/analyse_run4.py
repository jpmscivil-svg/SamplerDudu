"""Run 4 (v0.2.3) analysis: reads the isolated REAPER's renders and logs and writes a pass/fail report.
usage: analyse_run4.py <renders dir> <logs dir> <report.md> [<kitTone.tones.json>]
Checks:
  tones   every output track's stem holds exactly its pad's tone; the instrument track only pad 1's; the master mix
          holds each tone once (not doubled, not missing)
  stop    "Stop all sounds" at 2.0 s: every stem and the master silent from 2.0 s + 2048 samples + 5 ms
  recall  portable kit + automation: render twice, after reopening, after clearing the cache - all identical
  script  routing script 1.3 on the real API: verified when intact; every user change NOT verified and nothing changed
  driver  underruns per scenario at the driver's own buffer (512 on the RME), if that pass ran"""
import glob, json, os, re, sys
import numpy as np, soundfile as sf

renders, logs, out = sys.argv[1], sys.argv[2], sys.argv[3]
tones = json.load(open(sys.argv[4]))["tones_hz"] if len(sys.argv) > 4 else [300 + 150 * i for i in range(17)]
R = []   # (area, check, ok, detail)
def add(area, check, ok, detail=""): R.append((area, check, bool(ok), detail))
def load(p): x, sr = sf.read(p, always_2d=True); return x, sr
def db(v): return 20 * np.log10(max(v, 1e-12))
def tone_levels(x, sr, t0=1.0, t1=2.0):
    seg = x[int(t0 * sr):int(t1 * sr)].mean(axis=1); w = np.hanning(len(seg))
    spec = np.abs(np.fft.rfft(seg * w)) * 2 / w.sum(); f = np.fft.rfftfreq(len(seg), 1 / sr)
    return {hz: spec[np.argmin(np.abs(f - hz))] for hz in tones}

# ---- tones
stems = sorted(glob.glob(os.path.join(renders, "r4_tone_*.wav")))
add("tones", "stems rendered (16 outputs + instrument)", len(stems) >= 17, "%d files" % len(stems))
for p in stems:
    name = os.path.basename(p)[len("r4_tone_"):-4]
    x, sr = load(p); lv = tone_levels(x, sr)
    present = [hz for hz, a in lv.items() if db(a) > -45]
    m = re.search(r"tone (\d+) Hz", name)
    if m:                                       # an output track: its pad's tone only
        want = int(m.group(1)); add("tones", "output track '%s'" % name, present == [want], "tones present: %s" % present)
    elif name.lower().startswith("tone kit"):   # the instrument track: main pair = pad 1 only
        add("tones", "instrument track (main pair)", present == [tones[0]], "tones present: %s" % present)
    elif name.lower() in ("", "master", "master mix"):
        amps = [db(lv[hz]) for hz in tones]
        add("tones", "master: every tone once", all(abs(a - db(0.05)) < 1.5 for a in amps), "levels dB: %s" % ", ".join("%.1f" % a for a in amps))

# ---- stop all sounds
for p in sorted(glob.glob(os.path.join(renders, "r4_stop_*.wav"))):
    x, sr = load(p); name = os.path.basename(p)[:-4]
    before = np.abs(x[int(1.0 * sr):int(1.9 * sr)]).max(); after = np.abs(x[int((2.0 + 0.005) * sr) + 2048:]).max()
    if before > 1e-4: add("stop", name, db(after) < -100, "before %.1f dBFS, after stop %.1f dBFS" % (db(before), db(after)))
    else: add("stop", name + " (no signal on this track)", db(after) < -100, "after stop %.1f dBFS" % db(after))

# ---- recall
ref = os.path.join(renders, "r4_recall_before.wav")
if os.path.exists(ref):
    a, _ = load(ref); add("recall", "render not silent", np.abs(a).max() > 1e-3, "peak %.1f dBFS" % db(np.abs(a).max()))
    for other in ("r4_recall_before_again", "r4_recall_after", "r4_recall_after_cache_cleared"):
        q = os.path.join(renders, other + ".wav")
        if not os.path.exists(q): add("recall", other, False, "missing render"); continue
        b, _ = load(q); n = min(len(a), len(b)); d = np.abs(a[:n] - b[:n]).max() if n else 1.0
        add("recall", other + " identical to the first render", d < 1e-6 and abs(len(a) - len(b)) < 2, "max difference %.1f dB, lengths %d/%d" % (db(d), len(a), len(b)))
else: add("recall", "renders", False, "r4_recall_before.wav missing")

# ---- script + driver (logs)
lines = []
for p in glob.glob(os.path.join(logs, "reaper_m1_*.log")): lines += open(p, encoding="utf-8", errors="replace").read().splitlines()
for l in lines:
    m = re.search(r"R4_SCRIPT case=(.+?) apply_verified=(\w+) rerun_actions=(\d+) rerun_verified=(\w+)", l)
    if m: add("script", "%s: apply + idempotent rerun verified" % m.group(1), m.group(2) == "true" and m.group(3) == "0" and m.group(4) == "true", l.split("R4_SCRIPT", 1)[1][:160])
    m = re.search(r"R4_SCRIPT case=(.+?) verify_only_verified=(\w+) unchanged=(\w+)", l)
    if m:
        intact = m.group(1) == "none"
        add("script", "%s: verification %s, nothing changed" % (m.group(1), "verified" if intact else "NOT verified"),
            (m.group(2) == "true") == intact and m.group(3) == "true", l.split("R4_SCRIPT", 1)[1][:200])
    m = re.search(r"R4_SCRIPT folder_parent verified=(\w+)", l)
    if m: add("script", "folder-parent instrument: verified", m.group(1) == "true", l.split("R4_SCRIPT", 1)[1][:200])
    m = re.search(r"R4_TONES applied verified=(\w+) created=(\d+) failed=(\d+)", l)
    if m: add("tones", "routing script built 16 outputs, verified", m.group(1) == "true" and m.group(2) == "16" and m.group(3) == "0", l.split("R4_TONES", 1)[1][:120])
    m = re.search(r"XRUN scenario=(\S+) .*?underruns=(\d+)", l)
    if m: add("driver", "underruns " + m.group(1), m.group(2) == "0", l.split("XRUN", 1)[1][:160])
    if "DEVICE" in l and ("running=" in l or "NOT OPEN" in l): add("driver", "device", "running=true" in l, l.split("DEVICE", 1)[1][:200])
    if "ERROR" in l or "COROUTINE ERROR" in l: add("harness", "error in a job", False, l[-200:])

ok = sum(1 for r in R if r[2]); L = ["# Sampler Dudu run 4 (v0.2.3) – isolated REAPER", "", "%d of %d checks passed." % (ok, len(R)), "",
                                     "| Area | Check | Result | Detail |", "|---|---|---|---|"]
for a, c, k, d in R: L.append("| %s | %s | %s | %s |" % (a, c, "PASS" if k else "**FAIL**", d.replace("|", "/")))
open(out, "w").write("\n".join(L) + "\n"); print("\n".join(L[:4]))
sys.exit(0 if ok == len(R) else 1)
