# REAPER run 3 – beta v0.2.0 (beta-cp-03, 52afe29) – 30 Nov 2026 07:44–07:49

Isolated portable test REAPER 7.86 x64 on Joao's PC (WaveOut, 512, 48 kHz), test identity "Sampler Dudu Test" (bundle SHA-256
1506b2d7… = CI). Normal REAPER untouched; reaper.ini restored after pass 2 (no `loopstopfx` line remains). Evidence class: REAPER.

| Job | Result | Evidence |
|---|---|---|
| b_script – companion script 1.0 on the real API | PASS | preview 6 actions ([NEW]/[CHANGES EXISTING]); applied: 3 output tracks + sends src 2/4/6 → dst 0, mode 3, instrument 8 ch, parent send 1-2; Undo → 1 track, Redo → 4; second run 0 actions, ok 3/3; user rename + send volume kept and reported; REAPER "Duplicate tracks" copy flagged and given its own outputs; verification record written |
| b_state – v2 state through a saved project | PASS | automated Pad 6 Cutoff 0.4000 and Macro 1 0.7000 recalled exactly; render before vs after reopen: difference −214 dB (identical samples) although a fresh instance would autoload another kit |
| m1_upgrade – v0.1.0-saved projects in the beta | PASS | both projects open; envelopes still on Pad 5 Level / Pad 7 Tune; value Pad 3 Pan 0.250; render identical to the beta's own recall render (−220 dB) |
| m1_recall, m1_rand | PASS | renders identical to run 2 (v0.1.1) sample for sample (−225 dB); two 48 kHz passes identical |
| m1_loop2 (flush FX on loop off) | PASS | plugin block gaps between wraps 5–6 (52 ms loop) / 11–12 (111 ms) / 69–70 (733 ms): no missed wrap (a miss = ~2× gap). REAPER's own polled count (5 on the 52 ms loop) is too coarse – not a plugin issue |
| m1_loop2 (flush FX on loop ON) | PASS (new information) | REAPER resets the plugin at every wrap: 100 wraps all classified `wrapViaReset` (voices cut per the host reset contract) |
| b_cc – CC 120 / CC 123 in a MIDI item | **Not delivered** | level unchanged after CC 120 and CC 123. Confirms X-03b: with JUCE CC emulation off REAPER passes no CC to a VST3 instrument. The plugin's handling is verified only in unit/host tests. Finding R3-01 |

Minor observation R3-02: for a copied instrument track the new output tracks are inserted directly after the copy (before the
original's outputs) – correct routing, cosmetic ordering only.
