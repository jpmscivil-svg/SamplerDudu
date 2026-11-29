# Sampler Dudu v0.1.0 (M1) – acceptance criteria, reconciliation and status

Status values: **Passed**, **Failed**, **Partially tested**, **Not tested**, **Not yet applicable**.
Evidence: `[U]` core unit test (`tests/`), `[H]` host harness (`plugin/src/HostTests.cpp`), `[R]` REAPER run 1 on Joao's PC
(29 Nov 2026 19:25–19:29, isolated portable REAPER, WaveOut 512 at 48 kHz, test identity; `docs/results/reaper/run1/`),
`[CI]` GitHub Actions run 46297284116, `[C]` cloud VM numbers (indicative only).

## 1. Reconciliation of document 15 §6 with roadmap 09 (GPT-M0-12)
Rule: each test sits in the earliest milestone where its functionality exists; M1 scope is not widened; no test is dropped.

| Source | Test | Milestone | Reason |
|---|---|---|---|
| 09 | T-S01…S08, T-E01…E14, T-P01, T-M01…M08, B-01, B-02, B-05, B-07, pluginval 10 | M1 | Unchanged |
| 15 §6.2 | T-FADE-1…8, T-DISC-1…7, T-ID-1, T-RT-1, T-PV-1 | M1 | Voices, trackers, transport handling, parameters exist in M1 |
| 15 §6.2 | T-RAND-1 | M1 (engine) | 15 placed it in M1; the selection engine must exist from the start because DUDU-SEL-1 is part of saved behaviour. 09 lists random/RR under M2 (T-E15…E17) |
| 15 §6.2 | T-PERF-1 "with FX" | M1 without FX; **FX part moves to M3** (09 B-04) | Pad FX are M3 |
| 09 | T-E15…E18 (random, RR, fade pool) | M2 as written; **already covered by M1 tests** (`selection.*`, `fade.*`) – rerun in M2 | No drop |
| 09 | T-S09…S14, T-Z, T-D | M2 | Presets, monolith, backups |
| 09 | T-R01…R08, T-RS01…06, T-E19, B-03, B-04 | M3 / M3s | Routing UI, FX, script |
| 09 | T-L, T-A | Library | – |

**Scope note (for GPT to judge).** Beyond 09's M1 list, M1 contains: the layer engine with velocity/stack, round robin
and the three random modes (needed for T-RAND-1, see above), up to 16 layers per pad in the UI, per-layer gain/tune/
velocity range, fades and reverse (09 puts fades/reverse in M4; they are cheap in the voice and were in Joao's M1 list as
"non-destructive sample editing"). Not in M1: crossfades, probability, presets other than kits, FX, buses, routing UI.

## 2. Roadmap 09 M1 criteria
| ID | Criterion | Status | Evidence / gap |
|---|---|---|---|
| T-S01 | Save → reopen: identical state, routing, automation; render bit-identical | **Passed** | [R] `m1_recall`: render before save = render after reopen, bit-identical (24-bit), although a different kit was set to autoload; [R] `m1_tid` automation; [H] `state_recall…` |
| T-S02 | Library deleted: projects render identically | Not yet applicable | No library yet (the plugin never needs one) |
| T-S03 | Moved samples: one dialog per project; "point to folder" fixes all instances | **Partially tested** | Per instance: search folders + relative paths [H] `state_recall…`, `kit_file_save_load_with_relative_paths`. Not done: one dialog for all instances of a project; renamed files are not found (M1-C-05) |
| T-S04 | Same path, different audio: flagged, nothing substituted | **Passed** | [U] `changed_audio_with_same_size_and_mtime…`; [H] `state_recall…` |
| T-S05 | Tag-only change = same audio, no prompt | **Passed** | [U] `metadata_only_change_keeps_identity` |
| T-S06 | Partially corrupted kit: valid pads load; report per pad/layer; saving over asks and keeps `.bak` | **Partially tested** | Per-pad report and `.bak` pass [U]. Save over the current kit file does **not** ask (it keeps `.bak`); a newer-schema kit refuses Save |
| T-S07 | Source hashes unchanged after every edit/render | **Passed** | [H] `s07_sources_never_modified…` (hash + mtime) |
| T-S08 | Kill during save: previous file intact | **Partially tested** | Temp file + atomic replace + `.bak` by design [U] `file_save_is_atomic_with_backup`; no fault injection (killing the process mid-write) |
| T-E01 | Sample-accurate trigger, block sizes 1…1024 | **Passed** | [U] 67 block sizes |
| T-E02 | Gate release at its offset; one-shot ignores note-off | **Passed** | [U] `one_shot…`, `gate_mode…` |
| T-E03 | Stealing: no step larger than the fade allows | **Passed** | [U] `e03…` threshold 0.5/240 (5 ms) and 0.5/24 (0.5 ms) per sample |
| T-E04 | Global and per-pad limits under a 64-voice burst | **Passed** | [U] `e04…` |
| T-E05 | Choke within fade time, no click | **Passed** | [U] exact 5 ms ramp (max error 4e−7) |
| T-E06 | Choke-group voice limit and steal modes | **Partially tested** | Choke = the group's other pads fade; per-pad and global limits tested. A separate per-choke-group voice limit is **not implemented** |
| T-E07 | Round-robin order and reset | **Passed** (reset note, start, seek, loop) | [U] `round_robin_resets…`. Reset by CC: not supported by design (D-M0-03: no CC reaches the plugin) |
| T-E08 | No-repeat never repeats; renders repeat | **Passed** | [U]; [R] renders identical |
| T-E09 | Aliasing ±12 st, High: below −90 dBFS | **Passed** | [U] worst −92.0 dBc = −98 dBFS for the −6 dBFS tone (−92 dBFS at full scale) |
| T-E10 | Pitch ±1 cent, 44.1–192 kHz, other-rate samples | **Passed** | [U] worst 0.00004 cent |
| T-E11 | Latency 0; bypass releases voices | **Passed** | [H] latency 0; [U]/[H] `processBlockBypassed` clears voices with silent output (no audible cut) |
| T-E12 | No allocation/lock on the audio thread across load, swap, choke, steal, preset change, state set while playing | **Passed** (Linux); allocations-only on Windows | [U] engine; [H] whole `processBlock` with kit edits and `setState` between callbacks: 0/0 |
| T-E13 | Sample swap while playing: no dropout at 32 samples; voice finishes on old sample | **Partially tested** | Old-sample continuity [U] `old_buffers_live…`; 32-sample real time impossible on WaveOut (N-2) |
| T-E14 | Offline render = real-time render | **Passed** | [H] `e11_e14…` bit-identical |
| T-P01 | Projects from each earlier version | Not yet applicable | First version. Frozen-ID guard [H] and REAPER binding [R] in place for v0.2 |
| T-M01 | Listen on: note selects its pad; off: never | **Partially tested** | On: [H] `ui.listen_and_learn_headless`. Off branch not tested; "within one UI frame" not timed (30 Hz timer) |
| T-M02 | Pinning while dragging/typing and 1 s after | **Passed** | [H] |
| T-M03 | Simultaneous notes all highlighted; selection rule | **Partially tested** | Flash per pad exists; not tested headlessly |
| T-M04 | Shared note: all trigger, lowest selected, ×N | **Passed** | [H]; [U] `midi_channel_filter_and_shared_notes` |
| T-M05 | Unmapped note shown with "assign to selected pad" | **Passed** | [H] |
| T-M06 | Learn: next note; Esc/timeout cancels; Move/Share; sequence advances | **Partially tested** | Assign, Move, advance [H]. Timeout (10 s) implemented, not tested. **Esc not implemented** (editor does not take keyboard focus in hosts) |
| T-M07 | Strip shows number, name, channel, velocity | **Passed** | [H] |
| T-M08 | Editor closed: no FIFO traffic, no UI CPU | **Passed** (FIFO) | [H]; UI CPU not measured |
| B-01 | Idle CPU, 64-pad kit loaded | **Passed** | [R] 6.9 µs mean per 512-sample callback (0.06 %) |
| B-02 | Per-voice CPU vs RS5K | **Partially tested** | [R] same MIDI, same samples, 20 s: Sampler Dudu renders in 1.26 s, 32 RS5K instances (default settings) in 22.4 s. Render-time comparison, not per-voice; RS5K mode not tuned (M0 X-04c showed large RS5K mode differences) |
| B-05 | RAM per instance beyond sample data; int16 option | **Partially tested** | [U] engine 249 KB + snapshot 21 KB per instance; SRC tables 1.4 MB per process; samples float32 + padding. int16 storage not implemented |
| B-07 | Editor open vs closed | **Partially tested** | [R] audio thread 424 µs (open) vs 429 µs (closed) mean per 512 block with 64 voices; UI-thread CPU not measured |
| pluginval | Strictness 10 | **Passed** | [CI] Windows; Linux ×3 randomised |

## 3. Document 15 §6.2 gates
| Gate | Pass condition | Status | Evidence |
|---|---|---|---|
| T-FADE-1…3 | 32/64/128 simultaneous steals, 48 and 96 kHz, 64-sample block: no miss; p99.9 ≤ 25 %; 32/64 = ideal | **Passed in v0.1.1 (processing-cost diagnostic; not device evidence – GPT-M1-13)** | Model [U]: 32/64 = ideal bit-exact at 44.1/48/96 kHz × 32/64/128/512; 128 shortened, 0 hard cuts. [R] REAPER run 2 (v0.1.1, AVX kernel), 64-pad burst kit, 64-sample pieces: **96 kHz p99.9 18.75 %** (v0.1.0: 31.25 %), p99 12.5 %, max 163 µs (24.5 %); 48 kHz p99.9 9.4 %; 44.1 kHz 6.3 %; 0 misses, 0 shortened/overflow/hard cuts. Run-1 v0.1.0 figures kept in docs/results/reaper/run1 |
| T-FADE-4 | Bursts within the fade time for 10 s: no miss, shortened counter | **Passed (model)**, partial in REAPER | [U] 239,936 steals, 239,896 shortened, 0 overflow, 0 hard cuts; [R] bursts every 50 ms (not within 5 ms): 0 misses, 0 shortened |
| T-FADE-5 | Tracker exhaustion: no hard cut while overflow has room | **Passed (model)** | [U] reduced capacities 16/32: 16 trackers, 32 overflow, 16 counted hard cuts; full capacities: 0 hard cuts |
| T-FADE-6 | Automation during fades = ideal (≤ −100 dB) | **Passed (model)** | [U] bit-identical (−600 dB) |
| T-FADE-7 | 4 instances: no miss at 128; 64 reported | **Passed** | [R] 128: each instance p99.9 ≤ 15.6 %, max ≤ 390 µs (15 %); 64: p99.9 ≤ 15.6 %, max ≤ 478 µs (36 %), 0 misses. REAPER may run tracks on different threads; the sum of four p99s (≤ 50 % at 64) is the conservative single-thread bound |
| T-FADE-8 | 44.1/48/96 kHz × 32/64/128/512 | **Partially tested** | Full matrix in the model [U]; REAPER: 44.1/48/96 at 64, 48 at 128; real-time blocks below 512 impossible on WaveOut |
| T-DISC-1…7 | Behaviour exactly per 13 §4.8; zero fades during ordinary playback | **Partially passed – spec discrepancy found** | Model [U] all rows pass. [R]: ordinary playback 0 fades (all 34 trackers were hi-hat chokes); stops 3/3; bypass while stopped → exactly 1 stale fade, no false positives; offline render start/end clears. **REAPER flushes the plugin (VST3 `setProcessing(false)` → `reset()`) on every seek, transport start and un-bypass**, so those voices are cleared, not faded (seek counter 0, 16 lifecycle clears). **Loop wraps: 1 of 2 detected** (M1-C-10). 64-sample real-time callbacks not testable (N-2) |
| T-RAND-1 | Reproducible: live/seek/loop/render, 44.1–96 kHz | **Partially passed** | [R] renders at 48 (twice), 44.1 and 96 kHz: 96/96 identical choices; [U] seek, loop, block size, cross-rate 96/96. Live playback and loop passes in REAPER were not captured |
| T-PERF-1 | 64 voices + 32 pads with FX, Sinc8, 64 samples: p99 ≤ 25 %, no miss | **Passed without FX** (FX: M3) | [R] High (anti-aliased kernel, not Sinc8): mean 55 µs, p99 ≤ 9.4 %, p99.9 ≤ 12.5 %, max 263 µs (19.8 %), 0 misses. Draft: mean 24 µs. Real-time at 512: 0 misses |
| T-ID-1 | X-02 with the real parameter set | **Passed** | [R] envelopes bound as `PARMENV 21:1947286842` / `33:1090158784`, names and value (Pad 3 Pan 0.250) intact after reopen |
| T-RT-1 | Sanitizers clean; no allocation/lock on the audio thread | **Passed** | [CI] ASan/UBSan (core + host harness), TSan (lifetime incl. two non-audio publishers) |
| T-PV-1 | pluginval 10 | **Passed** | [CI] |
| N-1 / X-14 | Portable exe with production toolchain | **Passed** | [R] marker → `data\` beside the exe, settings written, no installer |

## 4. GPT M1 engineering requirements
| Requirement | Status |
|---|---|
| Unit tests, golden renders, migration fixtures, fingerprint golden vectors | Passed: 60 core + 10 host cases; golden renders bit-identical **across Windows MSVC and Linux GCC**; v0 fixture; 12 vectors = Python |
| RT allocation and lock detection | Passed (locks counted on Linux only) |
| ASan/UBSan/TSan | Passed |
| pluginval strictness 10 | Passed |
| Thread-safe instrumentation, whole-run callback stats | Passed (load and gap histograms; per-piece timing in the test identity) |
| Reproducible builds | **Partially tested**: pinned toolchain verified in CI (JUCE commit check, VS/CMake versions logged); bit-identical rebuild of the binary not checked |
| SRC quality incl. anti-aliasing during pitch changes | Passed; spec amended (`docs/SRC.md`) |
| Buffers/snapshots/trackers valid through sample replacement, preset changes, instance destruction, host lifecycle | Passed [U]/[H] under ASan/TSan |
| Findings traceable | `docs/FINDINGS.md` |
| Plugin deadline misses ≠ dropouts (GPT-M0-11) | Kept separate; no dropout claim is made anywhere; studio-driver test pending Joao's approval |

## 5. What is untested, what could fail, next investigations
- **Host flush semantics (M1-C-11):** REAPER resets the plugin on seek/start/un-bypass; voices still ringing then stop abruptly instead of fading over 5 ms. Inaudible when the host output also jumps (seek), possibly audible at a transport start while tails ring after a stop. Next: decide whether `reset()` should fade (trackers) instead of clearing; test REAPER with "flush FX on stop/loop" preferences on and off.
- **Loop wrap detection (M1-C-10):** one of two wraps went undetected (no fade, no reset; only round-robin/no-repeat history may not reset there). Next: log per-block transport around loop points in the test identity.
- **96 kHz at 64 samples:** p99.9 above the 25 % gate under steal bursts. Options: cheaper tracker rendering, lower tracker budget at high rates, or SIMD across voices.
- Not tested at all: real low-latency drivers (ASIO/your studio interface), live playing in REAPER with Learn clicks by a person, the UI by eye on your monitor, large real libraries, a second Windows account, multi-hour sessions.
- Could fail in real use: kits with >4× read ratios (aliasing), 64-bit float files (rejected), FLAC without MD5 (unverified), renamed samples (not found).
