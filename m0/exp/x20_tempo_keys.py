# X-20 (GPT req 5): which position key keeps strict reproducible selection stable under tempo changes/ramps,
# sample-rate changes and block sizes? Host simulation with an exact tempo map. Throwaway.
import numpy as np, hashlib
rng = np.random.default_rng(11)
def H(*v): return int.from_bytes(hashlib.blake2b(repr(v).encode(), digest_size=8).digest(), "little") % 4
# tempo map: 120 bpm for 4 beats, linear ramp to 180 over 8 beats, step change to 95 bpm
def tempo_at_beat(b): return 120.0 if b < 4 else (120 + 60*(b-4)/8 if b < 12 else 95.0)
# exact beat->time by integration (fine grid)
beats = np.linspace(0, 32, 320001); dt = np.diff(beats) * 60.0 / np.array([tempo_at_beat(b) for b in beats[:-1]])
tgrid = np.concatenate([[0], np.cumsum(dt)])
def beat_to_time(b): return np.interp(b, beats, tgrid)
def time_to_beat(t): return np.interp(t, tgrid, beats)
on_grid = [k*0.25 for k in range(120)]                                  # 16ths
off_grid = sorted(rng.uniform(0, 30, 300).tolist())                      # humanised positions
def keys(note_beats, sr, block):
    out = []
    for b in note_beats:
        t = beat_to_time(b); s = int(round(t*sr))                        # host places event at nearest sample
        blk = (s // block) * block; off = s - blk
        ppq_blk = time_to_beat(blk/sr); bpm_blk = tempo_at_beat(ppq_blk)  # what JUCE gives at block start
        ppq_est = ppq_blk + off/sr*bpm_blk/60.0                          # plugin-side extrapolation inside the block
        out.append({"sample": H(s), "ppq960": H(int(round(ppq_est*960))), "ms": H(int(round(s/sr*1000))),
                    "ppq960_blockstart_exact": H(int(round(time_to_beat(s/sr)*960)))})
    return out
def agree(a, b, k): return np.mean([x[k] == y[k] for x, y in zip(a, b)])
print(f"{'notes':9s} {'comparison':42s} {'sample':>8s} {'ppq/960 (extrap.)':>18s} {'ms':>8s} {'ppq exact (ideal)':>18s}")
for label, nb in (("on-grid", on_grid), ("off-grid", off_grid)):
    ref = keys(nb, 48000, 512)
    for comp, (sr, bl) in {"same SR 48k, block 512 vs 32": (48000, 32), "same SR 48k, block 512 vs 1024": (48000, 1024),
                           "48k vs 44.1k (block 512)": (44100, 512), "48k vs 96k (block 512)": (96000, 512)}.items():
        o = keys(nb, sr, bl)
        print(f"{label:9s} {comp:42s} {agree(ref,o,'sample'):8.1%} {agree(ref,o,'ppq960'):18.1%} {agree(ref,o,'ms'):8.1%} {agree(ref,o,'ppq960_blockstart_exact'):18.1%}")
