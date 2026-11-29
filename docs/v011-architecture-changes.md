# 02 – Architecture and specification changes in v0.1.1

Only what changed since v0.1.0 (02 of the v0.1.0 package remains the base). Spec amendments are marked **[13 §x]**.

## Voices and triggering (core/src/Engine.cpp)
- **One hit per pad per MIDI event** (GPT-M1-02): `noteOn` keeps a `std::bitset<kMaxPads>` of pads already hit by this
  event; a wildcard and a channel-specific mapping of the same note no longer double-trigger. **[13 §4.3]** "a note
  triggers every pad mapped to it, each at most once".
- **Hit groups** (GPT-M1-03): all voices started by one pad hit share `Voice::age` (the hit id). The per-pad polyphony
  limit counts distinct active hit ids; the oldest hit is stolen as a whole. The v0.1.0 `primary` flag is removed.
- **Choose before destroying** (GPT-M1-04): `startPadHit` selects layers first. If no chosen layer has sample data (missing,
  changed, undecodable) or no layer matches the velocity, the hit does nothing – no choke, no steal – and is counted
  (`missingSampleHits`). Selection state (round robin, random history) still advances, so layer sequences do not depend on
  which files are missing. **[13 §4.5]** policy added.
- **Channel mode messages** (GPT-M1-01): CC 123 (All Notes Off) releases gated voices of that MIDI channel; CC 120 (All
  Sound Off) fades (5 ms trackers) voices of that channel. Voices started from the editor (channel 0) are not MIDI-channel
  voices and are unaffected. **[13 §4.3]**.

## Kit state, snapshots and project state (Engine::publish, plugin/src/Processor.cpp)
- **Revisioned publication** (GPT-M1-05): `KitSnapshot::revision` = load generation of the committed kit (`liveRevision`).
  `Engine::publish` (now returns bool) rejects a revision older than the last accepted one under `publishMutex`
  (`stalePublishDropped`); revision 0 = unversioned (tests). `Processor::publishSnapshot` builds and publishes under one
  `publishLock`, so the snapshot published last is always built from the newest committed kit. The audio-thread side
  (single atomic pending slot, parking, retire FIFO, serialised reclamation) is unchanged.
- **Coherent saved state** (GPT-M1-06): three kits exist – requested (`kit`, UI), committed (`liveKit` + `data`, audible
  after the next block) and serialised. `getStateInformation` first calls `settleLoads(5000)`: waits for running loads
  (the loader thread never needs the calling thread) and applies the newest finished result, so the saved state is the
  committed kit with complete sample identities. If a load is still running after 5 s, the requested kit is saved with
  `extra.loadPending = true`; its new samples carry no digest and are identified on reopen (residual, documented).
  A failed load keeps the reference without identity and reopens as Missing.

## Outputs (GPT-M1-09)
- A disabled output bus is passed to the engine as `nullptr`: voices on it render silently (they advance, so a bus
  enabled again resumes in place) and are never mixed into another bus (`discardedOutputVoices`). The pad shows
  "OUT n OFF (silent)". **[13 §4.7]** "disabled outputs are silent; fallback to main may become an explicit option in
  the routing milestone".

## Host transitions (GPT-M1-07/08)
- `reset()` (VST3 `setProcessing(false)`) still clears voices, trackers and selection at once – the host asks for
  processing state to be discarded, so nothing old is carried into new audio (offline renders included).
- New: the engine remembers the transport before a reset and classifies the first block after it
  (`seeksViaReset`, `startsViaReset`, `loopWrapsViaReset`); it records the level of the last output sample before each
  reset (`resetsCuttingAudio` > −60 dBFS).
- New: bounded transport recorder (1,024 events, lock-free FIFO, enabled only in the test identity): start, stop, seek,
  wrap, reset, first block after a reset, loop-flag change, blocks reaching the loop end, stale-gap fades – each with
  position, expected position, PPQ, loop points, tempo, flags, cut level. Detection logic unchanged (REAPER run 2:
  124/124 wraps).
- **[13 §4.8]** amended: the seek and start rows (5 ms fade / keep ringing) apply to hosts that do not flush; REAPER
  flushes at seek, start and bypass (measured in run 2), not at stop or loop wraps.

## Renderer and SRC (GPT-M1-10, GPT-M1-12) – details in 02b (docs/SRC.md)
- `renderVoice<Q, Stereo>`: voice state held in locals for the whole range, mono/stereo specialised, truncation instead
  of `floor` (positions are ≥ 0 whenever used), region-fade tests only when the range can reach a fade.
- High-quality sinc: positions and phases of up to 64 output samples are computed first, then one call computes all dot
  products with the widest kernel the CPU supports: AVX (`core/src/SrcAvx.cpp`, compiled alone with AVX code generation,
  no shared inline code; selected after a CPUID/XGETBV check) → SSE2 → scalar. Canonical summation order (8 partial
  sums, fixed fold), separate multiplies and adds, no FMA: **identical bits on every kernel, CPU and platform** (CI
  checks scalar/SSE2/AVX against the golden references on Linux and Windows; Windows MSVC = Linux GCC bit-exact).
  Rounding differs from v0.1.0's 4-partial-sum order: −139 / −141 dB in the golden scenarios; references regenerated,
  v0.1.0 references kept (`tests/data/golden_v010`).
- Validated SRC range stated: read ratio ≤ 4 (`kValidatedMaxRatio`); `highRatioVoices` counter; pad tag "SRC>4".

## Measurement hooks
- `Processor::maintenanceCost` (processor timer: snapshot reclamation, runs with the editor closed) and
  `editorTimerCost` (editor refresh) – logged by the test identity (GPT-M1-11).
- Test log: SRC kernel name at `prepare`, TRANSPORT lines, new counters in STATS lines.

## Unchanged
Kit JSON schema v1 and migration chain, host-state layout ("SAMPLERDUDU-STATE-1" + routing manifest + gzip + SHA-256),
DUDU-PCM-2 fingerprint, truncation rules, DUDU-SEL-1 selection hash, parameter IDs (T-ID-1 passes in REAPER run 2),
buses (main + 16 aux), plugin identities.
