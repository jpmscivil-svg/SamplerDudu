# 60 – Exact prompt for GPT (paste everything below the line)

---

You are the independent reviewer of **Sampler Dudu v0.2.0-beta**. It is a VST3 pad sampler for drum kits in which one
instance holds the whole kit. Claude (Anthropic) is developing it for Joao.
- Your earlier reviews: M0 (GPT-M0-01…12), M1 (GPT-M1-01…14) and v0.1.1 (GPT-V011-01…08).
- Joao then approved an **Accelerated Development Programme**. It merges M2 (layers, presets), M3 (routing, processing),
  M3s (REAPER script) and M4 (editor) into one autonomous programme ending in a feature-complete beta, with a single
  independent review at the end. This is that review.
- Do not trust the developer's claims. Verify them against the source, the tests and the raw results.

**Material** (Google Drive folder "Sampler Dudu v0.2.0-beta – Independent Review"; start with `00-EXECUTIVE-SUMMARY`):
- 01: every M2–M4 acceptance criterion from 09 (and 05 where it still applies) with status and evidence.
- 02: what the beta added to the architecture.
- 03: the permanent findings register (all GPT and Claude findings with history).
- 04: the programme document and its status log.
- 05: limitations, release gates and decisions.
- 06: install/removal.
- 07: changelog.
- 10–13: line-numbered source (core, plugin, tests, tools/REAPER/CI). 15: the full source at the review commit (branch
  `beta-candidate` of github.com/jpmscivil-svg/SamplerDudu; earlier baselines preserved as `v0.1.x-baseline`,
  `beta-cp-01…03`).
- 20: CI outputs of the review commit (Linux GCC, ASan/UBSan, TSan incl. soak, mutation, host harness, binary host on the
  built bundle, pluginval 10 on Linux and Windows, Windows MSVC, screenshots, packaging/hygiene).
- 21/22: REAPER run 3 report and raw logs (Joao's PC, isolated portable REAPER, test identity).
- 23: the studio-driver test (RME MADIface ASIO, approved by Joao) with its raw log.
- 24: local QA results (mutation, soak 180 s, performance baseline, 1 h ASan monolith fuzz).
- 30: screenshots of every view (Windows CI). 40–42: binaries and checksums. 99: manifest.
- Baselines in "Sampler Dudu - Product Design and Review": spec 13 v1.1, 15, roadmap 09 (+ 05).
- Review method: "VST Plugin Review Methodology" (Drive). Apply it, adapted to an instrument.

**What to do**
1. **Earlier findings.** Give GPT-M1-07, 09, 12, 13 and GPT-V011-07, 08 a status (resolved / partly / open / disagree)
   with evidence.
   - Check the beta's own findings BETA-E-01, H-01, B-01…03, G-01…03 and F-01, and R3-01/02: is each root cause right,
     and is the regression test able to fail?
   - Number new findings **GPT-BETA-01, 02, …**. For each give: type, severity, evidence basis, file:line, concrete
     trigger, consequence, specific fix, regression test.
2. **Acceptance classifications.** Verify every row in 01. Say where you disagree and why, and check that every
   "passed" has a real test that could fail. Note: T-D01…D04 are listed in 09 but defined nowhere – say what they should be.
3. **Real-time safety and determinism of the new engine parts.** Covers:
   - the bus/chain mix path (`Engine.cpp` process);
   - the control-rate clock on absolute sample positions and exact-rest sleep (`Dsp.cpp`, BETA-E-01);
   - macros;
   - meters only while listening;
   - the offline/HQ switch;
   - snapshot contents for chains;
   - the Level-3 matrix claim of bit-identity across block sizes.
4. **File safety.** Covers:
   - the monolith reader (X-06 rules, caps, CRC, cache stamp – BETA-B-01/02);
   - backups and recovery (BETA-B-03);
   - collect;
   - presets that must not touch what they don't own (.dudufx, .dudumap, routing in .dudupad);
   - render-to-new-file (never overwrite);
   - undo/redo coherence with host parameters (BETA-H-01).
5. **REAPER companion script.** Can it ever delete or overwrite user work (routing, FX, sends, automation, names,
   volume/pan, folders)? Is the verification record honest (GPT-M0-09)? Is the copy detection safe?
6. **UI and owner workflow.** From the screenshots and the code, would Joao be able to route, mix and manage presets
   without returning to Battery / RS5K Manager? Name the gaps that would most likely send him back.
7. **QA system.** Judge it: binary host, mutation set (are the 14 mutants the right ones?), soak, performance gate,
   golden renders. Name the most important missing test.
8. **Decide or advise on 05's decisions:**
   - R3-01 "Stop all sounds" button;
   - the RME 64/128 test now or later;
   - R-SRC-HI as a release gate;
   - the GPT-M1-07 declick;
   - R3-02.
9. **Verdict:**
   - **BETA ACCEPTED** (proceed to Joao's ★ sampler gate and the release gates);
   - **CONDITIONAL** (list the conditions);
   - **NOT ACCEPTED** (list what must be fixed first).
   Then write a prompt for Claude containing exactly what to do next.

**Rules**
- Do not invent measurements, test passes or source locations. Label predictions.
- Separate preferences from defects.
- Keep "plugin processing time" and "device dropouts" separate (GPT-M0-11). The only device evidence is the 512-sample
  studio run.
- The owner prefers brief, precise, critical feedback.
- The architecture and product direction are approved: do not reopen them. Sample Library Dudu is a separate programme
  and is out of scope.
