# Sampler Dudu v0.1.0 – architecture and algorithms (as built in M1)

Baseline: spec 13 v1.1, document 15, roadmap 09. Deviations are marked **[Δ M1]** with the reason.

## 1. Code map
| Part | Files | Notes |
|---|---|---|
| Kit model, JSON, migrations, host state | `core/include/sd/Kit.h`, `core/src/Kit.cpp` | `juce::var` based; unknown fields preserved at kit, pad and layer level; `library` namespace untouched |
| Hashing | `core/src/Sha256.cpp`, `core/src/Md5.cpp` | SHA-256 for identities and state integrity; MD5 only to verify FLAC STREAMINFO |
| Audio decode, DUDU-PCM-2, resolution, store | `core/include/sd/Audio.h`, `core/src/Audio.cpp` | Loader/message threads only |
| SRC kernels | `core/include/sd/Interp.h`, `core/src/Interp.cpp` | See `docs/SRC.md` |
| Real-time engine | `core/include/sd/Engine.h`, `core/src/Engine.cpp` | Audio thread; never allocates, locks or frees |
| RT checks | `core/include/sd/RtCheck.h`, `tests/RtHooks.cpp` | `ScopedRealtime` marks audio-thread code; test builds count `new`/`delete`/`pthread_mutex_lock` inside it |
| VST3 processor | `plugin/src/Processor.*` | Buses, parameters, state, loading, test-identity hooks (`SD_TEST_BUILD` only) |
| Editor | `plugin/src/Editor.*` | Logical 1120 × 720 layout, scaled uniformly (840 / 1120 / 1680 = 0.75 / 1 / 1.5) |
| Instrumentation | `plugin/src/Stats.*` | Whole-run histograms; plugin process time and callback gaps kept separate (GPT-M0-11) |
| Tools | `plugin/src/Shots.cpp`, `plugin/src/HostTests.cpp`, `tools/*.py`, `tests/reaper/*` | Screenshots, host harness, Python fingerprint reference, REAPER job harness |

## 2. Identity, buses, parameters (frozen from v0.1.0)
- VST3: company **Dudu**, manufacturer code `Dudu`, plugin code `SDud`, name "Sampler Dudu". Test identity (isolated REAPER
  only): "Sampler Dudu Test", `DuduTest`/`Dutt`/`SDtt` – same code plus test hooks; CI checks the product binary contains none.
- Outputs: Main (stereo) + Out 2 … Out 17 (16 stereo aux) = 34 channels; aux buses may be disabled – their pads fall back
  to Main. No inputs. Latency 0.
- 321 parameters, string IDs frozen and append-only (`tests/data/param_ids_v1.txt` holds ID + hash; the host harness
  fails if any frozen ID moves): `master`, then per pad 1–64 `pNN_level` (−96…+12 dB, −96 = −inf), `pNN_pan`, `pNN_tune`
  (±48 st), `pNN_mute`, `pNN_solo`. JUCE derives VST3 parameter IDs from the string hash; REAPER binds automation to them
  (X-02). JUCE MIDI-CC emulation is off (no hidden parameters).
- Everything else (samples, layers, envelopes, modes, notes, choke, outputs) lives in the kit, not in host parameters.

## 3. Kit format and host state
- `dudu.kit`, `schemaVersion` 1. Migration chain `migrateToCurrent`: v0 (M0 prototype layout) → v1 with a stored fixture;
  a newer schema opens best-effort **read-only** (Save refuses to overwrite; Save As works).
- Per sample: absolute path, path relative to the kit file, file SHA-256, DUDU-PCM-2 digest, frames, rate, channels.
- Corruption is reported per pad/layer (`LoadReport.padErrors`); valid pads still load.
- Kit files are written to a temporary file and swapped in; the previous file is kept as `.dudukit.bak`.
- Host state: `"SAMPLERDUDU-STATE-1"`, the uncompressed routing manifest `DUDU-ROUTING-V1{…}DUDU-END` (for the REAPER
  script), the instance ID, then gzip(JSON {kit, plugin}) and its SHA-256. A truncated or damaged state is rejected as a
  whole and the current kit stays. No audio is ever stored in the state.
- `setStateInformation` loads samples **synchronously**, so an offline render started straight after opening a project
  hears every pad (host test `state_recall…`, REAPER job `m1_recall`).

## 4. Samples: decode, identity, verification (GPT-M0-07, GPT-M0-10)
1. Container check before decoding: WAV/RF64 data chunk vs file size, AIFF SSND/COMM vs file size → **Truncated**.
2. Full decode (WAV, AIFF, FLAC via JUCE) in two streaming passes: pass 1 decides the domain (I24 / I32 / F32), pass 2
   hashes `DUDU-PCM-2 | domain | rate | channels | frames | layout | samples` and fills the playback copy (planar float,
   128 zero frames of padding on both sides so kernels never bounds-check).
3. FLAC: decoded audio is checked against the STREAMINFO MD5 → **Damaged** on mismatch (JUCE zero-fills a truncated FLAC
   silently; this check catches it). FLAC without MD5: accepted, shown "ok (unverified)".
4. Empty → **Empty**; NaN/Inf → **NonFinite** (identity kept, never played); >2 channels or 64-bit float → **Unsupported**.
5. No size/mtime cache exists: every load decodes and hashes. In-session edits reuse buffers already in memory only when
   path **and** digest are unchanged – that memory *is* the verified audio.
6. Resolution order: absolute path → path relative to the kit → search folders (by file name). A candidate is accepted
   only if its digest equals the stored one; otherwise the layer is **Changed** and its audio is never handed to the
   engine (no substitution). "Accept audio" adopts the new digest; "Locate" defines a new identity.
7. `SampleStore` keeps one buffer per digest process-wide (weak references), shared by all instances.

## 5. Real-time engine
**Snapshot hand-over and reclamation.** The message thread builds an immutable `KitSnapshot` (pads, layers with
`shared_ptr` buffers, note table) and `publish`es it into one atomic slot (an untaken older one is deleted there – the
audio thread never saw it). At block start the audio thread takes it; the previous snapshot is parked (16 slots) while any
voice or tracker still references it (plain counter, audio thread only), then pushed through a lock-free FIFO to the
message thread, which deletes it (`collectGarbage`, timer + after each publish). If the parking slots are full the swap
waits a block (counted). Buffers therefore stay valid through sample replacement, kit changes, instance destruction and
host lifecycle (tests `lifetime.*` under ASan/TSan).

**Voices.** Pool 128 (kit `maxVoices`, default 64). Per voice: position, increment = (source/host rate) · 2^(layer tune +
pad cents)/12 · 2^(pad tune param/12) per block, direction, AHDSR linear envelope (sample-accurate), region fades in the
source domain (automatic 1 ms fade at a trimmed end), velocity gain `(1 − s) + s · v²`, per-pad gain/pan ramped linearly
across each block (equal-power pan normalised to 0 dB at centre). Note-on at the exact sample offset (E-01).
Steal order: oldest on the same pad → oldest released → quietest. Per-pad polyphony counts hits (all layers of the
oldest hit go together). Choke groups fade every voice of other pads in the group.

**Fade trackers (GPT-M0-06).** A stolen/choked/sought voice becomes a tracker: the same render code with a 5 ms linear
ramp, so it follows pitch, level, pan. 512 trackers + 1,024 overflow (0.5 ms ramp) preallocated. Work budget per callback
64 voice-equivalents: above it the oldest fades are shortened to 0.5 ms. Hard cut only if the overflow list is full
(counted). No pre-rendered tails.

**Discontinuity policy (13 §4.8, GPT-M0-01)** in `Engine::handleTransport`:
| Situation | Detection | Action |
|---|---|---|
| Seek while playing (incl. resume after host bypass) | position ≠ expected ±1, not a loop wrap | fade all; reset selection |
| Loop wrap | backward jump while looping, landing within one block of the loop start (ppq) | keep voices; reset selection |
| Start / stop | playing flag changes | start: reset selection; stop: release gate pads |
| Stopped, wall-clock gap > 250 ms | live playing after a host bypass | fade stale voices |
| Irregular callbacks while playing | – | nothing |
| prepare / release / reset / offline render start or end | lifecycle | clear |
| `processBlockBypassed` | explicit | clear; output silence |

**Layer selection (GPT-M0-05).** Velocity (all matching layers = stack), round robin (resets at start, seek, loop wrap,
reset note), random: Reproducible = DUDU-SEL-1 `splitmix64(msKey, pad, group, ordinal)` with msKey = round(project
sample × 1000 / rate) (round-to-nearest makes ms-grid notes identical at every rate); No-repeat; Free. Transport stopped
→ running generator.

**MIDI.** Note on/off, all-notes-off (release gates), all-sound-off (fade). Note map: note × channel (0 = any); shared
notes trigger every pad. Listen FIFO written only while an editor is open. UI audition through a separate lock-free FIFO.

## 6. Editor
Pad grid (16 / 32 / 64), status badges (MISSING / CHANGED), activity flash, drag and drop (files → consecutive pads,
Shift → layers, `.dudukit` → load kit), click to audition (vertical position = velocity). Pad panel: name, colour,
Play/Mute/Solo, Level/Pan/Tune (host parameters), velocity sensitivity, waveform with draggable start/end (non-destructive),
layer list with status, Add/Remove/Locate/Accept, previous/next/random file in the folder, fades, gain, tune, velocity
range, reverse, AHDSR, play mode, layer and random mode, choke group, voices, output, note, channel, Learn. MIDI strip:
Listen (selection follows played pads; pinned for 1 s after any user action), note number/name/channel/velocity, ×N for
shared notes, "Assign to pad" for unmapped notes, Learn with Move/Share and sequence advance, 10 s timeout.

## 7. Test identity hooks (`SD_TEST_BUILD`, never in the product)
Kit autoload from `Documents\SamplerDudu-M0\m1\autoload.dudukit`; `bench.txt` `sub=N` times every N-sample piece of each
host block separately (a per-call CPU measure independent of the device block); a statistics log per instance in
`Documents\SamplerDudu-M0\logs\m1_test_<id>.log`.

---

## v0.1.1 changes (GPT independent M1 review)
See `docs/v011-architecture-changes.md` (also document 02 of the v0.1.1 review package): one hit per pad per event,
hit groups, choose-before-destroy, channel mode messages, revisioned publication, coherent saved state, silent disabled
outputs, reset classification and transport recorder, chunked SIMD SRC with identical bits, validated SRC range.
