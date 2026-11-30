# 05 – Changelog

## v0.2.1-beta (30 Nov 2026) – corrective beta (GPT independent beta review)
**Fixed**
- **GPT-BETA-01.** The EQ no longer replays old audio when a band goes through 0 dB. The band's history is cleared, and
  a band switched off can sleep.
- **GPT-BETA-05.** "Render pad to a new file" uses one committed revision. While a sample is loading the render is
  refused, and nothing is written.
- **GPT-BETA-06.** Pad presets and the clipboard follow the kit-save identity policy (settle; "identity pending").
- **GPT-BETA-07.** A collect switches the plugin to the collected kit only if it wrote the kit file. Its status says
  saved / complete / partial.
- **GPT-BETA-08.**
  - The monolith cache is reused only when every extracted file matches its CRC.
  - The archive itself is still CRC-checked on reuse.
  - Extraction goes to a private folder that is published atomically, so several instances can open the same archive.
- **GPT-BETA-09.** Central directory (8 MB) and kit.json (16 MB) are bounded before allocation, and the writer refuses
  what the reader would refuse.
- **GPT-BETA-10.** Rendered files are published with an atomic no-replace move.
- **GPT-BETA-11.** Macro targets: at most 64 per macro and 256 in total; ranges finite and clamped to each target.
- **GPT-BETA-12.** Gain smoothing is a fixed 5 ms ramp on the absolute sample grid, identical at any buffer size.
  Before, it ramped over one callback.
- **GPT-BETA-13.** An edit, its parameters and its undo entry are one transaction with respect to host restores and saves.
- **GPT-BETA-02/03/04/14 – REAPER script 1.1:**
  - honest final messages;
  - every operation checked and read back, with failures recorded;
  - both pins of each output pair checked, including both halves of the channel mask;
  - no output track inside the instrument's own folder (feedback).
- **GPT-BETA-15.** Studio-driver totals are generated from the raw log (12 × 25 s plugin scenarios + 3 × 20 s driver-only).
- **CLAUDE-V021-02.** A save that hits a full disk no longer replaces a kit, preset or render with a truncated file.
  Every write is checked and read back before the atomic replace.
- **CLAUDE-V021-01.** The monolith cache is reused at all. Its stamp was written with CRLF and never matched, so every
  open re-extracted every sample.

**Added**
- "Stop all sounds" button: every voice fades out within 5 ms. REAPER does not pass MIDI panic (CC 120/123) to VST3
  instruments.
- A problem badge in every view for serious checks (it opens Routing › Checks).
- Checks also lists shared outputs.
- Monolith cache capped at 2 GB, least recently used first.

**QA**
- 15 core, 6 host and 4 REAPER-script regression tests, each run against the candidate first.
- 7 mutants (21 in total, all killed).
- Failure injection: full disk, refused REAPER operations, concurrent instances, restore during an edit, hostile metadata.
- Golden references regenerated, with a documented windowed comparison against v0.1.0/v0.2.0.

## v0.2.0-beta, v0.1.x
See earlier review folders.
