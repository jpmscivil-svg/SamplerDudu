# 05 – Known limitations, release gates and open decisions (v0.2.0-beta)

## Known limitations (accepted for the beta, documented)

| ID | Limitation | Effect | Plan |
|---|---|---|---|
| R3-01 | REAPER does not deliver CC 120/123 to VST3 instruments while JUCE CC emulation is off (13 §11 rejects emulation) | A panic in a MIDI item does not stop ringing one-shots. Stop, seek and bypass still reset through the host contract | Decision 1 |
| GPT-M1-12 / R-SRC-HI | High-quality SRC is validated for read ratios ≤ 4 | Very high pitch-up on high-rate samples may alias. Such pads are tagged "SRC>4" and listed in Checks | Release gate |
| GPT-M1-07 | Host resets (REAPER: seek, start, un-bypass; every loop wrap with "flush FX on loop") clear voices at once | Ringing tails are cut at those moments (−8 … −20 dBFS measured in run 2) | Decision 4 |
| GPT-M1-09 | A disabled host output is silent; there is no automatic fall-back to main | Shown as "OFF (silent)" with a warning in Routing and Checks | Kept (no silent re-routing) |
| M1-C-02/03/04/05 | 64-bit float WAV unsupported; FLAC without MD5 is "ok (unverified)"; renamed samples are not found by search | – | As before |
| M1-C-06 | Pads 65–128 exist in the format but have no host parameters (v1 UI: 64) | – | Accepted |
| Render | "Render pad" excludes bus and master processing, at velocity 100; maximum 30 s | Documented in the menu result | Options later if wanted |
| Checks | Read-only list. It neither fixes nor jumps to the problem | – | Owner feedback |
| T-R02 | Agreement of badge, cable and matrix is by construction (one source of truth), not by a randomised drawing test | – | Optional test before release |
| R3-02 | The companion script places a copied instrument's new output tracks before the original's | Cosmetic | Decision 5 |
| Monolith | The cache lives in `%APPDATA%\Sampler Dudu\Monolith cache` and is never cleaned automatically | Disk use grows with many portable kits | Add a size cap / "clear cache" before release |

## Release gates (09 / 15 / PROGRAMME [R-])
1. **R-SRC-HI.** Pre-decimated levels for 4 < r ≤ 16, with a sweep that includes 88.2/176.4/192 kHz material.
2. **Studio driver at 64 and 128 samples** on the RME MADIface. The buffer is set in the RME panel by Joao.
   Measure underruns and CPU as for 512.
3. **Listening (Joao).** DSP blocks, SRC High vs Draft, chokes and fades, the feel of a real kit.
4. **T-Z03.** Monolith on a second Windows account. Needs approval to create the account.
5. **Owner tests T-R01 and T-R08** (routing usability).
6. **★ Sampler gate.** Two weeks on real sessions instead of Battery / RS5K Manager.
7. **M5.** Migration fixtures from each 0.x, documentation, installer and removal.
8. **B-01…B-08 benchmark campaign** against RS5K and Battery (05 §4 matrix), if Joao still wants the comparison.

## Decisions requested
1. **R3-01.** Add an in-plugin "Stop all sounds" button (instant, with the 5 ms fade), or document only.
   - Developer view: add the button. It is small, and it removes the only panic gap in REAPER.
2. **RME buffer.** Run the 64/128 test now (≈ 10 min of Joao's time) or at the release gate.
3. **R-SRC-HI.** Confirm it as a release gate. The cost is extra RAM per sample for pitch-up pads only.
4. **GPT-M1-07.** Keep the immediate clear on host resets, or add an optional ≤ 1 ms real-time-only declick.
5. **R3-02.** Fix the ordering now (cosmetic) or later.
