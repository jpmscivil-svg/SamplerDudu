# REAPER run 2 – Sampler Dudu v0.1.1 (test identity) – Joao's PC, isolated portable REAPER 7.86

Date 2026-11-29, 21:21–21:27 (suite started by `Run v0.1.1 REAPER tests.bat`, all 10 jobs ran, no errors).
Build: CI run 46309314460, commit 93e5d6b (code identical to every later docs-only commit). Test bundle SHA-256
d24eb182…f6daf6a0c7 (checked in `plugins\m1` before the run). Audio: WaveOut, 512-sample device block, 48 kHz.
SRC kernel chosen at start-up: **avx** in every instance. REAPER flush preferences: defaults (no keys in reaper.ini).
v0.1.0 test bundles kept in `plugins\m1_v010`; normal REAPER, projects and plugins untouched.

## GPT-M1-10 – 96 kHz steal bursts (T-FADE-1..3), per 64-sample piece (sub-block timing = processing-cost diagnostic, not device evidence)
| | run 1 (v0.1.0) | run 2 (v0.1.1) | gate |
|---|---|---|---|
| 96 kHz mean | 48.1 µs | **27.3 µs** (−43 %) | – |
| 96 kHz p99 | 21.9 % | **12.5 %** | – |
| 96 kHz p99.9 | 31.25 % ✗ | **18.75 % ✓** | ≤ 25 % |
| 96 kHz max | 287.8 µs (43 %) | 163.1 µs (24.5 %) | – |
| 48 kHz p99.9 (x1) | 15.6 % | 9.4 % | ≤ 25 % |
| 44.1 kHz p99.9 | – | 6.3 % | ≤ 25 % |
| shortened / overflow / hard cuts | 0 / 0 / 0 | 0 / 0 / 0 | – |
| deadline misses (pieces, callbacks) | 0 | 0 | 0 |
Percentiles are histogram bins of 3.125 % of the period. Instance `m1_test_7b54413c.log` (96 kHz), run 1 `m1_test_4aec2760.log`.

## GPT-M1-08 – loop wraps (job m1_trans + m1_disc)
REAPER splits the block at the loop end (wrap blocks of 64…512 samples) and jumps to the loop start; it does not reset
the plugin at a wrap with default preferences. **124 of 124 wraps identified** (122 in m1_trans over 4 loop lengths
0.23–1.13 s × 4 tempi 90–173 bpm, 2 in m1_disc – the run-1 scenario, where v0.1.0 counted 1 of 2), 0 seeks
mis-classified during loops, every wrap at exactly the loop start sample. REAPER's own polled count (play position going
back, ~30 Hz) reads one more in two segments: the poll's first sample after `OnPlayButton` still saw the previous stop
position; the plugin's counts match the played duration (e.g. 11.33 s / 0.37 s = 30.6 → 30). Round-robin first hit of
each pass: selection history reset at every wrap. The run-1 miss cannot be reconstructed (v0.1.0 had no recorder);
not reproduced in 124 wraps.

## GPT-M1-07 – what REAPER does at transitions, and the audio a reset cuts (level of the last sample before the reset)
| Transition | REAPER resets the plugin? | Cut level (sustained 60 Hz + cymbal, kitA in m1_disc) |
|---|---|---|
| Seek while playing | yes | −9.5 … −19.6 dBFS |
| Start after stop (tails ringing while stopped) | yes | −8.1 dBFS (trans), −32.9 / −52.1 dBFS (disc, tails decayed) |
| Bypass while playing | yes | −11.6 / −13.6 dBFS |
| Stop | no (one-shots keep ringing, gates released) | – |
| Loop wrap | no | – (voices ring across the wrap) |
Consequence: in REAPER a seek or a start cuts tails abruptly – like every instrument REAPER flushes (the host jumps all
tracks at a seek anyway). Not changed in v0.1.1 (reset contract). Option for a later milestone, if Joao hears it in
practice: a ≤ 1 ms declick on host reset in **real-time playback only**, never offline/render.
Diagnostic note: the reset at un-bypass is labelled `seekViaReset` because the transport advanced while bypassed
(label only; no behaviour depends on it).

## GPT-M1-11 – audio thread vs message-thread work (job m1_cpu11, kitA, 48 kHz, 512)
| Phase (8.5 s each) | audio thread mean / callback | editor timer | maintenance (snapshot reclamation) |
|---|---|---|---|
| stopped, editor closed | ≈ 9.4 µs | 0 calls | 0.36 µs per call |
| stopped, editor open | ≈ 10.2 µs | ≈ 2 µs per refresh (30 Hz) | 0.36 µs |
| playing, editor closed | ≈ 41 µs | 0 calls | 0.36 µs |
| playing, editor open | ≈ 37 µs | ≈ 47 µs per refresh (≈ 1.4 ms/s UI thread) | 0.36 µs |
Closed editor: no UI work at all; maintenance is negligible (product timer 4 Hz ≈ 1.5 µs/s; test build 20 Hz for log
draining). Opening the editor does not raise audio-thread cost (within noise).

## Regression of run-1 results
T-ID-1 pass (automation on Pad 5 Level / Pad 7 Tune by parameter ID). Recall: renders before save and after reopen
bit-identical. T-RAND-1: 96/96 identical at 48 (×2), 44.1, 96 kHz. B-02: 1.08 s (Sampler Dudu) vs 22.1 s (32 × RS5K).
B-01 idle 64-pad kit: 8.2 µs per callback. X-14 pass. Scan: 325 parameters (321 + JUCE bypass + REAPER's 3), 34 outputs.
