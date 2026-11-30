# 01 – Acceptance criteria traceability: M2, M3, M3s, M4 (roadmap 09, plus the 05 tests that still apply)

**Status values:**
- **Passed:** an automated test that can fail, or a recorded REAPER/device run.
- **Partially tested:** the named part is missing.
- **Not tested:** with the reason.
- **Owner:** needs Joao.
- **Not yet applicable.**

**Evidence classes:**
- [U] unit/core;
- [H] host harness (real processor; headless UI);
- [B] binary host on the built VST3;
- [CI] tool (pluginval, sanitizers, mutation);
- [R] REAPER on the PC;
- [D] device (studio driver);
- [L] local run (committed result file).

M1 criteria (T-S01…S08, T-E01…E14, T-P01, T-M01…M08) keep their v0.1.1 classification (Drive "Sampler Dudu v0.1.1 –
Independent Review", 03); their tests still run in CI. Changes since then are listed in section 6.

## 1. M2 – layers and presets

| ID | Criterion (short) | Status | Evidence |
|---|---|---|---|
| T-E15 | Reproducible random identical on render, playback, after seek | Passed | [U] `selection.reproducible_random_same_live_after_seek_loop_and_blocksize`, `…across_sample_rates_on_ms_grid`; [R] `m1_rand` (runs 2 and 3 identical) |
| T-E16 | Free random: no consecutive repeats; renders differ | Passed | [U] `selection.no_repeat_never_repeats_and_free_varies`, `v011.m1_14_*` |
| T-E17 | Round robin resets at start, seek, loop jump, reset note | Passed (CC part n/a) | [U] `selection.round_robin_resets_on_start_seek_loop_and_reset_note`. "Reset by CC" is rejected (13 §11) |
| T-E18 | Fade pool: 64 pads together → zero forced cuts | Passed | [U] `fade.simultaneous_steals_match_ideal_up_to_64`, `fade.exhaustion_*` |
| T-L-SEL-1…4 (new) | Stack, velocity crossfade, probability weights, reproducible probability | Passed | [U] `layers.t_l_sel_1…4` |
| T-S09 | Pad preset round trip in another instance | Passed (library part n/a) | [U] `presets.pad_preset_round_trip_*`, `presets.applying_a_pad_preset_*`; [H] `host.beta_b_pad_copy_paste_between_instances_and_pad_presets` |
| T-S10 | Processing-only preset leaves samples, note, routing | Passed | [U] `presets.fx_preset_changes_processing_only`; [H] `host.beta_b_fx_presets_and_builtin_midi_maps` |
| T-S11 | Replace sample keeps processing and routing | Passed | [H] `host.browse_previous_next_random_sample_in_folder` (extended for the beta: bus, output, filter, chain and choke survive both prev/next/random and replacing by drop); pad presets keep routing unless asked [U] (mutant M12 killed) |
| T-S12 | Copy/paste pad between two instances via the clipboard | Passed | [H] `host.beta_b_pad_copy_paste_between_instances_and_pad_presets`; [U] `presets.clipboard_rejects_foreign_or_damaged_text` |
| T-S13 | Favourites/recent/tags survive a restart; search by name and tag | Passed | [U] `presets.preset_index_favourites_recent_tags_search` (index reopened from file); [H] `ui.beta_preset_view_*` |
| T-S14 | Rolling 10 backups; restore works | Passed | [U] `presets.rolling_backups_keep_ten_*`, `presets.backups_keep_save_order_within_the_same_millisecond` (BETA-B-03), `presets.damaged_kit_recovers_from_backups_*`; [H] `host.beta_b_undo_redo_and_backup_recovery` |
| T-Z01 | Rejects every X-06 hostile case; fuzz 1 h without crash | Passed | [U] `presets.z02_hostile_monoliths_*` (21 cases); fuzz: CI 4 s and **1 h under ASan locally** (`24-local-QA`) |
| T-Z02 | Streaming cap holds against false header sizes | Passed | [U] z02 cases with sizes that lie in the headers; extraction is byte-capped and CRC-checked (`Presets.cpp` openMonolith) |
| T-Z03 | Monolith on a second Windows account, no original paths, render identical | **Partially tested** | [H] `host.beta_b_collect_and_monolith_play_without_the_originals_and_recall`: originals removed, cache cleared, recall plays. A real second account needs Joao's approval (not done) |
| T-D01…D04 | (listed in 09 M2) | **Not traced** | Not defined in 05, 09 or 13 – documentation gap, reported to the reviewer |
| Internal undo | Undo/redo of kit edits | Passed | [H] `host.beta_b_undo_redo_and_backup_recovery`; routing batch = one step: `ui.beta_routing_view_*` |
| 05 S-05 / E-07 / E-08 / P-02 | Collect + monolith; RR; random renders; migration fixtures | Passed / partly | S-05 as T-Z03. P-02: v0.1.0 fixtures [H] `host.v012_t_p01_*` and v1 → v2 [H] `host.beta_h_v1_states_load_*`; fixtures for 0.1–0.4 are M5 |

## 2. M3 – routing and processing

| ID | Criterion (short) | Status | Evidence |
|---|---|---|---|
| T-R01 | 1 pad and 8 selected pads to a bus in ≤ 2 actions each | **Owner** (mechanics passed) | [H] `ui.beta_routing_view_*`: a batch of selected pads routes in one action and undoes in one step. The usability check is Joao's |
| T-R02 | Badge, cable and matrix dot always agree (randomised) | **Partially tested** | All three are drawn from the same kit routing fields. A randomised comparison of the three drawn results is not automated. Screenshots of cables and matrix for the same kit are in 30 |
| T-R03 | Bus rename shows in all views and in the manifest | Passed (views by construction) | [U] `kit.host_state_roundtrip_and_manifest`; manifest names come from the bus (`Kit.cpp:411`); [R] run 3 track names |
| T-R04 | Checks panel flags no-destination pads, empty buses, shared auxes | Passed | [H] `ui.beta_checks_panel_and_render_pad_to_new_file`: output off, unused/muted/empty bus, shared aux, pad without note, SRC>4, missing/changed |
| T-R05 | One cable per destination; label count = number of pads | Passed (rendering) | Bus boxes show "n pads"; [H] routing test checks the kit side; screenshot 30 |
| T-R06 | Quick routing actions give the documented results | Passed | [H] `ui.beta_routing_view_*`: batch to bus/output, bus to output, remove bus (pads go to the bus output, never silenced), 8-bus limit |
| T-R07 | Routing undo/redo | Passed | [H] same test (batch undone and redone as one step) |
| T-R08 | Joao finds where pad X goes in < 5 s | **Owner** | – |
| T-E19 | Empty/disabled slot < 1 % idle cost; latency 0 with all blocks | Passed | [U] `mix.disabled_or_unknown_slots_cost_nothing_t_e19`, `mix.e_disabled_or_idle_processing_does_no_work` (0 slot runs); [B] latency 0; [H] `host.e11_e14_*` |
| 05 E-15 | Chains asleep when silent; tails not cut | Passed | [U] `dsp.blocks_sleep_on_silence_and_wake` (exact-rest sleep, bit-exact wake) |
| B-03 | CPU scales with active pads, not loaded pads | Passed (model) / device partial | [U] idle 0.2 % of a 64-sample period with chains loaded (perf report, VM); [D] studio driver 0 underruns at 512. Battery/RS5K comparison not run |
| B-04 | p99 callback, K16 with full pad FX, 64 voices | Partially tested | [L] perf timing: 64 voices + chains 8.3 % median / 25 % p99 of a 64-sample period on the CI VM (**not a real-time claim**); [D] 0 underruns at 512 only |
| Golden renders | Fixed renders per feature | Passed | [U] `golden.*` (scenario renders vs references) and block-size/rate bit-identity: `mix.block_size_invariance_*`, Level-3 `matrix.*` |
| DSP correctness | Independent verification | Passed | [U] `dsp.*` against analytic references (RBJ response, compressor static curve, limiter ceiling, SVF cutoff) |

## 3. M3s – REAPER script 1.0

| ID | Criterion | Status | Evidence |
|---|---|---|---|
| T-RS01 | Tracks only for used outputs | Passed | [U] Lua RS01, RS10; [R] run 3 b_script (3 tracks for 3 used outputs) |
| T-RS02 | Correct audio on every aux (test tone per pad) | **Partially tested** | [R] run 3: sends verified by channel (src 2/4/6 → dst 0). No per-pad tone check through the created tracks |
| T-RS03 | Rerun adds/relabels, never deletes; user FX, automation, volume untouched | Passed | [U] Lua RS02, RS03, RS05, RS08 (and RS04 copies, RS06 instances, RS07 hostile input, RS09 declined moves); [R] run 3: idempotent rerun, user changes kept and reported |
| T-RS04 | One undo step reverses a run | Passed | [R] run 3: Undo → 1 track, Redo → 4 |
| T-RS05 | No feedback-loop warning with the folder layout | Passed (by design) / not observed | Sends go to the new tracks inside the instrument's folder; no warning seen in run 3. No dedicated check |
| T-RS06 | Plugin works identically without the script | Passed | Every non-script test runs without it |
| GPT-M0-02 / M0-09 | Preserve user routing; script exit ≠ routing verified | Passed | The verification record keeps ok / mismatch / missing / unused counts separately and is time-stamped, never "confirmed" (`SamplerDudu_RoutingSync.lua:180`) |

## 4. M4 – editor completion

| ID | Criterion | Status | Evidence |
|---|---|---|---|
| Waveform (cached peaks), fades, reverse, gain-normalise | Passed | [H] `ui.beta_waveform_zoom_normalise_and_non_destructive_edits` (source byte-identical) |
| Render pad to a new file | Passed | [U] `render.*` (render = live playback of the pad < −120 dB; never overwrites; gate/one-shot length; refusals); [H] `ui.beta_checks_panel_and_render_pad_to_new_file`; mutants M13/M14 |
| Pitch envelope | Passed | [U] `mix.pitch_envelope_starts_high_and_settles`; block-size invariance with pitch env (BETA-E-01) |
| T-S07 (renders) | Sources unchanged after edits and renders | Passed | [H] `host.s07_*`, waveform test, render test (source SHA-256 unchanged) |
| B-07 | Editor open vs closed | Passed | [R] run 2 (GPT-M1-11); meters only while the editor is open [U] `mix.meters_only_while_listening_*`; [D] studio 0 underruns with editor open |
| B-08 | Kit load/save and project load times | **Not measured as a benchmark** | Loads are asynchronous; no timing campaign |

## 5. Programme-level gates (PROGRAMME §4)

| Gate | Status |
|---|---|
| Level 1/2: CI green, sanitizers, pluginval 10, binary host, mutation, perf gate | Passed on the review commit (20) |
| Level 3: long fuzz | Passed: 1 h ASan (24) |
| Level 3: soak | Passed: 180 s local + CI 6 s Release + TSan |
| Level 3: multi-instance stress | Passed: [B] 6 instances on 6 threads; [R] run 2 4 instances |
| Level 3: all rates × block sizes, large kits | Passed: `matrix.large_kit_every_rate_and_block_size` (64 × 16, 44.1–192 kHz × 16–2048) |
| Level 3: consolidated REAPER run | Passed: run 3 + studio driver |
| Level 3: screenshots | Passed: 30 |
| Device latency 64/128 | Not tested (RME buffer) |

## 6. Changes to earlier classifications
- **T-S08** (kill during save): partly tested → **passed**. Covered by the v0.1.2 child-process kill loop
  (`host.v012_interrupted_kit_save_never_damages_the_kit`) and orphan-temp cleanup.
- **V011-08** (loop variants): pending → **resolved** in REAPER run 3.
- **GPT-M0-11 / GPT-M1-13** (device evidence): pending approval → **partly closed**. 0 underruns at 512 on the studio
  driver; 64/128 open.
