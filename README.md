# Sampler Dudu

Pad-based VST3 sampler (one instance = whole kit) and its companion app Sample Library Dudu.
Design documents live in Google Drive ("Sampler Dudu - Product Design and Review").

**Status: pre-production.** This repository currently holds only **M0 validation material** – throwaway probes and
test scripts, not product code. Production implementation (M1) starts only after the owner's explicit approval.

- `m0/probe` – JUCE test plugins ("DuduProbe …", company DuduTest, code `Dutt`) and a portable standalone probe.
- `m0/reaper` – REAPER job scripts used in an isolated portable REAPER (never the owner's normal install).
- `m0/exp` – cloud experiments (Python / C++).
- `.github/workflows/m0-probes.yml` – builds the probes with the pinned production toolchain (JUCE 9.0.6 + MSVC) and runs pluginval.
