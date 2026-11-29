"""Generates the DUDU-PCM-2 golden vectors (tests/data/fp/*.wav|flac|aiff + manifest.json) with the Python reference.
The C++ test (tests/test_audio.cpp) must reproduce every digest and every rejection. Run: python3 tools/fp_golden.py"""
import json, os, struct, sys, numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dudu_fp2_ref import fingerprint, FingerprintError
D = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests", "data", "fp"); os.makedirs(D, exist_ok=True)
P = lambda n: os.path.join(D, n)
rng = np.random.default_rng(20261129)
N = 2400
x16 = rng.integers(-32768, 32767, size=(N, 2)) / 32768.0
sf.write(P("a16.wav"), x16, 48000, subtype="PCM_16"); sf.write(P("a16.flac"), x16, 48000, subtype="PCM_16")
sf.write(P("a24.wav"), x16, 48000, subtype="PCM_24"); sf.write(P("af32_i24.wav"), x16.astype(np.float32), 48000, subtype="FLOAT")
sf.write(P("a16.aiff"), x16, 48000, subtype="PCM_16")
x24 = rng.integers(-2**23, 2**23 - 1, size=(N, 1)) / 2**23
sf.write(P("m24_44k.wav"), x24, 44100, subtype="PCM_24")
x32 = rng.integers(-2**31, 2**31 - 1, size=(N, 2)) / 2**31
sf.write(P("i32.wav"), x32, 48000, subtype="PCM_32")
xf = (rng.standard_normal((N, 2)) * 0.1).astype(np.float32)
sf.write(P("f32.wav"), xf, 96000, subtype="FLOAT")
def nanfile(name, payload):
    y = xf.copy(); y[100, 0] = np.nan; y[200, 1] = np.inf
    sf.write(P(name), y, 48000, subtype="FLOAT")
    raw = bytearray(open(P(name), "rb").read()); data = raw.find(b"data") + 8
    struct.pack_into("<I", raw, data + (100 * 2) * 4, payload); open(P(name), "wb").write(raw)
nanfile("nan1.wav", 0x7FC00000); nanfile("nan2.wav", 0x7FC12345)
sf.write(P("wavex.wav"), x16, 48000, subtype="PCM_16", format="WAVEX")
def setmask(name, mask):
    raw = bytearray(open(P("wavex.wav"), "rb").read()); i = raw.find(b"fmt ") + 8; struct.pack_into("<I", raw, i + 20, mask); open(P(name), "wb").write(raw)
setmask("mask_flfr.wav", 0x3); setmask("mask_sides.wav", 0x600); os.remove(P("wavex.wav"))
sf.write(P("empty.wav"), np.zeros((0, 2)), 48000, subtype="PCM_16")
open(P("garbage.wav"), "wb").write(rng.integers(0, 256, 4096, dtype=np.uint8).tobytes())
raw = open(P("a16.wav"), "rb").read()
open(P("hdronly.wav"), "wb").write(raw[:30])
open(P("trunc.wav"), "wb").write(raw[: len(raw) // 2])
rawf = open(P("a16.flac"), "rb").read(); open(P("trunc.flac"), "wb").write(rawf[: len(rawf) // 2])
rawa = open(P("a16.aiff"), "rb").read(); open(P("trunc.aiff"), "wb").write(rawa[: len(rawa) // 2])
sf.write(P("f64.wav"), rng.standard_normal((N, 1)) * 0.1, 48000, subtype="DOUBLE")
man = {}
for n in sorted(os.listdir(D)):
    if n == "manifest.json": continue
    try:
        r = fingerprint(P(n)); man[n] = {"digest": r["digest"], "domain": r["domain"], "layout": r["layout"], "nonfinite": r["nonfinite"]}
    except FingerprintError as e:
        man[n] = {"rejected": str(e).replace(os.path.abspath(D), "").replace(D, "")[:80]}
json.dump(man, open(P("manifest.json"), "w"), indent=1, sort_keys=True)
for k, v in man.items(): print(k, v.get("digest", v.get("rejected"))[:40], v.get("domain", ""))
