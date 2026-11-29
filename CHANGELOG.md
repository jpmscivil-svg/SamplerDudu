# Changelog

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
