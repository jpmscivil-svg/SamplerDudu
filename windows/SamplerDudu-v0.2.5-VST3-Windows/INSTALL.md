# Sampler Dudu v0.2.0-beta – install and removal (Windows, VST3)

**Status:** this is a feature-complete beta candidate for independent review. It is not a release.
- Platform: 64-bit Windows 10/11, in VST3 hosts. The tested host is REAPER.
- Before release, the gates in the review package (`05`) still have to pass.

## What is in the zip
- `Sampler Dudu.vst3`: the plugin bundle. It uses the static C runtime and has no installer and no registry entries.
- `INSTALL.md`: this file.

The bundle name has no version on purpose. A later version replaces it in place, so projects keep loading it.
- The VST3 identity never changes: company "Dudu", plugin code `SDud`.
- Parameters are only ever appended. v0.1.x projects open unchanged, as checked in REAPER run 3.
- The version is shown in the zip name and in the plugin's title bar.

## Install for testing (recommended for the beta: isolated REAPER first)
1. Close the isolated test REAPER (`Documents\SamplerDudu-M0\Reaper\reaper.exe`).
2. Unzip the archive. Copy the folder `Sampler Dudu.vst3` into `Documents\SamplerDudu-M0\plugins\m1\`, replacing the old one.
3. In the isolated REAPER, open Options › Preferences › Plug-ins › VST and click "Re-scan".
4. Optional: install the REAPER companion script `SamplerDudu_RoutingSync.lua` from the source zip (`reaper/`).
   Use Actions › Show action list › New action › Load ReaScript.

## Install for everyday use (after the beta is approved)
1. Copy `Sampler Dudu.vst3` into `C:\Program Files\Common Files\VST3\`. This needs administrator rights.
2. Re-scan in the host.

## Remove
1. Delete the `Sampler Dudu.vst3` folder.
2. Re-scan in the host.
3. Optional: delete `%APPDATA%\Sampler Dudu\` (preset index, presets you saved there, the monolith cache).

The plugin never touches your kits and samples.

## Files the plugin writes
- **Samples are never modified.** Edits are stored in the kit (non-destructive), including:
  - start/end and fades;
  - reverse, gain, normalise and tune;
  - filter and envelopes.
- **Kits you save** (`.dudukit`). Each save is written to a temporary file and then swapped in. It also keeps:
  - the previous version as `.dudukit.bak`;
  - up to 10 rolling backups in `.dudu-backups\<kit name>\` next to the kit.
- **Presets you save:** `.dudupad`, `.dudufx` and `.dudumap`, in the folder you choose. The default is
  `%APPDATA%\Sampler Dudu\Presets`.
- **Collected kit folders and portable `.dudukitz` files**, only when you ask for them. The originals are copied, never moved.
- **`%APPDATA%\Sampler Dudu\preset-index.json`:** favourites, recent presets and tags.
- **`%APPDATA%\Sampler Dudu\Monolith cache\`:** samples extracted from `.dudukitz` kits. It is safe to delete; it is
  re-created when needed.
- **Rendered pads** ("Render pad to a new WAV file…"), only to a new file name you choose. Existing files are never overwritten.
