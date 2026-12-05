# 07 – Installation and rollback verification

## What's installed now, and what's staged

| | Status | Evidence |
|---|---|---|
| v0.2.3 in the owner's normal REAPER (studio PC) | **Installed on 5 Dec by the owner and seen working** | On 5 Dec Claude saw the plugin window title "SAMPLER DUDU v0.2.3" in the owner's REAPER, by screenshot, during the Battery comparison. The owner copied the **DLL file** itself (not the bundle folder) into `C:\Program Files\Common Files\VST3\Sampler Dudu.vst3`. REAPER loads it; the layout is to be tidied |
| v0.2.4 DLL staged on the studio PC | **Staged, not installed** | Written by Claude on 5 Dec to `Documents\SamplerDudu-M0\v0.2.4\Sampler Dudu.vst3`. The device reported the file as written, with size **10,378,752 bytes**, which matches the release DLL (`1c728a39…`) |
| v0.2.3 rollback DLL staged | Staged | `Documents\SamplerDudu-M0\v0.2.3-rollback\Sampler Dudu.vst3`. It's the trial DLL `1af10288…`, 10,330,624 bytes, from `trial-v0.2.3-binaries` |
| v0.2.4 installed into the owner's REAPER | **Not done / not verified** | The owner hasn't reported installing it. Claude can't write to Program Files (that needs admin rights). The studio PC was offline while this package was prepared, so the staged files couldn't be hashed on the device |

## Install procedure (`docs/TRIAL.md` §9)

1. Close REAPER.
2. Copy `Documents\SamplerDudu-M0\v0.2.4\Sampler Dudu.vst3` over `C:\Program Files\Common Files\VST3\Sampler Dudu.vst3`. Windows asks for admin approval.
3. Start REAPER. The plugin title must read **v0.2.4**.

There's no rescan and no new plugin identity: same VST3 class ID, name and parameters, so existing project tracks pick it up.

## Rollback procedure

Repeat the same steps with `Documents\SamplerDudu-M0\v0.2.3-rollback\Sampler Dudu.vst3`. Then:
- **Projects saved with v0.2.4 open in v0.2.3.** Document 06, run 4: state recall and the moved kit are identical, including grouped velocity pads, learned notes on cleared pads, round-robin layers, mute and routing.
- **Leftover preference file:** `ui-settings.json` stays behind and v0.2.3 ignores it. In v0.2.3 the Listen follow is on again each time the editor opens (old behaviour).
- **Stable pins** (none of these are force-pushed):
  - v0.2.3: branches `trial-v0.2.3` and `trial-v0.2.3-binaries`.
  - v0.2.4: branches `trial-v0.2.4` (source `6a9a8ff`) and `trial-v0.2.4-binaries` (`c47c187`).
  - These pins were created on 5 Dec while this package was prepared, because a new `beta-dev` CI run (C2 fixtures, below) would otherwise have overwritten `binaries-beta-dev`.

## Verification still to do (owner present, about 5 minutes)

1. Install it and check the title shows v0.2.4.
2. Open an existing trial project: the kit loads, the samples show ok, routing is unchanged.
3. Save, close, reopen: everything recalls.
4. Optional: roll back to v0.2.3 and reopen the same project.

These steps need the studio PC online, and they can be bundled with the outstanding RME 512 test (document 09).
