# X-15 (GPT finding 1): strict reproducibility vs history-dependent no-repeat. Host simulation. Throwaway.
import random, hashlib
N = 4; PADS = 32
def H(*v): return int.from_bytes(hashlib.blake2b(repr(v).encode(), digest_size=8).digest(), "little")
random.seed(7)
# score: 8 bars of 16ths at 120 bpm, 3 pads, some simultaneous hits on the same pad (flams written at the same tick)
notes = []
for k in range(8*16):
    notes.append((k*0.25, 2))                       # hats every 16th
    if k % 4 == 0: notes.append((k*0.25, 0))        # kick
    if k % 8 == 4: notes += [(k*0.25, 1), (k*0.25, 1)]  # two snare notes at the same tick (same pad)
notes.sort()
def quant(ppq): return round(ppq * 960)            # musical position in 1/960 quarter ticks
class Sel:
    def __init__(s, key, memory): s.key, s.memory = key, memory; s.reset()
    def reset(s): s.prevbase = {}
    def pick(s, sample, ppq, pad, ordinal):
        k = quant(ppq) if s.key == "ppq" else sample
        base = H(k, pad, ordinal) % N
        c = base
        if s.memory and s.prevbase.get(pad) == base: c = (base + 1 + H(k, pad, ordinal, 1) % (N - 1)) % N
        s.prevbase[pad] = base; return c
def play(sel, sr, bpm=120, start_ppq=0.0, end_ppq=32.0, loops=1, blocks=None):
    """Return {(ppq,pad,ordinal): [picks...]} as the plugin would see them, with block-wise delivery and resets at start/jumps."""
    out = {}; spq = sr * 60 / bpm
    for _ in range(loops):
        sel.reset()                                   # transport start or loop jump detected -> reset history
        seg = [(p, pad) for p, pad in notes if start_ppq <= p < end_ppq]
        last = None; ordn = 0
        # deliver in blocks (block size affects nothing if the algorithm is position-based; we still iterate)
        for p, pad in seg:
            ordn = ordn + 1 if last == (p, pad) else 0; last = (p, pad)
            sample = round(p * spq)
            out.setdefault((p, pad, ordn), []).append(sel.pick(sample, p, pad, ordn))
    return out
def agree(a, b, skip_first_after=None):
    keys = sorted(set(a) & set(b)); same = sum(a[k][0] == b[k][0] for k in keys); return same, len(keys)
def repeats(res, pad):
    seq = [res[k][0] for k in sorted(res) if k[1] == pad]; return sum(seq[i] == seq[i-1] for i in range(1, len(seq))) / max(1, len(seq)-1)
print(f"{'selector':28s} {'render48k vs render48k':>22s} {'RT@48k vs render@44.1k':>23s} {'seek(bar3) vs render':>21s} {'loop pass1 vs pass3':>20s} {'hat repeats':>11s}")
for key in ("sample", "ppq"):
    for mem in (False, True):
        name = f"{'strict' if not mem else 'no-repeat(1-note mem)'} key={key}"
        r1 = play(Sel(key, mem), 48000); r2 = play(Sel(key, mem), 48000)
        r441 = play(Sel(key, mem), 44100)
        sk = play(Sel(key, mem), 48000, start_ppq=8.0)
        lp = play(Sel(key, mem), 48000, end_ppq=8.0, loops=3)
        loop_same = all(len(set(v)) == 1 for v in lp.values())
        a1 = agree(r1, r2); a2 = agree(r1, r441); a3 = agree(r1, sk)
        print(f"{name:28s} {a1[0]}/{a1[1]:<17} {a2[0]}/{a2[1]:<18} {a3[0]}/{a3[1]:<16} {str(loop_same):>20s} {repeats(r1,2):11.1%}")
# divergence after seek is bounded: which notes differ for the memory variant?
r1 = play(Sel("ppq", True), 48000); sk = play(Sel("ppq", True), 48000, start_ppq=8.0)
diff = [k for k in sorted(set(r1) & set(sk)) if r1[k][0] != sk[k][0]]
print("no-repeat variant, seek to ppq 8: differing notes =", diff, "(only the first hit per pad after the seek can differ)")
