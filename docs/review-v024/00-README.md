# 00 – Sampler Dudu v0.2.4: independent release review package (index)

**Release candidate:** Sampler Dudu **v0.2.4**, source `6a9a8ffa7db89584a2f47ff1c984a1fc1dcd6f60`.
- Pinned on branch `trial-v0.2.4`.
- Windows DLL SHA-256 `1c728a39434dbfcfefe67afd0214312c59daa2040160193e6d4dd497de13ca8d`, pinned on `trial-v0.2.4-binaries`.

**Baseline:** the GPT-accepted v0.2.3-beta (`e9c86a3`), installed for the owner trial as `3f72b76`.

**Scope:** a focused independent release review. No development cycle was started for this package. One new finding (N24-1) is recorded for decision, not fixed.

Folder: https://drive.google.com/drive/folders/1bdqxAXBEydhnpqVJzdktFmc_WSM_DIpq

| # | Document | Link |
|---|---|---|
| 01 | Changes since v0.2.3: commits, behaviour, files, unchanged formats | https://docs.google.com/document/d/1Op0G-a64lN0k7DvTjlAQfakY-jk5DbzIBOGSqV6mefk/edit |
| 02 | Independent review findings and resolutions (R24-1…7) and the Windows relative-path defect (W24-1) | https://docs.google.com/document/d/1xUUXNzMzUdYsC9dPSs5ju1w5p6-S-jcaOcDft2to3L0/edit |
| 03 | Failing-before / passing-after regression evidence | https://docs.google.com/document/d/1uWmxLqW4AKVbAvvehRcAMkUrgvX-tjcaGFBP4wE-Dlw/edit |
| 04 | Full CI results (run 47549317773, plus run 47577577350) | https://docs.google.com/document/d/1SgScAh16J1SSQK_MOvKqIbF7inwIu1QWeHoBTtQ_R4Q/edit |
| 05 | Windows binary provenance and SHA-256 | https://docs.google.com/document/d/1CX-inBkpJBEqTNIG81HG0BwnxGu68W4sFG0TprQnxtY/edit |
| 06 | Backwards compatibility and project recall: cross-version tests both ways, plus fixtures from all six releases | https://docs.google.com/document/d/1OVYnQvY105gFq3IFzwpHE4Utqoc_mjsGceDLII4i_WY/edit |
| 07 | Installation and rollback verification | https://docs.google.com/document/d/1YyHF-vxpbDgaBuJEIio9K93CkYAm8r_QKZipn0Et1J8/edit |
| 08 | Focus areas: MIDI learn, velocity grouping, multi-pad, Undo, relative paths, kit compatibility | https://docs.google.com/document/d/1DTVxuto2dwiuliGvf6b-YIsYHNecWl1WAx9dqeOnnT0/edit |
| 09 | Outstanding limitations, **new finding N24-1**, untested scenarios, RME 512, Battery item | https://docs.google.com/document/d/1fMKy7q_qA27Yw9g5KKBT2Qwzh4JxbxJFk19rPaKCEqs/edit |
| 10 | Owner trial issue register (T-01…T-08) | https://docs.google.com/document/d/1Z1Ml9pnDAzR736tRuvCCtnv8KIXoSJUUTFZLvVwow_M/edit |

Raw files:

| File | Link |
|---|---|
| Source diff v0.2.4 vs the v0.2.3 trial build (code only) | https://drive.google.com/file/d/1DNFgWfjRs8meWn-A5NiU1g66XUIF99Hn/view |
| Diff from the v0.2.3 candidate to the trial build (already accepted run-4 delta) | https://drive.google.com/file/d/1o8UXClwnPWBQBORF1fTK-EHyknw0iU_j/view |
| Commit list e9c86a3..6a9a8ff | https://drive.google.com/file/d/1C4c13lWMU9CnifcUdTUsmhBj35nqRdDF/view |
| Evidence: before/after outputs, cross-version runs, probes, N24-1 | https://drive.google.com/file/d/1iEd_3bZB_o49sgQh5y5XN3wfLlze7FrU/view |
| CI logs: every job of run 47549317773, plus the C2 run excerpts | https://drive.google.com/file/d/16UowZ-mclmc6ObS2Jl7CcRfaD2xiXpt9/view |
| Windows provenance: BUILD, SHA256SUMS, toolchain, dependencies, hygiene, pluginval, binary host | https://drive.google.com/file/d/1YvLAHyCfLiX2NRzxFjuVYdsIIeq3nC7G/view |

Repository: https://github.com/jpmscivil-svg/SamplerDudu.
- Package docs are in `docs/review-v024/`.
- Diff: https://github.com/jpmscivil-svg/SamplerDudu/compare/3f72b76c32ba26e93d200bff58c2d2cc25266abc...6a9a8ffa7db89584a2f47ff1c984a1fc1dcd6f60

## Headline

- **Changes.** v0.2.4 adds the owner-requested workflow changes T-02…T-08 and a right-click pad menu. The owner approved them during the trial, overriding GPT's no-new-features condition. Kit, state, preset and parameter formats, the engine and the routing script are unchanged.
- **Review and fixes.** The adversarial review confirmed 5 defects. CI found 1 more on Windows (W24-1, relative paths). All are fixed, with permanent regressions: 5 of the 15 final regressions fail on the pre-review code, and 0 fail on the release.
- **CI.** All green, Linux and Windows: core 153, host 68/67, mutation 31/31, TSan, ASan/UBSan, pluginval 10, callgrind 1.0001.
- **Compatibility.**
  - v0.2.3 files open identically in v0.2.4, and v0.2.4 files in v0.2.3 (rollback). This covers state recall and a really moved kit.
  - Fixtures from all six earlier releases open losslessly on the v0.2.4 code.
- **Open:**
  - **N24-1** (new): after a Shift+drop on an empty pad, Round robin/Random no longer alternates. A workflow regression against v0.2.3, with no data loss. Decision needed.
  - No REAPER or real-mouse run of v0.2.4 yet.
  - v0.2.4 isn't installed on the owner's PC yet (it's staged).
  - The RME 512 test is still outstanding.
  - Battery kits remain a separate research item.
