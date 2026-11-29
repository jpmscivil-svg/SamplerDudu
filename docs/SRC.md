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
- v0.1.0: SSE inner loop with four fixed partial sums. **v0.1.1 (GPT-M1-10):** dot products of up to 64 output samples
  per call, by a kernel chosen at start-up – AVX (CPU and OS support checked, `core/src/SrcAvx.cpp`, compiled alone with
  AVX code generation and sharing no inline code), SSE2, or scalar (`SAMPLERDUDU_SIMD=scalar|sse|avx` forces one for
  tests). All use the same canonical order – 8 partial sums over taps t+j, folded (p[j] + p[j+4]), then
  (q0 + q1) + (q2 + q3), separate multiplies and adds, no FMA – so every kernel gives identical bits on every CPU and
  platform (CI checks scalar/SSE2/AVX against the golden references on Linux and Windows). Compared with v0.1.0 the
  summation order changed: High-quality renders differ by rounding only (−139 / −141 dB in the golden scenarios).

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

## Validated range and known limits
- **Validated: read ratio r ≤ 4** (`sd::kValidatedMaxRatio`). r = source rate / host rate × 2^(tune/12), e.g. a 96 kHz
  sample in a 48 kHz project tuned up more than +12 st, or a 192 kHz sample in a 44.1 kHz project at any pitch.
- r > 4 uses the last band: residual aliasing (−1.2 dBc at r = 6). v0.1.1 makes this visible (GPT-M1-12): voices above
  the range are counted (`highRatioVoices`) and affected pads show "SRC>4" in the editor.
- **Mandatory gate R-SRC-HI** before any release outside the test environment: pre-decimated sample levels (or another
  validated method) and the G1–G3 sweep extended to 4 < r ≤ 16, including 88.2 / 176.4 / 192 kHz sources.
- Draft (Hermite) has no anti-aliasing by design; it is a low-CPU option and is labelled so in the UI.
