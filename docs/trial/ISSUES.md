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
| T-02 | 5 Dec | Workflow friction | A dropped sample got the pad name "381BBH~1" (Windows 8.3 short name) instead of its real file name | Icon Kit 2025 export, 18 files dropped on pad 1 | Cosmetic | Observed, not yet reproduced | – | **v0.2.4**: 8.3 names expanded on drop (Windows) | Fixed in v0.2.4 (owner-approved, outside the GPT trial rule) |
| T-03 | 5 Dec | Workflow friction | Velocity sets ("ClosedHH Garage 1 V1…V15") dropped together become 15 separate pads; expected one pad with velocity layers | own sample folder | **Blocks use** for multi-velocity samples: Shift+drop stacks them on one pad but every layer keeps velocity 1–127, so all 15 play at once; splitting needs 15 manual VEL LOW/HIGH edits; layer order follows the drag order, not V1…V15 | Confirmed (code: `assignFiles` adds layers at 1–127 and doesn't sort) | v0.2.3 | **v0.2.4**: plain drop groups V1…Vn onto one pad (velocity split evenly); Shift+drop on an empty pad splits; Split velocity in the pad menu | Fixed in v0.2.4 (owner-approved, outside the GPT trial rule) |
| T-04 | 5 Dec | Workflow friction | Wants to drag one pad onto another to merge its sample(s) into that pad as layers and free the source pad | – | Annoying (workaround: on the target pad, + Layer and pick the other file, then Remove the source pad's layer) | Not a defect: pad-to-pad drag doesn't exist (only Copy pad / Paste pad, which replaces) | – | **v0.2.4**: drag a pad + Shift = merge as layers | Fixed in v0.2.4 (owner-approved, outside the GPT trial rule) |
| T-05 | 5 Dec | Workflow friction | Dragging a sample onto a pad that already has one replaced it instead of adding a layer | – | Annoying: adding a layer needs Shift while dropping, which isn't discoverable (no hint on screen) | Not a defect (by design: plain drop replaces, Shift+drop adds); discoverability gap | v0.2.3 | **v0.2.4**: hint over a filled pad while dragging ("Replace (Shift: + layer)"); stacking is reported | Fixed in v0.2.4 (owner-approved, outside the GPT trial rule) |
| T-06 | 5 Dec | Workflow friction | During playback the right-hand pad panel jumps to every struck pad; distracting, and possibly costs graphics. Highlighting the struck pads is enough | – | Annoying (workaround: switch off **Listen**, bottom left; resets to on each time the window opens) | Not a defect: Listen is on by default (design decision); it only runs while the editor is open and never touches the audio thread | v0.2.3 | **v0.2.4**: Listen follow off by default, remembered | Fixed in v0.2.4 (owner-approved, outside the GPT trial rule) |
| T-07 | 5 Dec | Workflow friction | Left click plays a pad (good). Wanted: left-click-and-hold drags the pad; dropping it on another pad copies everything except the MIDI note into that pad. Right click currently does the same as left click | – | Annoying | Not a defect: pad-to-pad drag doesn't exist | v0.2.3 | **v0.2.4**: drag a pad onto another = copy except its note and mute/solo | Fixed in v0.2.4 (owner-approved, outside the GPT trial rule) |
| T-08 | 5 Dec | Workflow friction | Shift+click (or similar) should select several pads, to mute/solo them together and set colour etc. | – | Annoying | Not a defect: single-pad selection only | v0.2.3 | **v0.2.4**: Ctrl/Shift multi-select; right-click menu acts on the selection | Fixed in v0.2.4 (owner-approved, outside the GPT trial rule) |

Owner decision, 5 Dec 2026: "you can make the updates". Workflow changes T-02…T-08 plus the right-click menu go into v0.2.4 during the trial.
This deliberately overrides GPT's no-new-features rule. v0.2.3 stays the pinned rollback.

## Planned trial activities
| Activity | When | Status |
|---|---|---|
| Install into the normal REAPER (after approval) | Day 1, studio PC | Pending approval |
| RME 512 pass (isolated REAPER, `TRIAL.md` §4) | First studio session | Pending |
| RAM comparison: same kit in Battery and Sampler Dudu (Task Manager, REAPER 7.86, RME ASIO) | 5 Dec 2026 | **Done**: REAPER empty 103.8 MB; + Battery 4 empty 356.8 MB (+253); + Icon Kit 2025 (19 cells) ≈ 355–362 MB; + Sampler Dudu with the same 18 files 391.6 MB (≈ +30–37). Sampler Dudu ≈ 7–8× lighter for this one-shot kit. One kit, readings ±5 MB |
| CPU comparison: same 18/19 samples, every note on every 8th at 120 BPM (stress pattern), REAPER Performance Meter FX CPU, RME ASIO 512 | 5 Dec 2026 | **Done**: Sampler Dudu 0.07 %, Battery 4 0.06–0.07 % (Battery hit its 32-voice cap: 30/32). Both negligible at 512; no meaningful difference. Battery's track meter showed no signal (its output routing in Icon Kit), but its voices were active |
| Release-readiness assessment (`TRIAL.md` §8) | End of the trial | – |
