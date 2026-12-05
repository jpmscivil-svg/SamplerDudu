# Sampler Dudu v0.2.3 – trial issue register

Trial build: v0.2.3 (§1 of `docs/TRIAL.md`). Started: 5 Dec 2026 (Joao installed it himself on the studio PC). Ends: 19 Dec 2026.
Install note: the DLL was copied as a single file `C:\Program Files\Common Files\VST3\Sampler Dudu.vst3` (not the bundle folder). REAPER loads it; tidy into the bundle layout at the next convenient moment.

Joao reports in one sentence in chat; Claude fills in the row, reproduces and classifies.

**Category:** Crash · Hang · Incorrect audio · Missing samples · Project recall · Routing · CPU performance · Workflow friction
**Severity:**
- **Blocks use:** the session can't continue, or the audio or data is wrong.
- **Annoying:** there is a workaround.
- **Cosmetic.**

**Kind:** Confirmed defect (reproduced) · Not reproduced · Theoretical · Not a defect
**Action:**
- Fix in trial: only a confirmed defect that blocks use (`TRIAL.md` §6).
- Release assessment.
- None.

| # | Date | Category | What happened (owner's words) | Project / kit | Severity | Kind | Reproduced on | Action | Status |
|---|---|---|---|---|---|---|---|---|---|
| T-01 | 5 Dec | Workflow friction | "It doesn't open Battery kits – it should" | Icon Kit 2025 (.nbkt) | Annoying (workaround: Battery › Save Kit with Samples, then drag all files onto pad 1; cell layout and settings are lost) | Not a defect (missing capability) | – | Release assessment. Option: separate Battery-kit converter outside the plugin, after checking whether the .nbkt format can be read reliably. No plugin feature during the trial | Open |
| T-02 | 5 Dec | Workflow friction | A dropped sample got the pad name "381BBH~1" (Windows 8.3 short name) instead of its real file name | Icon Kit 2025 export, 18 files dropped on pad 1 | Cosmetic | Observed, not yet reproduced | – | Release assessment: find which drag path delivers short names and expand them | Open |

## Planned trial activities
| Activity | When | Status |
|---|---|---|
| Install into the normal REAPER (after approval) | Day 1, studio PC | Pending approval |
| RME 512 pass (isolated REAPER, `TRIAL.md` §4) | First studio session | Pending |
| RAM comparison: same kit in Battery and Sampler Dudu (Task Manager, REAPER 7.86, RME ASIO) | 5 Dec 2026 | **Done**: REAPER empty 103.8 MB; + Battery 4 empty 356.8 MB (+253); + Icon Kit 2025 (19 cells) ≈ 355–362 MB; + Sampler Dudu with the same 18 files 391.6 MB (≈ +30–37). Sampler Dudu ≈ 7–8× lighter for this one-shot kit. One kit, readings ±5 MB |
| Release-readiness assessment (`TRIAL.md` §8) | End of the trial | – |
