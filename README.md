# Sampler Dudu

Pad sampler (VST3) for drum kits – one instance holds the whole kit, with reliable recall in REAPER.
Companion app Sample Library Dudu comes later.

**Status:** v0.1.0 (M1) development build under independent review. Do not use in real projects yet.

## What changed in v0.1.0
First playable kit: pads, layers, envelopes, choke groups, 17 stereo outputs, kit files by reference with
missing/changed-sample handling, host recall, MIDI Listen/Learn, initial front panel. Full list: `CHANGELOG.md`.

## Build
Pinned toolchain: JUCE 9.0.6 (`654bdbc`), CMake ≥ 3.22, Visual Studio 2022 17.14 (Windows) or GCC 13 (Linux).
```
git clone --depth 1 --branch 9.0.6 https://github.com/juce-framework/JUCE.git JUCE
cmake -S . -B build -DSD_BUILD_PLUGIN=ON          # Windows: add -A x64
cmake --build build --config Release --target SamplerDudu_VST3 sd_tests SamplerDuduHostTests
```
Tests: `sd_tests` (core), `SamplerDuduHostTests` (processor/editor harness). CI: `.github/workflows/m1.yml`.

## Documents
- `docs/ARCHITECTURE.md` – architecture and algorithms as built
- `docs/SRC.md` – sample-rate conversion design and measurements (spec amendment)
- `docs/FINDINGS.md` – permanent findings register
- `docs/M1-GATES.md` – every acceptance criterion with its status
- `docs/INSTALL.md` – install and removal
- `m0/` – M0 experiments and evidence (preserved unchanged)

## M0 material (preserved)
Design documents live in Google Drive ("Sampler Dudu - Product Design and Review").
- `m0/probe` – JUCE test plugins ("DuduProbe …", company DuduTest, code `Dutt`) and a portable standalone probe.
- `m0/reaper` – REAPER job scripts used in an isolated portable REAPER (never the owner's normal install).
- `m0/exp` – cloud experiments (Python / C++).
- `.github/workflows/m0-probes.yml` – builds the probes with the pinned production toolchain (JUCE 9.0.6 + MSVC) and runs pluginval.
