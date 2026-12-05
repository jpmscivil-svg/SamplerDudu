# Sampler Dudu – Consolidated development programme (v0.1.2 → feature-complete beta)

Authority: Joao's "Accelerated Development Programme" instruction (29 Nov 2026). It combines M2, M3, M3s and M4 into one
autonomous programme ending in a feature-complete **beta candidate (v0.5.0-beta)** and one independent GPT review.
Requirement sources consolidated here (none is superseded silently): 13 spec v1.1 (+ amendments in docs/v011-architecture-
changes.md and v0.1.2 policies in FINDINGS.md), 09 roadmap + acceptance criteria (05 tests still apply where 09 does not
list them), 15 §6 production gates, GPT reviews M0 / M1 / v0.1.1 (findings GPT-M0-01…12, GPT-M1-01…14, GPT-V011-01…08),
Claude findings M1-C-01…12, docs/M1-GATES.md. Not started: Sample Library Dudu (L0/L1/X) – separate programme.

## 1. Requirement classification

**[P] Permanent architectural (13 §1, §3, §4.1, §4.3, §5.1, §5.3–5.5, §6):** one instance = whole kit; no AI/DB/indexing/IPC
in the VST; recall independent of the library; non-destructive; no silent substitution (+ v0.1.2 pending-identity rule);
backward-compatible kits/projects (migration fixtures from every release); frozen plugin/class/parameter IDs, params only
appended; shared kit format with unknown-field and `library{}` preservation; audio thread: no alloc/lock/free/file I/O;
snapshot publication + counted lifetimes; bounded work + graceful degradation; resources scale with what is active;
offline; capacities 128 pads × 32 layers, 256 voices, 1,024 trackers, 8 buses; modular slot chain (pad/bus/master).

**[B] Required for the feature-complete beta** (09 M2–M4 + M3s, 13 V1 items, owner instruction §5):
| WS | Scope | Acceptance (09/05/15 IDs + new) |
|---|---|---|
| A Sampling & layers | 16 layers/pad (V1 limit, UI), modes Stack / Velocity with crossfade ranges / Round robin / Random (3 modes) / **Probability**; per-layer gain, tune, start/end, fades, reverse, velocity range + crossfade width; RR reset note; replace sample keeping pad settings (done M1 for prev/next) | T-E01…E18, T-E15…E17 (05/09), T-E18 pool, new T-L-SEL-1…4 |
| B Presets | .dudukit (reference) • **.dudupad** (pad instrument, optional routing) • **.dudufx** (processing only) • **.dudumap** (MIDI map: GM, SD3, GetGood, custom) • **collected folder** (kit + copied samples, relative) • **monolith** (stored-ZIP .dudukitz, X-06 rules) • copy/paste pads via clipboard JSON • preset index in user folder: favourites, recent, names + tags, search • rolling 10 backups + .bak • internal undo/redo • missing/changed handling (done) • migrations + partial-corruption recovery | T-S01…S14, T-Z01…Z03, T-P01 (fixtures per release), new T-PRE-* |
| C Routing & mixer | 4 buses + master (8 capacity), pad → bus/output, bus → output, names + colours, **Back view** (rear panel, cables per destination), **Matrix**, Front badges, multi-select batch routing, quick actions, checks panel, internal mixer (pad/bus level/pan/mute/solo), main + 16 aux, disabled-output warnings, "DAW routing: unknown – verify in REAPER" (never shown as confirmed), routing manifest DUDU-ROUTING-V1, routing undo | T-R01…R08, B-03, B-04 |
| D REAPER script 1.0 | Plan → Preview ([NEW]/[CHANGES EXISTING]) → Apply, one undo; tracks for used outputs only; names/colours; folder; never delete/overwrite user routing, FX, sends, automation, names, vol/pan, folders; tag matching; copied-track detection; idempotent; multi-instance; verification record | T-RS01…RS06, X-05c hostile project |
| E Processing | slot chain per pad, bus, master; v1 blocks, all zero latency: HP/LP filter (per voice, automatable cutoff), 3-band EQ, compressor, transient shaper, saturation/clip, limiter (bus/master); sleep on silence; disabled slot ≈ pointer check; control-rate gain computers (X-04 rule) | T-E19, B-03/B-04, golden renders, independent DSP verification, P3 |
| F Editing | waveform with cached peaks (loader thread), zoom/scroll, start/end, fades, reverse, gain + normalise (non-destructive), tune, AHDSR, **pitch envelope** [V1-should], layer editing, audition, render pad to a new file (new file only), colours/names | T-S07, B-07, B-08 |
| G UI | Front (pads, editor, MIDI strip) / Back (routing) / Matrix; 16/32/64 layouts (32 default); Listen/Learn (done) ; legibility 840–1680 px; editor-open CPU low; closed = zero work | T-M01…M08, B-07, P8, new T-UI-* (automated) |
| H Parameters | per pad (64): level, pan, tune, mute, solo, **filter cutoff** (new, appended); **8 macros** (new, appended, assignable to any state value) – 13 §6 | T-ID-1, T-P01, T-P02 (count = 1 + 64×6 + 8 = 393 + JUCE bypass) |
| Q QA system | §3 below | gates in §4 |
| R Carried findings | GPT-V011-08 loop variants (REAPER run), T-S08 orphan temp cleanup, CC 120/123 VST3 delivery in REAPER, 13 §4.6 "High quality when rendering" switch (opt-in, off) | listed tests |

**[R-] Required before production release (not beta-blocking):** GPT-V011-07 / R-SRC-HI (pre-decimated levels, 4 < r ≤ 16);
studio-driver tests (Joao's approval, GPT-M1-13); subjective listening (Joao); B-01…B-08 on the PC; ★ sampler gate (2 weeks
on real sessions, 09); M5 migration fixtures 0.1–0.4; docs; installer/removal instructions; second-Windows-account monolith
test T-Z03 (PC).

**[F] Future:** 128-pad layout, reverb/delay sends, latency-producing blocks, disk streaming, loop editor, modulation,
articulation/humanise, version history / kit compare, relocation map and similarity index from the library, int16 storage
option exposure (exists in design only).
**[L] Sample Library Dudu (separate programme):** L0/L1, T-L01…L08, T-A01, library preset browser.
**[X] Experimental:** alignment suggestions (T-G1/G2), Complement/Find Layer, language queries, AI rerank.
**[Rejected] (13 §11):** destructive editing, AI/DB in VST, in-plugin CC learn, IPC requirement, reset-by-CC, JUCE CC
emulation, learn-from-live-input-only, offset/slope declicker, generic reset declicker (GPT v0.1.1 decision).

## 2. Workstreams, order and dependencies

```
F0 foundations (v0.1.2) ──► WS-H params ──► WS-A layers ──► WS-B presets ──────────────► beta
                    │                         │              ▲   (core first, UI later)
                    ├──► WS-Q test host ──────┼──────────────┤
                    │                         └► WS-E processing ► WS-C routing/mixer ► WS-D script
                    └──► WS-F editing (peaks cache first) ─────► WS-G UI integration (Front/Back/Matrix)
```
Kit schema changes are made once, early (v2 schema: buses, slots, macros, crossfades, probability, pitch env), with a v1→v2
migration and fixtures, so later workstreams do not churn the format. Each workstream lands on `beta-dev` as validated
checkpoints (tags `beta-cp-NN` as branches, because tag pushes are refused by the proxy). `v0.1.2-dev` stays as the
validated baseline.

## 3. QA system (owner §7–9)

| Layer | What | Where |
|---|---|---|
| Unit / property | core model, schema, migrations, selection, SRC, DSP blocks (independent reference maths), routing graph | sd_tests (Linux + Windows CI) |
| Host harness | real `sdp::Processor` (state, presets, threads, buses) | SamplerDuduHostTests |
| **Binary test host** | `DuduHost`: loads the **built VST3 binary** through JUCE's VST3 hosting (Linux CI bundle and Windows bundle), drives a simulated DAW (transport, seeks, loops, block-size changes, state save/restore cycles, bypass, offline↔online recreation, multiple instances, editor open/close) | new tool + CI job |
| Golden audio | fixed renders per feature; references never regenerated silently (any regeneration = documented finding) | tests/data/golden* |
| Fuzz | kit JSON, host state, monolith ZIP (T-Z01: 1 h), WAV/AIFF/FLAC headers | CI (time-boxed) + nightly-style long job |
| Mutation | controlled mutation switches compiled only into a `SD_MUTATION` test build (never in product/test-identity builds); each listed mutant must make ≥ 1 named test fail | CI job "mutants" |
| Fault injection | short writes, rename failure, disk full, kill during save, decoder errors, loader exceptions | host tests |
| Concurrency | TSan on engine + host tests; deterministic barrier tests; stress loops | CI |
| RT safety | allocation/lock detector across engine + processBlock, incl. processing blocks | CI |
| Performance | callgrind instruction counts per scenario (deterministic) + wall-clock; regression thresholds documented | CI |
| Soak / stress | millions of MIDI events, thousands of kits/preset changes, instance create/destroy, editor open/close, sample replacement | Level-3 job |
| UI automation | headless editor driving: routing views agree (T-R02 randomised), screenshots per view/size | host tests + Shots |
| pluginval | strictness 10, Windows + Linux ×3 randomised | CI |
| REAPER | consolidated PC sessions only (isolated portable REAPER, test identity) | as few runs as possible |

Evidence classes in every register: [U] unit/model, [H] host harness, [B] binary test host, [CI] CI tool (pluginval,
sanitizer), [R] REAPER on PC, [D] device measurement (needs approval), [L] listening (Joao), [S] static prediction.

## 4. Internal quality gates

* **Level 1 (every commit):** builds, targeted tests, all core + host tests green locally.
* **Level 2 (each checkpoint `beta-cp-NN`):** full CI green on Linux + Windows (tests, ASan/UBSan, TSan, pluginval 10,
  binary host, golden, kernel parity), mutation job for touched areas, no new allocation/lock on the audio thread,
  callgrind budgets, schema fixtures pass.
* **Level 3 (beta candidate):** long fuzz, soak, multi-instance stress, all sample rates (44.1–192 kHz) × block sizes
  (16–2048), large kits (64 pads × 16 layers), consolidated REAPER run (incl. V011-08 loop variants, T-P01 REAPER part,
  T-RS script tests, CC 120/123 delivery), screenshots, review package.
* A failing gate is fixed or recorded as an open finding with impact on dependent work; tests, tolerances and goldens are
  never weakened silently (any change documented in FINDINGS with reason).

## 5. Status log
| Date | Checkpoint | Notes |
|---|---|---|
| 29 Nov 2026 | v0.1.2-dev 33a7325 | V011-01…06 resolved (4 reproduced on v0.1.1), 07 open (release gate), 08 pending PC |
| 29 Nov 2026 | v0.1.2 CI run 46316270527 | All green: core 72/72 (Linux, ASan/UBSan), TSan 4+10, host 20/20 Linux/ASan/Windows, pluginval 10 Linux+Windows, SRC parity scalar/SSE2/AVX. Preserved: `v0.1.2-baseline`, `v0.1.2-ci-results` |
| 29 Nov 2026 | beta-cp-01 ff9b7b3 | Schema v2; buses + chains + master; DSP blocks (analytic tests); voice SVF; pitch env; macros (engine); layer Stack/Probability/crossfade. Defect found by test and fixed: chain output depended on block size (−25…−31 dB diff) — causes (a) slot control-rate clock ran per-slot and paused while asleep, (b) pitch-env voices switched SRC band/copy path mid-voice. Fix: absolute sample-clock control points; exact-rest sleep; per-voice band choice. Now bit-identical at 1/64/333/4096. Core 95/95, host 20/20 |
| 29 Nov 2026 | WS-H 89edd62 | 64 cutoff + 8 macro params (393, append-only; v2 ID list frozen). BETA-H-01 (editKit vs parameter-mirrored fields, pre-existing since v0.1.0) reproduced + fixed |
| 29 Nov 2026 | WS-B core | .dudupad/.dudufx/.dudumap; 12 built-in maps generated from Midi Mapper Dudu's verified tables (tools/gen_midimaps.py); clipboard copy/paste; collected folder; monolith write/validate/open (21 hostile cases T-Z02, fuzz T-Z01 ~16k mutations in 4 s); rolling 10 backups, orphan-temp cleanup (closes T-S08 residual), recovery from .bak/backups; preset index (fav/recent/tags/search); internal undo/redo. BETA-B-01/02 found by tests and fixed. Core 108/108, host 27/27. UI for these: WS-C/G |
| 29 Nov 2026 | WS-Q binary host | `SamplerDuduBinaryHost` hosts the BUILT bundle via JUCE VST3 hosting (no plugin code linked): identity/version/34 outputs/latency 0; 393 hosted params = frozen list (VST3 ParamID = string hash & 0x7fffffff, unique after masking); state round trip + block sizes 512/64/333 bit-identical; host automation −12.0 dB exact; 6 instances on 6 threads bit-identical to solo; editor churn. Exit-time segfault traced to the harness's static JUCE shutdown order (not the plugin; JUCE symbols are hidden in the .so) and fixed. CI: Linux (built bundle) + Windows (packaged bundle). Version → 0.2.0 on beta-dev |
| 29 Nov 2026 | **beta-cp-02 d84f7b8** (CI run 46323501128, all green) | Core 108/108 Linux/Windows/ASan; host 27/27 Linux/ASan/Windows; binary host 7/7 Linux (built bundle) + Windows (packaged bundle); pluginval 10 both. Two CI failures on the way were test-code defects (ASan dangling ref; case-insensitive FS fixture) – fixed, no product change. Results preserved: `beta-cp-02-ci-results` |
| 30 Nov 2026 | WS-C/G views | Editor gets view tabs (Kit / Routing / Mixer / Presets) + Undo/Redo + Copy/Paste pad. Routing (Back): cables pad→bus→output, Matrix toggle, multi-select batch routing (one undo step), buses add/rename/colour/output/mute/solo/remove (remove never silences: pads go to the bus output), "in use" vs host-enabled, disabled-output warning (dashed red, "OFF (silent)"), "DAW routing: unknown". Mixer: pad strips (16/page, parameters), bus strips (kit state), master, meters (computed only while the editor is open), FX-chain editor generated from the DSP parameter tables (add/remove/reorder/on-off, ≤8 slots). Presets: search names/#tags/fav:, kind filter, recent, favourite, tags, load into selected pad, save pad/pad+routing/map/collected/portable, built-in maps by order/name. BETA-G-01/02 found (screenshot OOM; headless test) and fixed. Host 30/30 |
| 30 Nov 2026 | WS-A/F UI | VOICE section (filter type, cutoff = automatable parameter, resonance, pitch env, per-layer crossfade + probability); Stack/Probability layer modes in the menu; ROUTE TO lists outputs and buses; pad tags show the bus. Waveform: wheel zoom (≥ 64 frames, bounded peaks cost), Shift/horizontal scroll, double-click whole sample, fade handles, menu: normalise (gain only), zoom to selection, reset trims/fades, reverse. Headless test checks the source file stays byte-identical. Host 31/31 |
| 30 Nov 2026 | WS-D script 1.0 | reaper/SamplerDudu_RoutingSync.lua: preview/approve/apply, one undo step, idempotent, tag matching, copy detection, multi-instance, never overwrites user settings (reported instead). 12 offline tests (RS00–RS11) on a mock REAPER API using real plugin states; 4 mutants killed. Manifest: real JSON, bus/pad colours, names = UI output numbers. Still to do: REAPER run 3 on the PC (real API) |
| 30 Nov 2026 | R: HQ render switch | 13 §4.6 opt-in "Draft live, High render" (off by default): offline = real time unless switched on; tested bit-exact both ways. Core 109, host 32 |
| 30 Nov 2026 | WS-E proof + WS-Q mutation | Disabled slots never reach the audio thread (bit-identical, 0 slot runs); enabled chains idle = 0 runs; limiter limited to buses/master in the UI. tools/mutate.py + tools/mutants.json (scratch copy, never the branch): first run 8/12 killed — M03 (bus routing load) was a real core-suite gap; M09–M11 host-only coverage. Added kit.v2_fields_round_trip_completely and engine-level meter/HQ tests → 12/12 killed. CI job `mutation`. Core 112 |
| 30 Nov 2026 | WS-Q soak | test_soak: audio thread (random notes, seeks, stop/start, resets, block sizes 1–512, some outputs off) vs editor thread (random kits: buses, chains incl. unknown types, layer modes, filters, pitch env, macros with bad paths). Local 180 s: 10,094 s of audio, 48,360 snapshots, 0 RT allocations/locks, finite, peak 3.9. TSan 20 s clean (3,922 snapshots). CI: 6 s Release + TSan matrix entry `soak` |
| 30 Nov 2026 | WS-Q perf | perf.timing (VM, report only; idle 0.2 % median, 64 voices 8 %, 64 voices + chains 8.3 % median / 25 % p99 of a 64-sample period – not a real-time claim) + callgrind instruction gate: baseline 3,944,497,214 (CI), +5 % fails |
| 30 Nov 2026 | **beta-cp-03 52afe29** (CI run 46329706331, all green) | core 116 (Linux/Windows/ASan), TSan lifetime/v011/soak, mutation 12/12 killed, Lua script tests 12/12, host 32 (Linux/ASan/Windows), binary host 7 (built + packaged bundle), pluginval 10 both. BETA-B-03 found as a CI flake, reproduced with a fixed clock, fixed. Results: `beta-cp-03-ci-results` |
| 30 Nov 2026 | REAPER run 3 (PC, isolated) | Companion script on the real API PASS (apply/undo/redo/idempotent/user changes/copy); v2 state recall PASS; v0.1.0 projects PASS; recall/rand identical to v0.1.1; loops: no missed wraps, flush-FX-on-loop = reset at every wrap; CC 120/123 not delivered by REAPER to VST3 (R3-01). Report docs/results/reaper/run3 |
| 30 Nov 2026 | Studio driver (PC, approved) | RME MADIface USB ASIO, 48 kHz, driver buffer 512: 0 underruns in 15 × 25 s (dense 64 voices, chains, steal bursts, editor open). 64/128 not tested: the RME driver takes its buffer only from its own panel (not touched). Report docs/results/reaper/studio-driver |
| 30 Nov 2026 | Final scope check | Two [B] items were missing: render pad to a new file (WS-F) and the checks panel (WS-C) – implemented and tested (BETA-F-01). BETA-G-03 (mute label) fixed. Mutants 14 (M13/M14 new, both killed locally). Core 120, host 33 |
| 30 Nov 2026 | Level-3 matrix | `matrix.large_kit_every_rate_and_block_size`: 64 pads × 16 layers (all layer modes), 256 voices, 4 buses with compressors, master limiter, 600 hits in 250 ms; 44.1/48/88.2/96/176.4/192 kHz × blocks 16/64/333/2048 (24 combinations): bit-identical across block sizes (ideal fades), finite, peak 0.78, 0 allocations/locks on the audio thread (also with the real tracker budget). Long monolith fuzz T-Z01 (1 h, ASan) run locally |
| 30 Nov 2026 | **beta-candidate 4101f66** (CI run 46391681013, all green) | core 121 (Linux/Windows/ASan), TSan lifetime/v011/soak, mutation 14/14 killed, Lua 12, host 33 (Linux/ASan/Windows), binary host 7 (built + packaged bundle), pluginval 10 both, callgrind ratio 1.0000. T-S11 test extended (replace keeps bus/output/filter/chain/choke); checks panel lists shared auxes (T-R04). Results: `beta-candidate-ci-results`. Review package: Drive "Sampler Dudu v0.2.0-beta – Independent Review" |
| 30 Nov 2026 | GPT beta review → v0.2.1-beta | CONDITIONAL ACCEPTANCE, 15 findings. 13 reproduced on 4101f66 by new regression tests (1 by construction, 1 partly disproved, 1 evidence correction); 2 new Claude findings (CLAUDE-V021-01 cache never reused; CLAUDE-V021-02 disk-full save truncated kits). All fixed; Stop all sounds; problem badge; cache cap. |
| 30 Nov 2026 | **beta-v021-candidate e78b88c** (CI run 46432799646, all green) | core 136 Linux/ASan (133 Windows: 3 POSIX-only fault-injection tests), host 39 (38 Windows), binary host 7, Lua 16, TSan, mutation 21/21, pluginval 10 both, callgrind ratio 1.0001. Results: `beta-v021-candidate-ci-results` |
| 30 Nov 2026 | GPT corrective review → v0.2.2-beta | CONDITIONAL ACCEPTANCE, 7 findings (V021-01…07). All reproduced on e78b88c with GPT's probes or new regressions, except the search-folder revert (fixed by construction). 1 new Claude finding (CLAUDE-V022-01). Script 1.2; no automatic cache eviction + sample provenance; archive damage kept on recall; no-replace collect; state transactions with deferred host notification; verified backups/index. |
| 30 Nov 2026 | **v0.2.2 code 172fce2** (CI run 46473303715, all green) | core 141 Linux/ASan (136 Windows: 5 POSIX-only), host 49 (47 Windows), binary host 7, Lua 20, TSan lifetime/v011/soak/v022 + new TSan host-transaction job, mutation 26/26, pluginval 10 both, callgrind ratio 1.0001. Candidate branch `beta-v022-candidate` (= 172fce2 + review documents). Review package: Drive "Sampler Dudu v0.2.2-beta – Independent Review" |
| 30 Nov 2026 | GPT review → v0.2.3-beta | CONDITIONAL ACCEPTANCE, GPT-V022-01…06. 01–05 reproduced on c5b7347; 06 was a verification gap (tests pass on both). Script 1.3 (final read-only inspection); cache publication never destroys a verified copy; provenance through browse/Save As/collect; accurate archive warnings + badge. REAPER run 4 prepared (tones per output, script on the real API, Stop all, portable recall + automation + cleared cache, RME 512). |
| 30 Nov 2026 | **v0.2.3 code cccc35d** (CI run 46491024005, all green) | core 145 Linux/ASan (139 Windows), host 53 (51 Windows), binary host 7, Lua 23, TSan incl. v023 + host-transaction job, mutation 27/27, pluginval 10 both, callgrind 1.0001. Candidate `beta-v023-candidate` (= cccc35d + review documents). Review package: Drive "Sampler Dudu v0.2.3-beta – Independent Review". Run 4 prepared, not run (needs a connected PC) |
| 30 Nov 2026 | **REAPER run 4 (laptop, isolated)** | 63/63 run-4 checks: tones on all 17 outputs, script on the real API (9 user changes + folder parent), Stop all on every output/bus/chain, portable recall with automation incl. cleared cache (null −240 dB); regressions m1_recall/b_state/loops clean. Live Focusrite ASIO 512/48k: 0 underruns in 5 scenarios. Found + fixed on the real API: RUN4-01 (send-count call), RUN4-02 (signed pin masks) → script 1.3.2. RME pass outstanding |
| 30 Nov 2026 | GPT review of v0.2.3 → **ACCEPTED: two-week owner trial** | V022-01…05 accepted in tested scope; V022-06 gap closed. New register items GPT-V023-01…04 (not blockers) and 05 (packaging, resolved by `docs/TRIAL.md`). No corrective round. Trial build pinned: production v0.2.3 from 3f72b76 (CI run 46512490892) + routing script 1.3.2; branches `trial-v0.2.3`, `trial-v0.2.3-binaries`. RME 512 pass = early-trial activity. Trial register `docs/trial/ISSUES.md` |
| 5 Dec 2026 | **v0.2.4 (owner-approved during the trial)** | Owner trial findings T-02…T-08 plus a right-click pad menu: velocity-set grouping, Shift+drop velocity split, pad drag copy/merge, multi-select, drop hints, Listen follow off and remembered, 8.3 names. Adversarial self-review (fresh agent): 5 confirmed defects + test gaps, all fixed with regressions (R24-1…7, `docs/review-v024/10`). Core 153/153, host 68/68, mutants M28–M31 killed. Branch `v024-dev` (`beta-v024-dev` holds the pre-review commit and is protected). Overrides GPT's no-new-features trial rule; v0.2.3 remains the pinned rollback |
