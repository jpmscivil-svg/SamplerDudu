# 02 – Remaining-test register (v0.2.2-beta)

Release gates unchanged. "Done in v0.2.2" items are removed from the v0.2.1 register and listed at the end.

## Tests NOT performed (why, and how they could be)

| # | Test | Why not done | How | Needs |
|---|---|---|---|---|
| 1 | Studio driver at 64 and 128 samples (RME MADIface ASIO) | RME buffer is set only in its own panel (not touched); GPT: release validation | Joao sets 128 then 64; re-run the `m1_driver` job on the final build | Joao, PC |
| 2 | Studio driver on the v0.2.2 build (512) | 512 run used beta-cp-03 | Same job after approval | PC (isolated REAPER) |
| 3 | T-RS02: per-pad test tone through every created output track | Needs a render through REAPER routing | Script 1.2 creates tracks; render each output stem; check tone per pad | PC (isolated REAPER) |
| 4 | Script 1.2 on the real REAPER API | Offline mock only; REAPER does not normally refuse these calls, so refusals can only be injected in the mock | Isolated REAPER session: apply / rerun / muted send / MIDI send / duplicate / folder-parent cases; record fields; messages | PC (isolated REAPER) |
| 5 | Listening (DSP blocks, SRC, chokes, kit feel) | Needs Joao | Real-kit session; A/B High/Draft | Joao |
| 6 | T-Z03 second Windows account | Account creation needs approval | Copy a .dudukitz, open in the isolated REAPER, compare render hash | Joao's approval |
| 8 | Render race on the old primitive | Window of microseconds; fixed by an atomic primitive | – | – |
| 10 | Disk full on Windows | `RLIMIT_FSIZE` is POSIX-only (4 core + 2 host tests are POSIX-only) | Small VHD/quota on the Windows runner, or a fault-injection hook | CI work |
| 11 | B-01…B-08 vs Battery 4 / RS5K | Benchmark campaign not run | 05 §4 matrix | Joao's time |
| 12 | Owner routing usability (T-R01, T-R08) | Owner judgement | Joao routes a 32-pad kit, timed | Joao |
| 13 | ★ sampler gate (2 weeks of real sessions) | After this revision is accepted | Joao uses it instead of Battery/RS5K Manager | Joao |
| 14 | R-SRC-HI (pitch-up > ×4) | Release gate (unchanged) | Pre-decimated levels + sweep | Development |
| 16 | "Stop all sounds" inside REAPER | Host-harness only (now incl. chains, trackers, max voices, aux) | Next REAPER run, via the header button | PC (isolated REAPER) |
| 17 | **New**: reference-safe monolith cache cleanup | Automatic eviction disabled (V021-03); the cache now grows | An owner-run cleanup that keeps folders referenced by open instances and saved kits/presets/projects (or simply relies on provenance: anything removed is re-extracted on demand), with its own regression | Development (post-trial) |
| 18 | **New**: cache restore from an archive on another drive / moved archive | Provenance stores the absolute archive path; a moved archive → missing with the reason | Search folders could also be searched for the archive by name + directory hash | Development (if needed in the trial) |
| 19 | **New**: host notification deferral inside REAPER | Re-entrancy proven with a simulated host lock; REAPER's own threading not exercised | Next REAPER run: automate parameters while loading kits and saving the project | PC (isolated REAPER) |
| 20 | **New**: TSan on the plugin host harness locally | Container has 2 cores; the TSan plugin build runs in CI only (new job `linux-host-tsan`) | – | CI |

## Done in v0.2.2 (formerly open)
- #9 Two instances saving the same .dudukit at the same time: `v022.v021_06_concurrent_kit_saves_*` (60 rounds,
  passes on both builds).
- #15 Monolith cache cap under real use: superseded – automatic eviction removed (V021-03).
- Failure injection on every modifying REAPER call: RS16 (13 calls × 4 = 52 runs).
- Concurrent collection; cache-eviction persistence; Stop all extended; continuous-automation workload.
