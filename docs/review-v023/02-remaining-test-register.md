# 02 – Remaining-test register (v0.2.3-beta)

Release gates are unchanged. "Confirmed defect" and "theoretical risk" are kept apart, as GPT asked.

## Prepared, not yet run (isolated REAPER run 4 – `docs/REAPER-RUN4.md`)
| # | Test | Needs |
|---|---|---|
| 1 | T-RS02 per-output tones through the tracks script 1.3 creates | A connected PC (laptop or studio) |
| 2 | Script 1.3 on the real API, including REAPER's own Duplicate Tracks and the folder-parent case | A connected PC |
| 3 | Stop all sounds inside REAPER (all outputs, buses, chains) | A connected PC |
| 4 | Portable-kit project recall with automation, also after clearing the cache | A connected PC |
| 5 | RME at 512 on the v0.2.3 build | The studio PC |

## Not performed
| # | Test | Why | How | Kind |
|---|---|---|---|---|
| 6 | RME at 64/128 | Release validation (agreed) | Joao sets the RME panel; the same job runs | Release gate |
| 7 | Listening (DSP, SRC, chokes, feel) | Owner judgement | Two-week trial | Owner |
| 8 | T-Z03 second Windows account | Needs approval | Copy a .dudukitz, open it, compare render hashes | Owner approval |
| 10 | Disk full on Windows | `RLIMIT_FSIZE` is POSIX-only (6 core + 2 host fault-injection tests are POSIX-only) | VHD/quota on the runner, or an injection hook | CI work |
| 11 | Battery 4 / RS5K comparison | Not run | 05 §4 matrix | Owner time |
| 12 | Owner routing usability (T-R01, T-R08) | Owner | Timed 32-pad routing | Owner |
| 13 | ★ Two-week sampler trial | After acceptance | – | Owner |
| 14 | R-SRC-HI (pitch-up > ×4) | Release gate | Pre-decimated levels | Development |
| 17 | Reference-safe cache cleanup | Eviction off since v0.2.2; v0.2.3 adds side folders for incomplete extractions. **Theoretical risk: disk use**, not data loss | Owner-run cleanup that keeps folders referenced by open instances, kits, presets and projects. Provenance makes any removal recoverable | Development (post-trial) |
| 18 | Archive moved / renamed | Provenance stores the absolute path. **Theoretical**: a moved archive → layer missing, with the reason | Search folders could be searched for the archive by name + directory hash | Development (if seen in the trial) |
| 19 | Deferred host notifications inside REAPER under real automation + kit loads | Deterministic and concurrency tests pass (V022-06); REAPER's own threading not exercised beyond run 4's automation render | A run 5 job if the trial shows anything | Theoretical |
| 20 | TSan on the host harness locally | 2-core container; runs in CI (`linux-host-tsan`) | – | – |

## Done in v0.2.3
- V022-01…06 regressions, all on the baseline first.
- Final-state routing verification (RS20: 13 conditions, nothing modified).
- Cache invariant (2 shapes).
- Provenance through every carrier, with the cache cleared and PCM digests compared.
- Accurate archive warnings and the badge.
- Notification-ordering tests.
