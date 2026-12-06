# Sampler Dudu v0.2.3 – owner trial configuration (GPT-V023-05)

GPT verdict on v0.2.3-beta: **ACCEPTED – start the two-week owner trial.**
- No new features, no architecture changes, no Sample Library Dudu work during the trial.
- Every existing release gate and permanent regression is kept (§7).

## 1. What is installed (pinned)

| Item | Value |
|---|---|
| Plugin | **Sampler Dudu v0.2.3** VST3, production identity (company "Dudu", code `SDud`, bundle `Sampler Dudu.vst3`). The test identity (`Sampler Dudu Test.vst3`) is **not** installed in the normal REAPER |
| Plugin source | commit `3f72b76c32ba26e93d200bff58c2d2cc25266abc` (beta-dev). Its production code is identical to the accepted candidate `cccc35d` / `e9c86a3`: the only plugin change is inside `#if SD_TEST_BUILD` (the run 4 Stop-all test hook), which is compiled out of the production identity |
| Build | GitHub Actions run 46512490892, all jobs green (core, sanitizers, TSan host, mutation 27/27, Linux plugin, Windows VST3 + tests + pluginval 10). Published on `binaries-beta-dev` commit `5641d13`, preserved by the branch `trial-v0.2.3-binaries` (never force-pushed) |
| `SamplerDudu-v0.2.3-VST3-Windows.zip` | SHA-256 `dcf5c40ddf7cc47ada419094ad502e1a9f42b64b9bfaafdd6de1e61feaa86736` |
| `Sampler Dudu.vst3` (the DLL in `Contents\x86_64-win\`) | SHA-256 `1af10288fa900488d3484cc8a517114da8b4cfd54898160f3c58d3d27cadac3d`, 10,330,624 bytes |
| Routing script | `SamplerDudu_RoutingSync.lua` **1.3.2** from the same commit `3f72b76`; SHA-256 `84d816b4c4909c6ea3a8066163201355611c100b4afadc9f8757916554e23393` |
| Trial documents | this file and `docs/trial/ISSUES.md`, branch `trial-v0.2.3` |

The trial bundle `SamplerDudu-v0.2.3-trial.zip` holds the plugin zip, the script, this file and `SHA256SUMS.txt`.

**Notes**
- Windows builds are not bit-reproducible: the accepted candidate build (run 46491024005, DLL `0b6c40b2…`) and this build
  differ in bytes, not in production source. This build passed the same CI gates.
- REAPER run 4 used the build from run 46506640361, whose production source is also identical.
- The `INSTALL.md` inside the plugin zip still has the heading "v0.2.0-beta". This is cosmetic. Its install and removal steps are correct, and this file replaces it for the trial.

## 2. Install into the normal REAPER (studio PC) – only with Joao's approval

This is the first change to the normal REAPER. Nothing in it is overwritten.
1. Close REAPER.
2. Check the zip's SHA-256 against §1, then unzip it.
3. Copy the folder `Sampler Dudu.vst3` into `C:\Program Files\Common Files\VST3\`. Windows asks for administrator approval.
4. Start REAPER. Open Options › Preferences › Plug-ins › VST and click **Re-scan**.
5. Create the folder `%APPDATA%\REAPER\Scripts\SamplerDudu\` and copy `SamplerDudu_RoutingSync.lua` into it.
6. Open Actions › Show action list › New action › **Load ReaScript…** and choose that file.
7. Check the install:
   - On a new track in a **new** project, insert "Sampler Dudu (Dudu)". The title bar must read v0.2.3.
   - Run the script once on that track. It reports what it created and verifies the result.

Projects:
- Use Sampler Dudu in new projects, or in a *Save As* copy of an existing one.
- Finished projects and their Battery / RS5K tracks are not changed.
- Keep REAPER's automatic `.rpp-bak` backups on (REAPER default).

## 3. Rollback

| Situation | Action | What is kept |
|---|---|---|
| Sampler Dudu misbehaves in one project | Return to the *Save As* original, or use Battery / RS5K there, as before the trial | Kits and samples are never modified. The project keeps the plugin state |
| A trial correction (v0.2.3.x) misbehaves | Reinstall v0.2.3 from this bundle (§2 steps 1–4; replace the folder) | Same VST3 identity and bundle name, so projects reload it. With every correction I state whether projects saved with it open in v0.2.3 |
| Remove completely | 1. Close REAPER and delete `C:\Program Files\Common Files\VST3\Sampler Dudu.vst3`.<br>2. Re-scan.<br>3. In the action list, remove "SamplerDudu_RoutingSync".<br>4. Optional: delete `%APPDATA%\REAPER\Scripts\SamplerDudu\` and `%APPDATA%\Sampler Dudu\` (preset index, saved presets, monolith cache) | Projects show the plugin as offline, and REAPER keeps its state. Reinstalling restores it. Tracks and sends made by the script are ordinary REAPER tracks |

The stable rollback version is always the last pinned trial build. It is never deleted or force-pushed: branches
`trial-v0.2.3` and `trial-v0.2.3-binaries` (git tags cannot be pushed from this environment), plus the Drive copy of the bundle.

## 4. RME 512 validation (early trial, studio PC)

- **Environment:** the isolated portable REAPER (`Documents\SamplerDudu-M0\Reaper`), the test identity only, and the existing `reaper.ini.manual_asio`.
- **Driver settings:** RME MADIface USB at its current panel buffer, 512. The RME panel and the normal REAPER are **not** touched.
- **Job:** the run 4 launcher, pass 2 (`m1_driver`). Pass 2 runs only where `reaper.ini.manual_asio` exists, which means the studio PC.
- **Scenarios:** driver_only, dense64, beta_chains, bursts64, and dense64 with the editor open, 25 s each.
- **Owner action:** be at the studio PC with the Claude desktop app open and say so. The run takes about 20 minutes unattended.
- **Reporting:** device underruns are reported separately from plugin processing time, as for run 4. No claim of glitch-free real-time operation is made from processing time alone.
- **Also recorded:** any main-thread stall, for GPT-V023-04.

## 5. Owner involvement

Joao uses Sampler Dudu to make music. He does not run QA. When something goes wrong:
- He tells Claude in one sentence: what happened and in which project.
- For a crash or hang, he keeps the project as it is (does not resave it).

Claude records it in `docs/trial/ISSUES.md`, reproduces it, and classifies it.

## 6. Changes during the trial

- **Only confirmed defects that materially compromise normal use are corrected.** Examples: a crash, a hang, wrong or missing audio, a project that does not recall, routing that breaks.
- Theoretical risks, wording and workflow friction are recorded for the release assessment and not fixed during the trial, unless they block use.
- Every correction is handled the same way:
  - a regression test first fails on the trial build;
  - every existing gate passes again;
  - a new pinned branch `trial-v0.2.3.N` (+ `-binaries`);
  - the previous pinned build remains the rollback.

## 7. Release gates kept (unchanged)

- **CI on every build:**
  - core and host suites (Linux/Windows), ASan/UBSan;
  - TSan (lifetime, v011, soak, v022, v023, host transactions);
  - mutation testing;
  - Lua routing suite;
  - binary host;
  - pluginval 10 on both platforms;
  - callgrind ratio ≤ 1.05.
- **Release gates still open** (`docs/review-beta/05`, `docs/review-v023/02`):
  1. R-SRC-HI;
  2. studio driver at 64 / 128 (the RME panel is set by Joao);
  3. listening;
  4. T-Z03 (second Windows account, needs approval);
  5. owner routing tests T-R01 / T-R08;
  6. ★ the two-week sampler trial;
  7. M5 (migration fixtures, documentation, installer);
  8. B-01…B-08 benchmark, if wanted.
- **Also:** disk-full on Windows (register #10) and reference-safe cache cleanup (#17).

## 8. End of the trial

A release-readiness assessment is prepared against §7 and contains:
- every gate with its status and evidence;
- the trial register summary;
- GPT-V023-01…04 re-assessed with the trial evidence;
- a recommendation on whether Sampler Dudu replaces Battery / RS5K.

## 9. v0.2.4 during the trial (owner decision, 5 Dec 2026)

Joao approved workflow updates (T-02…T-08 plus a right-click pad menu) during the trial. This overrides GPT's no-new-features trial rule. v0.2.3 (§1) stays the pinned rollback.

| Item | Value |
|---|---|
| Source | `beta-dev` at commit `6a9a8ffa7db89584a2f47ff1c984a1fc1dcd6f60` (also branch `v024-dev`) |
| Build | CI run 47549317773, all jobs green; binaries in `binaries-beta-dev` at commit `c47c187` |
| `SamplerDudu-v0.2.4-VST3-Windows.zip` | SHA-256 `42645fae085cd0653c2117032b29b87376f7cd2030480896ef0bf7aef9364b05` |
| `Sampler Dudu.vst3` (DLL) | SHA-256 `1c728a39434dbfcfefe67afd0214312c59daa2040160193e6d4dd497de13ca8d`, 10,378,752 bytes |
| Review | adversarial self-review `docs/review-v024/10`; core 153/153, host 68/68 (Linux and Windows), mutants M28–M31 |

**Install** on the studio PC. The DLL is already staged in `Documents\SamplerDudu-M0\v0.2.4\`.
1. Close REAPER.
2. Copy `Sampler Dudu.vst3` from that folder over `C:\Program Files\Common Files\VST3\Sampler Dudu.vst3`. Windows asks for admin approval.
3. Start REAPER. The title must read v0.2.4.

**Rollback:** do the same with `Documents\SamplerDudu-M0\v0.2.3-rollback\Sampler Dudu.vst3`. That is the v0.2.3 DLL `1af10288…`, the build pinned in §1.
- Projects reload with either version: same plugin identity, and the kit format is unchanged.
- The routing script is unchanged (1.3.2).

## 10. v0.2.5: ACCEPTED by GPT for controlled installation (6 Dec 2026)

v0.2.4 is **superseded and must not be installed**. v0.2.5 changes only N24-1 and GPT-V024-01 (`docs/review-v025/62`).

| Item | Value |
|---|---|
| Source | `28ec5af19366cf6625608dc650765e4a25e5d9a2`, branch `trial-v0.2.5` |
| Build | CI run 47582833335, all jobs green; binaries pinned on `trial-v0.2.5-binaries` (`5c59f5b`) |
| `SamplerDudu-v0.2.5-VST3-Windows.zip` | SHA-256 `2059d11361b3655a8a0af1445c178f3521b03234071fbe0e97a71917a979c6ee` |
| `Sampler Dudu.vst3` (DLL) | SHA-256 `441ac3143ccdec20ed6f1ab93456e48b781a3d29b8ab8d7799347775834457b2`, 10,378,752 bytes |
| Rollback | v0.2.3 DLL `1af10288…` (§1), unchanged |

**Install** only after GPT accepts and the owner approves. Follow `docs/review-v025/62` §8: REAPER closed, hash check, copy, project recall check, gesture check, and the RME 512 test, all in the same session.

**GPT verdict (6 Dec 2026):** ACCEPTED FOR CONTROLLED INSTALLATION, source `28ec5af`. N24-1 and GPT-V024-01 are closed and the review fixes are accepted. No further development or review cycle.
Installation runs when the studio PC is available **and** the owner authorises it:
1. Stage the pinned DLL.
2. Hash the staged v0.2.5 DLL and the v0.2.3 rollback DLL.
3. Keep an untouched copy of the trial project.
4. Close REAPER and replace the DLL.
5. Check recall, sample identity, routing and automation.
6. Check mouse gestures, Round robin layering, velocity-series drops and unmapped pads.
7. Save and reopen the project.
8. Run the RME 512 test, with the driver configuration unchanged.
9. Record the results and continue the trial.

On a material failure: preserve the evidence and roll back to v0.2.3. v0.2.4 stays superseded.
