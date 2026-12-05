# Release-compatibility fixtures (C2)

Sampler Dudu has shipped six releases, and users have kits, host sessions and presets saved by every one of them.
`tests/data/compat_releases/<release>/` holds files written **by each release's own code**. The
`compat_releases` tests (`tests/test_compat_releases.cpp`) prove that the current core opens all of them without
losing or changing anything. If a future change breaks an old file, the suite fails.

| Release | Branch | Commit | Kit schema |
|---|---|---|---|
| v0.1.1 | release/v0.1.1 | 05dfa4507ff7c9de25922f0b523b8afe065cfa60 | 1 |
| v0.1.2 | release/v0.1.2 | 33a732531ae744ae11eb7ee91380002ce811e7d9 | 1 |
| v0.2.0 | release/v0.2.0 | 4101f668064f0e9adb675f9dd088620d063e5e0b | 2 |
| v0.2.1 | release/v0.2.1 | e78b88cdedb50194ceac4fbc9b6d439cce50a2b0 | 2 |
| v0.2.2 | release/v0.2.2 | c5b73472bcfc16f0be97b9a3474f39f616efc35f | 2 |
| v0.2.3 | release/v0.2.3 | e9c86a32fe0b9ef4edaa6174dea13d482ae868ac | 2 |

## Layout

| Path | What it is |
|---|---|
| `tests/compat_releases/CompatFixture.h` | The single definition of the fixture content. The generator (built against a release) and the tests (built against the current core) both include it, so the expected values are the values that were written. |
| `tools/compat_releases/generate.cpp` | The generator. It is compiled against one release's `core/` and writes that release's fixtures through its public API. |
| `tools/compat_releases/regenerate.sh` | Builds and runs the generator for one release. |
| `tools/compat_releases/make_manifest.py` | Writes `tests/data/compat_releases/MANIFEST.json`, or checks it with `--check`. |
| `tests/data/compat_releases/<release>/` | The committed fixtures. |
| `tests/data/compat_releases/MANIFEST.json` | For each release, the commit SHA and the sha256 of every file. |

## How to regenerate

Use JUCE 9.0.6 (commit 654bdbc7), which every release is built with. For each release, export its commit as a plain
tree and run the script into an empty folder:

```bash
git archive release/v0.2.3 | (mkdir -p /tmp/src-v0.2.3 && tar -x -C /tmp/src-v0.2.3)
JUCE_DIR=/path/to/JUCE-9.0.6 bash tools/compat_releases/regenerate.sh v0.2.3 /tmp/src-v0.2.3 /tmp/out-v0.2.3
diff -r /tmp/out-v0.2.3 tests/data/compat_releases/v0.2.3      # byte-identical
python3 tools/compat_releases/make_manifest.py --check
```

The script checks that `<release_src_dir>` really is that version, using `project(SamplerDudu VERSION …)` in its
CMakeLists.txt. It builds the generator from the release's own core source list in a scratch folder under `$TMPDIR`,
runs it, and deletes the scratch folder. It works offline (needs CMake and a C++20 compiler; Ninja is used if
present). Each release takes about a minute.

The output is byte-identical wherever and whenever it runs, for these reasons:

- The samples are synthesised with integer arithmetic only.
- Every sample's `"path"` is a fixed, deliberately missing location (`/compat-fixture/missing/<file>`), and the
  provenance archive is `/compat-fixture/portable/Old kit.dudukitz`. The build machine's paths never appear.
- The instance id and plugin state are fixed values.
- JSON, deflate (zlib inside JUCE) and the stored ZIP writer (fixed 1980-01-01 timestamps) are deterministic.
- `LC_ALL=C` and `TZ=UTC` are set anyway.

Only regenerate if the fixture definition itself changes, and that means changing `CompatFixture.h` and the tests
together. Never regenerate because a test fails: a failing test means the current code no longer reads what a
release wrote.

## What each fixture covers

Every release's folder holds the following files, all written by that release's code:

| File | Written by | Content |
|---|---|---|
| `kit.dudukit` | `saveKitFile` | See below. |
| `state.bin` | `encodeState` | The same kit, with instance id `compat-instance-<release>-été` and a non-trivial plugin state object (nested objects and arrays, null, non-ASCII text, an unknown `x_futurePlugin` key). |
| `expect.json` | the generator | The release name and commit, the instance id, the plugin state, and each sample's file hash and DUDU-PCM-2 digest as computed by the release's own decoder. |
| `samples/*.wav` | the generator | Four small synthetic WAVs: 16-bit mono 44.1 kHz, 24-bit stereo 48 kHz, 32-bit float mono 96 kHz and 16-bit stereo 44.1 kHz. The kit references them relatively (`"rel": "samples/…"`). |
| `pad.dudupad` (v0.2.0+) | `savePadPreset` | Pad 0 with its routing (`includeRouting = true`). |
| `chain.dudufx` (v0.2.0+) | `fxPresetToJson (fxPresetFromPad …)` | Pad 0's processing chain and voice filter. |
| `map.dudumap` (v0.2.0+) | `midiMapToJson (midiMapFromKit …)` | Every used pad's notes, under a non-ASCII map name. |
| `kit.dudukitz` (v0.2.0+) | `writeMonolith` | The kit plus the four samples, with real SHA-256 file hashes. |

The kit sets every field that the release serialises to a non-default value at least once:

- **Root:** name, layout, master level, voices, quality, round-robin reset note and library. From v0.2.0 also buses,
  master chain, macros and the high-quality render flag.
- **Pads, envelopes and notes:** every non-default layer selection mode the release knows, every random mode, gate play mode,
  choke group 16, output 16, and notes on channel 0 (any) as well as channels 1, 2, 10 and 16. Pad 0 and pad 127, the highest index, are used, and so is
  pad 64, the first beyond the v1 automation range. Pads 0, 64 and 127 have two or more layers.
- **Layers and samples:** start and end, fades, reverse, gain and tune at both ends of their ranges, and velocity
  ranges. v0.1.2+ adds an `"identity": "pending"` reference. v0.2.0+ adds velocity crossfades and probabilities.
  v0.2.2+ adds the sample `"origin"`.
- **v0.2.0+ processing:** enabled and disabled slots, an unknown block type, buses 0 and 7 (the highest), and
  macros 0 and 7. The macro targets cover the pad, bus, master-slot and pad-slot paths plus an unknown path, all
  within their ranges.
- **Unknown future fields** (`x_…`) are present at every object level that preserves them: the root, pads and layers,
  and from v0.2.0 also buses and processing slots. Envelopes, notes, samples, filters, pitch envelopes, macros and
  macro targets do not preserve unknown fields in any release, so they get none.
- **Non-ASCII names** appear in the kit, pads, buses, macro, map, library and unknown fields (Latin-1, Greek,
  Japanese, symbols).

The tests (`--filter compat_releases`, well under a second) check, for every release:

- **Manifest:** `MANIFEST.json` lists exactly the files present, with the right commit and sha256 for each.
- **Coverage:** the key paths found in `kit.dudukit` are exactly the release's serialised set, and every struct field
  is non-default somewhere.
- **Samples:** the current decoder accepts every sample and gives the same file hash and the same DUDU-PCM-2 digest
  as the release did.
- **In-memory values:** the kit, the host state, the pad preset, the processing preset, the MIDI map and the opened
  portable kit load with no fatal and no pad errors. Every struct field is compared with the definition, including
  unknown fields. The structs are checked directly, not a re-serialisation, so a field the reader stops reading is
  caught even though it would survive as an "unknown" field.
- **Write-back:**
  - Schema-2 files are written back byte for byte: kit file, host state, pad preset, processing preset, MIDI map
    and the portable kit's `kit.json`.
  - Schema-1 kit files and states are equal after the documented migration below.
  - A second load of the written copy gives the same values.

Thirteen mutants in `tools/mutants.json` (M32–M44, `"filter": "compat_releases"`) guard the read paths these files
rely on. Run them with `python3 tools/mutate.py <repo> <scratch> --juce <JUCE>`.

## Documented migration differences

These are the only differences the tests accept between what a release wrote and what the current version reads or
writes back:

1. **Schema 1 to 2 (kit files and host states from v0.1.1 and v0.1.2).** `schemaVersion` becomes 2, and every pad
   gains `"bus": -1` (direct to its output, which is how v1 played it). No other key is added, removed or changed. The
   other v2 fields are written only when they differ from their "no effect" defaults.
2. **Routing manifest in host states from v0.1.1 and v0.1.2.** This is the uncompressed `DUDU-ROUTING-V1` block for
   the REAPER script. It is regenerated in the current format (track numbering, colours from the pad, `"sources"`)
   when the state is saved again. The kit and plugin state inside are unaffected. From v0.2.0 the manifest is
   unchanged and the whole state is byte-identical.
3. **Pad presets (all versions, load behaviour).** A layer's relative path becomes an absolute path next to the
   preset when the stored absolute path does not exist. The relative path is then cleared. Notes, mute and solo are
   never taken from a preset. Writing the preset back from its stored references gives the original bytes.
4. **Portable kits (all versions, load behaviour).** Layers point at the extracted copies in the cache and record
   their provenance (`originArchive`, `originEntry`). Writing the kit back the way the archive stores it (relative
   entry names, no provenance) gives the original `kit.json` bytes.

## Out of scope

- Rendered audio comparisons. Audio rendering is covered by `tests/data/golden*` and `compat_v010`.
- Plugin-level host state, meaning the plugin wrapper's own parameters around `encodeState`.
- Releases after v0.2.3.
- Files written by Sample Library Dudu, beyond the `library` namespace, which is preserved verbatim.
- Collected folders (`collectKit`). Their output is a `.dudukit` plus copied samples, already covered by the kit
  fixture.
- Backups and recovery (`saveKitWithBackups`, `.bak`), and the preset index. These files are local to one machine
  and are not exchanged between versions.
