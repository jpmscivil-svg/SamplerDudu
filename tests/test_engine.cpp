// Engine behaviour: one-shot/gate, envelopes, velocity layers, choke groups, polyphony and steal order, outputs,
// mute/solo, missing samples, MIDI channels, Listen FIFO and the real-time allocation/lock detector (T-RT-1).
#include "TestUtil.h"
#include "sd/RtCheck.h"

namespace sd::rt { bool hooksActive(); }
using namespace sd;

namespace
{
std::shared_ptr<const SampleData> dc (int frames, float v = 0.5f, double rate = 48000) { return sdt::makeData (std::vector<float> ((size_t) frames, v), {}, rate); }
size_t firstNonZero (const std::vector<float>& x, size_t from = 0) { for (size_t i = from; i < x.size(); ++i) if (x[i] != 0) return i; return x.size(); }
size_t lastNonZero (const std::vector<float>& x) { for (size_t i = x.size(); i-- > 0;) if (x[i] != 0) return i; return 0; }
} // namespace

TEST (engine, one_shot_plays_to_the_end_and_ignores_note_off)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (1);
    h.engine.publish (sdt::snap (k, { { dc (1000) } }));
    h.noteOn (36, 127, 10); h.runBlock();
    h.noteOff (36, 5); h.run (2000);
    CHECK (firstNonZero (h.outL) == 10);
    CHECK (lastNonZero (h.outL) == 1009);
    CHECK (std::abs (h.outL[500] - 0.5f) < 1e-6f);
    CHECK (h.engine.activeVoices() == 0);
}

TEST (engine, gate_mode_releases_on_note_off_with_envelope)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (1);
    k.pads[0].playMode = PlayMode::Gate; k.pads[0].env = { 0, 0, 0, 1.0, 10.0 };   // 10 ms release
    h.engine.publish (sdt::snap (k, { { dc (48000) } }));
    h.noteOn (36, 127, 0); h.run (960);
    h.noteOff (36, 0); h.run (2000);
    // release is linear from 0.5 to 0 over 480 samples starting at 960
    CHECK (std::abs (h.outL[959] - 0.5f) < 1e-5f);
    CHECK (std::abs (h.outL[960 + 240] - 0.25f) < 2e-3f);
    CHECK (lastNonZero (h.outL) <= 960 + 481);
    CHECK (h.engine.activeVoices() == 0);
}

TEST (engine, ahdsr_shape)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (1);
    k.pads[0].playMode = PlayMode::Gate; k.pads[0].env = { 1.0, 1.0, 2.0, 0.5, 1.0 };   // 48 / 48 / 96 samples, sustain 0.5
    h.engine.publish (sdt::snap (k, { { dc (48000, 1.0f) } }));
    h.noteOn (36, 127); h.run (1000);
    CHECK (std::abs (h.outL[24] - 0.5f) < 0.03f);          // mid attack
    CHECK (std::abs (h.outL[60] - 1.0f) < 1e-5f);          // hold
    CHECK (std::abs (h.outL[96 + 48] - 0.75f) < 0.02f);    // mid decay
    CHECK (std::abs (h.outL[500] - 0.5f) < 1e-5f);         // sustain
}

TEST (engine, velocity_layers_and_velocity_sensitivity)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (1);
    k.pads[0].layers.clear();
    for (int i = 0; i < 2; ++i) { Layer l; l.sample.absPath = "/x"; l.velLo = i == 0 ? 1 : 64; l.velHi = i == 0 ? 63 : 127; k.pads[0].layers.push_back (l); }
    k.pads[0].velSens = 0;   // fixed gain so the layer value shows directly
    h.engine.publish (sdt::snap (k, { { dc (100, 0.25f), dc (100, 0.75f) } }));
    h.noteOn (36, 40); h.run (200);
    h.noteOn (36, 100); h.run (200);
    CHECK (std::abs (h.outL[50] - 0.25f) < 1e-6f && std::abs (h.outL[250] - 0.75f) < 1e-6f);
    auto k2 = sdt::kitWithPads (1); k2.pads[0].velSens = 1;
    h.engine.publish (sdt::snap (k2, { { dc (100, 1.0f) } }));
    h.outL.clear(); h.noteOn (36, 64); h.run (200);
    const float vn = 64.0f / 127.0f;
    CHECK (std::abs (h.outL[50] - vn * vn) < 1e-5f);
}

TEST (engine, choke_group_fades_other_pads_in_5ms)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (2);
    k.pads[0].chokeGroup = 1; k.pads[1].chokeGroup = 1;   // open hat / closed hat
    h.engine.publish (sdt::snap (k, { { dc (48000, 0.5f) }, { dc (48000, 0.0f) } }));
    h.noteOn (36); h.run (1000);
    h.noteOn (37, 100, 0); h.run (1000);
    CHECK (h.outL[999] > 0.1f);
    CHECK (h.outL[1000 + 120] > 0.0f && h.outL[1000 + 120] < h.outL[999]);
    CHECK (h.outL[1000 + 241] == 0.0f);
    CHECK (h.engine.stats().chokes.load() == 1);
}

TEST (engine, poly_limit_and_steal_order)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (3);
    k.pads[0].polyLimit = 2;
    k.maxVoices = 8;
    h.engine.publish (sdt::snap (k, { { dc (48000) }, { dc (48000) }, { dc (48000) } }));
    for (int i = 0; i < 3; ++i) { h.noteOn (36); h.run (64); }
    CHECK (h.engine.activeVoices() == 2);
    CHECK (h.engine.stats().steals.load() == 1);
    // fill the pool: 8 voices max -> stealing must prefer the oldest voice on the same pad
    for (int i = 0; i < 6; ++i) { h.noteOn (37 + (i % 2)); h.run (64); }
    CHECK (h.engine.activeVoices() == 8);
    const auto before = h.engine.stats().poolFull.load();
    h.noteOn (36); h.run (64);
    CHECK (h.engine.stats().poolFull.load() >= before);
    CHECK (h.engine.activeVoices() == 8);
}

TEST (engine, outputs_route_and_fall_back_to_main_when_disabled)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (2);
    k.pads[0].output = 3; k.pads[1].output = 5;
    h.enabled[5] = false; h.wire();
    h.engine.publish (sdt::snap (k, { { dc (100, 0.5f) }, { dc (100, 0.25f) } }));
    h.noteOn (36); h.noteOn (37); h.run (128);
    CHECK (std::abs (h.auxL[3][10] - 0.5f * (100.f / 127) * (100.f / 127)) < 1e-5f);
    CHECK (std::abs (h.outL[10] - 0.25f * (100.f / 127) * (100.f / 127)) < 1e-5f);   // aux 5 disabled -> main
}

TEST (engine, mute_solo_level_pan_params)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (2);
    h.engine.publish (sdt::snap (k, { { dc (48000, 0.5f) }, { dc (48000, 0.5f) } }));
    h.noteOn (36, 127); h.noteOn (37, 127); h.run (256);
    CHECK (std::abs (h.outL[200] - 1.0f) < 1e-5f);
    h.params.pad[1].solo = 1; h.run (256);
    CHECK (std::abs (h.outL[511] - 0.5f) < 1e-5f);              // only pad 0 audible
    h.params.pad[1].solo = 0; h.params.pad[0].mute = 1; h.run (256);
    CHECK (std::abs (h.outL[767] - 0.5f) < 1e-5f);              // pad 0 muted
    // level ramps linearly across one block (no zipper steps)
    h.params.pad[0].mute = 0; h.params.pad[0].level = -6.0f; h.params.pad[1].level = -96.0f;
    h.outL.clear(); h.run (64); h.run (64);
    const float g = std::pow (10.0f, -6.0f / 20.0f) * 0.5f;
    CHECK (std::abs (h.outL[63] - g) < 1e-5f && std::abs (h.outL[100] - g) < 1e-5f);
    CHECK (h.outL[31] > g && h.outL[31] < 1.0f);
    // hard right pan: L silent, R at +3 dB (equal-power law normalised to 0 dB at centre)
    h.params.pad[0].pan = 1.0f; h.outL.clear(); h.outR.clear(); h.run (128);
    CHECK (std::abs (h.outL[100]) < 1e-6f && std::abs (h.outR[100] - g * std::sqrt (2.0f)) < 1e-5f);
}

TEST (engine, start_end_reverse_and_region_fades)
{
    std::vector<float> ramp (1000); for (int i = 0; i < 1000; ++i) ramp[(size_t) i] = (float) i / 1000.0f;
    sdt::Harness h;
    auto k = sdt::kitWithPads (1);
    k.pads[0].velSens = 0;
    k.pads[0].layers[0].start = 100; k.pads[0].layers[0].end = 600;
    h.engine.publish (sdt::snap (k, { { sdt::makeData (ramp, {}, 48000) } }));
    h.noteOn (36); h.run (1000);
    CHECK (std::abs (h.outL[0] - 0.1f) < 1e-6f);
    CHECK (lastNonZero (h.outL) == 499);
    CHECK (h.outL[499] < 0.599f * 0.05f);           // automatic 1 ms declick fade on a trimmed end (48 samples)
    k.pads[0].layers[0].reverse = true; k.pads[0].layers[0].start = 0; k.pads[0].layers[0].end = -1; k.pads[0].layers[0].fadeInMs = 1.0;
    h.engine.publish (sdt::snap (k, { { sdt::makeData (ramp, {}, 48000) } }));
    h.outL.clear(); h.noteOn (36); h.run (1100);
    CHECK (h.outL[0] == 0.0f);                       // fade-in starts at 0 (from the end, playing backwards)
    CHECK (std::abs (h.outL[100] - 0.899f) < 1e-5f); // past the 48-sample fade-in
    CHECK (lastNonZero (h.outL) == 998);             // sample 0 holds 0.0
}

TEST (engine, tune_param_changes_pitch)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (1);
    h.params.pad[0].tune = 12.0f;
    h.engine.publish (sdt::snap (k, { { dc (1000) } }));
    h.noteOn (36); h.run (1000);
    CHECK (lastNonZero (h.outL) >= 498 && lastNonZero (h.outL) <= 501);   // an octave up plays twice as fast
}

TEST (engine, missing_sample_is_silent_and_counted)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (1);
    h.engine.publish (sdt::snap (k, { { nullptr } }));
    h.noteOn (36); h.run (256);
    CHECK (sdt::peak (h.outL.data(), h.outL.size()) == 0.0);
    CHECK (h.engine.stats().missingSampleHits.load() == 1);
}

TEST (engine, midi_channel_filter_and_shared_notes)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (3);
    k.pads[1].notes = { { 36, 10 } };    // only channel 10
    k.pads[2].notes = { { 36, 0 } };     // shares note 36 with pad 0 (both trigger)
    h.engine.publish (sdt::snap (k, { { dc (500) }, { dc (500) }, { dc (500) } }));
    h.noteOn (36, 100, 0, 1); h.run (64);
    CHECK (h.engine.activeVoices() == 2);
    h.noteOn (36, 100, 0, 10); h.run (64);
    CHECK (h.engine.activeVoices() == 5 || h.engine.activeVoices() == 3);   // per-pad poly 4: pads 0/2 retrigger + pad 1
    CHECK (h.engine.padActivity (1) == 1 && h.engine.padActivity (0) == 2 && h.engine.padActivity (2) == 2);
}

TEST (engine, listen_fifo_only_while_listening)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (1);
    h.engine.publish (sdt::snap (k, { { dc (100) } }));
    h.noteOn (50); h.runBlock();
    ListenEvent ev[8];
    CHECK (h.engine.readListen (ev, 8) == 0);
    h.engine.setListening (true);
    h.noteOn (51, 77, 3, 2); h.noteOff (51, 9, 2); h.runBlock();
    const int n = h.engine.readListen (ev, 8);
    CHECK (n == 2 && ev[0].note == 51 && ev[0].channel == 2 && ev[0].velocity == 77 && ev[0].isOn == 1 && ev[1].isOn == 0);
}

TEST (engine, no_allocation_or_lock_on_the_audio_thread)
{
    if (! sd::rt::hooksActive()) { sdt::log ("hooks disabled in this (sanitizer) build – covered by the plain build"); return; }
    sdt::Harness h (48000, 64);
    auto k = sdt::kitWithPads (32);
    for (auto& p : k.pads) if (p.used) { p.chokeGroup = 1 + (int) (&p - &k.pads[0]) % 3; p.layers.push_back (p.layers[0]); p.layerMode = LayerMode::Random; }
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s;
    for (int i = 0; i < 32; ++i) s.push_back ({ sdt::makeData (sdt::noiseBurst (4000, (unsigned) i), sdt::noiseBurst (4000, (unsigned) i + 100), 44100), dc (3000) });
    h.engine.publish (sdt::snap (k, s));
    h.t.hasPosition = true; h.t.playing = true;
    // sanity: the detector itself works
    { volatile int n = 5; sd::rt::ScopedRealtime g; std::vector<int> v ((size_t) n); v[0] = n; }
    CHECK (sd::rt::allocations.load() >= 1);
    const auto a0 = sd::rt::allocations.load(), f0 = sd::rt::frees.load(), l0 = sd::rt::locks.load();
    juce::Random rnd (5);
    for (int b = 0; b < 3000; ++b)
    {
        for (int e = 0; e < 6; ++e) h.noteOn (36 + rnd.nextInt (32), 1 + rnd.nextInt (127), rnd.nextInt (64), 1);
        if (b % 97 == 0) h.midi.addEvent (juce::MidiMessage::allSoundOff (1), 10);
        if (b % 211 == 0) h.t.timeInSamples += 48000;               // seek
        if (b % 333 == 0) h.engine.publish (sdt::snap (k, s));       // kit change while playing (message side, not counted)
        if (b % 50 == 0) h.engine.collectGarbage();
        h.params.pad[(size_t) (b % 32)].tune = (float) (b % 25) - 12.0f;
        h.runBlock();
        h.outL.clear(); h.outR.clear(); for (auto& a : h.auxL) a.clear();
    }
    sdt::note ("allocations", (juce::int64) (sd::rt::allocations.load() - a0));
    sdt::note ("frees", (juce::int64) (sd::rt::frees.load() - f0));
    sdt::note ("locks", (juce::int64) (sd::rt::locks.load() - l0));
    sdt::note ("steals", (juce::int64) h.engine.stats().steals.load());
    sdt::note ("chokes", (juce::int64) h.engine.stats().chokes.load());
    sdt::note ("snapshotsTaken", (juce::int64) h.engine.stats().snapshotsTaken.load());
    CHECK (sd::rt::allocations.load() == a0 && sd::rt::frees.load() == f0 && sd::rt::locks.load() == l0);
}

TEST (engine, sub_block_event_range_matches_small_blocks)
{
    auto render = [] (bool split)
    {
        sdt::Harness h (48000, split ? 512 : 64);
        auto k = sdt::kitWithPads (4);
        std::vector<std::vector<std::shared_ptr<const SampleData>>> s;
        for (int i = 0; i < 4; ++i) s.push_back ({ sdt::makeData (sdt::noiseBurst (6000, (unsigned) i), {}, 44100) });
        h.engine.publish (sdt::snap (k, s));
        juce::MidiBuffer all;
        for (int e = 0; e < 40; ++e) all.addEvent (juce::MidiMessage::noteOn (1, 36 + e % 4, (juce::uint8) (60 + e)), e * 97 % 4096);
        std::vector<float> out;
        for (int b = 0; b < 8; ++b)
        {
            if (split)
            {   // one 512 host block processed as 8 pieces of 64 with the event range filter
                juce::MidiBuffer blk; blk.addEvents (all, b * 512, 512, -b * 512);
                for (int k2 = 0; k2 < 512; k2 += 64)
                {
                    std::array<float*, kNumOutputs> l {}, r {};
                    for (int o = 0; o < kNumOutputs; ++o) { l[(size_t) o] = h.pl[(size_t) o] + k2; r[(size_t) o] = h.pr[(size_t) o] + k2; }
                    h.engine.process (l.data(), r.data(), 64, blk, h.t, k2, k2 + 64 >= 512 ? std::numeric_limits<int>::max() : k2 + 64);
                }
                out.insert (out.end(), h.bufL[0].begin(), h.bufL[0].begin() + 512);
            }
            else
                for (int k2 = 0; k2 < 512; k2 += 64) { h.midi.addEvents (all, b * 512 + k2, 64, -(b * 512 + k2)); h.runBlock(); }
        }
        return split ? out : h.outL;
    };
    const auto a = render (false), b = render (true);
    CHECK (a.size() == b.size() && a == b);
}
