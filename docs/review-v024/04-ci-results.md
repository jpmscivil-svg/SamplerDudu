# 04 – Full CI results for the v0.2.4 release candidate

**Run:** https://github.com/jpmscivil-svg/SamplerDudu/actions/runs/47549317773

- Commit: `6a9a8ffa7db89584a2f47ff1c984a1fc1dcd6f60`, branch `beta-dev`, triggered by a push.
- Time: 5 Dec 2026, 17:41 to 17:57 UTC.
- **Conclusion: success. All 13 jobs green.**
- Raw logs of every job are in `ci-logs-run47549317773.zip`, one file per job id.

| Job (id) | Result | Key output (from the job log) |
|---|---|---|
| Linux core tests (Release) + Python reference (145765107526) | ✅ | `153 cases, 0 failed`. Callgrind `ratio 1.0001 (gate 1.05)`. Lua routing suite: `24 cases, 0 failed`. Includes `kit.migration_v0_fixture` and `kit.host_state_roundtrip_and_manifest` |
| Linux address;undefined (145765107585) | ✅ | ASan/UBSan core: `153 cases, 0 failed` |
| Linux thread, TSan core (6 jobs) | ✅ | tsan `4/0`; v011 `10/0`; soak `1/0`; v022 `7/0`; v023 `4/0`; **v024 `8/0` (new)** |
| Linux host harness, TSan / state transactions (145765107543) | ✅ | `14/0`, `4/0`, `15/0`, `4/0`, `1/0`, `3/0` across filters v022, v023, **host24 (new: 15/0)**, v012_v011, v021_beta13, v011_m1 |
| Mutation testing (145765107368) | ✅ | `Mutants: 31; killed 31; survived 0; stale 0.` (M1–M27 kept, M28–M31 new) |
| Linux plugin: host harness, pluginval, screenshots (145765107531) | ✅ | Host harness `68 cases, 0 failed`. Binary host `7 cases, 0 failed`. Pluginval `SUCCESS`. Second host-harness pass `68 cases, 0 failed` |
| **Windows VST3 (JUCE 9 + MSVC, static CRT), tests, pluginval 10** (145765107651) | ✅ | Core `147 cases, 0 failed`. Host harness `67 cases, 0 failed` (all 16 `host24` tests, including the Windows-only real 8.3 test). Binary host `7 cases, 0 failed`. Pluginval level 10 `SUCCESS`. Hygiene: `product binary: no test-hook strings` |
| Publish results (145769769619) | ✅ | Published to `binaries-beta-dev` at `c47c187` ("M1 results, run 47549317773 from 6a9a8ff…") |

Test counts against v0.2.3 (CI run 46512490892):

| Suite | v0.2.3 | v0.2.4 |
|---|---|---|
| Core (Linux) | 145 | 153 (+8 `v024`) |
| Host (Linux) | 53 | 68 (+15 `host24`) |
| Lua routing | 24 | 24 |
| Mutation | 27 | 31 |

No existing test was removed. One existing test was adapted: Listen follow is now enabled explicitly (document 01 §4).

**Known build warnings.**
- **Pre-existing, unchanged:** shadowing warnings in `Views.cpp` (`c`, `k`, `e`, `ed`) and `Engine.cpp` (`mix`). Also `-Wfloat-equal` at `Processor.cpp:766–778`, which is pre-existing code moved down by the 4 added include lines; its diff with 3f72b76 is empty.
- **New, one only:** `HostTestsV024.cpp:105` `-Wfloat-equal`. It's in a test: an exact comparison of a value assigned from the same literal (`env.decayMs == 77`), so it's harmless.
- No warnings in `Editor.cpp`, `DropRules.cpp` or the new `Processor.cpp` code (Linux and Windows logs).

## Earlier v0.2.4 runs (failures that led to fixes)

| Run | Commit | Result | Why |
|---|---|---|---|
| 47544191819 | `8a69e02` | Cancelled | Superseded by the review fixes before it finished |
| 47545670235 | `0e591f4` | ❌ | Windows: W24-1, a real defect (relative paths, 4 failures). Linux plugin and TSan host: W24-2, a test environment problem (no clipboard). See documents 02 and 03 |
| 47545648811 | `8a69e02` | Cancelled | Dispatched on a stale ref |
| 47547493049 | `6a9a8ff` on branch `v024-dev` | Tests ✅, publish ❌ | Every test job passed. The publish failed because the repository rule blocks creating new `binaries-*` branches. Release binaries were taken from the `beta-dev` run 47549317773 above, which built the same commit |

## Later run on the same product code

**Run 47577577350** on `f442792` (C2 compatibility fixtures, test-only; `core/` and `plugin/` identical to `6a9a8ff`): **all green**.
- Linux core 165/0, Windows core 159/0, Windows host 67/0, pluginval SUCCESS.
- Mutation 44/44 killed.
- Details in document 06 §2b.
