"""Builds the M1 REAPER test assets (samples + kits) for Joao's isolated test REAPER.
Output: <out>/m1/{samples,kits}/...  Kits reference samples by absolute Windows path under the M1 workspace
(C:\\Users\\<user>\\Documents\\SamplerDudu-M0\\m1) and by path relative to the kit file."""
import json, os, sys, numpy as np, soundfile as sf
out = sys.argv[1]; user_ws = sys.argv[2]          # e.g. C:\Users\JPMSC\Documents\SamplerDudu-M0
M1 = os.path.join(out, "m1"); S = os.path.join(M1, "samples"); K = os.path.join(M1, "kits")
os.makedirs(S, exist_ok=True); os.makedirs(K, exist_ok=True)
rng = np.random.default_rng(1129)
def win(*p): return user_ws + "\\m1\\" + "\\".join(p)
def wav(name, x, sr, sub="PCM_24"): sf.write(os.path.join(S, name), x, sr, subtype=sub); return name
def burst(sec, sr, f0, decay, noise, ch=1):
    t = np.arange(int(sec * sr)) / sr; env = np.exp(-t / decay)
    x = env * (0.6 * np.sin(2 * np.pi * f0 * t * (1 + 0.5 * np.exp(-t * 30))) + noise * rng.standard_normal(t.size))
    x = 0.8 * x / np.max(np.abs(x))
    return np.stack([x, np.roll(x, 7)], 1) if ch == 2 else x
names = ["kick", "kick2", "snare", "snare2", "hat_c", "hat_o", "tom1", "tom2", "tom3", "ride", "crash1", "crash2", "china", "splash", "clap", "rim"]
for i, n in enumerate(names):
    wav(n + ".wav", burst(0.4 + 0.15 * (i % 5), 44100, 50 + 40 * i, 0.08 + 0.05 * (i % 4), 0.2 + 0.05 * (i % 6), ch=1 + (i % 2)), 44100)
for i in range(4):   # selection layers: constant levels 0.1..0.4 for 30 ms, 48 kHz, so the chosen layer can be read from a render
    wav("sel%d.wav" % i, np.full(int(0.03 * 48000), 0.1 * (i + 1)), 48000)
for i in range(32):  # long stereo tails for CPU and steal tests (2 s, 44.1 kHz -> sinc path at 48 kHz)
    wav("long%02d.wav" % i, burst(2.0, 44100, 60 + 25 * i, 0.9, 0.3, ch=2), 44100)
# v0.1.1 transition test (GPT-M1-07/08): sustained 60 Hz (kick-like low end) and a 6 s cymbal-like noise tail
_t = np.arange(int(10.0 * 48000)) / 48000
wav("sus60.wav", 0.5 * np.sin(2 * np.pi * 60 * _t), 48000)
wav("cym.wav", burst(6.0, 44100, 3000, 2.0, 1.0, ch=2), 44100)
def pad(idx, name, files, **kw):
    p = {"index": idx, "name": name, "notes": [{"note": kw.pop("note", 36 + idx), "channel": 0}],
         "layers": [{"sample": {"path": win("samples", f), "rel": "../samples/" + f}, **(kw.pop("layer", {}))} for f in files]}
    p.update(kw); return p
def kit(name, pads, **kw):
    d = {"format": "dudu.kit", "schemaVersion": 1, "name": name, "layout": 32, "pads": pads}; d.update(kw)
    json.dump(d, open(os.path.join(K, name + ".dudukit"), "w"), indent=1)
kit("kitA", [pad(i, n, [n + ".wav"], output=(1 + i // 4) if i < 8 else 0, chokeGroup=1 if n in ("hat_c", "hat_o") else 0,
                 playMode="gate" if n == "hat_o" else "oneShot") for i, n in enumerate(names)])
kit("kitB", [pad(i, n + " (B)", [names[(i + 5) % 16] + ".wav"]) for i, n in enumerate(names)])   # deliberately different
kit("kitR", [pad(0, "random", ["sel%d.wav" % i for i in range(4)], layerMode="random", randomMode="reproducible", velSens=0, polyLimit=16),
             pad(1, "rr", ["sel%d.wav" % i for i in range(4)], layerMode="roundRobin", velSens=0, polyLimit=16)])
kit("kitP", [pad(i, "long%02d" % i, ["long%02d.wav" % i], polyLimit=4) for i in range(32)], maxVoices=64, quality="high")
kit("kitPdraft", [pad(i, "long%02d" % i, ["long%02d.wav" % i], polyLimit=4) for i in range(32)], maxVoices=64, quality="draft")
kit("kitF", [pad(i, "long%02d" % (i % 32), ["long%02d.wav" % (i % 32)], polyLimit=1, note=i) for i in range(64)], maxVoices=128, layout=64)
kit("kitT", [pad(0, "sus60", ["sus60.wav"], velSens=0), pad(1, "cymbal", ["cym.wav"]),
             pad(2, "rr", ["sel%d.wav" % i for i in range(3)], layerMode="roundRobin", velSens=0, polyLimit=16)])
# beta (schema v2): outputs, a bus with processing, master limiter, voice filter, a macro – for run 3 (b_script, b_state)
kb = [pad(i, n, [n + ".wav"]) for i, n in enumerate(names[:8])]
kb[0]["output"] = 1; kb[1]["output"] = 1; kb[4]["output"] = 2
kb[2]["bus"] = 0; kb[3]["bus"] = 0; kb[5]["filter"] = {"type": "lp", "cutoffHz": 1200.0, "resonance": 0.3}
kit("kitBeta", kb, schemaVersion=2,
    buses=[{"index": 0, "name": "Toms", "colour": "ff9bc53d", "output": 3, "levelDb": -2.0, "pan": 0.0,
            "fx": [{"type": "comp", "enabled": True, "params": {"threshDb": -20.0, "ratio": 4.0}}]}],
    masterFx=[{"type": "limiter", "enabled": True, "params": {"ceilingDb": -1.0}}],
    macros=[{"index": 0, "name": "Tone", "targets": [{"path": "pad.5.cutoff", "min": 200.0, "max": 8000.0}]}])
print("assets in", M1, sum(len(f) for _, _, f in os.walk(M1)), "files")
