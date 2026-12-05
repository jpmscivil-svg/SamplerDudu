# 06 – Backwards compatibility and project recall evidence

## 1. What changed in the stored formats: nothing

Diff `3f72b76 → 6a9a8ff`:
- **Empty:** `core/src/Kit.cpp`, `core/include/sd/Kit.h` (`kSchemaVersion` unchanged), `core/src/Presets.cpp`, `core/include/sd/Presets.h`, the engine, `Audio.cpp` and `reaper/`.
- **Untouched in `Processor.cpp`:** `getStateInformation` / `setStateInformation`. The only hunks are the includes and the new drop/copy/preference functions.
- **Parameters:** IDs and count unchanged. The binary host on Windows sees 393 hosted parameters, matching the frozen list.
- **New file:** `ui-settings.json` (the Listen-follow preference) lives in the user-data folder, not in projects or kits. Older versions ignore it.

So a v0.2.3 project, kit or preset is read by the same code in v0.2.4. The new features change only *what the user creates*, for example a grouped velocity pad or a cleared pad with a learned note, and those are ordinary kit content that v0.2.3 can also represent.

## 2. Cross-version test, both directions (5 Dec 2026)

**Setup.** One probe, `HostTestsCompat.cpp` (in the package), compiled unchanged into two Linux host harnesses:
- **v0.2.3:** trial build source `3f72b76`.
- **v0.2.4:** release source `6a9a8ff`.

**The writer creates a kit covering the review focus areas:**

| Pad | Content |
|---|---|
| 1 | 3 velocity layers (1–40 / 41–90 / 91–127, Velocity mode) with a **learned note 60 on MIDI channel 10** |
| 2 | **A learned note 70 with no sample**: the state that MIDI Learn and the v0.2.4 Clear both create |
| 3 | 2 layers in Round robin, output 4, choke group 2, a custom colour, **muted** |
| 4 | A sample in a sub-folder, level −6 dB, tune +2.5 st, **two notes** (38 and 40) |
| Kit | View 32 |

It saves the kit with samples beside it (relative paths), saves the plugin state (what REAPER stores in the project), and records a field-by-field summary. The summary covers:
- names, notes and channels;
- layer files, velocity ranges and load status;
- layer mode, output, bus, choke, colour, mute/solo, level and tune;
- the host parameters for mute, solo and level.

**The reader checks the files two ways:**
- **(a) Project recall:** it restores the state into a fresh processor.
- **(b) A really moved kit:** it copies the kit folder elsewhere and hides the original folder while loading, so absolute paths fail and the relative paths must resolve. It then checks every layer now points into the moved folder.

Both results must equal the writer's summary.

| Run | Writer → reader | (a) state recall | (b) moved kit | Raw output |
|---|---|---|---|---|
| 3 | **v0.2.3 → v0.2.4** (upgrade) | ✅ identical | ✅ identical; all layers under the moved folder, status ok | `compat-3-v0.2.3-files-read-by-v0.2.4.txt` |
| 4 | **v0.2.4 → v0.2.3** (rollback) | ✅ identical | ✅ identical | `compat-4-v0.2.4-files-read-by-v0.2.3-ROLLBACK.txt` |
| 5 | v0.2.3 → v0.2.3 (control) | ✅ | ✅ | `compat-5-…` |
| 6 | v0.2.4 → v0.2.4 (control) | ✅ | ✅ | `compat-6-…` |

Each run reports `1 cases, 0 failed`. The writers' summaries and kit files are included:
- `compat-expected-summary-written-by-v0.2.3.json` and `…-v0.2.4.json`;
- `compat-kit-written-by-v0.2.3.dudukit` and `…-v0.2.4.dudukit`.

**Diffing the two kit files** shows only (i) the folder in the absolute paths and (ii) two intended v0.2.4 behaviour differences from the writer's Shift+drop:
- the pad is named "Hat" rather than "Hat V1";
- the 2-sample pad is split 1–63 / 64–127. That second difference is what revealed **N24-1** (document 09).

The fields and structure are otherwise identical.

**Honest note on the first attempt.** The first version of the probe *copied* the kit folder while the original stayed in place. The moved kit then (correctly) used the still-valid absolute paths, and the "points into the moved folder" check failed in every run, controls included. The designed rule is absolute path first, relative path as the fallback, and it's the same rule the permanent test `host.kit_file_save_load_with_relative_paths` checks. The probe was corrected to a real move. Product code wasn't changed.

## 2b. Release-compatibility fixtures v0.1.1…v0.2.3, run on the v0.2.4 code (C2)

A parallel work stream (commit `f442792`, "C2: release-compatibility fixtures") landed on `beta-dev` after the release candidate.
- **It is test-only.** `git diff 6a9a8ff f442792 -- core plugin` is empty, and the only `CMakeLists.txt` change adds the test file.
- **Fixtures.** Each one is written by the release's own code, for v0.1.1, v0.1.2, v0.2.0, v0.2.1, v0.2.2 and v0.2.3 (`e9c86a3`): kit file, host state, pad preset, FX preset, MIDI map and portable `.dudukitz`. A manifest records the commits and sha256 hashes.

**CI run 47577577350** (https://github.com/jpmscivil-svg/SamplerDudu/actions/runs/47577577350) on that commit is **all green**, so the v0.2.4 product code opens every earlier release's files:

| Suite | Result |
|---|---|
| Linux core | `165 cases, 0 failed`. All 12 `compat_releases.*` tests: kit file loads with every value and writes back losslessly; host state decodes with every value and writes back losslessly; pad/FX presets and MIDI maps load and write back; portable kit opens with every value; manifest hashes match; fixtures cover every serialised field |
| Windows core | `159 cases, 0 failed` |
| Windows host | `67 cases, 0 failed` |
| Windows pluginval | `SUCCESS` |
| Mutation | `Mutants: 44; killed 44` (the 31 above plus 13 for the compat suite) |

## 3. Permanent compatibility regressions (all green in CI run 47549317773)

- `kit.migration_v0_fixture`: a v0 kit fixture migrates.
- `kit.host_state_roundtrip_and_manifest`.
- `kit.reaper_script_fixtures_are_real_plugin_state`: the routing script's fixtures are real plugin state.
- `host.state_recall_restores_kit_params_and_sample_status`.
- **`host.kit_file_save_load_with_relative_paths`**: moving a kit folder still resolves its samples. It caught W24-1.
- `host.v012_t_p01_v010_state_and_kit_open_identically`: v0.1.0 state and kit open identically.
- `host.beta_h_cutoff_and_macro_parameters_recall_and_drive_the_engine`.
- `host.beta_b_collect_and_monolith_play_without_the_originals_and_recall`.
- `host.v022_v021_04_archive_damage_is_reported_on_project_recall`.
- `binary.state_round_trip_renders_bit_identically_and_block_size_does_not_matter`. This runs on the real Windows DLL.

## 4. Not covered

- **No REAPER run of v0.2.4.** No real REAPER project was saved in v0.2.3 and reopened in v0.2.4, or the reverse. The REAPER run-4 harness wasn't rerun for v0.2.4, and the studio PC was offline while this package was prepared.
- **No Windows run of the cross-version test.** It ran on Linux only. On Windows, the state round trip and relative paths are covered by the CI suites above, including W24-1's regressions.
- **Kits from other samplers aren't covered.** Battery kits (T-01) are a separate research item.
