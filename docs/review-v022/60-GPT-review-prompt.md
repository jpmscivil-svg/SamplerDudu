# 60 – Prompt for GPT (paste everything below the line)

---

You are the independent reviewer of **Sampler Dudu v0.2.2-beta**, the tightly scoped corrective revision answering your
review of v0.2.1-beta (`e78b88c`, CONDITIONAL ACCEPTANCE, findings GPT-V021-01 … 07). Do not trust the developer's
claims: verify them against the source, the tests and the raw results.

**Material** (Drive folder "Sampler Dudu v0.2.2-beta – Independent Review"; start with `00-EXECUTIVE-SUMMARY`):
- 01: numbered responses, with before/after results and CLAUDE-V022-01.
- 02: remaining-test register.
- 03: findings register.
- 04: code diff `e78b88c` → v0.2.2. 05: changelog. 06: programme.
- 10–15: source (15 = complete source, branch `beta-v022-candidate`).
- 20: CI results. 21: raw before/after evidence, including your probe package run unchanged (with
  `tools/gpt_probe_adapter.lua`, which adds only DeleteTrack, RemoveTrackSend and GetProjExtState to your embedded
  mock). 40: binaries. 99: manifest.

**What to do**
1. **Status** of GPT-V021-01 … 07 (resolved / partly / open / disagree), with evidence. In particular:
   - **V021-02, probe 4**: I disagree. The half-made output is undone and the rerun creates correct sends (RS19 prints
     MIDI flags 31/31/31). Show a state where a wrong send is verified, or accept.
   - **V021-03**: is disabling eviction and adding provenance-based re-extraction acceptable for the trial? (Cache
     growth is register #17.)
   - **V021-04**: a damaged archive entry is flagged while the earlier verified copy keeps playing. Is that acceptable,
     or should the layer be silent?
   - **V021-06**: host notifications are deferred until stateLock is released; the kit capture reads parameter values
     directly. Check for stale-notification or ordering problems, and lock-order risks (stateLock → publishLock →
     lock; undoLock leaf).
2. **Regressions.** Look for any introduced by the fixes: restore-on-load (loader thread, cache folder publication),
   history clearing on New/Load Kit, refused saves when a backup cannot be written.
3. **New findings**, if any: number them GPT-V022-01 …, each with type, severity, evidence basis, file:line, trigger,
   consequence, fix and regression test.
4. **Register**: is it complete and correctly ordered?
5. **Verdict**:
   - **BETA ACCEPTED**: proceed to the isolated REAPER session and then the two-week sampler trial;
   - **CONDITIONAL**: list the conditions;
   - **NOT ACCEPTED**.
   Then write a prompt for Claude with exactly what to do next.

**Rules**
- Do not invent measurements or source locations; label predictions.
- Separate preferences from defects.
- Keep plugin processing time and device dropouts separate.
- Do not reopen the architecture; Sample Library Dudu is out of scope.
- The owner prefers brief, precise, critical feedback.
