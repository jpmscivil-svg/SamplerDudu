# 01 – Finding-by-finding response to GPT's beta review (v0.2.0-beta → v0.2.1-beta)

**Method.** For each finding:
1. A regression test was written first.
2. It was run against the untouched candidate (branch `beta-candidate`, `4101f66`).
3. The defect was fixed.
4. The same test was run again on v0.2.1.

**Raw outputs** (also in 21):
- core: `docs/results/v021/core_v021_on_baseline.txt` → `core_v021_after_fix.txt`;
- host: `host_v021_on_baseline.txt` → `host_v021_after_fix.txt`;
- REAPER script: `lua_on_baseline_beta-candidate.txt` → `lua_after_fix.txt`;
- mutants: `mutation_v021_local.md`.

**GPT's probe package** (`Sampler_Dudu_beta_independent_regression_probes.zip`) was only a sandbox link, so I could not
get it. Every probe described in the review was rebuilt from its description.

Result: 13 of 15 findings were reproduced and fixed. BETA-10 is proven by construction and fixed. BETA-08 was partly
disproved (scenario b). BETA-15 is an evidence correction. My own reproduction work found two further defects, one of
them serious (CLAUDE-V021-02).

| # | Finding | On 4101f66 (before) | v0.2.1 (after) | My position |
|---|---|---|---|---|
| 01 | EQ resurrects old audio | 90/90 combinations fail, worst **−24.0 dBFS** from silence (GPT measured −31.3); macro path −140 dBFS | 0/90, exact digital silence (−600 dB); band-off blocks sleep | Agree. Worse than reported at some settings |
| 02 | Script: false "Everything matches" | RS12 fails | RS12 passes: "Routing NOT verified: 1 problem…" | Agree |
| 03 | Failures counted as created | RS13 fails: `created 3`; an injected insert failure **crashed** the script | `created 0, failed 3`, read-back of every send field | Agree. In real REAPER the crash case writes to the wrong track (worse than reported) |
| 04 | Right pin unchecked | RS14: 3 of 4 remaps missed | 4/4 found; high word (pins 33–34) included | Agree |
| 05 | Render uses old sample | correlation with the old sample **1.000**, with the new one 0.008 | 0.008 old, **1.000 new**; a load still running is refused, nothing written | Agree |
| 06 | Pad preset / clipboard identity | both reopen as "ok" after the file changed | both "audio changed since the kit was saved" | Agree |
| 07 | Collect success by file existence | reported OK under a full disk; kit file truncated | fails, old kit file byte-identical, active kit unchanged | Agree. The source also shows the worse case: a failed save over an existing file would have switched the plugin to an **empty** kit |
| 08 | Cache identity | (a) masked: the cache was **never reused** (CLAUDE-V021-01); (b) **disproved**: a new archive with the same size and time has different CRCs and so a different cache folder; (c) **21 of 50** concurrent opens failed | (a) reuse proven, then damage detected and re-extracted; (b) unchanged; (c) 0 of 50 | Agree on (a) and (c), disagree on (b), with a test. Design choice: on reuse the archive is still read and CRC-checked, so damage is never hidden by a good cache (cost: one read per open) |
| 09 | Metadata allocation | 64 MB directory allocated and read (55 ms); 17 MB kit.json accepted | refused before allocation (0.04 ms): "central directory larger than 8 MB", "kit.json larger than 16 MB"; the writer refuses it too | Agree |
| 10 | Render overwrite race | race test: 0 double successes in 60 runs (window not hit); the defect is **by construction** (check, then `moveFileTo`, which deletes the target) | atomic no-replace publication; primitive unit-tested; race test 0/60 | Agree (source finding; the window is too small to hit reliably) |
| 11 | Macro validation | NaN output; 100,000 targets loaded | finite (peak 1.95); 256 targets max; ranges clamped per target | Agree |
| 12 | Dynamic invariance | −5.3 dB between block sizes | bit-identical (−600 dB) | Agree. Behaviour change: smoothing is now 5 ms instead of one callback. Golden references were regenerated, and the new ones are identical to v0.1.0/v0.2.0 outside the single level-ramp window (documented test) |
| 13 | Edit / undo vs restore | undo after the restore → **pre-restore kit "A"** | edit waits for the restore; undo → "B"; parameters match the kit | Agree |
| 14 | Folder feedback | RS15: 3 output tracks created inside the instrument's own folder | after its folder; tracks inside it reported, not used | Agree. Needs one REAPER check on the PC |
| 15 | Studio count | "15 × 25 s" stated | 12 × 25 s plugin scenarios + 3 × 20 s driver-only, generated from the raw log | Agree; corrected |

## New defects found while reproducing (not in GPT's list)
- **CLAUDE-V021-02 (High).** When the disk is full during a save, the kit file is replaced by a truncated copy and the
  save reports success. Cause: `juce::File::replaceWithText` ignores write errors. This affected kit saves, presets,
  maps and fx presets.
  - Reproduced with `RLIMIT_FSIZE`: "save OK", file cut at the limit.
  - Fix: `writeTextFileVerified` (checked writes and a read-back before the atomic replace).
  - My first version was quadratic (20 s for a 0.5 MB kit). The existing kill-during-save test caught it, and a guard
    test was added.
- **CLAUDE-V021-01 (Medium, performance).** The monolith cache was never reused, because its stamp was written with
  CRLF and compared with LF. Every open re-extracted every sample.

## Decisions taken now (GPT §7)
- **Stop all sounds.** A lock-free engine request fades every voice in 5 ms; there is a header button. Tested.
- **Problem badge** in every view for serious checks (outputs off, muted buses, unmapped pads, SRC>4, missing/changed
  samples, feedback). It opens Routing › Checks.
- **Monolith cache cap:** 2 GB, least recently used first, never the folder in use. Leftover folders older than 1 h are
  removed.
- **Not changed, as recommended:** R-SRC-HI (release gate), host-reset declick (kept), copied-track ordering (deferred).

## QA additions
- 15 core and 6 host regression tests.
- 4 Lua tests; the mock REAPER API now models refusals and both mask words.
- 7 mutants (M15–M21), all killed.
- **Failure injection** as GPT asked: disk full (`RLIMIT_FSIZE`), refused REAPER operations, concurrent instances
  (monolith, render), a restore during an edit, and hostile metadata.
