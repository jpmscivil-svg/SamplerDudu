# X-16 (GPT finding 2): fade-pool exhaustion under repeated bursts, and a safe exhaustion behaviour. Throwaway.
import numpy as np
from scipy.signal import butter, sosfilt
SR = 48000; FADE = int(0.005*SR)
# --- part 1: demand for fade slots under repeated simultaneous retriggers (event-level, 1-sample resolution)
def demand(pads, interval_ms, bursts, pool=64, fade_slots=64):
    t = 0; fades = []; cuts = 0; peak = 0
    for b in range(bursts):
        t = int(b*interval_ms*SR/1000)
        fades = [e for e in fades if e > t]
        for p in range(pads):                     # every pad retriggers: its playing voice must fade (self-steal, 1 voice/pad)
            if b > 0:
                if len(fades) >= fade_slots: fades.sort(); fades.pop(0); cuts += 1
                fades.append(t + FADE)
        peak = max(peak, len(fades))
    return peak, cuts
print("part 1 – fade-slot demand (5 ms fade)")
for pads, iv in [(32, 10), (32, 5), (32, 2), (32, 1), (64, 1)]:
    pk, cuts = demand(pads, iv, 40)
    print(f"  {pads} pads retriggered together every {iv:>2} ms x40: peak concurrent fades {pk:4d}  forced cuts with 64 fade slots: {cuts}")
# --- part 2: what a forced cut sounds like, and a 'residual declicker' that makes exhaustion safe
rng = np.random.default_rng(1); n = int(0.05*SR); t = np.arange(n)/SR
voice = 0.6*np.sin(2*np.pi*150*t)*np.exp(-t/0.2)          # tonal kick body (worst case for clicks: no noise to mask them)
cut_at = int(np.argmax(np.abs(voice[int(0.01*SR):int(0.02*SR)])) + int(0.01*SR))   # cut at a waveform peak
def render(mode):
    y = voice.copy()
    if mode == "hard cut": y[cut_at:] = 0
    elif mode == "5 ms fade (slot available)":
        g = np.ones(n); g[cut_at:cut_at+FADE] = np.linspace(1, 0, FADE); g[cut_at+FADE:] = 0; y *= g
    elif mode == "declicker (cut + decaying residual offset)":
        y[cut_at:] = 0
        resid = voice[cut_at-1]                       # last output value of the cut voice
        k = np.arange(n - cut_at); y[cut_at:] += resid*np.exp(-k/(0.0015*SR))   # one float per output channel, 1.5 ms decay
    return y
hp = butter(4, 4000, "high", fs=SR, output="sos")
print("part 2 – click at the cut, voice cut at a waveform peak (HF = content above 4 kHz within 3 ms after the cut)")
ref = None
for m in ["5 ms fade (slot available)", "hard cut", "declicker (cut + decaying residual offset)"]:
    y = render(m); h = sosfilt(hp, y); seg = h[cut_at:cut_at+int(0.003*SR)]
    pk = 20*np.log10(np.max(np.abs(seg)) + 1e-12); step = np.max(np.abs(np.diff(y[cut_at-2:cut_at+3])))
    print(f"  {m:45s} HF peak {pk:6.1f} dBFS   max sample step {step:.3f}")
