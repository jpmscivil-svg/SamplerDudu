# v0.2.4 – adversarial self-review (fresh-context agent, 5 Dec 2026)

Reviewed commit 8a69e02 (first v0.2.4 commit). Probes: `adversarial-probes-HostTestsReview.cpp` (scratch build).
Each confirmed defect became a permanent regression in `plugin/src/HostTestsV024.cpp`. These tests failed on 8a69e02 and pass after the fix.

| # | Severity | Finding | Fix | Regression |
|---|---|---|---|---|
| R24-1 | Should-fix (data) | "Clear pad (notes kept)" set `used=false`. A learned note was lost on save/load, on the next drop and on a pad copy, and the cleared pad showed as unmapped in the MIDI strip | Clear keeps the pad (used, no layers: the state Learn creates) | `r24_1_…` |
| R24-2 | Should-fix (undo) | "Paste pad into all" made one undo step per pad | `Processor::pastePadTextToPads`: parse once, one `editKit` | `r24_2_…` |
| R24-3 | Should-fix (selection) | After switching to a smaller view, menu actions could reach hidden pads (range, Ctrl focus, anchor) | `Editor::pruneSelection` on layout change, refresh, click and menu | `r24_3_…` |
| R24-4 | Minor | Merging into a full pad said "source is empty"; a partial merge didn't say layers were dropped | `copyPadTo` reports added/available; messages state "16 layers", "6 of 10" | `r24_4_…` |
| R24-5 | Minor / design | Lowercase "v1/v2" version names are grouped as velocity layers; folder match was case-insensitive | Kept by design. The summary now names each grouped set and points to Undo. The folder match is now exact | core v024 |
| R24-6 | Minor | "Split velocity" switched round-robin/random pads to Velocity mode | Only Velocity-mode pads are split; the others are skipped, and the message says so | `r24_6_…` |
| R24-7 | Test gap | T-02 (8.3 names) had no positive test; T-06 had no check that "follow on" moves the panel | Windows-only test creates a real short name (skipped where 8.3 is off); `t06_follow_on_moves_the_panel` | host24 |

Checked with no defect found:
- real-time safety and audition release;
- parameter mirroring;
- `juce::var` cloning;
- provenance copy;
- the `GetLongPathNameW` declaration;
- drop-rule ordering (300-name fuzz);
- the preference file;
- Learn with follow off.

Residual (minor, not fixed):
- with follow on, an incoming note collapses a multi-selection (the existing 1 s pin softens this);
- an open editor doesn't pick up a Listen preference changed in another instance until it is reopened.
