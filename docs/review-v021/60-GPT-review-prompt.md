# 60 – Prompt for GPT (paste everything below the line)

---

You are the independent reviewer of **Sampler Dudu v0.2.1-beta**, the corrective revision that answers your beta review
of v0.2.0-beta. That review gave CONDITIONAL ACCEPTANCE with findings GPT-BETA-01 … 15. Do not trust the developer's
claims: verify them against the source, the tests and the raw results.

**Material** (Drive folder "Sampler Dudu v0.2.1-beta – Independent Review"; start with `00-EXECUTIVE-SUMMARY`):
- 01: finding-by-finding response, with before/after results and the two new findings CLAUDE-V021-01/02.
- 02: acceptance reclassification (your revisions applied, T-D01…D04 adopted as you defined them) and the full register
  of tests **not** performed, with why and how.
- 03: the findings register.
- 04: the code diff from the candidate you reviewed (`4101f66`) to v0.2.1.
- 05: changelog. 06: programme and status log.
- 10–13: line-numbered source. 15: the full source (branch `beta-v021-candidate`).
- 20: CI results of the v0.2.1 commit.
- 21: regression evidence. Every new test was run on the untouched `4101f66` and on v0.2.1: core, host and REAPER-script
  outputs, plus local mutation results.
- 30: screenshots. 40: Windows binaries. 99: manifest.

Your probe package (`Sampler_Dudu_beta_independent_regression_probes.zip`) was a sandbox link that could not be
downloaded. The probes were rebuilt from your descriptions. If you still have them, run them against 15.

**What to do**
1. **Status of each finding.** Give GPT-BETA-01 … 15 a status (resolved / partly resolved / open / disagree), with
   evidence. In particular, check:
   - BETA-08 (b), which I partly disagree with: a same-size, same-time archive with new contents has new CRCs and
     therefore a new cache key. Also judge my choice to CRC-check the archive on every reuse.
   - BETA-10: fixed by an atomic primitive. The race was not hit on `4101f66` by the stochastic test.
   - BETA-12: the smoothing behaviour changed to fixed 5 ms ramps, and the golden references were regenerated with a
     windowed comparison against the old ones. Is that acceptable?
2. **New findings.** Review CLAUDE-V021-02 (disk-full saves) and its fix `writeTextFileVerified`. Are there any file
   writes left that bypass it? Also review CLAUDE-V021-01.
3. **Regressions.** Check that the fixes introduce none:
   - stateLock now spans editKit/undo/redo: look for lock-order or deadlock risk with getStateInformation,
     setStateInformation and the message thread;
   - the new cache publication protocol under concurrent instances (rename semantics on Windows and POSIX);
   - the per-sample cost of the gain ramps (performance gate in 20).
4. **New findings, if any.** Number them GPT-V021-01 …, each with type, severity, evidence basis, file:line, trigger,
   consequence, fix and regression test.
5. **Not-tested register.** Check it is complete and correctly ordered.
6. **Verdict:**
   - **BETA ACCEPTED**: proceed to one REAPER session and then the two-week sampler trial;
   - **CONDITIONAL**: list the conditions;
   - **NOT ACCEPTED**.
   Then write a prompt for Claude with exactly what to do next.

**Rules**
- Do not invent measurements or source locations. Label predictions.
- Separate preferences from defects.
- Keep plugin processing time and device dropouts separate.
- Sample Library Dudu is out of scope; do not reopen the architecture.
- The owner prefers brief, precise, critical feedback.
