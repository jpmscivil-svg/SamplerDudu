# Changelog

## v0.1.1 (M1 corrective) – fixes for GPT's independent M1 review – development build for independent review

Corrective release for findings GPT-M1-01 … 14 (`docs/FINDINGS.md`). No new features; M1 scope unchanged; kit format,
host state and the 321 parameter IDs are unchanged (v0.1.0 projects and kits open as before).

**Fixed (each reproduced first on v0.1.0 with a regression test)**
- All Notes Off / All Sound Off act on their own MIDI channel only (GPT-M1-01).
- A pad mapped twice to the same note (any channel + a specific channel) is hit once per MIDI event (GPT-M1-02).
- Layered pads: a hit counts towards the pad's polyphony while any of its layers sounds (GPT-M1-03).
- A hit that cannot sound (missing sample, no layer for the velocity) no longer chokes or steals other audio (GPT-M1-04).
- Kit edits applied from two threads can no longer leave an older kit audible (revisioned, serialised publication) (GPT-M1-05).
- Saving the project while a sample is loading stores the committed kit with complete sample identity (GPT-M1-06).
- A pad routed to a disabled output is silent (it was mixed into the main output) and the pad shows "OUT n OFF" (GPT-M1-09).

**Changed**
- Faster voice rendering: same results, CPU-specific SRC kernels chosen at start-up (AVX / SSE2 / scalar, identical bits).
  High-quality renders differ from v0.1.0 by rounding only (−139 dB) (GPT-M1-10).
- Pads whose pitch/sample-rate ratio exceeds the validated anti-aliasing range show "SRC>4" (GPT-M1-12).
- Host resets still discard old audio (VST3 contract); they are now classified and measured (GPT-M1-07/08).

**Diagnostics (test identity only)**: transport/reset recorder (TRANSPORT lines with cut level), message-thread cost of
maintenance and editor refresh, SRC kernel name, new REAPER jobs `m1_trans` (transitions, 120 loop wraps) and `m1_cpu11`.

## v0.1.0 (M1) – playable kit and recall – development build for independent review

First production code of Sampler Dudu (VST3, Windows; also builds on Linux for CI). Not a release.

**What it does**
- One instance = one kit: 32 pads by default, 16/32/64 layouts (128 pads in the format), up to 16 layers per pad in the UI.
- Drag and drop audio onto pads (Shift = layers) or a `.dudukit` onto the grid; previous/next/random file in the folder.
- Per pad: level, pan, tune (host-automatable, IDs frozen), velocity sensitivity, AHDSR, one-shot/gate, choke group,
  polyphony, output (Main or Out 2–17), note + channel, MIDI Learn. Per layer: non-destructive start/end (waveform),
  fades, reverse, gain, tune, velocity range. Layer modes: velocity/stack, round robin, random (reproducible,
  reproducible no-repeat, free).
- Kits saved by reference (absolute + relative paths, PCM fingerprint); missing and changed samples are flagged per pad,
  never substituted; Locate / Accept audio / Find missing (search folders).
- Reliable host recall: state = compressed kit + checksum; samples load synchronously on project open.
- MIDI strip: Listen (selection follows played pads, pinned while you work), note number/name/channel/velocity,
  shared-note ×N, assign unmapped notes, Learn with Move/Share and sequence.

**Evidence** (see `docs/M1-GATES.md` for every acceptance criterion)
| Area | Result |
|---|---|
| Core tests (Linux GCC, Windows MSVC) | all pass; golden renders bit-exact per platform and ≤ −120 dB across platforms |
| ASan/UBSan, TSan | clean (core suite; lifetime under TSan; host harness under ASan) |
| pluginval strictness 10 | pass (Windows, Linux) |
| SRC quality (High) | worst spurious −92 dBc, passband ±0.0003 dB, pitch ±0.00004 cent; the spec's 8-tap kernel measured −0.1 dBc and was replaced |
| Fingerprint | C++ = Python reference on 12/12 golden vectors; truncated WAV/AIFF/FLAC rejected (15/15 and 7/7 cuts) |
| Real-time safety | 0 allocations, 0 locks on the audio thread (engine and whole `processBlock`) |
| REAPER (isolated portable install, test identity) | see `docs/results/reaper/` |
