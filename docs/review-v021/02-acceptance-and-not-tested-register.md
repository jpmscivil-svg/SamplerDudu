# 02 – Acceptance reclassification and the register of tests not performed (v0.2.1-beta)

## 1. GPT's reclassifications

All of them are accepted. This table gives each status after v0.2.1.

| Criterion | GPT (on 0.2.0) | v0.2.1 status | Evidence / what is still missing |
|---|---|---|---|
| T-S09 pad preset portability | Partial | **Passed** for identity during loads | `host.v021_beta06_*`. Library part: n/a (Sample Library Dudu not started) |
| T-S12 clipboard portability | Partial | **Passed** for identity during loads | `host.v021_beta06_*` (clipboard) |
| T-Z01 hostile monoliths | Partial | **Passed** (unit + fuzz) | 21 hostile cases + metadata bounds (`v021.beta09_*`) + 1 h ASan fuzz (v0.2.0 code; the reader changed since, see section 3, item 7) |
| T-Z02 bounded processing | Partial | **Passed** | Central directory and kit.json bounded before allocation; streaming caps unchanged |
| T-Z03 second-account portability | Partial | **Partial** | Needs a second Windows account (Joao's approval) |
| T-RS02 audio on every output | Partial | **Partial** | Mock + run 3 channel checks; no per-pad tone through the created tracks (section 3, item 3) |
| T-RS03 user routing preserved | Partial | **Passed (offline)**; REAPER re-run pending | RS02–RS05, RS08, RS12–RS15; script 1.1 not yet run on the real API |
| T-RS05 no feedback | Not adequately tested | **Passed (offline)**; REAPER pending | RS15 (instrument as folder parent; tagged track inside the folder) |
| T-E19 sleeping DSP / idle cost | Partial | **Passed** | Band-off EQ now sleeps (`v021.beta01_*` counts runs); slot-run counter tests |
| Render-to-new-file safety | Partial | **Passed** | Committed revision (`host.v021_beta05_*`), atomic no-replace (`v021api.move_*`, `v021.beta10_*`) |
| Dynamic block-size invariance | Partial | **Passed** | `v021.beta12_*` bit-identical; Level-3 matrix unchanged |
| Undo and concurrent state coherence | Partial | **Passed** for restore/edit/undo interleaving | `host.v021_beta13_*`; plus the GPT-V011-03/06 tests |
| Studio driver at 512 | Passed (checkpoint) | **Passed for beta-cp-03**; not repeated on 0.2.1 | Count corrected (12 + 3) |
| Studio driver at 64/128 | Not tested | **Not tested** | Release validation (section 3, item 1) |

**T-D01…D04.** GPT's proposed definitions are adopted as written:

| ID | Definition | Status |
|---|---|---|
| T-D01 | Preset integrity during asynchronous sample replacement | Passed: `host.v021_beta05_*`, `host.v021_beta06_*`, GPT-V011-01/02 tests |
| T-D02 | Persistence through interrupted and failed file operations | Passed: kill loop (40 kills), disk full on save and collect (`v021.disk_full_*`, `host.v021_beta07_*`), monolith write failures |
| T-D03 | Independent portability across machines, accounts and paths | Partial: other paths and machines via collect/monolith tests and v0.1.0 fixtures; second account not tested |
| T-D04 | Concurrent instances saving, loading and sharing resources | Partial: monolith cache (`v021.beta08_concurrent_*`), render race, 6 binary instances. Two instances saving the same kit file at once is not tested (section 3, item 9) |

## 2. Tests passing on v0.2.1
| Suite | Result |
|---|---|
| Core (Linux GCC, Windows MSVC, ASan/UBSan) | 136/136 Linux and ASan; 133/133 Windows (3 POSIX-only fault-injection tests) – CI run 46432799646 |
| Host harness (Linux, ASan, Windows) | 39/39 Linux and ASan; 38/38 Windows (1 POSIX-only) |
| Binary host on the built VST3 (Linux bundle, Windows packaged bundle) | 7/7 |
| REAPER companion script (mock API) | 16/16 |
| TSan: lifetime, v0.1.1, soak | pass |
| Mutation | 21 mutants, 21 killed |
| pluginval strictness 10 | Linux and Windows |
| Performance gate (callgrind) | ratio 1.0001 against the baseline (gate 1.05) |

## 3. Register of tests NOT performed (why, and how they could be)

| # | Test | Why not done | How to do it | Needs |
|---|---|---|---|---|
| 1 | Studio driver at 64 and 128 samples (RME MADIface ASIO) | RME takes its buffer only from its own panel, which was deliberately not touched; GPT: at release validation | Joao sets 128 then 64 in the RME panel; I re-run the existing `m1_driver` job (≈ 10 min each) on the final build | Joao, PC |
| 2 | Studio driver on the v0.2.1 build | The 512 run used beta-cp-03 | Same job, 512, after approval of v0.2.1 | PC |
| 3 | T-RS02: per-pad test tone through every created output track | Needs a render through REAPER's routing | REAPER job: script 1.1 creates tracks, render each output track's stem, check tone frequency per pad | PC (isolated REAPER) |
| 4 | Script 1.1 on the real REAPER API (pins, feedback case, refusals, messages) | Changed after run 3 | Extend `b_script`: instrument as folder parent; remapped right pin; check record fields; message text | PC |
| 5 | Listening (DSP blocks, SRC, chokes, kit feel) | Needs Joao | Session with a real kit; A/B High/Draft; EQ/comp sweeps | Joao |
| 6 | T-Z03 second Windows account | Account creation needs approval | Create the account, copy a .dudukitz, open in the isolated REAPER, compare the render hash | Joao's approval |
| 7 | 1 h ASan fuzz of the v0.2.1 monolith reader | The 1 h run was on v0.2.0 code; the reader changed (cache, bounds) | `SD_FUZZ_SECONDS=3600` on the ASan build (about 1 h, no PC needed) | Time only |
| 8 | Render race reproduced on 4101f66 | The window between check and move is microseconds; 60 runs missed it | Only with an injection point between check and move (not in 4101f66); the fix is a primitive that cannot race | – |
| 9 | Two instances saving the same .dudukit at the same time | Not written yet | Two processors save in a loop with a barrier; the file must always load as one of the two kits | – |
| 10 | Disk full on Windows | `RLIMIT_FSIZE` is POSIX-only | Small VHD or quota on the Windows runner; or a fault-injection hook | CI work |
| 11 | B-01…B-08 comparison against Battery 4 / RS5K | Benchmark campaign not run | 05 §4 matrix on the PC | Joao's time |
| 12 | Owner tests T-R01, T-R08 (routing usability) | Owner judgement | Joao routes a 32-pad kit, timed | Joao |
| 13 | ★ sampler gate (2 weeks of real sessions) | After this corrective beta is accepted | Joao uses it instead of Battery/RS5K Manager | Joao |
| 14 | R-SRC-HI (pitch-up > ×4) | Release gate (unchanged) | Pre-decimated levels + sweep 4 < r ≤ 16 | Development |
| 15 | Monolith cache cap under real use (many kits) | Unit-tested only | Open 30 portable kits in REAPER; watch the cache size and that the kit in use is never removed | PC |
| 16 | "Stop all sounds" inside REAPER | Host-harness tested only | Add to the next REAPER run (button via a test hook) | PC |
