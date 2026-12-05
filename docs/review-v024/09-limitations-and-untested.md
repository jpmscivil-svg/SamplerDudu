# 09 – Outstanding limitations, a new finding, and untested scenarios

## A. New finding from this release review (not fixed: no new development cycle)

### N24-1: Shift+drop's velocity split stops a later Round robin / Random from alternating

| | |
|---|---|
| **Kind** | Confirmed behaviour regression against v0.2.3, introduced by the T-03 change in `8a69e02`. It wasn't caught by the adversarial review or by CI |
| **Cause** | Shift+drop of two or more samples onto an **empty** pad now splits velocity evenly (1–63 / 64–127 …) in Velocity mode. The engine (`Engine::chooseLayers`, unchanged) first keeps only the layers whose velocity range contains the hit, then applies Round robin, Random or Probability. After a split, each velocity matches exactly one layer, so a pad the user then switches to Round robin always plays the same sample |
| **Evidence** | Probe `HostTestsRR.cpp`, Shift+drop loud A + quiet B on an empty pad, set Round robin, 6 hits at velocity 100:<br>• **v0.2.3:** layers `1-127; 1-127`, peaks `0.239 0.023 0.239 0.023 0.239 0.023` (alternates) [N24-1-round-robin-v0.2.3.txt]<br>• **v0.2.4:** layers `1-63; 64-127`, peaks `0.023 ×6` (never alternates) [N24-1-round-robin-v0.2.4.txt]<br>It also shows in the compatibility kit file diff (doc 06) |
| **Impact** | Workflow only. No data loss, no crash, nothing changes in existing kits: it only affects pads built by Shift+drop in v0.2.4. A plain drop of a V-series and Shift+drop onto an already filled pad are not affected |
| **Workaround** | Set each layer's VEL LOW/HIGH back to 1/127 after choosing Round robin. Or Shift+drop the first sample onto a filled pad, which stacks it |
| **Options for GPT / the owner** (not implemented) | (1) Split on Shift+drop only when the files form a velocity series, and stack 1–127 otherwise. (2) When LAYERS is switched to Round robin/Random/Probability on a pad whose ranges came from an automatic split, offer to reset them to 1–127. (3) Keep the behaviour and document it. Recommendation: (1). It's the smallest change and keeps both the T-03 request and the old round-robin workflow |

## B. Theoretical residuals (no reachable failure found)

| # | Item |
|---|---|
| R-1 | `copyPadTo` onto an *unused* pad uses the default note. No v0.2.4 path creates an unused pad with a custom note (doc 03 §1) |
| R-2 | With Listen follow **on**, an incoming note collapses a multi-selection. The existing 1 s pin after user interaction softens this |
| R-3 | An open editor doesn't pick up a Listen preference changed in another instance until it's reopened. Writes are atomic; last writer wins |
| R-4 | R24-5, by design: lowercase "v1/v2" *version* names in one folder are grouped as velocity layers. It's announced in the drop summary and one Undo reverts it |
| R-5 | Mutation testing covers the core drop rules (M28–M31). Plugin-level code (`copyPadTo`, `editPads`, menu, selection) is covered by host tests only, because the mutation runner builds the core suite |

## C. Not tested (environment or scope)

| # | Scenario | Why / plan |
|---|---|---|
| U-1 | **The real mouse in REAPER:** pad drag, right-click menu, Ctrl/Shift click, drop hints, file drags from Explorer and Media Explorer | Gestures are tested headless through the same `Editor` functions the mouse handlers call. Not exercised by a real mouse or REAPER yet. This is part of the owner's trial |
| U-2 | **A popup menu inside REAPER's plugin window:** focus, multi-monitor position, HiDPI | Not exercised |
| U-3 | **Project save/reopen of v0.2.4 in REAPER**, and the v0.2.3 ↔ v0.2.4 swap in REAPER | Covered at harness level (doc 06). A REAPER run is pending, with the owner present (doc 07) |
| U-4 | **RME MADIface at 512 samples, studio PC**: the isolated REAPER, run-4 pass 2 | **Still outstanding**, as GPT required, from v0.2.3 onwards. Not affected by v0.2.4, which has no engine or real-time changes, but still to be run. It can be bundled with U-3 in one studio session |
| U-5 | 8.3 names on the owner's volumes | The real 8.3 test ran on CI (Windows Server). The owner's drives may have 8.3 names disabled, in which case the code path is a no-op |
| U-6 | The cross-version test on Windows | Ran on Linux; the Windows CI covers the state round trip and relative paths |
| U-7 | Listen preference with several REAPER instances writing at once | Atomic write; no multi-process test |

## D. Kept separate (unchanged)

- **T-01, opening Battery 4 kits (`.nbkt`):** a separate **research item**, not started. First step: find out whether the format can be read reliably. If it can, a converter outside the plugin is preferred. No plugin feature.
- **Earlier release gates still open** (`docs/TRIAL.md` §7):
  - R-SRC-HI;
  - studio driver at 64/128;
  - listening;
  - T-Z03;
  - T-R01/T-R08;
  - the two-week trial;
  - M5;
  - the B-01…B-08 benchmark;
  - disk-full on Windows;
  - reference-safe cache cleanup.
- **GPT-V023-01…04:** unchanged. v0.2.4 doesn't touch managed routing, cache repair or archive wording.
- **Process deviation, recorded:** v0.2.4 adds features during the trial on the owner's explicit instruction, against GPT's v0.2.3 condition. v0.2.3 remains the pinned rollback.
