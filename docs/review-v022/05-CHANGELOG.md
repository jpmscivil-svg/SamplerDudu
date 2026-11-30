# 05 – Changelog v0.2.1-beta → v0.2.2-beta

Corrective only. No new features, no architecture change.

## Plugin / core
- Monolith cache: no automatic eviction (GPT-V021-03).
- Sample provenance `origin {archive, entry}` on samples extracted from a portable kit. Saved in kits, pad presets,
  clipboard and host state. A missing sample is re-extracted from its archive (GPT-V021-03).
- Host restore keeps the archive's validation result and flags damaged layers (GPT-V021-04).
- Collect: verified no-replace publication; existing names re-checked by content (GPT-V021-05). A folder created
  concurrently is success (CLAUDE-V022-01).
- State transactions on every kit-changing entry point. Undo history cleared on New/Load Kit. Host parameter
  notifications deferred until stateLock is released (GPT-V021-06).
- File writes (GPT-V021-07):
  - verified copies for `.bak`, rolling backups, `.dudukitz.bak` and the index `.corrupt`;
  - pruning only after success;
  - a damaged index is never overwritten;
  - index save failures and backup warnings are shown;
  - verified cache marker.

## REAPER companion script 1.2
- Every modifying call is checked and read back, including the verification record. Dependent steps stop. A
  half-made output is undone; an undo that cannot be done is reported. Folder-depth invariant (GPT-V021-01).
- User-changed sends (muted / mode / MIDI / duplicate) are kept and not verified. The record is refreshed on every
  run (GPT-V021-02).

## Tests and CI
- `tests/test_v022.cpp` (5), `plugin/src/HostTestsV022.cpp` (10), Lua RS16–RS19.
- Mutants M21 updated, M22–M26 new (26 total).
- New CI jobs: TSan core `v022`; TSan host harness (v022 + v012 + v021_beta13 + v011_m1 transaction tests).
- All previous gates unchanged.
- Version 0.2.2.
