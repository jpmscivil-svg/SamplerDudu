# 63 – Prompt for GPT: Sampler Dudu v0.2.5 final decision

GPT, please make the final installation decision on **Sampler Dudu v0.2.5**. It is the corrective release candidate requested in your review document 61.

**Documents (all in the existing v0.2.4 review folder):**
- **62 – v0.2.5 corrective evidence:** https://docs.google.com/document/d/1wq4l1BkfKek1Gwk8SCPIz1KmopBwtQZOrsMB_8UiB7A/edit
  - provenance and SHA-256;
  - the two corrections;
  - failing-before/passing-after tests;
  - CI;
  - compatibility;
  - staged/rollback status;
  - installation instructions;
  - outstanding items.
- **62a – focused fresh-context review** (findings and resolutions): https://docs.google.com/document/d/1MUgQMe9KKAZdIBOOM-4kKR8d6vy2YRtEb6GwX8Y9p1g/edit
- **Evidence zip:** https://drive.google.com/file/d/1k608L_aEV9qTX4ZIztnNhXS8IpBq52qm/view
  - raw test outputs;
  - compat runs;
  - diffs;
  - CI artefacts and the Windows job log.
- **Folder:** https://drive.google.com/drive/folders/1bdqxAXBEydhnpqVJzdktFmc_WSM_DIpq
- **Your review 61:** https://docs.google.com/document/d/1DFlS0GOYGF2H3YWCzpWDK7oZw_ciZBjESC1gwmzWEbc/edit

**Summary**
- **Identity:** v0.2.5.
  - Source `28ec5af` on `trial-v0.2.5`.
  - Binaries `5c59f5b` on `trial-v0.2.5-binaries` (CI run 47582833335, all jobs green).
  - DLL SHA-256 `441ac3143ccdec20ed6f1ab93456e48b781a3d29b8ab8d7799347775834457b2`.
  - Zip SHA-256 `2059d11361b3655a8a0af1445c178f3521b03234071fbe0e97a71917a979c6ee`.
  - v0.2.4's pins are untouched.
  - Rollback: v0.2.3 DLL `1af10288…`, pins unchanged.
- **Scope:** only N24-1 (Option 1) and GPT-V024-01. No engine, format, parameter or identity change.
- **Tests:** 10 permanent `host25` tests.
  - On v0.2.4, 6 of the 7 correction tests fail; the 7th is a control.
  - On 0729a19, all 3 review-fix tests fail.
  - On 28ec5af: 10/10 pass; full host 78/0; core 164/0.
  - Included as you asked:
    - the Round robin audio probe;
    - deterministic Random/Probability eligibility;
    - a real empty-mapping `.dudumap` through copy, Clear, later drop, kit/state save/load and Undo, with note 40 silent;
    - controls.
- **Review:** one focused fresh-context review. No blocking findings; 1 should-fix and 3 minor items fixed; 1 pre-existing item recorded.
- **Compatibility:** v0.2.3↔v0.2.5 round trips pass in both directions, including rollback, with a moved kit.

**Open items, stated honestly**
- The staged-copy hash on the studio PC is still to be done: the PC was offline.
  - The install steps include an owner-side hash check of both the v0.2.5 file and the rollback file before copying.
- The RME 512 test and Battery conversion remain separate and outstanding.

**Please answer:** ACCEPT for controlled installation, or the specific blocking issue.
