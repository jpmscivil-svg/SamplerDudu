# REAPER run 4 (v0.2.3) – isolated validation session

Runs only in the isolated portable test REAPER: `Documents\SamplerDudu-M0`, with test identity "Sampler Dudu Test".
The normal REAPER, its projects, plugins and studio settings are not touched.

## What it tests
| Job | What | Pass criterion (`tests/reaper/analyse_run4.py`) |
|---|---|---|
| `r4_tones` (T-RS02) | kitTone: pad i plays a sine of 300 + 150·i Hz on output i (main + 16 auxes). Script 1.3 builds the output tracks; every track's stem and the master are rendered | Each output track holds only its pad's tone. The instrument track holds only pad 1's. The master holds every tone once (±1.5 dB of a single tone) |
| `r4_script` | Script 1.3 on the real API: apply, idempotent rerun. Then, in turn: send muted, MIDI sent, pre-FX mode, instrument channels reduced, parent send widened, output track duplicated by REAPER's own action, send removed, pin remap. Also a folder-parent instrument | Intact → verified. Every change → NOT verified, and the verification run changes nothing |
| `r4_stop` | Stop all sounds (test hook: ch 16 note 0, velocity 127 – REAPER delivers no CCs to the VST3, R3-01) at 2.0 s, with every output in use (kitTone) and with buses and chains (kitBeta) | Every stem and the master below −100 dBFS from 2.0 s + 2048 samples + 5 ms |
| `r4_recall` | Portable kit (kitBetaZ) with automated pad level, pad pan and a macro. Rendered twice; after reopening the project; after reopening with the plugin's cache deleted | All four renders identical (≤ −120 dB difference) |
| `b_state` | v2 state recall (as in run 3) | As in run 3 |
| `m1_driver` (pass 2) | Live playback at the RME driver's own buffer (512). Runs only on the studio PC (`reaper.ini.manual_asio` present) | 0 underruns per scenario, reported separately from plugin processing time |

## How it runs (no owner action beyond being at a connected PC)
1. Claude stages `v023_stage` into `Documents\SamplerDudu-M0`: both plugin bundles from CI, harness, script 1.3 and the
   run 4 assets made by `make_assets.py` + `make_assets_run4.py`.
2. Claude starts `Run v0.2.3 REAPER session (run 4).bat`. It:
   - points the isolated REAPER's settings at this folder, so it also works after a copy to another PC or user;
   - backs up the isolated `reaper.ini` and restores it afterwards;
   - runs pass 1, then pass 2 only where the RME is set up.
3. Claude stages the renders and logs, runs the analysis and adds the report to the review package.

## On the laptop (other place)
- The isolated kit (110 MB) is kept in this session and can be written straight into the laptop's
  `Documents\SamplerDudu-M0`. Nothing is installed: it is the portable REAPER folder.
- The REAPER there runs pass 1 only. Its audio interface is irrelevant to offline renders; if no device opens, the
  jobs still render.
- Pass 2 (RME at 512) needs the studio PC.
