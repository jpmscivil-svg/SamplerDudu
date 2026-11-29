"""X-24 (GPT-M0-07): edge cases for the DUDU-PCM-2 fingerprint. Writes x24_fingerprint_edges.log."""
import os, sys, struct, tempfile, time, tracemalloc, numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dudu_fp2 import fingerprint, FingerprintError, short
D = tempfile.mkdtemp(prefix="x24_"); L = open("x24_fingerprint_edges.log", "w")
def log(*a):
    s = " ".join(str(x) for x in a); print(s); L.write(s + "\n")
ok = 0; bad = 0
def check(name, cond, detail=""):
    global ok, bad
    ok += bool(cond); bad += (not cond); log(("PASS " if cond else "FAIL ") + name + (" | " + detail if detail else ""))
def P(n): return os.path.join(D, n)
rng = np.random.default_rng(1)
x16 = (rng.integers(-32768, 32767, size=(48000, 2)) / 32768.0)
sf.write(P("a16.wav"), x16, 48000, subtype="PCM_16"); sf.write(P("a16.flac"), x16, 48000, subtype="PCM_16")
sf.write(P("a24.wav"), x16, 48000, subtype="PCM_24"); sf.write(P("af32.wav"), x16.astype(np.float32), 48000, subtype="FLOAT")
f = {n: fingerprint(P(n)) for n in ["a16.wav", "a16.flac", "a24.wav", "af32.wav"]}
check("16-bit WAV = 16-bit FLAC = 24-bit WAV = float WAV holding the same values (domain I24)",
      len({v["digest"] for v in f.values()}) == 1 and all(v["domain"] == "I24" for v in f.values()), short(f["a16.wav"]))
x32 = rng.integers(-2**31, 2**31 - 1, size=(4800, 2)) / 2**31
sf.write(P("i32.wav"), x32, 48000, subtype="PCM_32"); sf.write(P("i32as24.wav"), x32, 48000, subtype="PCM_24")
a, b = fingerprint(P("i32.wav")), fingerprint(P("i32as24.wav"))
check("32-bit integer PCM -> domain I32, differs from its 24-bit truncation", a["domain"] == "I32" and a["digest"] != b["digest"], a["domain"] + "/" + b["domain"])
xf = rng.standard_normal((4800, 2)).astype(np.float32) * 0.1
sf.write(P("f32.wav"), xf, 48000, subtype="FLOAT"); a = fingerprint(P("f32.wav"))
check("arbitrary float32 -> domain F32", a["domain"] == "F32")
xd = rng.standard_normal((4800, 2)) * 0.1
sf.write(P("f64.wav"), xd, 48000, subtype="DOUBLE"); a = fingerprint(P("f64.wav"))
check("arbitrary float64 -> domain F64", a["domain"] == "F64")
# NaN payloads: write two float files whose NaNs have different bit patterns
def nanfile(name, payload):
    y = xf.copy(); y[100, 0] = np.nan; y[200, 1] = np.inf
    sf.write(P(name), y, 48000, subtype="FLOAT")
    raw = bytearray(open(P(name), "rb").read()); data = raw.find(b"data") + 8
    struct.pack_into("<I", raw, data + (100 * 2 + 0) * 4, payload); open(P(name), "wb").write(raw)
nanfile("nan1.wav", 0x7FC00000); nanfile("nan2.wav", 0x7FC12345)
a, b = fingerprint(P("nan1.wav")), fingerprint(P("nan2.wav"))
check("non-finite: different NaN payloads give one identity; count reported", a["digest"] == b["digest"] and a["nonfinite"] == 2, f"nonfinite={a['nonfinite']} domain={a['domain']}")
# empty / malformed / truncated
sf.write(P("empty.wav"), np.zeros((0, 2)), 48000, subtype="PCM_16")
for name, maker in [("empty.wav", None), ("garbage.wav", lambda: open(P("garbage.wav"), "wb").write(os.urandom(4096))),
                    ("hdronly.wav", lambda: open(P("hdronly.wav"), "wb").write(open(P("a16.wav"), "rb").read()[:30]))]:
    if maker: maker()
    try:
        fingerprint(P(name)); check(f"{name} rejected", False, "got a digest")
    except FingerprintError as e:
        check(f"{name} rejected with FingerprintError", True, str(e)[:60])
raw = open(P("a16.wav"), "rb").read(); open(P("trunc.wav"), "wb").write(raw[: len(raw) // 2])
try:
    r = fingerprint(P("trunc.wav")); check("truncated data chunk: no silent full-length identity", r["digest"] != f["a16.wav"]["digest"], "digest differs (decoder reports shorter length)")
except FingerprintError as e:
    check("truncated data chunk rejected", True, str(e)[:60])
# channel layout metadata
sf.write(P("wavex.wav"), x16, 48000, subtype="PCM_16", format="WAVEX")
def setmask(name, mask):
    raw = bytearray(open(P("wavex.wav"), "rb").read()); i = raw.find(b"fmt ") + 8; struct.pack_into("<I", raw, i + 20, mask); open(P(name), "wb").write(raw)
setmask("mask_flfr.wav", 0x3); setmask("mask_sides.wav", 0x600)
a, b, c = fingerprint(P("mask_flfr.wav")), fingerprint(P("mask_sides.wav")), f["a16.wav"]
check("explicit FL|FR mask = plain stereo (default layout)", a["digest"] == c["digest"])
check("different channel mask (side L/R) -> different identity", b["digest"] != c["digest"], hex(b["layout"]))
# bounded memory on a large file
big = P("big.wav")
with sf.SoundFile(big, "w", 48000, 2, subtype="PCM_24") as w:
    for _ in range(120):
        w.write(rng.integers(-2**23, 2**23 - 1, size=(48000, 2)) / 2**23)
size = os.path.getsize(big); tracemalloc.start(); t0 = time.time(); r = fingerprint(big); dt = time.time() - t0
cur, peak = tracemalloc.get_traced_memory(); tracemalloc.stop()
check("120 s stereo 24-bit file hashed with bounded memory", peak < 20e6, f"file {size/1e6:.1f} MB, peak Python heap {peak/1e6:.1f} MB, {dt:.1f} s, domain {r['domain']}")
# content changed with size and mtime preserved
p = P("inplace.wav"); sf.write(p, x16, 48000, subtype="PCM_16"); st = os.stat(p); before = fingerprint(p)
raw = bytearray(open(p, "rb").read()); mid = len(raw) // 2; raw[mid:mid + 64] = bytes(64); open(p, "wb").write(raw)
os.utime(p, ns=(st.st_atime_ns, st.st_mtime_ns)); st2 = os.stat(p); after = fingerprint(p)
quick_same = (st.st_size, st.st_mtime_ns) == (st2.st_size, st2.st_mtime_ns)
head_tail = lambda q: open(q, "rb").read(65536) + open(q, "rb").read()[-65536:]
check("edit preserving size+mtime: quick (size, mtime) key cannot see it; full digest does", quick_same and before["digest"] != after["digest"],
      "head/tail 64 KB check " + ("also misses it" if len(raw) > 131072 else "covers this small file"))
check("full digest is 64 hex characters; short() is display only", len(after["digest"]) == 64 and len(short(after)) == 12)
log(f"\n{ok} passed, {bad} failed")
