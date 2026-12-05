# v0.2.5 – focused fresh-context review (required by GPT review 61)

**Reviewer:** a separate agent with no access to the implementation conversation. It was given commit `0729a19`, GPT document 61 and the repository, and asked to attack the two corrections.
**Scope:** N24-1 and GPT-V024-01 only. It changed no files.
**Verdict:** **no blocking findings.** It found one should-fix and four minor items. All of them fall inside N24-1 or are test/CI coverage, and they were fixed in `28ec5af`.

## What the reviewer verified (raw)

- `host25` was run 3× and gave identical results each time:
  - `random = "QLQQLLLQQQLLLQQLLQLLQLLL"`
  - `probability = "QLLLLLLQLLLLLLQQLQLLQLQQ"`
  - `7 cases, 0 failed`
- Full host suite: 76/0. Core: 164/0.
- `git diff 0729a19~1 0729a19 -- core/src/Engine.cpp core/src/Kit.cpp core/src/Presets.cpp core/include`: only `DropRules.h | 3 ---`. Engine, Kit, Presets and the schemas are untouched.
- `orderForLayers` has no remaining callers in code, tests, tools or CI. Mutants M28–M31 still find their target strings.
- **GPT-V024-01, traced through every path that writes a default note:**
  - These give a default note only to a pad that is **not used**:
    - `freshPad`
    - merge
    - copy
    - Clear
    - `Editor::edit`
    - `applyPadPreset`
  - These never add a default mapping:
    - `applyMidiMap`
    - MIDI Learn
    - Undo/redo (whole-kit snapshots)
    - `loadPadPreset`
- **N24-1, traced through the code and through `groupDroppedFiles` edge cases:**
  - Split happens only when the pad is empty **and** the drop is one complete series.
  - Otherwise: input order, 1–127, layer mode unchanged.
  - An occupied pad gets an append; authored ranges are kept.
  - Edge cases checked:
    - duplicates
    - more than 16 files
    - a single file
    - two folders
    - mixed case
    - 8.3 names
- **Test determinism:** a fixed-seed free RNG per Engine; no transport; edits apply synchronously.

## Findings and resolutions

| # | Severity | Finding | Resolution in `28ec5af` |
|---|---|---|---|
| 1 | Should-fix | The **Add layer** file chooser ran the same assignment rules but threw away the status text. A split, or files that did not fit, went unreported (dates from v0.2.4). | The chooser result now goes through `Editor::addLayerFiles`, which shows the same message as a Shift+drop. Test: `n24_1_review_non_velocity_message_and_add_layer_chooser_reports`. |
| 2 | Minor | A Shift+drop that adds **nothing** (pad already holds 16 layers) still renamed a generic "Pad N" pad and created an Undo step. | Renames only when at least one layer was added; no change means no Undo step. Test: `n24_1_review_full_pad_drop_adds_nothing_and_renames_nothing`. |
| 3 | Minor | The split message did not say the layer mode changed to Velocity. Round robin / Random / Probability pads were told to "use Split velocity", which skips those pads. | The split message now adds "layer mode set to Velocity" when the mode changed. For non-Velocity modes the message is "layer mode … unchanged, every layer stays eligible". Tests: `…named_round_robin_pad_reports_mode_change_and_undoes` and the chooser test above. |
| 4 | Minor, pre-existing | The channel box on a used, unmapped pad creates `{36, ch}`. | **Not changed.** This is an explicit user edit, outside V024-01 ("later drops"), and changing it is out of scope. Recorded. |
| 5 | Test gaps | Missing tests: custom name kept on split; Undo after split; rename on an occupied pad. `host25` was missing from the TSan host filter. | Covered by the three new tests. `host25` was added to the TSan loop in `m1.yml`. |

The reviewer confirmed that no existing test now passes vacuously. The v0.2.4 test of Split velocity on a Shift-dropped pad now exercises real behaviour, because the drop no longer pre-splits.

## Failing-before / passing-after for the review fixes

The three new tests were run against the 0729a19 behaviour, with the test hook kept so the file compiles: **3 cases, 3 failed** (`evidence/before-0729a19-review-edges.txt`).
- The pad was renamed to "x".
- The drop created an Undo step.
- The mode-change notice was missing.
- "Split velocity" was advised on a Round robin pad.
- The chooser message was empty, twice.

At `28ec5af`, all three pass.
