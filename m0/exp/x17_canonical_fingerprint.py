# X-17 (GPT finding 4): canonical decoded-audio fingerprint. Throwaway reference implementation + test matrix.
import numpy as np, soundfile as sf, hashlib, struct, os
D = "fp4"; SR = 44100; rng = np.random.default_rng(5)
base16 = (rng.standard_normal((22050, 2)) * 3000 * np.exp(-np.arange(22050)/6000)[:, None]).astype(np.int16)
def w(name, data, sr=SR, subtype="PCM_16", **kw): sf.write(f"{D}/{name}", data, sr, subtype=subtype, **kw); return name
files = {}
files["wav16"] = w("a.wav", base16)
files["flac16"] = w("a.flac", base16)
files["aiff16"] = w("a.aiff", base16)
files["wav24 (16-bit values zero-padded)"] = w("a24.wav", base16.astype(np.int32) << 16, subtype="PCM_24")
files["float32 wav (exact 16-bit values)"] = w("af.wav", base16.astype(np.float32) / 32768.0, subtype="FLOAT")
files["float32 wav (+1e-6 offset, not exact)"] = w("af2.wav", base16.astype(np.float32) / 32768.0 + 1e-6, subtype="FLOAT")
files["channels swapped"] = w("swap.wav", base16[:, ::-1].copy())
files["48 kHz header, same samples"] = w("sr48.wav", base16, sr=48000)
files["one extra silent frame"] = w("pad.wav", np.vstack([base16, np.zeros((1, 2), np.int16)]))
files["mono (left only)"] = w("mono.wav", base16[:, 0].copy())
files["dual-mono stereo (L,L)"] = w("dual.wav", np.stack([base16[:, 0], base16[:, 0]], 1))
files["1 LSB changed"] = (lambda d: w("lsb.wav", d))(base16.copy() + np.pad(np.array([[1, 0]], np.int16), ((5000, 22050 - 5001), (0, 0))))
def canonical(path):
    info = sf.info(path)
    f = sf.read(path, dtype="float64", always_2d=True)[0]
    # canonical sample domain: if every sample is an exact integer at 24-bit resolution -> integer domain, else float32 bits
    q = f * 8388608.0
    if np.all(np.abs(q - np.round(q)) == 0) and np.max(np.abs(q)) <= 8388608:
        dom, payload = b"I24", np.round(q).astype("<i4").tobytes()
    else:
        dom, payload = b"F32", f.astype("<f4").tobytes()
    h = hashlib.sha256()
    h.update(b"DUDU-PCM-1" + dom + struct.pack("<IHQ", info.samplerate, info.channels, info.frames))  # rate, channels, frames
    h.update(b"order:interleaved-file-order")    # channel order as stored (L,R,...); WAVE_FORMAT_EXTENSIBLE mask would be appended here
    h.update(payload); return dom.decode(), h.hexdigest()[:12]
ref = canonical(f"{D}/a.wav")[1]
print(f"{'file':42s} {'domain':6s} {'canonical hash':14s} same as wav16?")
for k, fn in files.items():
    dom, hh = canonical(f"{D}/{fn}"); print(f"{k:42s} {dom:6s} {hh:14s} {'YES' if hh == ref else 'no'}")
