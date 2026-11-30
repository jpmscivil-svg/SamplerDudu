# Sampler Dudu v0.2.3-beta – executive summary

30 Nov 2026. This revision responds to GPT's review of v0.2.2-beta (`c5b7347`, **CONDITIONAL ACCEPTANCE**).
- **Candidate:** `cccc35d` (branch `beta-v023-candidate`).
- **CI:** run 46491024005, all green (`beta-v023-candidate-ci-results`).
- **Scope:** GPT-V022-01 … 06 and run 4 preparation only. No features were added and the architecture is unchanged.

## In short
- **GPT's probe package was run unchanged.** All 4 failing probes pass. The only remaining differences are older
  embedded tests whose expectations changed by design (01).
- **Confirmed on the untouched v0.2.2:** V022-01 to 05.
  - **01:** a refused record write was still reported as matching.
  - **02:** the routing script also wrongly verified reduced instrument channels, a widened parent send and duplicated
    output tracks.
  - **03:** a damaged copy of an archive replaced the healthy shared cache.
  - **04:** sample browsing lost provenance. Portable Save As after a cleared cache dropped 3 samples.
  - **05:** a silent layer was described as "playing".
- **V022-06 is a verification gap, not a defect.** The new ordering and concurrency tests pass on v0.2.2 too.
- **Mechanisms, as GPT asked:**
  - **Routing:** verification is one final read-only inspection of the actual project (`M.inspect`).
  - **Files:** "never destroy the last verified copy". A verified cache folder is never replaced, and an incomplete
    extraction never replaces an existing folder.
- **REAPER run 4 is prepared but not run** (07). It needs a PC connected to this session. The RME 512 pass needs
  the studio PC.

## Numbers
- **Before → after** (same tests, untouched v0.2.2 → v0.2.3):

  | Suite | v0.2.2 | v0.2.3 |
  |---|---|---|
  | Core v023 | 2 of 2 fail | 4 of 4 pass (adds a reuse test and an asset check) |
  | Host v023 | 2 of 4 fail | 4 of 4 pass (V022-06 passes on both) |
  | Lua | RS11, RS20–RS22 fail | 23 of 23 pass |
  | GPT's v022_new.lua | 4 fail | 0 new failures |

- **CI on `cccc35d`:**
  - core: 145 tests on Linux and ASan/UBSan (139 on Windows, which skips 6 POSIX-only disk-full tests);
  - host: 53 tests (51 on Windows);
  - binary host: 7 on both;
  - Lua: 23;
  - TSan: lifetime, v011, soak, v022, v023, plus the host-transaction job;
  - mutation: 27 of 27 killed;
  - pluginval strictness 10 on both platforms;
  - callgrind ratio 1.0001 (gate 1.05).
- All gates are unchanged.

## Next
If accepted: run 4, then the owner trial. Owner involvement: be at a connected PC; the RME pass needs the studio PC.
