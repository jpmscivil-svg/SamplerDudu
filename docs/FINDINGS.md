# Sampler Dudu – permanent findings register

Every finding stays in this register with its history. Status values: **Open**, **Resolved (M1)** (fixed and tested),
**Partly resolved**, **Scheduled** (milestone named), **Accepted limitation**. "Evidence" points at code (file:line in
the review package source listing) and at tests (suite.case in `tests/` or `plugin/src/HostTests.cpp`).

## GPT findings

| ID | Sev. | Finding (short) | Status | Implementation | Tests / evidence |
|---|---|---|---|---|---|
| GPT-M0-01 | High | Discontinuity detection must not fade ordinary playback; v1.0 wall-clock rule invalid | **Partly resolved**: model all rows pass; REAPER: 0 fades in ordinary playback, stale-fade rule exact; see M1-C-10/11 | `Engine::handleTransport` (core/src/Engine.cpp) implements the 13 §4.8 table exactly; wall clock only when stopped and gap > 250 ms | `disc.*` (6 cases incl. 1,400 irregular callbacks with 0 fades); REAPER job `m1_disc` |
| GPT-M0-02 | Medium | Routing script must preserve user routing | **Scheduled: routing milestone** | v0.3 script unchanged (M0) | X-05c (M0) |
| GPT-M0-03 | Low | No confirmation of routing back into the plugin | **Accepted limitation** (revisit in routing milestone) | Output menu shows bus numbers only | – |
| GPT-M0-04 | Medium | Benchmark equivalence (RS5K claim) | **Partly resolved** | Test identity times every 64-sample piece (`Processor::processBlock`, `SD_TEST_BUILD`) | `bench.voice_render_cost` [CLOUD]; REAPER job `m1_perf` (PC) |
| GPT-M0-05 | High | Reproducible random | **Resolved (M1), model + REAPER** | Three modes; DUDU-SEL-1 hash; ms key rounded to nearest (`msKeyFromSamples`) | `selection.*` (golden vectors, seek/loop/block size, 96/96 across 44.1/48/96 kHz); REAPER job `m1_rand` |
| GPT-M0-06 | High | Fade-tracker worst case | **Resolved in model; PC gates in `m1_fade`/`m1_perf`** | Trackers 512 + overflow 1,024, budget 64 voice-equivalents, 0.5 ms shortening | `fade.*` (exact ramp, = ideal for ≤ 64 at 44.1/48/96 kHz × 32/64/128/512, exhaustion, automation) |
| GPT-M0-07 | High | Fingerprint edge cases | **Resolved (M1)** – C++ = Python on 12/12 vectors; 6/6 rejections | `core/src/Audio.cpp` `decodeSample` | `audio.fingerprint_golden_vectors_match_python_reference`; CI `tools/fp_check.py` |
| GPT-M0-08 | Medium | Instrumentation | **Resolved** | `plugin/src/Stats.*` whole-run histograms (load and gap), test-identity log | host harness report; REAPER logs |
| GPT-M0-09 | Medium | Routing verification record says ok / mismatches=0 despite findings: script success ≠ verified routing | **Scheduled: routing milestone** (not in M1 scope) | – | The routing milestone must report two separate fields: `script_exit` and `routing_verified` (per-send diff); a run with any finding may not print ok |
| GPT-M0-10 | Medium | Truncated audio gave a different digest but was not rejected; no silent substitution via size/mtime cache | **Resolved (M1)** before the kit schema is frozen | Explicit rules in `inspectContainer`: WAV/RF64 data chunk, AIFF SSND/COMM, FLAC STREAMINFO MD5 → `Truncated` / `Damaged`. Every load decodes and hashes the file; there is no size/mtime cache. A digest mismatch is `Changed` and the audio is never handed to the engine | `audio.truncation_and_malformed_files_are_rejected_explicitly` (15/15 WAV cuts, 7/7 FLAC cuts rejected), `audio.changed_audio_with_same_size_and_mtime_is_not_substituted`, `host.state_recall_restores_kit_params_and_sample_status`; Python reference updated (`tools/dudu_fp2_ref.py`) |
| GPT-M0-11 | High | Do not equate zero plugin deadline misses with zero dropouts | **Open by design until the production-readiness test** (does not block M1) | Measurements are kept separate: (1) plugin process time per call (`CallbackStats` load histogram), (2) callback interval gaps (gap histogram), (3) per-64-sample-piece cost (test identity), (4) offline calls counted separately; no measurement is labelled "dropouts" | Production readiness requires a test on Joao's normal studio driver **with his explicit approval**; not done in M1 |
| GPT-M0-12 | Medium | Reconcile 15's M1 gates with the roadmap; earliest milestone per test; no scope growth, no dropped tests | **Resolved (document)** | `docs/M1-GATES.md` | – |

## Earlier open items (documents 12 and 15)

| ID | Item | Status |
|---|---|---|
| O-2 | Real-driver low latency | Before release, with Joao present and his approval (see GPT-M0-11) |
| O-4 | Live MIDI input for Listen/Learn | M1: live input path exercised in REAPER (`m1_disc`, virtual keyboard on an armed track); Learn UI itself needs a human click – not automated |
| O-5 | Second Windows account / read-only install | Library-app milestone (needs approval) |
| N-1 | X-14 with production build | M1 session (see notes of the run) |
| N-2 | WaveOut at 64 samples cannot run real time on this PC | Accepted test-environment limit: real-time runs at 512; per-call CPU at 64 via the test identity's sub-block timing |
| N-3 | 4 instances over budget at 64 samples [CLOUD] | REAPER job `m1_fade` (4 instances, 64 and 128) |

## New in M1 (Claude, self-review)

| ID | Sev. | Finding | Status |
|---|---|---|---|
| M1-C-01 | High | The spec's "High = 8-tap windowed sinc" fails the quality target: aliasing at −0.1 dBc when reading faster than real time, images to −16 dBc, passband droop 0.46 dB at 0.35 fs (measured, `src.quality_sweep_and_gates`) | **Resolved**: High is now a 17-band anti-aliased polyphase Kaiser sinc (40–128 taps); worst spurious −83.5 dBc, passband ±0.0012 dB. Spec amendment in `docs/SRC.md`. Cost: ~2× an 8-tap kernel per voice with SSE (unity-ratio playback is a plain copy) |
| M1-C-02 | Medium | Read ratios above 4 (e.g. +24 st on a 96 kHz sample in a 44.1 kHz project) still alias (−1.2 dBc at r = 6) | **Accepted limitation (M1)**; fix = pre-decimated copies (mip levels) – proposed for M2 |
| M1-C-03 | Medium | 64-bit float WAV files are rejected as unsupported (JUCE cannot read them); the Python reference still gives them an F64 identity | **Accepted limitation**; documented |
| M1-C-04 | Low | FLAC files without an MD5 signature cannot be checked for truncation; they load, flagged "ok (unverified)" in the layer list | **Accepted limitation**; all mainstream encoders write the MD5 |
| M1-C-05 | Medium | Missing samples are found in search folders by file name only (a renamed file is not found); identity is then checked by digest | **Accepted for M1**; content search belongs to Sample Library Dudu |
| M1-C-06 | Low | Pads 65–128 exist in the kit format but have no host parameters (level/pan/tune/mute/solo); the UI offers at most 64 | Accepted (spec: 64 pads in v1) |
| M1-C-07 | Medium | Std library differences (normal_distribution) made test signals differ between MSVC and GCC; golden renders failed across platforms in the first CI run | **Resolved**: deterministic test noise; golden renders compared across platforms with ≤ −120 dB tolerance |
| M1-C-08 | High | Snapshot reclamation assumed one consumer thread; hosts may call `setStateInformation` from a background thread (pluginval does), so two threads could drain the retire FIFO together → double delete / use-after-free. Found as an intermittent pluginval segfault on the Linux CI runner | **Resolved**: `collectGarbage` serialised by a mutex (never taken on the audio thread); generation counter atomic. Regression test `lifetime.concurrent_audio_and_message_threads` adds a second publishing/collecting thread: without the fix TSan reports 86 data races and 100 heap-use-after-free; with it, clean |
| M1-C-09 | Medium | The editor's scaled root component was created with `new` and never deleted; with the Listen pinning mouse listener this left a dangling listener after the editor closed (pluginval segfault after its editor tests) | **Resolved**: owned by `std::unique_ptr`, listener removed in the destructor; host harness now also runs under ASan (leaks on) in CI |
| M1-C-10 | Medium | REAPER run 1: of two loop wraps only one was detected (no fade and no reset at the other, so only selection history could fail to reset) | **Open** – next: per-block transport log around loop points (test identity) |
| M1-C-11 | Medium | REAPER flushes the plugin on every seek, transport start and un-bypass (VST3 `setProcessing(false)` → JUCE `reset()`); Sampler Dudu then clears voices immediately. The 13 §4.8 seek/start rows (fade 5 ms / keep ringing) therefore only apply in hosts that do not flush. Tails ringing after a stop are cut at the next start | **Open (design decision for Joao/GPT)**: keep the clear (VST3 flush contract) or fade via trackers on `reset()` |
| M1-C-12 | Low | REAPER lists 325 parameters: our 321, JUCE's VST3 bypass parameter, and REAPER's own Bypass/Wet/Delta. 09 T-P02 says "parameter count = the 07 §6 number exactly" | **Accepted**: the JUCE bypass parameter is the standard VST3 soft-bypass; no CC-emulation parameters exist |
