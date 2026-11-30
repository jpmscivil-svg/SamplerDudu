# Studio driver test (GPT-M0-11 / GPT-M1-13) – 30 Nov 2026 08:45–08:56, approved by Joao

Isolated portable test REAPER 7.86, beta v0.2.0 test identity, **ASIO MADIface USB (RME)**, 48 kHz, driver buffer **512**.
Live playback (not render), 25 s per scenario, REAPER audio underruns counted by polling GetUnderrunTime every defer tick.
Master at −30 dB (plugin work unchanged). Three passes; REAPER's requests for 128 / 64 were ignored by the RME driver
(its buffer is set only in the RME settings panel, which was deliberately not touched) – passes 2–3 are repeats at 512.

| Scenario | Pass 1 | Pass 2 | Pass 3 |
|---|---|---|---|
| driver only (empty project) | 0 | 0 | 0 |
| 64 voices dense (kitP) | 0 | 0 | 0 |
| beta kit: bus comp + master limiter + filter | 0 | 0 | 0 |
| 64-pad steal bursts every 50 ms | 0 | 0 | 0 |
| 64 voices dense, editor open | 0 | 0 | 0 |

Result: **0 underruns in 15 × 25 s at 512 on the studio ASIO driver.** Not yet shown: 64 / 128 samples (needs the RME
buffer changed in its own panel – Joao's decision). Evidence class: device (REAPER).

Run history: the first attempts failed because the launcher wrote `mode=0` – in REAPER 7.86's reaper.ini the ASIO value is
`mode=3` (found when Joao selected ASIO by hand). Each failed pass logged "device not open" and measured nothing; the
isolated REAPER's original settings were restored each time (final state verified: mode=2 WaveOut, 512).
