# 07 – Changelog

## v0.2.0-beta (30 Nov 2026) – feature-complete beta candidate
Accelerated programme: M2, M3, M3s and M4 on top of v0.1.2.

**Added**
- **Kit schema v2.** Buses, chains, macros, filter, pitch envelope, crossfades, Stack/Probability. v1 kits and
  v0.1.x projects open unchanged.
- **Layers.** 16 per pad (UI) in five modes, with velocity crossfade widths and probability weights.
- **Processing.** Chains on pad, bus and master: EQ3, compressor, transient shaper, saturation, clip and limiter
  (limiter on buses/master only). Per-voice HP/LP filter and pitch envelope. All zero latency, with sleep on silence.
- **Routing.** Four buses + master (capacity 8), pad → bus or output, bus → output, names and colours, mute/solo.
- **Views.**
  - Kit;
  - Routing: cables, Matrix, batch routing, bus actions, warnings, Checks;
  - Mixer: strips, meters while the editor is open, FX-chain editor, VOICE section;
  - Presets: search, tags, favourites, recent, built-in maps.
- **Presets.** .dudupad, .dudufx and .dudumap (12 built-in maps), collected folder, portable monolith .dudukitz,
  copy/paste pads between instances, 10 rolling backups with recovery, undo/redo.
- **Editor.** Waveform zoom/scroll, fade handles, normalise (gain only), reverse, reset, render pad to a new WAV file.
- **Parameters.** 64 pad cutoffs and 8 macros, appended (393 in total). No existing ID changed.
- **"High quality when rendering"** opt-in switch (13 §4.6), off by default.
- **REAPER companion script 1.0** (`reaper/SamplerDudu_RoutingSync.lua`).

**Fixed (found during the programme)**
- BETA-E-01: chain output depended on block size.
- BETA-H-01: edits to parameter-mirrored fields were reverted at save. Present since v0.1.0.
- BETA-B-01: a damaged monolith reused the cache of an intact copy.
- BETA-B-02: monolith recall after the cache was cleared.
- BETA-B-03: backup order within one millisecond.
- BETA-G-01: editor hang from a NaN knob angle.
- BETA-G-02: quick "+ Bus" clicks re-used one bus.
- BETA-G-03: unreadable mute label on narrow mixer strips.

**QA added**
- Binary test host on the built VST3.
- Mutation testing (14 mutants).
- Soak test (two threads) with a TSan entry.
- Performance timing and callgrind gate.
- Level-3 matrix (64 × 16 layers, 6 rates × 4 block sizes).
- 1-hour monolith fuzz.
- Studio-driver job for REAPER.

## v0.1.2 (29 Nov 2026)
GPT-V011-01…06 resolved (identity during loads, pending identities, lost concurrent edits, recorder saturation,
T-P01 fixtures, mixed state capture).

## v0.1.1 / v0.1.0
See the earlier review folders.
