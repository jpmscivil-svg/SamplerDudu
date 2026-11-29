# X-19 (GPT req 4): fade-pool exhaustion fallbacks. Compares methods against the ideal 5 ms fade on several sources,
# sample rates, block sizes and repeated retrigger bursts. Throwaway; produces WAVs for listening (not done here).
import numpy as np, soundfile as sf
from scipy.signal import butter, sosfilt
def source(kind, sr, n):
    t = np.arange(n) / sr
    if kind == "808 40 Hz": return 0.9*np.sin(2*np.pi*(40 + 80*np.exp(-t/0.02))*t)*np.exp(-t/0.8)
    if kind == "kick 60 Hz": return 0.8*np.sin(2*np.pi*(60 + 140*np.exp(-t/0.015))*t)*np.exp(-t/0.25)
    if kind == "snare 180 Hz+noise": r = np.random.default_rng(3); return (0.5*np.sin(2*np.pi*180*t) + 0.4*r.standard_normal(n))*np.exp(-t/0.12)
    if kind == "hat (noise)": r = np.random.default_rng(4); return 0.5*r.standard_normal(n)*np.exp(-t/0.05)
def render(kind, sr, retrig_ms, hits, method, block, fade_ms=5.0, tau_ms=1.5):
    """One pad retriggered every retrig_ms; every retrigger must stop the previous voice. Fade pool = 0 (worst case) for
    fallback methods; 'ideal' assumes unlimited fade slots. Processed block-wise to check block-size independence."""
    n_total = int(sr*(retrig_ms*hits/1000 + 0.3)); out = np.zeros(n_total); F = int(fade_ms*sr/1000)
    src = source(kind, sr, n_total + F + 10); starts = [int(k*retrig_ms*sr/1000) for k in range(hits)]
    voices = []                       # (start, end_or_None)
    resid = 0.0; slope = 0.0; tail = np.zeros(n_total + F + 2)   # per-channel declick state / pre-rendered tail buffer
    pos = 0
    while pos < n_total:
        b = min(block, n_total - pos)
        for i in range(pos, pos + b):
            if i in starts:
                for v in voices:
                    if v[1] is None:
                        age = i - v[0]
                        if method == "ideal 5 ms fade":
                            v[1] = i                               # handled in mixing below (fade from i)
                        elif method == "hard cut":
                            v[1] = -i
                        elif method == "offset declick":
                            v[1] = -i; resid += src[age]           # value at the cut continues as decaying offset
                        elif method == "offset+slope declick":
                            v[1] = -i; resid += src[age]; slope += (src[age] - src[age-1]) if age > 0 else 0.0
                        elif method == "pre-rendered tail":
                            v[1] = -i; g = np.linspace(1, 0, F, endpoint=False)
                            tail[i:i+F] += src[age:age+F] * g      # render the fade once, into a per-channel buffer
                voices.append([i, None])
            s = 0.0
            for v in voices:
                age = i - v[0]
                if v[1] is None: s += src[age]
                elif v[1] > 0:                                     # ideal fade in progress
                    k = i - v[1]
                    if k < F: s += src[age]*(1 - k/F)
            if method in ("offset declick", "offset+slope declick"):
                s += resid; d = np.exp(-1/(tau_ms*sr/1000))
                if method == "offset+slope declick": resid = resid*d + slope; slope *= d*d   # carries the slope, then decays
                else: resid *= d
            if method == "pre-rendered tail": s += tail[i]
            out[i] = s
        pos += b
    return out
def a_weight_sos(sr):  # rough A-weighting via high-pass 500 Hz + presence emphasis (adequate for relative click comparison)
    return butter(2, [500, min(10000, sr*0.45)], "bandpass", fs=sr, output="sos")
methods = ["ideal 5 ms fade", "hard cut", "offset declick", "offset+slope declick", "pre-rendered tail"]
print(f"{'source':20s} {'sr':>6s} {'retrig':>7s} {'method':24s} {'err vs ideal: peak dBFS':>24s} {'err A-ish rms(10ms) dBFS':>25s}")
for kind in ["808 40 Hz", "kick 60 Hz", "snare 180 Hz+noise", "hat (noise)"]:
    for sr in (44100, 96000):
        for retrig in (3.0, 20.0):
            ref = render(kind, sr, retrig, 12, "ideal 5 ms fade", 256)
            for m in methods[1:]:
                y = render(kind, sr, retrig, 12, m, 256); e = y - ref
                ew = sosfilt(a_weight_sos(sr), e); w = int(0.01*sr)
                rms = max(np.sqrt(np.mean(ew[i:i+w]**2)) for i in range(0, len(ew)-w, w//2))
                print(f"{kind:20s} {sr:6d} {retrig:5.0f}ms {m:24s} {20*np.log10(np.max(np.abs(e))+1e-12):24.1f} {20*np.log10(rms+1e-12):25.1f}")
                if sr == 44100 and retrig == 3.0:
                    sf.write(f"declick_wavs/{kind.split()[0]}_{m.replace(' ','_').replace('+','plus')}.wav", (y/ max(1,np.max(np.abs(y)))).astype(np.float32), sr)
            if sr == 44100 and retrig == 3.0: sf.write(f"declick_wavs/{kind.split()[0]}_ideal.wav", (ref/max(1,np.max(np.abs(ref)))).astype(np.float32), sr)
# block-size independence of the fallback (pre-rendered tail & offset declick)
for m in ("offset declick", "pre-rendered tail"):
    ys = [render("kick 60 Hz", 48000, 3.0, 12, m, b) for b in (1, 32, 64, 500, 1024)]
    print(f"block-size independence {m:20s}: max diff across block sizes 1/32/64/500/1024 = {max(np.max(np.abs(y-ys[0])) for y in ys):.3e}")
