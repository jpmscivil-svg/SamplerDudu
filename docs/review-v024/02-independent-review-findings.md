# 02 – Independent review findings and resolutions

## Who reviewed what

- **Reviewer:** a separate, fresh-context agent with no part in the implementation. This follows the owner's standing rule of a mandatory adversarial self-review before any GPT submission.
- **Reviewed commit:** `8a69e02`, the first v0.2.4 commit.
- **Method:**
  - code reading;
  - probe tests compiled against `8a69e02` in a scratch build, never in the repo;
  - a 300-name fuzz of the sort order used for dropped files.
- **Probe source:** `docs/review-v024/adversarial-probes-HostTestsReview.cpp`, also in this package.

The reviewer confirmed **five defects** by running probes, and found **test gaps**. Continuous integration (CI) found **one further defect** on Windows (W24-1) and one test-environment problem (W24-2). Everything is fixed, and each defect has a permanent regression test. Document 03 has the before and after evidence.

## Findings

| # | Severity (reviewer) | Finding | Failure scenario (confirmed) | Resolution (commit) | Permanent regression |
|---|---|---|---|---|---|
| **R24-1** | Should-fix, **high (data)** | "Clear pad (notes kept)" set `used = false`. Unused pads are not saved (`Kit.cpp`), are re-noted by the next drop (`freshPad` → 36+p) and by a pad copy, and are ignored by the Listen/Learn lookup | A learned e-kit note (60 / ch 10) was lost after save/load (`notes=0`), after a drop (`now 39`) and after a copy onto the cleared pad (`now 40`) | Clear keeps the pad: used, no layers, name "Pad N", notes kept. This is the same state MIDI Learn creates (`0e591f4`) | `host24.r24_1_clear_keeps_the_learned_note_through_save_drop_and_copy` covers save/load, drop, copy, and the MIDI strip not showing "unmapped" |
| **R24-2** | Should-fix (Undo) | "Paste pad into all" called `pastePadText` once per pad, giving N undo steps | Paste into 3 pads, then one Undo, left `x,x,c`. With 64 pads, 64 of the 100 undo entries were used | `Processor::pastePadTextToPads`: parse once, apply every target inside one `editKit` (`0e591f4`) | `host24.r24_2_paste_into_several_pads_is_one_undo_step` |
| **R24-3** | Should-fix (selection) | The multi-selection wasn't pruned when the view shrank: (a) a range selected in the 64 view; (b) Ctrl focus could move to a hidden pad, and the anchor could stay hidden | (a) Select 3..51 in the 64 view, switch to 16, right-click → Clear: "Cleared 49 pads", hidden pad 41 cleared. (b) Selection {2, 50} in the 16 view, Ctrl-click 2: focus 50 (hidden) | `Editor::pruneSelection()` runs on layout change, refresh, every click and every menu (`0e591f4`) | `host24.r24_3_selection_never_reaches_pads_hidden_by_a_smaller_view` covers range, Ctrl and anchor |
| **R24-4** | Minor | Merging into a full pad reported "source is empty"; a partial merge (10 + 10) silently dropped 4 layers | `msg = "Pad 1 is empty – nothing to copy"` for a pad that has a sample | `copyPadTo` reports added/available layers. Messages say "already has 16 layers" and "6 of 10 layers … (16 layers max)" (`0e591f4`) | `host24.r24_4_merge_reports_a_full_or_partly_full_target` |
| **R24-5** | Minor / design risk | A lowercase bare `v` also matches version numbering (`Kick v1`, `Kick v2` → one pad with a velocity split). The folder comparison was case-insensitive, so `/Kicks` and `/kicks` merged on case-sensitive file systems | Confirmed by the core probe | **Design kept**: `_v01` is common velocity naming. Mitigations: the drop summary names every grouped set ("…: Hat (3) – Undo if these were not velocity layers"), and one Undo reverts it. The folder match is now exact (`0e591f4`) | core `v024.*` (14 negative name cases, folder separation, duplicates, >16) |
| **R24-6** | Minor | "Split velocity evenly" on a multi-selection silently switched Round-robin, Random and Probability pads to Velocity mode | – | Only Velocity-mode pads are split. Others are skipped, and the message says so (`0e591f4`) | `host24.r24_6_split_velocity_skips_round_robin_and_random_pads` |
| **R24-7** | Test gaps | T-02 had no positive test. T-06 had no "follow on moves the panel" test. The mutants covered `DropRules` only | – | Windows-only test with a real 8.3 name from `GetShortPathNameW` (it ran on CI: `C:\Users\RUNNER~1\…\AREALL~1.WAV`); `host24.t06_follow_on_moves_the_panel` | see column |

## Found by CI after the review

| # | Kind | Finding | Evidence | Resolution |
|---|---|---|---|---|
| **W24-1** | **Real defect, Windows** | The first T-02 code expanded the whole path with `GetLongPathNameW`. Where TEMP or the profile is in 8.3 form (the CI runner: `C:\Users\RUNNER~1\…`), dropped samples got a different spelling of the kit's folder. Relative sample paths broke: a moved kit no longer found its samples | CI run 47545670235 (commit `0e591f4`), Windows: the existing permanent regressions `host.kit_file_save_load_with_relative_paths` and `host.v011_m1_06_state_saved_during_a_load_is_coherent` failed, as did both T-02 tests | Expand only the file's own name and keep the folders exactly as given (`6a9a8ff`). The Windows test now asserts that the folder is unchanged and that the pad gets the long name. Run 47549317773: all pass |
| **W24-2** | Test environment | CI's headless Linux display has no working system clipboard, so the R24-2 test never received its pad text. The product was fine | Run 47545670235, Linux plugin and TSan host jobs: `r24_2` failed with names `Pad 1,Pad 2,Pad 3` | The test uses the menu path when the clipboard works, and otherwise `pastePadTextToPads` directly. The one-step Undo is asserted either way (`6a9a8ff`) |

**Note on W24-1:** this defect existed only in the unreleased v0.2.4 branch. It never reached the owner, because no build of `8a69e02` or `0e591f4` was ever published or installed. The existing relative-path regressions caught it, which is what they're for.

## Checked by the reviewer, no defect found

- Real-time safety: no engine changes; nothing new runs on the audio thread.
- Audition release:
  - a drag releases at drag start;
  - Ctrl, Shift and right click never audition;
  - a `mouseUp` outside the grid still reaches PadGrid, and with no pad under it there is no drop.
- Host-parameter mirroring in `editKit`. Pads ≥ 64 can't be reached from the grid.
- `juce::var` `extra` fields are cloned on copy and merge.
- Provenance fields (`originArchive`/`originEntry`, `identityPending`, `fileHash`, `pcmDigest`) are copied whole.
- The `GetLongPathNameW` declaration is compatible with the SDK prototype.
- Drop rules:
  - every file is used exactly once;
  - the sort comparator is a strict weak order (300-name fuzz, 0 violations).
- The preference file:
  - is written atomically;
  - falls back to the default when corrupt;
  - doesn't stop Learn from working with follow off.

## Residual (minor, accepted, listed in document 09)

- With follow **on**, an incoming note collapses a multi-selection. The existing 1 s pin softens this.
- An open editor doesn't pick up a Listen preference changed in another instance until it is reopened.
- Version-numbered files are grouped as velocity layers (R24-5): reversible and announced.
- Mutation testing covers the core drop rules (M28–M31) but not plugin-level code: `copyPadTo`, `editPads`, the menu. Those are covered by host tests only.
