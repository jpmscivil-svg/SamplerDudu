"""Run 4 (v0.2.3) REAPER assets, added to the M1 assets (make_assets.py must have run first: kitBeta's samples).
  kitTone.dudukit   pad i (0..16) plays a sine of 300 + 150*i Hz (amplitude 0.05, 3 s) on output i (0 = main)
  kitBetaZ.dudukitz kitBeta as a portable kit (standard ZIP: kit.json + samples/, as writeMonolith makes it)
usage: make_assets_run4.py <out> <user_ws>   (same arguments as make_assets.py)"""
import json, os, sys, zipfile, numpy as np, soundfile as sf
out = sys.argv[1]; user_ws = sys.argv[2]
M1 = os.path.join(out, "m1"); S = os.path.join(M1, "samples"); K = os.path.join(M1, "kits")
os.makedirs(S, exist_ok=True); os.makedirs(K, exist_ok=True)
def win(*p): return user_ws + "\\m1\\" + "\\".join(p)
TONES = [300 + 150 * i for i in range(17)]
t = np.arange(int(3.0 * 48000)) / 48000
for i, f in enumerate(TONES):
    sf.write(os.path.join(S, "tone%02d.wav" % i), 0.05 * np.sin(2 * np.pi * f * t), 48000, subtype="PCM_24")
pads = [{"index": i, "name": "tone %d Hz" % f, "notes": [{"note": 36 + i, "channel": 0}], "output": i, "velSens": 0,
         "layers": [{"sample": {"path": win("samples", "tone%02d.wav" % i), "rel": "../samples/tone%02d.wav" % i}}]}
        for i, f in enumerate(TONES)]
json.dump({"format": "dudu.kit", "schemaVersion": 2, "name": "kitTone", "layout": 32, "pads": pads},
          open(os.path.join(K, "kitTone.dudukit"), "w"), indent=1)
json.dump({"tones_hz": TONES}, open(os.path.join(K, "kitTone.tones.json"), "w"))
# portable kitBeta: same kit, samples inside the archive
kb = json.load(open(os.path.join(K, "kitBeta.dudukit")))
names = []
for p in kb["pads"]:
    for l in p["layers"]:
        fn = os.path.basename(l["sample"]["rel"]); names.append(fn)
        l["sample"] = {"rel": "samples/" + fn}
kb["name"] = "kitBetaZ"
with zipfile.ZipFile(os.path.join(K, "kitBetaZ.dudukitz"), "w", zipfile.ZIP_STORED) as z:
    z.writestr("kit.json", json.dumps(kb, indent=1))
    for fn in sorted(set(names)): z.write(os.path.join(S, fn), "samples/" + fn)
print("run 4 assets:", len(TONES), "tones, kitBetaZ with", len(set(names)), "samples")
