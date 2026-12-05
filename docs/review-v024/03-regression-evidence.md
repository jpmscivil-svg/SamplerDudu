# 03 – Failing-before / passing-after regression evidence

All runs below were made on 5 Dec 2026 for this package. Raw outputs are in `evidence-v0.2.4.zip`, file names in brackets.

**Test layout.** The permanent regression tests are in `plugin/src/HostTestsV024.cpp` (`host24.*`) and `tests/test_v024.cpp` (`v024.*`).

- **"Before" runs:** the final regression file from `0e591f4` was compiled against the pre-review product code `8a69e02`, in a scratch build.
- **"After" runs:** release source `6a9a8ff`.
- **Extra evidence probes:** `HostTestsReview.cpp` (the reviewer's probes), `HostTestsCompat.cpp` (document 06) and `HostTestsRR.cpp` (finding N24-1, document 09). They were compiled into the same harness for evidence only. They are not part of the product suite and not in the repo.

## 1. Adversarial review findings (R24-*)

| Finding | Before: `8a69e02` | After: `6a9a8ff` |
|---|---|---|
| R24-1 MIDI learn kept through Clear | ❌ `r24_1_…` [before-8a69e02-final-regressions-host24.txt]. Reviewer probe: `learned note survives save/load after Clear: notes=0`, `… after a drop: now 39` | ✅ `r24_1_…` [after-6a9a8ff-final-regressions-host24.txt] |
| R24-2 Paste into several pads = one Undo | ❌ `r24_2_…`; reviewer probe: `x,x,c` after one Undo | ✅ |
| R24-3 Selection limited to the visible view | ❌ `r24_3_…`; reviewer probe: `targets = "49 first 2 last 50"`, `Cleared 49 pads` | ✅. Reviewer probe: `targets = "14 first 2 last 15"`; Ctrl probe `selectedPad = 2` |
| R24-4 Merge messages | ❌ `r24_4_…`; reviewer probe `msg = "Pad 1 is empty – nothing to copy"` | ✅ `msg = "Pad 2 already has 16 layers – nothing added"`, "6 of 10 layers…" |
| R24-6 Split velocity skips non-Velocity pads | ❌ `r24_6_…` | ✅ |
| R24-7 Test gaps | n/a: the tests are new | ✅ Linux `t06_follow_on_moves_the_panel`. Windows `t02_a_short_8_3_name_is_expanded_on_drop`, run on CI with a real short name `C:\Users\RUNNER~1\…\AREALL~1.WAV` |

**Summary of the host24 regression runs:**
- before `8a69e02`: **15 cases, 5 failed** (exactly r24_1, r24_2, r24_3, r24_4, r24_6);
- after `6a9a8ff`: **15 cases, 0 failed**.

**Reviewer probes, unchanged source:**
- against `8a69e02`: **7 cases, 5 failed** [before-8a69e02-review-probes.txt];
- against `6a9a8ff`: **8 cases, 1 failed** [after-6a9a8ff-review-probes.txt].

The one remaining probe failure is `review24.copy_onto_cleared_pad_drops_its_kept_note`. **It isn't a v0.2.4 defect:**
- **What the probe does:** it hard-codes the pre-fix Clear (`pd = Pad()` with `used = false`) through `editPads` rather than the menu. It then shows that `copyPadTo` gives an *unused* pad the default note.
- **Why it can't happen in v0.2.4:** nothing produces an unused pad with a custom note.
  - Clear keeps `used = true`.
  - Learn marks the pad used.
  - Unused pads aren't saved, so they always load with default notes.
- **Coverage:** the real path, menu Clear followed by a copy onto the cleared pad, is covered by `r24_1` (✅).
- It's listed as a theoretical residual in document 09.

## 2. Windows relative-path defect (W24-1)

| | Run / source | Result |
|---|---|---|
| Before | CI run 47545670235, commit `0e591f4`, Windows job [evidence-W24-1-before-run47545670235-windows.txt] | ❌ `host.kit_file_save_load_with_relative_paths`: moved kit, sample not `Ok`, path not under the moved folder. ❌ `host.v011_m1_06_state_saved_during_a_load_is_coherent`. ❌ both T-02 tests. `67 cases, 4 failed`. The runner's TEMP is in 8.3 form (`C:\Users\RUNNER~1\…`) |
| After | CI run 47549317773, commit `6a9a8ff`, Windows job (document 04) | ✅ `67 cases, 0 failed`. Includes both permanent relative-path regressions and the real-8.3 test, which also asserts the folder is unchanged |

The defect was caught by **pre-existing permanent regressions** (`kit_file_save_load_with_relative_paths` from M1 and `v011_m1_06`). No test was weakened to make it pass.

## 3. Clipboard-dependent test (W24-2)

| | Result |
|---|---|
| Before: run 47545670235, Linux plugin and TSan host [evidence-W24-2-before-run47545670235-linux.txt] | ❌ `r24_2`: names `Pad 1,Pad 2,Pad 3`, because the clipboard was empty on headless Linux |
| After: run 47549317773 | ✅ in all host jobs. The one-step-Undo assertion is unchanged |

## 4. Full suites on the release source (local, 5 Dec, after the before-run)

- **Core:** `153 cases, 0 failed` [after-6a9a8ff-core-sd_tests.txt].
- **Host harness, product tests:** 68/68 pass.
- **Host harness, whole run:** `78 cases, 2 failed` [after-6a9a8ff-full-host-harness-incl-review-probes.txt]. The 78 are the 68 product tests plus 10 evidence probes. The two failures are both evidence probes:
  - the theoretical `review24.copy_onto_cleared_pad…` above;
  - **`n24.shift_dropped_pair_then_round_robin_alternates`: a new finding, N24-1**, see document 09. It passes on v0.2.3 [N24-1-round-robin-v0.2.3.txt] and fails on v0.2.4 [N24-1-round-robin-v0.2.4.txt].
- **CI on the release commit** (document 04): core 153/0, host 68/0 (Linux) and 67/0 (Windows), mutation 31/31, TSan, ASan/UBSan, pluginval 10.
