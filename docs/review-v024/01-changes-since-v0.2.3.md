# 01 – Sampler Dudu v0.2.4: complete changes since the approved v0.2.3-beta

## 1. Baselines and the release candidate

| Role | Commit | Notes |
|---|---|---|
| Accepted by GPT ("ACCEPTED – start the owner trial") | `e9c86a3` (candidate `beta-v023-candidate`) | v0.2.3-beta review package |
| Installed for the owner trial | `3f72b76c32ba26e93d200bff58c2d2cc25266abc` | e9c86a3 plus routing script 1.3.2 (RUN4-02) and the run-4 test hook. The hook sits inside `#if SD_TEST_BUILD`, so it isn't in the product. Pinned on branches `trial-v0.2.3` / `trial-v0.2.3-binaries`. DLL SHA-256 `1af10288…` |
| **v0.2.4 release candidate** | **`6a9a8ffa7db89584a2f47ff1c984a1fc1dcd6f60`** | Branch `beta-dev` (code identical to `v024-dev`). Later commits on `beta-dev` (`56c017f`) change only `docs/` |

Commits from v0.2.3 to v0.2.4 that touch code:

| Commit | Content |
|---|---|
| `8a69e02` | Owner-trial workflow updates T-02…T-08 |
| `0e591f4` | Fixes for the adversarial self-review, R24-1…R24-7 |
| `6a9a8ff` | W24-1: Windows relative paths. W24-2: clipboard-independent test |

The rest are docs-only trial-register commits. Full list: `commits-e9c86a3..6a9a8ff.txt`.

## 2. Why v0.2.4 exists, and the rule it overrides

The owner trial started on 5 Dec 2026. The owner found the workflow problems T-02…T-08 in the trial issue register (document 10).

- **Owner decision, 5 Dec:** "you can make the updates". He also approved a right-click pad menu.
- **Rule overridden:** this deliberately overrides GPT's v0.2.3 instruction "no new features … within this trial programme". It's recorded in the trial register and in `docs/PROGRAMME.md`.
- **Kept out of v0.2.4:**
  - T-01, opening Battery kits: a separate research item, not started.
  - The RME 512 test: still outstanding.
- **Rollback:** v0.2.3 stays pinned as the rollback.

## 3. Behaviour changes, from the user's side

| Trial item | Before (v0.2.3) | v0.2.4 |
|---|---|---|
| T-03, velocity sets | A plain drop of `X V1…X V15` filled 15 pads. Shift+drop stacked them on one pad, all at velocity 1–127, in drag order | **Plain drop:** files of one folder named `<key><sep>(V\|vel\|velo\|velocity)<sep?><n>` become one pad when they meet all of these: 2–16 members, distinct numbers, same folder. Layers are ordered V1…Vn and split evenly over 1–127; each velocity selects exactly one layer. Other files keep their drop order, one per pad. The drop summary names every grouped set and points to Undo. **Shift+drop on an empty pad:** layers in natural or velocity order, split evenly. **Shift+drop on a filled pad:** stacks, unchanged, and says so |
| T-05, drop on a filled pad | Replaced silently; Shift (add a layer) wasn't discoverable | Unchanged behaviour. While dragging over a filled pad, a hint shows "Replace (Shift: + layer)" / "+ Layer" |
| T-07, pad drag | Didn't exist | Click and drag a pad (6 px threshold) onto another pad: the target gets the source's whole content except its own MIDI note(s) and mute/solo. Samples, layers, settings, FX, routing and choke all come across. A plain click still plays; the audition is released when the drag starts |
| T-04, merge | Didn't exist | Shift while dropping a dragged pad: the source's layers are appended to the target, up to 16. Messages report a full or partly full target |
| T-08, multi-select | One pad | Ctrl+click toggles a pad; Shift+click selects a range. Selecting doesn't audition. The selection is always pruned to the visible 16/32/64 view |
| Right-click menu (new) | Right click = left click (played) | Pad menu: Copy pad, Paste pad (into all selected; one Undo step), Rename, Colour ▸, Mute, Solo, Output ▸ (Main, Out 2–17, buses; host-disabled outputs flagged), Choke group ▸, Split velocity evenly (Velocity-mode pads only), Clear. Acts on the selection if the clicked pad is in it, otherwise on that pad |
| T-06, Listen follow | On by default; turned itself back on whenever the editor opened | Off by default, stored in `ui-settings.json` in the user-data folder and shared by all instances. Listen/Learn events still flow when follow is off |
| T-02, 8.3 names | A dropped Windows short name (`381BBH~1`) became the pad name | `GetLongPathNameW` expands **only the file name**. The folders are kept exactly as given (W24-1) |
| Clear (new) | – | Empties the layers and keeps the pad and its note(s). This is the same state MIDI Learn creates (R24-1) |

Not changed:
- kit file format: `schemaVersion` and `Kit.cpp` unchanged;
- plugin state format;
- parameters and their IDs;
- engine, DSP, presets and archive code;
- routing script (1.3.2);
- cache and file-safety code.

Diff check:
```
git diff --stat 3f72b76 6a9a8ff -- core/src/Kit.cpp core/src/Presets.cpp core/src/Engine.cpp core/src/Audio.cpp \
     core/include/sd/Kit.h core/include/sd/Presets.h core/include/sd/Engine.h reaper/      -> (empty)
git diff 3f72b76 6a9a8ff -- plugin/src/Processor.cpp | grep ^@@
@@ -1,8 +1,12 @@                     (includes + GetLongPathNameW declaration)
@@ -836,32 +840,157 @@ bool Processor::saveKit …   (assignFiles / copyPadTo / pastePadTextToPads / editPads / preferences only)
```
`getStateInformation`, `setStateInformation`, `editKit` and the undo mechanism are untouched. Every new edit goes through the existing `editKit`: one undo step per action, with host parameters mirrored.

## 4. Files changed (code, 3f72b76 → 6a9a8ff)

```
 .github/workflows/m1.yml     |   3 +-   (TSan v024 job; host24 in the TSan host loop)
 CMakeLists.txt               |   5 +-   (version 0.2.4; DropRules.cpp; test_v024.cpp)
 core/include/sd/DropRules.h  |  33 ++++ (new)
 core/src/DropRules.cpp       | 111 ++++ (new: velocitySeriesKey, groupDroppedFiles, orderForLayers, splitVelocityEvenly)
 plugin/CMakeLists.txt        |   2 +-   (HostTestsV024.cpp)
 plugin/src/Editor.cpp        | 261 +++++ (pad grid gestures, hints, selection, menu, Listen preference)
 plugin/src/Editor.h          |  25 ++-
 plugin/src/HostTests.cpp     |   1 +    (Listen test enables follow explicitly: the default changed)
 plugin/src/HostTestsV024.cpp | 377 +++++ (new: 16 host tests)
 plugin/src/Processor.cpp     | 159 +++++ (assignFiles, copyPadTo, pastePadTextToPads, editPads, preferences, longPathName)
 plugin/src/Processor.h       |  16 +-
 tests/test_v024.cpp          | 120 +++++ (new: 8 core tests)
 tools/mutants.json           |  34 +++-  (M28–M31)
 13 files changed, 1118 insertions(+), 29 deletions(-)
```

One existing test was changed: `host` Listen-follow test. It now enables follow explicitly with `setListenFollows (true)`, because the owner changed the default. No other permanent regression was edited or removed.

## 5. Source diff

- `SamplerDudu-v0.2.4-source-diff-vs-trial-v0.2.3-3f72b76.patch`: everything except `docs/`, 74 KB.
- `SamplerDudu-v0.2.3-candidate-e9c86a3-to-trial-3f72b76.patch`: the run-4 delta already covered by the v0.2.3 acceptance (routing script 1.3.2, test hook), 14 KB.
- Repo: https://github.com/jpmscivil-svg/SamplerDudu/compare/3f72b76c32ba26e93d200bff58c2d2cc25266abc...6a9a8ffa7db89584a2f47ff1c984a1fc1dcd6f60
