# 05 – Changelog v0.2.2-beta → v0.2.3-beta

Corrective only. No new features; the architecture is unchanged.

## REAPER companion script 1.3
- Verification is a final read-only inspection of the actual project (`M.inspect`), not derived from the plan
  (GPT-V022-02).
- Duplicated tagged output tracks and a short instrument channel count block verification.
- A prerequisite that is not approved blocks creation.
- Every final message comes from the returned results, including nothing-to-change and declined runs (GPT-V022-01).

## Plugin / core
- Monolith cache: a folder that verifies is never replaced. An incomplete extraction never replaces an existing
  folder (GPT-V022-03).
- Provenance is kept by sample browsing. Samples are restored from their archive before portable Save As and collect
  (GPT-V022-04).
- Archive damage: the layer flag `archiveDamaged`. Wording comes from what is heard (playing an earlier verified copy,
  or silent). "Damaged inside" vs "not in" the portable kit. Shown in Checks and the problem badge (GPT-V022-05).
- Test identity only (REAPER run 4):
  - isolated user data;
  - `.dudukitz` autoload;
  - MIDI channel 16 note 0 (velocity 127) = Stop all sounds.

## Tests and CI
- `tests/test_v023.cpp` (2 + 1 asset check), `plugin/src/HostTestsV023.cpp` (4), Lua RS20–RS22.
- Mutant M27 (27 total).
- TSan v023 (core) and v023 in the TSan host job.
- REAPER run 4: harness jobs, assets, launcher and analysis.
- All previous gates are unchanged. Version 0.2.3.
