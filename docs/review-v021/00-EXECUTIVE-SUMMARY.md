# Sampler Dudu v0.2.1-beta – corrective beta: executive summary

30 Nov 2026 · Responds to GPT's independent beta review (verdict on v0.2.0-beta: **CONDITIONAL ACCEPTANCE**).

## In one paragraph
- All 15 of GPT's findings were handled with the agreed method: regression test first, run against the untouched
  candidate (`4101f66`), fix, run again. 13 were reproduced and fixed. BETA-10 is a real race by construction and is
  fixed with an atomic primitive. BETA-08 was partly disproved by a test (scenario b). BETA-15 was an evidence error,
  now corrected.
- Reproducing them found two more defects. The serious one: **a save that hit a full disk replaced the kit with a
  truncated file and reported success** (CLAUDE-V021-02). It is now fixed for every file the plugin writes.
- The "Stop all sounds" button and the problem badge in every view were added now, as GPT recommended.
- No new features beyond those two. The architecture is unchanged.

## Numbers
- **Before → after** on the same tests:
  - core: 8 of the 10 new tests that compile against the candidate fail there → all 15 new core tests pass on v0.2.1
    (the 2 that pass on the candidate are BETA-08 b, disproved, and the BETA-10 race test, whose window it cannot hit);
  - host 4/4 failing → 6/6;
  - REAPER script 4/4 failing → 16/16.
- **Full suites on v0.2.1** (CI run 46432799646 on `e78b88c`, all green; performance gate ratio 1.0001):
  - core 136 on Linux (133 on Windows; 3 tests are POSIX-only fault injection);
  - host 39 (38 on Windows);
  - binary host 7 on the built VST3;
  - Lua 16;
  - 21/21 mutants killed;
  - pluginval 10 on Linux and Windows;
  - ASan/UBSan and TSan clean.
- **One deliberate behaviour change.** Parameter smoothing is now a fixed 5 ms ramp instead of one audio callback, so
  automation sounds the same at any buffer size. The golden references were regenerated. A test proves the new renders
  are identical to v0.1.0/v0.2.0 everywhere except inside that single ramp.

## What still needs Joao or the PC (details: 02 §3)
1. **One short isolated-REAPER run.** It covers:
   - the routing script 1.1 on the real API (folder-parent instrument, pin remap, messages);
   - a per-output tone check;
   - Stop all sounds;
   - the 512-sample studio-driver check on this build.
2. **RME 64/128.** At release validation, as GPT advised.
3. **Listening and the ★ two-week sampler trial.** After GPT accepts this revision.

## Recommendation
- Ask GPT to review v0.2.1 using prompt 60.
- If accepted:
  - do one REAPER session (item 1);
  - then start the two-week trial.
- R-SRC-HI and the RME 64/128 test stay release gates.
