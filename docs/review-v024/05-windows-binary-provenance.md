# 05 – Windows binary provenance and SHA-256

| Item | Value |
|---|---|
| Product | **Sampler Dudu v0.2.4**, VST3, production identity. Company "Dudu", code `SDud`, bundle `Sampler Dudu.vst3`. Unchanged since v0.2.0, so REAPER projects reload it |
| Source | `6a9a8ffa7db89584a2f47ff1c984a1fc1dcd6f60` (branch `beta-dev`) |
| Built by | GitHub Actions run **47549317773**, job 145765107651 "Windows VST3 (JUCE 9 + MSVC, static CRT), tests, pluginval 10". Runner image `win22 20261129.381.1` |
| Toolchain | JUCE 9.0.6 (`654bdbc7a9db0dae90849b44abe91f339e9f0768`); Visual Studio Enterprise 2022 17.14.45; CMake 3.31.6; static CRT |
| Published | Commit `c47c18749930abb13b85d483b7f8d167aafd3b19`: "M1 results, run 47549317773 from 6a9a8ff…". First published on `binaries-beta-dev`, which the next `beta-dev` CI run overwrites. **Pinned permanently on branch `trial-v0.2.4-binaries`**; the source is pinned on `trial-v0.2.4` (`6a9a8ff`) |
| **`SamplerDudu-v0.2.4-VST3-Windows.zip`** | SHA-256 **`42645fae085cd0653c2117032b29b87376f7cd2030480896ef0bf7aef9364b05`** |
| **`Sampler Dudu.vst3`** (the DLL in `Contents\x86_64-win\`) | SHA-256 **`1c728a39434dbfcfefe67afd0214312c59daa2040160193e6d4dd497de13ca8d`**, 10,378,752 bytes |
| Test identity (CI only, not for the owner's REAPER) | `Sampler Dudu Test.vst3` `e65a5611…`, in a separate `…-TESTONLY` folder |

## How the hashes were checked (three independent places)

1. **CI computed them during the build.** The Windows job log uses PowerShell `Get-FileHash … SHA256`:
   ```
   1c728a39434dbfcfefe67afd0214312c59daa2040160193e6d4dd497de13ca8d  Sampler Dudu.vst3
   42645fae085cd0653c2117032b29b87376f7cd2030480896ef0bf7aef9364b05  SamplerDudu-v0.2.4-VST3-Windows.zip
   ```
2. **The published `SHA256SUMS.txt`** in `binaries-beta-dev` `c47c187` has the same values (file included).
3. **Recomputed independently.**
   - Steps: `git archive c47c187 windows` → unzip → `sha256sum`.
   - Result: zip `42645fae…`, DLL `1c728a39…`, 10,378,752 bytes.
   - The product DLL contains no "Sampler Dudu Test" strings.

## Binary checks in CI

- **Hygiene** (`HYGIENE-windows.txt`): "product binary: no test-hook strings (autoload.dudukit, m1_test_, bench.txt)".
- **Dependencies** (`DEPENDENCIES-windows.txt`, from `dumpbin`): Windows system DLLs only. No MSVC runtime DLL, because the CRT is static.
- **Pluginval 1.0.4, strictness 10:** `SUCCESS` (full log included).
- **Binary host** (`windows-binary-host.jsonl`): the real DLL loaded by a host harness. 7/7 ok:
  - bundle loads with the frozen identity and outputs (`name "Sampler Dudu", manufacturer "Dudu", version "0.2.4"`);
  - 393 hosted parameters match the frozen list, plus 1 bypass;
  - state round trip renders bit-identically, whatever the block size;
  - host automation of level and cutoff reaches the sound;
  - multiple instances on separate threads don't interfere;
  - editor open/close and instance churn;
  - shutdown.

Provenance files are in `provenance-v0.2.4-windows.zip`: BUILD.txt, SHA256SUMS.txt, TOOLCHAIN, DEPENDENCIES, HYGIENE, the pluginval log and the binary-host jsonl.
