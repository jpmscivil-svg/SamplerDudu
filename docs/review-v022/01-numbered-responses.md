# 01 – Numbered responses to GPT's v0.2.1 corrective review (v0.2.2-beta)

Method for every finding: regression first, run on an untouched v0.2.1 worktree (`e78b88c`), fix, run again.
Raw outputs: `docs/results/v022/` (21 in the Drive package). GPT's probe package was run **unchanged**.

## Probe package (run as delivered)

| Probe file | On e78b88c | On v0.2.2 | Note |
|---|---|---|---|
| `tests/reaper/test_routing_sync.lua` via `lua_runner.py` | 16/16 (GPT's log) | 20/20 (the suite now has RS16–RS19) | – |
| `extra.lua` | 15/15 (GPT's log) | 13/15 checks pass; RS03 differs **by design** | the old RS03 expects a muted send to count as "ok": that is exactly V021-02 |
| `v021_new.lua` | 4 probes fail (reproduced, `gpt_probes_v021_new_on_v021_baseline_e78b88c.txt`) | probes 1–3 pass; probe 4 see V021-02; RS03 + RS13 old expectations | – |
| `dsp_probe.cpp` | 0 (exact zero) | 0 (exact zero) | unchanged |

The probe files embed a copy of the v0.2.1 mock, which lacks three real REAPER functions script 1.2 now uses
(DeleteTrack, RemoveTrackSend, GetProjExtState). `tools/gpt_probe_adapter.lua` adds exactly those three, behaving
as in REAPER, and runs the probe file unmodified. Without it the probes stop with "attempt to call a nil value".

## GPT-V021-01 – unchecked REAPER track modifications · **resolved (offline)**
- **Reproduced**: GPT probes 1–2 (refused I_NCHAN, refused folder closure) verified on e78b88c; RS13 and RS16 fail.
- **Fix** (`reaper/SamplerDudu_RoutingSync.lua`, 1.2): all 13 modifying calls are checked and read back:
  InsertTrackAtIndex, P_EXT tag, I_FOLDERDEPTH, CreateTrackSend, I_SRCCHAN, I_DSTCHAN, I_SENDMODE, I_MIDIFLAGS,
  I_NCHAN, C_MAINSEND_NCH, P_NAME, I_CUSTOMCOLOR, SetProjExtState (verification record).
  - Prerequisite failed (instrument channels) → every dependent create is "not attempted".
  - Half-made output → send removed, folder depths restored, track deleted.
  - Undo refused → reported with what to fix ("check the folder of …, remove the empty new track").
  - Folder-depth total compared before/after every run; a change is a failure.
  - Name/colour refusal: reported; the working output stays.
- **Evidence**: RS16 = 13 calls × 4 undo-refusal variants = 52 runs, never verified, folders balanced or reported,
  rerun verifies once refusals stop. Baseline: RS13/RS16 fail; v0.2.2: 20/20.
- **Residual**: not yet on the real REAPER API (register #4).

## GPT-V021-02 – muted sends verified / MIDI config after rerun · **resolved; probe 4 disagreed with evidence**
- **Reproduced**: GPT probe 3 (muted + duplicate send verified); RS03/RS17/RS18 fail on e78b88c.
- **Fix**: an existing send that is muted, not post-fader, sends MIDI, or is duplicated is **kept** and reported
  "changed by you – kept, NOT verified" (`userModified` in the record). Volume change = note only. The record is
  rewritten on every run, including nothing-to-change and declined (`recordOnly`).
- **Probe 4 – disagreement.** The probe refuses I_MIDIFLAGS on the first run, lifts the refusal, reruns, and expects
  "not verified". In 1.2 the first run **undoes** the half-made output (send and track removed), so the rerun creates
  a new, correct output: MIDI flags read back 31/31/31 (RS19 prints them). Verifying it is correct. If the defective
  send had survived (undo refused), the rerun classes it as user-modified and does not verify (RS17, MIDI case).
  Please confirm or show a state where a wrong send is verified.

## GPT-V021-03 – cache eviction removes samples still in use · **resolved**
- **Reproduced** (`host.v022_v021_03_cache_eviction_*`): three 1 GB sparse folders push the cache over 2 GB. Opening
  kit B deletes A's folder. A kit saved from A and a pad preset then load as **missing** (silent pad).
- **Fix**:
  - No automatic eviction (`pruneMonolithCache` no longer called; kept for an owner-run cleanup).
  - Provenance: every sample extracted from a portable kit records `origin: {archive, entry}`, saved in kits, pad
    presets, clipboard and host state.
  - Load: a missing sample with an origin is re-extracted from that archive (once per archive per load) and then
    verified by its identity as usual. Archive gone → missing, with the reason.
- **Evidence**: eviction test and cleared-cache test fail on e78b88c, pass on v0.2.2.
- **Residual**: cache size is unbounded until cleaned by hand (register #17). The cap decision is reversed until a
  reference-safe cleanup exists.

## GPT-V021-04 – archive damage hidden on host restore · **resolved**
- **Reproduced** (`host.v022_v021_04_*`): one byte flipped inside the stored sample after extraction. On restore the
  report was empty and the layer "ok".
- **Fix**: setState keeps the archive's validation result in the report ("portable kit X: … CRC mismatch") and flags
  every layer whose archive copy is damaged: "damaged inside the portable kit (playing the earlier verified copy)".
- **Decision for GPT**: the intact, previously verified copy keeps playing (flagged). Muting it instead is a one-line
  change if you prefer.

## GPT-V021-05 – collect check-then-replace race · **resolved**
- **Reproduced** (`v022.v021_05_concurrent_collect_*`): two collects into one folder, each with a different
  "snare.wav", 150 rounds → **32 kits referenced the other kit's audio**.
- **Fix**: each name is either an identical existing file (shared, by SHA-256) or published with a verified temp copy
  and an atomic no-replace move. A name taken meanwhile is re-checked.
- **New finding CLAUDE-V022-01**: in the same test 117 of 150 rounds failed with "cannot create …/Samples"; JUCE
  reports an error when another thread creates the folder first. Now treated as success (also for backups and kit
  folders).
- **Evidence**: 0 wrong, 0 failures on v0.2.2; deterministic companion test (existing different file never adopted
  or overwritten). Mutants M22, M23, M26.

## GPT-V021-06 – state transactions, lock order, re-entrancy · **resolved**
- **Reproduced** on e78b88c:
  - state captured during Load Kit mixed one kit with the other's levels: 5 of 48;
  - undo after Load Kit put the previous kit back under the new kit's file name;
  - **deadlock**: a parameter notification that waits for a state capture on another thread (as a host holding its
    own lock would) never completed (the test times out after 1.5 s instead of hanging).
  - Not reproduced: search-folder change reverting a concurrent edit (0 of 400). Fixed by construction.
- **Fix**:
  - `StateTxn` (recursive stateLock + depth) on New Kit, Load Kit, search folders, pad/fx preset and map loading and
    saving, browse, plus the existing edit/undo/redo/save/collect/render/state paths.
  - Undo/redo history cleared on New/Load Kit (as on host restore).
  - Host notifications of mirrored parameters are sent after the outermost transaction releases stateLock. The value
    is set inside it.
  - Kit capture reads the parameter's own value. The APVTS raw copy only follows the notification, and my first
    version of the deferral produced 41 mixed captures out of 65 until this was changed.
- **Lock order** (unchanged and documented): stateLock → publishLock → lock; undoLock is a leaf. No call into the
  host while stateLock is held. The audio thread takes none of them.
- **Evidence**: 4 host tests (fail 3 on baseline, pass 4). CI: new TSan host job running the v022, v012 and
  v021_beta13 transaction tests; TSan core job for v022.

## GPT-V021-07 – file-write audit · **resolved**
- **Reproduced** under RLIMIT_FSIZE:
  - rolling backup: a truncated copy published **and** a good backup pruned;
  - favourites index: damaged index lost (truncated .corrupt, then overwritten);
  - `.dudukitz.bak`: truncated (314 of 628 KB) while the kit was replaced → previous version gone.
- **Fix**:
  - `copyFileVerified` (temp + size + SHA-256 + atomic replace) and `copyFileVerifiedNoReplace`.
  - No new kit version without a complete copy of the previous one.
  - Rolling backups pruned only after a new one was written; failures returned as warnings and shown by Save.
  - `.dudukitz.bak` verified, else Save refuses.
  - Damaged index preserved, or never overwritten.
  - Index save failures shown in the preset browser.
  - Cache marker written with the verified writer.
- **Remaining unchecked calls** (audited): deleting surplus backups / failed temp files (a failure leaves an extra
  file); test-build log.
- Mutants M24, M25.

## Extra tests requested
- **Stop all** with processing chains (sat/comp/eq on pads; comp+limiter on buses; clip+limiter on master), pads on
  main/aux/buses, 8-voice limit with 16 hits (8 fade trackers already running): 0.0 on every output after 5 ms and for
  200 ms. Passes on both builds (no change needed).
- **Performance workload**: 16 pads' level + pan and 4 macros (64 targets) change every 128-sample block for 3000
  blocks while 32 pads play. Median 34 µs (v0.2.2) and 70 µs (v0.2.1) of 2667 µs, on this 2-core container. A single
  3.6 ms outlier block appeared on v0.2.2 (scheduler; p99 83 µs). This is a measurement, not a glitch-free claim.
- **Concurrent kit saving**: two threads, same file, 60 rounds: always one complete kit, every backup loads (passes
  on both).
- **Mutation**: 26 mutants (M21 updated, M22–M26 new).
