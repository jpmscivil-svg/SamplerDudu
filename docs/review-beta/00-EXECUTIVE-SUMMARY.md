# Sampler Dudu v0.2.0-beta – Executive summary

30 Nov 2026 · Developer: Claude (Anthropic) · Owner: Joao · Reviewer: GPT (independent)

## The result in one paragraph
- Sampler Dudu has reached a **feature-complete beta candidate** under the Accelerated Development Programme
  (v0.1.2 → M2, M3, M3s, M4 combined). It is a VST3 drum sampler in which one instance holds the whole kit.
- **Contents.** 16 layers per pad in 5 layer modes, and buses plus a master with modular zero-latency processing chains.
  It also has:
  - presets in every planned format, including a collected folder and a portable monolith;
  - a Back (routing) view, a Matrix, a Mixer and a checks panel;
  - an editor with waveform, fades, normalise, render-to-new-file and a pitch envelope;
  - 64 automatable cutoffs and 8 macros, appended without breaking v0.1.x projects;
  - a REAPER companion script that builds the multi-output tracks without touching user work.
- **Testing.** The code passes the full CI suite on Linux and Windows. The REAPER sessions were run on Joao's PC, and the
  plugin ran **without a single dropout at 512 samples on the RME MADIface studio driver**.
- **Not proven yet:** low-latency operation (64/128 samples), listening quality, and two weeks of real use.
  These are release gates, not beta gates.

## Recommendation
- **Ready for the independent GPT review as a beta candidate.** It is not ready for release.
- Release still needs the gates in section 5, the decisions in section 6, and Joao's ★ sampler gate (two weeks on real
  sessions instead of Battery / RS5K Manager).

## 1. What was delivered (scope against PROGRAMME §1 [B])

| Workstream | Delivered | Main evidence |
|---|---|---|
| A Sampling & layers | 16 layers per pad (v1 UI limit; capacity 32). Modes Velocity (with crossfade widths), Round robin (+ reset note), Random (3 modes), Stack, Probability. Per-layer gain, tune, start/end, fades, reverse, velocity range | `layers.t_l_sel_1…4`, `selection.*` (M1), Level-3 matrix |
| B Presets | .dudukit, .dudupad, .dudufx, .dudumap (12 built-in maps from Midi Mapper Dudu), collected folder, monolith .dudukitz (X-06 rules), clipboard copy/paste between instances, preset index (favourites, recent, tags, search), 10 rolling backups + .bak + recovery, internal undo/redo | `presets.*` (14), `host.beta_b_*` (4), T-Z02 (21 hostile archives), T-Z01 fuzz (CI 4 s; 1 h under ASan locally) |
| C Routing & mixer | 4 buses + master (capacity 8), pad → bus/output, Back view (cables), Matrix, batch routing, bus actions, internal mixer, disabled-output warnings, "DAW routing: unknown", **checks panel**, manifest DUDU-ROUTING-V1, routing undo | `ui.beta_routing_view_*`, `ui.beta_checks_panel_*`, `mix.*` |
| D REAPER script 1.0 | Plan → preview → apply in one undo step. Tracks only for outputs in use. Never overwrites user routing, FX, sends, automation, names, volume/pan or folders. Tag matching, copy detection, several instances, idempotent | 12 offline tests (mock API, real plugin states); REAPER run 3 on the real API: PASS |
| E Processing | Chains on pad, bus and master: EQ3, compressor, transient, saturation, clip, limiter (bus/master). Per-voice filter. All zero latency, sleep on silence, disabled slots cost nothing | `dsp.*` (analytic references), `mix.e_disabled_or_idle_processing_does_no_work`, `mix.block_size_invariance_*` |
| F Editing | Waveform (cached peaks, zoom/scroll), fade handles, normalise (gain only), reverse, tune, AHDSR, pitch envelope, **render pad to a new file** (never overwrites) | `ui.beta_waveform_*`, `render.*` (4), `ui.beta_checks_panel_and_render_pad_to_new_file` |
| G UI | View tabs Kit / Routing / Mixer / Presets; 16/32/64 layouts; legible 840–1680 px; editor-closed = zero UI work | screenshots (Windows CI); B-07 (REAPER run 2) |
| H Parameters | 393 parameters (+64 cutoffs, +8 macros, appended). Frozen-ID list checked on the built binary | `binary.parameters_seen_by_a_host_match_the_frozen_list`, `host.beta_h_*`, REAPER b_state |
| R Carried items | Loop variants (V011-08) resolved in REAPER; orphan-temp cleanup (T-S08); CC 120/123 checked in REAPER (not delivered by REAPER, see R3-01); "High quality when rendering" opt-in switch | REAPER run 3, `host.beta_r_*` |

The final scope check (BETA-F-01) found two [B] items still missing: render-to-file and the checks panel. Both were built
and tested before this package; nothing in [B] is knowingly left out.

## 2. Quality evidence

**CI run 46391681013 on the review commit `4101f66`** (branch `beta-candidate`; Linux GCC + Windows MSVC; all jobs green; see `20-results`):

| Check | Result |
|---|---|
| Core tests (Linux, Windows, ASan/UBSan) | 121/121 pass. These include 4 render tests and the Level-3 matrix: 64 pads × 16 layers, 6 rates × 4 block sizes, bit-identical, 0 audio-thread allocations/locks |
| TSan | Lifetime, v0.1.1 and soak suites |
| Host harness (Linux, ASan, Windows) | 33/33 pass, including headless UI tests of every view |
| Binary test host on the **built VST3** (Linux built bundle, Windows packaged bundle) | 7/7 pass: identity, 393 parameters, state and block-size bit-identity, automation, 6 instances on 6 threads, editor churn |
| pluginval strictness 10 | Linux and Windows |
| Mutation testing | 14/14 killed (12 earlier + 2 new for render) |
| Performance gate | callgrind instruction count, +5 % fails (baseline 3,944,497,214) |
| REAPER companion script, offline | 12/12 pass |

**On Joao's PC** (isolated portable REAPER, test identity; normal studio untouched). These sessions ran the beta-cp-03
build (`52afe29`, test DLL `1506b2d7…`, file 42). Since then the code has gained only render-to-file, the checks panel,
a mixer label font fix and tests, all of which CI covers. None of them is on the audio path of an ordinary session.

| Session | Result |
|---|---|
| REAPER run 3 (beta) | Script on the real API PASS. v2 state recall exact (−214 dB). v0.1.0 projects open and render identically. Recall and random renders identical to v0.1.1. No missed loop wraps. CC 120/123 not delivered by REAPER (R3-01) |
| Studio driver test (approved) | ASIO MADIface USB, 48 kHz, buffer 512: **0 underruns in 15 × 25 s**, covering dense 64 voices, processing chains, steal bursts and the editor open |

**Defects found by the QA system during the programme, all reproduced first and then fixed:**
- BETA-E-01: chains depended on block size.
- BETA-H-01: an edit could be lost at save; present since v0.1.0.
- BETA-B-01/02/03: monolith cache reuse, monolith recall, backup ordering.
- BETA-G-01/02/03: UI hang from a NaN knob, a bus-add race, an unreadable mute label.

None of them reached a release.

## 3. What has not been tested (honest list)
- **Device latency below 512 samples.** The RME driver takes its buffer only from its own panel, which was not touched.
  64/128 needs Joao to set it (≈ 10 min).
- **Listening.** No subjective check of the DSP blocks, SRC quality or the feel of the kit.
- **Owner usability:** T-R01 (≤ 2 actions), T-R08 (find where pad X goes in < 5 s).
- **T-Z03** (monolith on a second Windows account) needs approval to create an account.
  T-S03 "one dialog per project" is partial.
- **T-R02** (badge / cable / matrix agree, randomised) is only partly automated. T-D01…D04 are listed in 09 but defined
  in no document.
- **B-01…B-08 product comparisons against Battery 4 / RS5K** (05 §4 matrix) were not run as a benchmark campaign. Only
  the B items measured in runs 1–2 and the CI performance gate exist.

## 4. Risks for real sessions (ranked)
1. **Panic in REAPER does not reach the plugin** (R3-01). A MIDI-item CC 120/123 does not stop long one-shots.
   Stop, seek and bypass still reset.
2. **Pitch-up above ×4 aliases** (R-SRC-HI, release gate). Affected pads are tagged "SRC>4" and listed in Checks.
3. **REAPER host resets cut ringing tails** at seek, start and bypass, and at every loop wrap when "flush FX on loop" is on.
   This is by contract (GPT-M1-07, kept).
4. **CPU at low buffers on the real driver** is not yet measured (see 3).

## 5. Release gates (not beta-blocking)
- R-SRC-HI: pre-decimated levels.
- Studio driver test at 64/128.
- Listening.
- T-Z03 on a second account.
- Owner tests T-R01/T-R08.
- ★ sampler gate (2 weeks).
- M5 migration fixtures.
- Documentation and installer.

## 6. Decisions for Joao (and GPT's view)
1. **R3-01:** add an in-plugin "Stop all sounds" button, or document only.
2. **RME buffer:** run the 64/128 test now or at release.
3. **R-SRC-HI:** implement before release, at extra RAM per sample.
4. **GPT-M1-07:** keep the immediate clear on host resets, or add an optional ≤ 1 ms real-time declick.
5. **R3-02:** order of a copied instrument's output tracks (cosmetic).

## 7. Where things are
- **Repository:** github.com/jpmscivil-svg/SamplerDudu, branch `beta-dev`. The review checkpoint branch is
  `beta-candidate` (+ `beta-candidate-ci-results`).
- **Earlier baselines preserved:** v0.1.0/0.1.1/0.1.2-baseline and beta-cp-01…03.
- **This folder:**
  - 01 acceptance traceability;
  - 02 beta architecture;
  - 03 findings register;
  - 04 programme and status log;
  - 05 limitations and gates;
  - 06 install/removal;
  - 07 changelog;
  - 10–15 source;
  - 20 CI results;
  - 21–23 REAPER and studio-driver evidence;
  - 24 local QA results;
  - 30 screenshots;
  - 40–42 binaries;
  - 60 GPT prompt;
  - 99 manifest.
