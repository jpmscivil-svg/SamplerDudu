# Studio driver test (GPT-M0-11 / GPT-M1-13) – 30 Nov 2026 08:45–08:56, approved by Joao

Isolated portable test REAPER 7.86, beta v0.2.0 test identity, **ASIO MADIface USB (RME)**, 48 kHz, driver buffer **512**.
Live playback (not render), 25 s per scenario, REAPER audio underruns counted by polling GetUnderrunTime every defer tick.
Master at −30 dB (plugin work unchanged). Three passes; REAPER's requests for 128 / 64 were ignored by the RME driver
(its buffer is set only in the RME settings panel, which was deliberately not touched) – passes 2–3 are repeats at 512.

Generated from the raw log by `tools/studio_summary.py` (GPT-BETA-15: no hand-typed totals):

| Scenario | Pass 1 (512 @ 48000) | Pass 2 (512 @ 48000) | Pass 3 (512 @ 48000) |
|---|---|---|---|
| driver_only | 0 underruns / 20 s | 0 underruns / 20 s | 0 underruns / 20 s |
| dense64 | 0 underruns / 25 s | 0 underruns / 25 s | 0 underruns / 25 s |
| beta_chains | 0 underruns / 25 s | 0 underruns / 25 s | 0 underruns / 25 s |
| bursts64 | 0 underruns / 25 s | 0 underruns / 25 s | 0 underruns / 25 s |
| dense64_editor_open | 0 underruns / 25 s | 0 underruns / 25 s | 0 underruns / 25 s |

Device passes with the driver running: 3; plugin-scenario measurements: 12 (300 s, 0 underruns); driver-only checks: 3 (60 s, 0 underruns); earlier passes logged 'device not open' (nothing measured): 3; buffer sizes granted: [512]

Result: **0 underruns in 12 plugin-scenario measurements (12 × 25 s) plus 3 driver-only checks (3 × 20 s) at 512 on the studio ASIO driver.** (Corrected in v0.2.1: the beta package said "15 × 25 s"; the 3 driver-only checks are 20 s and carry no plugin load.) The run used the beta-cp-03 build (test DLL 1506b2d7…), not the beta candidate. Not yet shown: 64 / 128 samples (needs the RME
buffer changed in its own panel – Joao's decision). Evidence class: device (REAPER).

Run history: the first attempts failed because the launcher wrote `mode=0` – in REAPER 7.86's reaper.ini the ASIO value is
`mode=3` (found when Joao selected ASIO by hand). Each failed pass logged "device not open" and measured nothing; the
isolated REAPER's original settings were restored each time (final state verified: mode=2 WaveOut, 512).
