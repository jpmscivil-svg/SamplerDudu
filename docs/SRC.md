# Sample-rate conversion in Sampler Dudu v0.1.0 (spec amendment to 13 §4.6)

## Why the spec changed
Spec 13 v1.1 §4.6 said: *High = 8-tap windowed sinc*. GPT's M1 instruction was not to assume that this meets the
quality target. It does not. Measured through the real engine path (`tests/test_src.cpp`, results in
`docs/results/src_sweep.txt`):

| Kernel | Worst spurious component below 0.40 × host rate (tones ≤ 0.45 × source rate, ratios 0.5–4) | Passband error to 0.35 × fs |
|---|---|---|
| M0 8-tap sinc (X-22/X-23 kernel) | **−0.1 dBc** (no anti-aliasing when reading faster than real time; images −16 dBc near Nyquist) | 0.46 dB |
| Draft: 4-point Hermite | −0.1 dBc | up to 4.5 dB droop near Nyquist |
| **High (v0.1.0)** | **−92.0 dBc** | **0.0003 dB** |

## The High kernel
- Polyphase Kaiser-windowed sinc, 256 phases with linear interpolation between neighbouring phases.
- 17 bands by read ratio r (source samples per output sample; includes the sample-rate ratio and all tuning):
  - band 0, r ≤ 1 (pitch down / up-sampling): passband edge 0.40, stopband edge 0.55 of the source rate → 40 taps;
  - bands 1–16, r ∈ (2^((k−1)/8), 2^(k/8)] up to r = 4: passband edge 0.40/r_min, stopband edge 0.60/r_max, so any
    content that would fold back below 0.40 × the host rate is removed first. Taps grow with r (40 → 144).
- Taps from the Kaiser estimate for 90 dB stopband; every row normalised to unity DC gain.
- Exactly unity ratio on integer positions (same rate, no tuning – the common drum case) is a plain copy: bit-transparent.
- SSE inner loop with four fixed partial sums; the scalar fallback performs the same operations in the same order.

## Gates (fixed before running) and results
| Gate | Condition | Result |
|---|---|---|
| G1 passband | source and output frequency ≤ 0.40 fs: |error| ≤ 0.2 dB | worst 0.0003 dB |
| G2 spurious | tones ≤ 0.45 × source rate: any alias/image landing ≤ 0.40 × host rate ≤ −70 dBc (spec E-09: below −90 dBFS for ±12 st) | worst −92.0 dBc (−98 dBFS for the −6 dBFS test tone) |
| G3 stopband | a tone that would land ≥ 0.60 × host rate is removed: total ≤ −70 dB | worst −88.8 dB |
| Unity | same rate, no tuning: output = input | bit-identical |
| E-10 pitch | 44.1–192 kHz hosts × 44.1/48/96 kHz samples × 0/+7/−5 st: ±1 cent | worst 0.00004 cent |

129 gated checks, 0 failures.

## Costs (cloud VM, indicative only [CLOUD]; Joao's PC decides)
64 stereo voices, 64-sample block at 48 kHz: unity ratio 29 µs; r = 0.919 (44.1 kHz kit in a 48 kHz project) 128 µs
(9.6 % of the period); r = 1.5 150 µs; Draft 46–61 µs.

## Known limits
- r > 4 (e.g. +24 st on a 96 kHz sample in a 44.1 kHz project) uses the last band: residual aliasing (−1.2 dBc at r = 6).
  Fix proposed for M2: pre-decimated copies (mip levels) selected by r.
- Draft (Hermite) has no anti-aliasing by design; it is a low-CPU option and is labelled so in the UI.
