# Sampler Dudu v0.1.0 – install and removal (Windows, VST3)

**Status:** M1 development build for independent review. Not a release. 64-bit Windows 10/11, VST3 hosts (tested target: REAPER).

## What is in the zip
- `Sampler Dudu.vst3` – the plugin bundle (static C runtime; no installer, no registry entries, no other files).
- `INSTALL.md` – this file.

The bundle name has no version on purpose: a later version replaces it in place, so projects keep loading it
(the VST3 identity – company "Dudu", plugin code `SDud` – never changes). The version is in the zip name and in the
plugin's title bar.

## Install for testing (recommended for v0.1.0: isolated REAPER only)
1. Close the isolated test REAPER (`Documents\SamplerDudu-M0\Reaper\reaper.exe`).
2. Unzip and copy the folder `Sampler Dudu.vst3` into `Documents\SamplerDudu-M0\plugins\m1\`.
3. In the isolated REAPER: Options › Preferences › Plug-ins › VST › add that folder to the VST3 path if it is not
   there yet, then "Re-scan". Insert **Sampler Dudu (Dudu)** on a track.
4. Your normal REAPER is not affected: it never scans that folder.

## Install for everyday use (later releases)
Copy `Sampler Dudu.vst3` into `C:\Program Files\Common Files\VST3\` (needs administrator rights) and re-scan in the host.

## Remove
Delete the `Sampler Dudu.vst3` folder from where you copied it, then re-scan in the host. The plugin writes no
settings files of its own. Kits you saved (`*.dudukit`) and your samples are yours and are never touched.

## Files the plugin writes
- Only `.dudukit` files you save yourself (written to a temporary file first, then swapped in; the previous version is
  kept next to it as `.dudukit.bak`).
- Samples are never modified. Start/end, fades, reverse, gain and tune are stored in the kit (non-destructive).
