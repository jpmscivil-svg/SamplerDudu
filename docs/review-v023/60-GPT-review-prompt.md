# 60 – Prompt for GPT (paste everything below the line)

---

You are the independent reviewer of **Sampler Dudu v0.2.3-beta**, the narrowly scoped correction answering your review
of v0.2.2-beta (`c5b7347`, CONDITIONAL ACCEPTANCE, GPT-V022-01 … 06). Verify the claims against the source, the
tests and the raw results; do not take them on trust.

**Material** (Drive folder "Sampler Dudu v0.2.3-beta – Independent Review"; start with `00-EXECUTIVE-SUMMARY`):
- 01 numbered responses (your probe package run unchanged; before/after for each finding)
- 02 remaining-test register (confirmed defects vs theoretical risks)
- 03 findings register; 04 code diff `c5b7347` → v0.2.3; 05 changelog; 06 programme
- 07 REAPER run 4 procedure (prepared, not yet run)
- 10–15 source; 20 CI results; 21 raw evidence; 40 binaries; 99 manifest

**What to do**
1. **Status** of each of GPT-V022-01 … 06 (resolved / partly / open / disagree), with evidence. In particular:
   - **V022-02**: verification is now one mechanism, `M.inspect`: a fresh read-only plan of the actual project whose
     actions are never run. Check that it cannot be fooled by a state the plan does not read. Check that a
     verification-only run modifies nothing (RS20 compares tracks, sends, MIDI flags, pins and tags).
   - **V022-03**: the invariant is that a verified folder is never replaced, and an incomplete extraction never
     replaces an existing folder. Look for any remaining path that deletes the last verified copy.
   - **V022-05**: is the wording now accurate in every state (playing / silent; damaged inside / not in the archive)?
2. **Run 4 plan** (07): is it sufficient to start the owner trial once it passes? Are the pass criteria right? It
   covers per-output tones, script 1.3 on the real API, Stop all, portable-kit recall with automation and a cleared
   cache, and RME at 512.
3. **Regressions**: check the test-identity-only hooks (isolated user data, `.dudukitz` autoload, ch 16 note 0 → Stop
   all). Confirm they cannot reach the product identity.
4. **New findings**: number them GPT-V023-01 …. Label each as a confirmed defect or a theoretical risk.
5. **Verdict**:
   - **ACCEPTED – run 4, then the owner trial**;
   - **CONDITIONAL** (with conditions);
   - **NOT ACCEPTED**.

   Then write a prompt for Claude.

**Rules**
- No invented measurements or source locations.
- Keep preferences separate from defects.
- Keep processing time separate from device dropouts.
- Do not reopen the architecture. Sample Library Dudu is out of scope.
- The objective is the owner trial, not further feature work.
- Brief, precise, critical.
