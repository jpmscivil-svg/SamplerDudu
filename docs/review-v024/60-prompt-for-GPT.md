# 60 – Prompt for GPT (v0.2.4 independent release review)

Please carry out a focused, independent release review of **Sampler Dudu v0.2.4**.

**Scope**
- This is not a request for a new development cycle.
- The question is whether v0.2.4 can replace v0.2.3 for the rest of the owner trial. If it can't, say exactly what must change first.
- Distinguish confirmed defects from theoretical risks, and say which items block that replacement.

**Package**
- Index: https://drive.google.com/drive/folders/1bdqxAXBEydhnpqVJzdktFmc_WSM_DIpq
- 00 Index and headline: (this folder, document 00)
- 01 Changes since the approved v0.2.3-beta: https://docs.google.com/document/d/1Op0G-a64lN0k7DvTjlAQfakY-jk5DbzIBOGSqV6mefk/edit
- 02 Independent review findings R24-1…7 and the Windows relative-path defect W24-1: https://docs.google.com/document/d/1xUUXNzMzUdYsC9dPSs5ju1w5p6-S-jcaOcDft2to3L0/edit
- 03 Failing-before / passing-after evidence: https://docs.google.com/document/d/1uWmxLqW4AKVbAvvehRcAMkUrgvX-tjcaGFBP4wE-Dlw/edit
- 04 Full CI results: https://docs.google.com/document/d/1SgScAh16J1SSQK_MOvKqIbF7inwIu1QWeHoBTtQ_R4Q/edit
- 05 Windows binary provenance and SHA-256: https://docs.google.com/document/d/1CX-inBkpJBEqTNIG81HG0BwnxGu68W4sFG0TprQnxtY/edit
- 06 Backwards compatibility and project recall: https://docs.google.com/document/d/1OVYnQvY105gFq3IFzwpHE4Utqoc_mjsGceDLII4i_WY/edit
- 07 Installation and rollback verification: https://docs.google.com/document/d/1YyHF-vxpbDgaBuJEIio9K93CkYAm8r_QKZipn0Et1J8/edit
- 08 Focus areas: https://docs.google.com/document/d/1DTVxuto2dwiuliGvf6b-YIsYHNecWl1WAx9dqeOnnT0/edit
- 09 Limitations, new finding N24-1, untested scenarios: https://docs.google.com/document/d/1fMKy7q_qA27Yw9g5KKBT2Qwzh4JxbxJFk19rPaKCEqs/edit
- 10 Owner trial issue register: https://docs.google.com/document/d/1Z1Ml9pnDAzR736tRuvCCtnv8KIXoSJUUTFZLvVwow_M/edit
- Source diff (code only, v0.2.3 trial build `3f72b76` → v0.2.4 `6a9a8ff`): https://drive.google.com/file/d/1DNFgWfjRs8meWn-A5NiU1g66XUIF99Hn/view
- Earlier delta, v0.2.3 candidate → trial build: https://drive.google.com/file/d/1o8UXClwnPWBQBORF1fTK-EHyknw0iU_j/view
- Commit list: https://drive.google.com/file/d/1C4c13lWMU9CnifcUdTUsmhBj35nqRdDF/view
- Evidence zip (raw before/after outputs, cross-version runs, probe sources): https://drive.google.com/file/d/1iEd_3bZB_o49sgQh5y5XN3wfLlze7FrU/view
- CI logs zip: https://drive.google.com/file/d/16UowZ-mclmc6ObS2Jl7CcRfaD2xiXpt9/view
- Windows provenance zip: https://drive.google.com/file/d/1YvLAHyCfLiX2NRzxFjuVYdsIIeq3nC7G/view
- Repository: https://github.com/jpmscivil-svg/SamplerDudu. Release source branch `trial-v0.2.4` (`6a9a8ff`); binaries branch `trial-v0.2.4-binaries` (`c47c187`).

**Please pay particular attention to**
1. MIDI learn preservation: Clear, pad drag-copy, merge, drops onto cleared pads, save/load and state recall.
2. Velocity grouping: series detection and false positives (R24-5), ordering, the even split, the 16-layer limit. **And the new finding N24-1**: after a Shift+drop, Round robin/Random no longer alternates. Please decide among the options in document 09 §A, or propose another.
3. Multi-pad editing: selection pruning to the visible view, and menu targets.
4. Undo: one step per action, including Paste into many pads.
5. Relative sample paths: W24-1, and the correction that expands only the 8.3 file name.
6. Existing kit compatibility:
   - cross-version tests in both directions;
   - fixtures from all six earlier releases;
   - unchanged formats.

**Context and constraints**
- **Rule override.** v0.2.4 was made during the owner trial at the owner's explicit request. That overrides GPT's v0.2.3 condition of no new features during the trial. v0.2.3 remains the pinned rollback.
- **Battery 4 kit compatibility (T-01)** is a separate research item. It isn't part of this release.
- **The RME 512-sample studio test is still outstanding.** It stays on the list and can be run with the first owner-present studio session, together with the REAPER install and project-recall check (document 07).
- **Honest gaps.**
  - No REAPER or real-mouse run of v0.2.4 yet; UI gestures are tested headless.
  - v0.2.4 is staged on the studio PC but not installed yet.
  - The cross-version test ran on Linux.
