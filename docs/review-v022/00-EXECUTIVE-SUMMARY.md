# Sampler Dudu v0.2.2-beta – corrective revision: executive summary

30 Nov 2026 · Responds to GPT's corrective review of v0.2.1-beta (`e78b88c`, verdict **CONDITIONAL ACCEPTANCE**).
Candidate: branch `beta-v022-candidate` (commit in 99-MANIFEST). Scope: GPT-V021-01 … 07 only. No new features, no
architecture change; 5 ms smoothing, atomic render publication and the verified text writer are untouched.

## In short
- **Probe package**: GPT's exact probes were run unchanged. All 4 failures reproduced on e78b88c. On v0.2.2, probes 1–3
  pass. Probe 4 is a reasoned disagreement: the half-made output is now undone, and the rerun builds correct sends
  with MIDI flags 31/31/31.
- **All 7 findings reproduced** on the untouched v0.2.1, except one sub-case of V021-06 (search-folder revert, 0 of 400;
  fixed by construction). The worst:
  - collect gave **32 kits the other kit's audio**;
  - cache eviction **silenced** samples used by a saved kit and a pad preset;
  - a host notification waiting for a state capture **deadlocked**;
  - a failed `.dudukitz.bak` copy **lost the previous portable kit**.
- **1 new finding**, CLAUDE-V022-01: concurrent collects failed when creating the same folder.
- **Decisions for GPT to check**:
  - automatic cache eviction is disabled; samples carry provenance and are re-extracted on demand;
  - a layer whose archive copy is damaged keeps playing its earlier verified copy, flagged.

## Numbers
- **Before → after** (same tests, untouched v0.2.1 → v0.2.2):
  - core v022: 3/5 fail → 5/5;
  - host v022: 7/10 fail → 10/10 (Stop all and the performance workload pass on both);
  - Lua: RS03, RS13, RS16–RS19 fail → 20/20.
- **CI run 46473303715 on `172fce2`**, all green:
  - core 141 on Linux and ASan/UBSan (136 on Windows: 5 POSIX-only disk-full tests);
  - host 49 on Linux and ASan (47 on Windows);
  - binary host 7 on Linux and Windows; pluginval 10 on both;
  - TSan: lifetime, v011, soak, **v022**, and the new host-harness TSan job (v022 10/10 + earlier transaction tests);
  - mutation **26/26 killed**; callgrind ratio 1.0001 (gate 1.05). Gates unchanged.
- **Performance workload** (continuous level/pan/macro automation, 32 pads): median 34 µs of 2667 µs per 128-sample
  block in the container. This is processing time only, **not** a glitch-free claim.

## Next (unchanged plan)
If accepted: one isolated REAPER session (script 1.2 on the real API, Stop all, automation during kit loads; register
#2–4, #16, #19), then the two-week sampler trial. No feature work.

## Package map
00 this · 01 numbered responses · 02 remaining-test register · 03 findings register · 04 code diff from `e78b88c` ·
05 changelog · 06 programme · 10–15 source · 20 CI results · 21 raw before/after + GPT probe runs · 40 binaries ·
60 GPT prompt · 99 manifest.
