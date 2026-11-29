// v0.1.1 regression tests for GPT's independent M1 review (findings GPT-M1-01 … 14).
// Each test is written so it also compiles against v0.1.0 (parts that need v0.1.1 APIs are wrapped in V011(...)), and
// the tests marked [fails on v0.1.0] were run there to show the defect (docs/results/v011/baseline_vs_fix.txt).
#include "TestUtil.h"

using namespace sd;
#ifdef SD_ENGINE_V011
 #define V011(x) x
#else
 #define V011(x)
#endif

namespace
{
std::shared_ptr<const SampleData> dc (int frames, float v = 0.5f, double rate = 48000) { return sdt::makeData (std::vector<float> ((size_t) frames, v), {}, rate); }
float at (const std::vector<float>& x, size_t i) { return i < x.size() ? x[i] : 0.0f; }
} // namespace

// GPT-M1-01 [fails on v0.1.0]: All Notes Off / All Sound Off act on their own MIDI channel only
TEST (v011, m1_01_channel_mode_messages_are_channel_specific)
{
    for (int sound = 0; sound < 2; ++sound)
    {
        sdt::Harness h;
        auto k = sdt::kitWithPads (2);
        for (auto& p : k.pads) { p.playMode = PlayMode::Gate; p.velSens = 0; p.env = { 0, 0, 0, 1.0, 10.0 }; }
        k.pads[0].notes = { { 36, 1 } }; k.pads[1].notes = { { 38, 10 } };
        h.engine.publish (sdt::snap (k, { { dc (96000, 0.25f) }, { dc (96000, 0.5f) } }));
        h.noteOn (36, 100, 0, 1); h.noteOn (38, 100, 0, 10); h.run (512);
        CHECK (std::abs (at (h.outL, 500) - 0.75f) < 1e-5f);
        h.midi.addEvent (sound ? juce::MidiMessage::allSoundOff (1) : juce::MidiMessage::allNotesOff (1), 0);
        h.run (2048);
        CHECK (std::abs (at (h.outL, 512 + 2000) - 0.5f) < 1e-5f);   // channel 10 voice untouched, channel 1 voice gone
        CHECK (h.engine.activeVoices() == 1);
        h.midi.addEvent (sound ? juce::MidiMessage::allSoundOff (10) : juce::MidiMessage::allNotesOff (10), 0);
        h.run (2048);
        CHECK (h.engine.activeVoices() == 0);
    }
}

// GPT-M1-02 [fails on v0.1.0]: a wildcard and a channel-specific mapping of the same note hit the pad once
TEST (v011, m1_02_overlapping_mappings_trigger_a_pad_once)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (1);
    k.pads[0].velSens = 0;
    k.pads[0].notes = { { 36, 0 }, { 36, 10 } };
    k.pads[0].layerMode = LayerMode::RoundRobin;
    k.pads[0].layers.clear();
    for (int i = 0; i < 2; ++i) { Layer l; l.sample.absPath = "/rr" + juce::String (i); k.pads[0].layers.push_back (l); }
    h.engine.publish (sdt::snap (k, { { dc (2000, 0.25f), dc (2000, 0.5f) } }));
    h.noteOn (36, 100, 0, 10); h.run (256);
    CHECK (h.engine.stats().voicesStarted.load() == 1);
    CHECK (h.engine.padActivity (0) == 1);
    CHECK (std::abs (at (h.outL, 100) - 0.25f) < 1e-6f);   // one voice, first round-robin layer
    h.noteOn (36, 100, 0, 10); h.run (256);
    CHECK (std::abs (at (h.outL, 356) - 0.5f) < 1e-6f || std::abs (at (h.outL, 356) - 0.75f) < 1e-6f);   // second layer (+ first still ringing)
    CHECK (h.engine.stats().voicesStarted.load() == 2);    // round robin advanced once per event
}

// GPT-M1-03 [fails on v0.1.0]: a hit counts towards the pad limit while any of its layers sounds
TEST (v011, m1_03_layered_hits_respect_the_pad_limit_after_the_first_layer_ends)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (1);
    auto& p = k.pads[0];
    p.polyLimit = 1; p.layerMode = LayerMode::Velocity; p.layers.clear();
    for (int i = 0; i < 2; ++i) { Layer l; l.sample.absPath = "/lay" + juce::String (i); p.layers.push_back (l); }   // both play at every velocity
    h.engine.publish (sdt::snap (k, { { dc (100), dc (48000) } }));   // short first layer, long second layer
    h.noteOn (36); h.run (256);                                       // short layer has ended, long one rings
    CHECK (h.engine.activeVoices() == 1);
    h.noteOn (36); h.run (64);
    CHECK (h.engine.activeVoices() == 2);                // the new hit's two layers; the old hit was stolen
    CHECK (h.engine.stats().steals.load() == 1);
    for (int i = 0; i < 5; ++i) { h.noteOn (36); h.run (200); }
    CHECK (h.engine.activeVoices() == 1);                // never more than one hit (= its long layer) after the short one ends
}

// GPT-M1-04 [fails on v0.1.0]: a hit that will not sound does not choke or steal
TEST (v011, m1_04_missing_or_unplayable_hits_do_not_interrupt_valid_audio)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (3);
    k.pads[0].chokeGroup = 1; k.pads[1].chokeGroup = 1;      // pad 1's sample is missing
    k.pads[2].polyLimit = 1; k.pads[2].layers[0].velLo = 100; // pad 2: no layer below velocity 100
    h.engine.publish (sdt::snap (k, { { dc (48000, 0.5f) }, { nullptr }, { dc (48000, 0.25f) } }));
    h.noteOn (36, 127); h.run (256);
    h.noteOn (37, 127); h.run (1024);                        // missing sample in the same choke group
    CHECK (h.engine.stats().chokes.load() == 0);
    CHECK (std::abs (at (h.outL, 1200) - 0.5f) < 1e-5f);
    h.noteOn (38, 127); h.run (256);
    h.noteOn (38, 50); h.run (1024);                         // velocity with no layer: must not steal pad 2's voice
    CHECK (h.engine.stats().steals.load() == 0);
    CHECK (h.engine.activeVoices() == 2);
    CHECK (h.engine.stats().missingSampleHits.load() >= 1);
}

// GPT-M1-05 [fails on v0.1.0]: a snapshot built earlier but published later must not replace a newer one
TEST (v011, m1_05_stale_snapshot_is_not_published_after_a_newer_one)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (1); k.pads[0].velSens = 0;
    auto older = sdt::snap (k, { { dc (4000, 0.25f) } });   // built first (revision 1) ...
    auto newer = sdt::snap (k, { { dc (4000, 0.75f) } });   // ... a newer edit (revision 2) is built and published first
    V011 (older->revision = 1; newer->revision = 2;)
    h.engine.publish (std::move (newer));
    h.engine.publish (std::move (older));                    // the stalled publisher arrives last
    h.noteOn (36); h.run (256);
    CHECK (std::abs (at (h.outL, 100) - 0.75f) < 1e-6f);
    V011 (CHECK (h.engine.stats().stalePublishDropped.load() == 1);)
}

// GPT-M1-09 [fails on v0.1.0]: a pad routed to a disabled output is silent, never heard on the main output
TEST (v011, m1_09_disabled_output_is_silent_and_recovers_when_enabled)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (2);
    k.pads[0].output = 5; k.pads[1].output = 0;
    k.pads[0].velSens = 0; k.pads[1].velSens = 0;
    h.enabled[5] = false; h.wire();
    h.engine.publish (sdt::snap (k, { { dc (48000, 0.5f) }, { dc (48000, 0.125f) } }));
    h.noteOn (36); h.noteOn (37); h.run (512);
    CHECK (std::abs (at (h.outL, 300) - 0.125f) < 1e-6f);   // main carries only pad 1
    V011 (CHECK (h.engine.stats().discardedOutputVoices.load() == 1);)
    h.enabled[5] = true; h.wire(); h.run (512);              // bus enabled again while the voice rings
    CHECK (std::abs (at (h.auxL[5], 300) - 0.5f) < 1e-6f);
    CHECK (std::abs (at (h.outL, 800) - 0.125f) < 1e-6f);
}

// GPT-M1-14: "no repeat" is guaranteed whenever at least two layers are eligible, also when the eligible set changes
TEST (v011, m1_14_no_repeat_holds_whenever_two_layers_are_eligible)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (1);
    auto& p = k.pads[0];
    p.layerMode = LayerMode::Random; p.randomMode = RandomMode::ReproducibleNoRepeat; p.velSens = 0; p.polyLimit = 16; p.layers.clear();
    const int lo[4] = { 1, 1, 64, 100 }, hi[4] = { 127, 63, 127, 127 };   // overlapping velocity ranges
    std::vector<std::shared_ptr<const SampleData>> d;
    for (int i = 0; i < 4; ++i) { Layer l; l.sample.absPath = "/nr" + juce::String (i); l.velLo = lo[i]; l.velHi = hi[i]; p.layers.push_back (l); d.push_back (dc (32, 0.001f * (float) (1 << i))); }
    h.engine.publish (sdt::snap (k, { d }));
    h.t.playing = true; h.t.hasPosition = true;
    int prev = -1, repeatsWithChoice = 0, hits = 0;
    const int vels[6] = { 30, 70, 110, 30, 110, 70 };
    for (int i = 0; i < 600; ++i)
    {
        const int vel = vels[i % 6] + (i / 6) % 7;
        h.outL.clear(); h.noteOn (36, vel); h.run (64);
        const float v = at (h.outL, 10); int layer = -1;
        for (int j = 0; j < 4; ++j) if (std::abs (v - 0.001f * (float) (1 << j)) < 1e-7f) layer = j;
        int eligible = 0; for (int j = 0; j < 4; ++j) eligible += (vel >= lo[j] && vel <= hi[j]) ? 1 : 0;
        CHECK (layer >= 0);
        if (layer == prev && eligible >= 2) ++repeatsWithChoice;
        prev = layer; ++hits;
    }
    CHECK (hits == 600);
    CHECK (repeatsWithChoice == 0);
}

#ifdef SD_ENGINE_V011
// GPT-M1-07/08: transitions signalled with a host reset are accounted for; selection history is reset either way.
// 100+ loop wraps across loop lengths, tempos, block sizes and non-block-aligned boundaries, signalled by a position
// jump (host splits the block at the loop end) or by a reset (host flushes on loop) – every wrap is identified.
TEST (v011, m1_08_every_loop_wrap_is_identified_jump_or_reset)
{
    const int blocks[] = { 32, 64, 100, 256, 512, 1024 };
    const double bpms[] = { 90.0, 120.0, 173.3 };
    int expectedWraps = 0;
    for (int signal = 0; signal < 2; ++signal)
        for (int bi = 0; bi < 6; ++bi)
            for (int ti = 0; ti < 3; ++ti)
            {
                const double rate = 48000, bpm = bpms[ti];
                const double loopStartPpq = 4.0, loopLenPpq = 1.5 + bi * 0.37 + ti * 0.11;   // never block-aligned
                const juce::int64 ls = (juce::int64) std::llround (loopStartPpq * 60.0 / bpm * rate);
                const juce::int64 le = (juce::int64) std::llround ((loopStartPpq + loopLenPpq) * 60.0 / bpm * rate);
                sdt::Harness h (rate, blocks[bi]);
                auto k = sdt::kitWithPads (1); k.pads[0].layerMode = LayerMode::RoundRobin; k.pads[0].velSens = 0; k.pads[0].layers.clear();
                for (int i = 0; i < 3; ++i) { Layer l; l.sample.absPath = "/w" + juce::String (i); k.pads[0].layers.push_back (l); }
                h.engine.publish (sdt::snap (k, { { dc (16, 0.25f), dc (16, 0.5f), dc (16, 0.125f) } }));
                h.engine.setTransportDiagnostics (true);
                Transport t; t.hasPosition = true; t.playing = true; t.looping = true; t.hasPpq = true; t.bpm = bpm; t.hasLoop = true;
                t.loopStartPpq = loopStartPpq; t.loopEndPpq = loopStartPpq + loopLenPpq; t.timeInSamples = ls;
                std::vector<float> firstHit;   // level of the first hit after each wrap: identical on every pass
                const int wraps = 4;
                for (int w = 0; w <= wraps; ++w)
                {
                    bool hitThisPass = false;
                    while (t.timeInSamples < le)
                    {
                        const int n = (int) std::min<juce::int64> (blocks[bi], le - t.timeInSamples);   // block split at the loop end
                        t.ppq = (double) t.timeInSamples / rate * bpm / 60.0;
                        juce::MidiBuffer m;
                        const juce::int64 hitAt = ls + 100;
                        if (! hitThisPass && t.timeInSamples <= hitAt && hitAt < t.timeInSamples + n) { m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), (int) (hitAt - t.timeInSamples)); }
                        h.engine.process (h.pl.data(), h.pr.data(), n, m, t);
                        if (! hitThisPass && t.timeInSamples <= hitAt && hitAt < t.timeInSamples + n) { firstHit.push_back (h.bufL[0][(size_t) (hitAt - t.timeInSamples)]); hitThisPass = true; }
                        t.timeInSamples += n;
                    }
                    if (w == wraps) break;
                    t.timeInSamples = ls;   // wrap
                    if (signal == 1) h.engine.lifecycleReset();
                    ++expectedWraps;
                }
                const auto& s = h.engine.stats();
                CHECK (s.loopWraps.load() + s.loopWrapsViaReset.load() == wraps);
                CHECK (s.seeks.load() == 0 && s.seeksViaReset.load() == 0);
                for (auto v : firstHit) CHECK (std::abs (v - firstHit[0]) < 1e-7f);   // same round-robin choice each pass
                TransportEvent ev[256]; int nw = 0, k2;
                while ((k2 = h.engine.readTransportEvents (ev, 256)) > 0)
                    for (int i = 0; i < k2; ++i) nw += (ev[i].kind == TransportEvent::Wrap || ev[i].kind == TransportEvent::WrapViaReset) ? 1 : 0;
                CHECK (nw == wraps);
            }
    CHECK (expectedWraps == 144);
}

// GPT-M1-07: a host reset clears every voice and tracker at once – nothing from before the reset is heard after it
TEST (v011, m1_07_host_reset_discards_old_audio)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (1);
    h.engine.publish (sdt::snap (k, { { dc (48000, 0.5f) } }));
    h.t.playing = true; h.t.hasPosition = true;
    h.noteOn (36); h.run (1024);
    h.engine.lifecycleReset();
    h.t.timeInSamples = 96000;   // the host jumped (seek) and flushed
    h.outL.clear(); h.run (1024);
    CHECK (sdt::peak (h.outL.data(), h.outL.size()) == 0.0);
    CHECK (h.engine.stats().seeksViaReset.load() == 1);
}
#endif
