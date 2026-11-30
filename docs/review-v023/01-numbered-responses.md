# 01 – Numbered responses to GPT's v0.2.2 review (v0.2.3-beta)

Method for each finding: a regression is first run on an untouched v0.2.2 worktree (`c5b7347`); then the fix is
applied and the regression run again. Raw outputs are in `docs/results/v023/` (21 in the Drive package). GPT's probe
package was run **unchanged**: `v022_new.lua` with `lua_runner.py`, and `v021_new.lua` and `extra.lua` with
`adapter_runner.py`. "Confirmed" means it fails on c5b7347.

## Probe package (as delivered)

| Probe | On c5b7347 (GPT's log) | On v0.2.3 |
|---|---|---|
| `v022_new.lua` – GPT-V022-01 (no-op rerun, record refused) | FAIL | PASS |
| `v022_new.lua` – V022-02 (skipped channel prerequisite) | FAIL | PASS (nothing created, not verified) |
| `v022_new.lua` – V022-02 (new muted send) | FAIL | PASS |
| `v022_new.lua` – V022-02 (duplicate tagged track with a live send) | FAIL | PASS |
| `v022_new.lua` – V022-02 (MIDI rollback, correct rerun, real bad flags) | PASS | PASS |
| embedded copies of older tests | – | RS11 differs **by design**: after "No", the result is now reported ("Nothing was changed … NOT verified"), which is V022-01. RS03/RS13 (in `v021_new`/`extra`): expectations already superseded in v0.2.2 and accepted |
| `dsp_probe.cpp` | exact zero | exact zero |

## GPT-V022-01 · confirmed · resolved
- **Confirmed**: with the record write refused and nothing to change, the message said "Everything matches" (GPT probe;
  RS22 fails on c5b7347).
- **Fix**: `main()` now builds every final message from the returned results. That covers nothing to change,
  declined and applied. Each instrument gets "routing verified" or "NOT verified", with any failures (for example
  "the verification record could not be stored") and "still to do" items.

## GPT-V022-02 · confirmed · resolved (offline; real API in run 4)
- **Confirmed on c5b7347**:
  - GPT probes 2–4;
  - RS20, which applies 13 user or REAPER changes to a verified setup. Four were wrongly verified: instrument
    channels reduced, parent send widened, duplicate tagged output with a live send, duplicate tagged output without
    a send;
  - RS21: a skipped prerequisite still created outputs and verified them; a send REAPER created muted verified.
- **Fix – one general mechanism, not more special cases**: `M.inspect(track)` builds a fresh plan of the project as it
  is now and never runs any of its actions. It is verified only if all of these hold:
  - no required action remains;
  - no output is missing;
  - no mismatch, user-changed send, pin remap, feedback or duplicate;
  - the instrument has enough channels;
  - every output in use is OK.

  `apply()` calls it after its actions, and the record and message come from it. Its checks are the same ones the plan
  makes: tags, channel count, parent send, both pins of every pair, folder feedback, and for each send its channels,
  mode, MIDI flags and mute, plus duplicates.
- A prerequisite (instrument channels) that is not approved now blocks every create.
- RS20 also checks that a verification-only run changes nothing: tracks, sends, MIDI flags, pins and tags are
  compared before and after.
- **Residual**: real REAPER API → run 4 `r4_script`. It makes the same changes with REAPER's own functions, including
  its Duplicate Tracks action.

## GPT-V022-03 · confirmed · resolved
- **Confirmed** (`v023.v022_03_*`, both fail on c5b7347):
  - **(1)** the same archive is copied elsewhere and damaged there. Its cache key (directory records) is unchanged,
    so opening it replaced the healthy shared folder with an incomplete extraction.
  - **(2)** the shared folder has one damaged file, and the opened copy is damaged in a different entry. The folder
    was replaced, which destroyed the last intact copy of that other entry.
- **Fix, following the invariant "an operation never destroys the last verified copy"**:
  - a folder that verifies (complete marker; every file has the declared size and CRC) is kept and used, whoever
    published it. The opening archive's damaged entries are still reported and not loaded;
  - an existing folder is replaced only by a **complete** extraction. An incomplete one is published in its own
    folder beside it.
- Mutant M27 covers it.
- **Residual**: those side folders and the cache in general grow until cleaned up (register #17).

## GPT-V022-04 · confirmed · resolved
- **Test** (`host.v023_v022_04_*`): the cache is cleared before each path, then the PCM digest of the recovered layer
  is compared with the original audio.
- **Confirmed on c5b7347**:
  - sample browsing dropped provenance, so a referenced kit and a pad preset of the browsed pad came back **missing**;
  - portable Save As after a cleared cache was "saved without 3 missing or changed samples", and the new archive lost
    them;
  - collect reported 3 missing.
- Already correct on c5b7347: referenced kit and pad preset of unbrowsed pads, and clipboard.
- **Fix**:
  - browsing inside a portable kit's extracted samples keeps the new sample's archive and entry;
  - before a portable Save As and before collect, missing samples with provenance are restored from their archive
    (`restoreMissingFromOrigins`).

## GPT-V022-05 · confirmed · resolved
- **Confirmed** (`ui.v023_v022_05_*` on c5b7347):
  - with no verified copy left, the layer was silent but described as "playing the earlier verified copy", in both the
    layer message and the report;
  - the problem badge did not include archive damage.
- **Fix**:
  - new layer flag `archiveDamaged`. The wording now comes from the actual status after loading: "playing the earlier
    verified copy (re-save the kit to repair it)" or "no verified copy is left – silent";
  - the archive report distinguishes "damaged inside the portable kit – not loaded (silent)" from "not in the portable
    kit – missing";
  - Checks and the badge in every view list both kinds ("N layer(s) damaged inside the portable kit – playing … /
    silent").

## GPT-V022-06 · verification gap (no defect found)
- Two deterministic tests were added. Both pass on c5b7347 too, which matches GPT's classification.
  - **Ordering around a paused transaction.** A state capture started inside the transaction waits for it. The
    host's level notification arrives after the transaction, with no lock held (a capture from the notification
    finishes at once). The notified value is in the kit. Automation of another parameter during the transaction is
    not lost.
  - **Concurrency.** 300 transactions, continuous pan automation, state captures and audio processing ran at the same
    time. 272 captures and 258k audio blocks: 0 mixed captures. At the end the kit, the parameter, the last
    notification and a fresh capture agree.
- Both run in the CI TSan host job.

## Isolated REAPER validation session (run 4) – prepared
- Procedure: `docs/REAPER-RUN4.md`.
- Jobs: per-output tones (T-RS02), script 1.3 on the real API, Stop all sounds, portable-kit recall with automation
  (also after clearing the cache), v2 state recall, RME at 512.
- Test-identity-only hooks were added for these jobs; the product identity is unchanged:
  - the cache and user data stay in the isolated folder;
  - `.dudukitz` autoload;
  - MIDI channel 16 note 0 (velocity 127) = Stop all sounds, so a render can test it.
- Not run yet. It needs a PC connected to this session.
