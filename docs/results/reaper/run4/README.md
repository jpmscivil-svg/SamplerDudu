# REAPER run 4 (v0.2.3) – laptop, isolated portable REAPER

30 Nov 2026, 20:13–21:01. Laptop: Windows on ARM64. The isolated x64 REAPER 7.86 runs under x64 emulation (the same
way the owner's own REAPER (x64) runs there). Audio device in pass 1: WaveOut; renders are offline. Test identity "Sampler
Dudu Test" v0.2.3 (CI run 46506640361).

**Result: 63 of 63 run-4 checks passed** (`run4_report_laptop.md`). Also clean: m1_recall and b_state nulls (−240 dB),
v2 parameter recall (cutoff 0.4000, macro 0.7000), loops (wraps 32/22/8, moving loop).

Found by running on the real API (both fixed, regressions added):
- **RUN4-01** (script, since 1.2): `GetTrackNumSends(track)` was called without its category in the create/undo path.
  REAPER raised an error, so no output could be created. The mock accepted the call. Fix: script 1.3.1. The mock now
  requires the category like REAPER; with it, 19 of 23 Lua tests fail on the old script.
- **RUN4-02** (script, since 1.1): REAPER returns pin masks as signed 32-bit integers. Pin 32 came back as
  −2147483648 and was reported as a user remap, so any kit using out 16 could never verify. Fix: script 1.3.2.
  RS23 fails on 1.3.1 and passes on 1.3.2.

Test-harness corrections (not product defects):
- Stop all test hook: a MIDI CC never reached the VST3 (R3-01: REAPER delivers no CCs to it). It now uses note 0 on
  channel 16.
- r4_recall: the harness had deleted the portable kit the project points to before the cleared-cache step.
- An operator slip ran the old run 3 launcher once in between; everything was re-staged and run 4 was re-run in full.

**Live ASIO pass (laptop, 21:21–21:26):** Focusrite USB ASIO opened at the buffer the owner set in Focusrite Control:
512 samples, 48 kHz. Results:

| Scenario | Seconds | Underruns |
|---|---|---|
| driver only | 20 | 0 |
| dense64 | 25 | 0 |
| beta_chains | 25 | 0 |
| bursts64 | 25 | 0 |
| dense64 with the editor open | 25 | 0 |

The x64 REAPER ran under emulation on ARM64. These are device dropouts, not processing time. Between beta_chains and
bursts64, REAPER's main thread stalled for about 3 minutes; the cause is unknown (no log entry). Playback during every
measured scenario was clean.

Still to do: the RME pass on the studio PC.
