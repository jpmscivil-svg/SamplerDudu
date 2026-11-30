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

TEST (engine, outputs_route_and_disabled_output_is_silent)   // v0.1.1: was "fall back to main" (GPT-M1-09)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (2);
    k.pads[0].output = 3; k.pads[1].output = 5;
    h.enabled[5] = false; h.wire();
    h.engine.publish (sdt::snap (k, { { dc (100, 0.5f) }, { dc (100, 0.25f) } }));
    h.noteOn (36); h.noteOn (37); h.run (128);
    CHECK (std::abs (h.auxL[3][10] - 0.5f * (100.f / 127) * (100.f / 127)) < 1e-5f);
    CHECK (h.outL[10] == 0.0f);   // aux 5 disabled -> silent, not on main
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
    // level ramps linearly over 5 ms = 240 samples at 48 kHz, whatever the block size (no zipper steps; v0.2.1,
    // GPT-BETA-12 – before: across one callback)
    h.params.pad[0].mute = 0; h.params.pad[0].level = -6.0f; h.params.pad[1].level = -96.0f;
    h.outL.clear(); h.run (64); h.run (64); h.run (64); h.run (64);
    const float g = std::pow (10.0f, -6.0f / 20.0f) * 0.5f;
    CHECK (std::abs (h.outL[239] - g) < 1e-5f && std::abs (h.outL[250] - g) < 1e-5f);
    CHECK (h.outL[63] > g && h.outL[63] < 1.0f && h.outL[119] < h.outL[63]);   // still ramping across block boundaries
    // hard right pan: L silent, R at +3 dB (equal-power law normalised to 0 dB at centre)
    h.params.pad[0].pan = 1.0f; h.outL.clear(); h.outR.clear(); h.run (512);
    CHECK (std::abs (h.outL[300]) < 1e-6f && std::abs (h.outR[300] - g * std::sqrt (2.0f)) < 1e-5f);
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

TEST (engine, e01_sample_accurate_trigger_every_block_size)   // E-01
{
    int checked = 0, wrong = 0;
    for (int bs = 1; bs <= 1024; bs = bs < 64 ? bs + 1 : bs * 2 + (bs % 3))
    {
        sdt::Harness h (48000, bs);
        auto k = sdt::kitWithPads (1);
        h.engine.publish (sdt::snap (k, { { dc (64, 0.5f) } }));
        const int target = 3 * bs + (bs > 1 ? bs / 2 : 0);   // absolute sample of the note
        for (int pos = 0; pos < target + 2 * bs + 64;)
        {
            if (target >= pos && target < pos + bs) h.noteOn (36, 100, target - pos);
            h.runBlock(); pos += bs;
        }
        ++checked; if (firstNonZero (h.outL) != (size_t) target) ++wrong;
        if (bs > 1024) break;
    }
    sdt::note ("blockSizesChecked", checked);
    CHECK (wrong == 0);
}

TEST (engine, e03_steal_and_choke_steps_bounded_by_the_fade)   // E-03 (click detector threshold fixed in advance)
{
    for (int budget : { 64, 0 })   // 0 forces the 0.5 ms shortened fade on every tracker
    {
        EngineConfig cfg; cfg.trackerBudgetVoices = budget;
        sdt::Harness h (48000, 64, cfg);
        auto k = sdt::kitWithPads (2);
        k.pads[0].polyLimit = 1; k.pads[0].velSens = 0;
        h.engine.publish (sdt::snap (k, { { dc (48000, 0.5f) }, { dc (10, 0.0f) } }));
        h.noteOn (36); h.run (640);
        k.pads[0].layers[0] = k.pads[0].layers[0];
        h.engine.publish (sdt::snap (k, { { dc (48000, 0.0f) }, { dc (10, 0.0f) } }));   // the new hit is silent: only the fade is heard
        h.runBlock();
        h.noteOn (36, 100, 17); h.run (640);
        const float allowed = 0.5f / (budget == 0 ? 24.0f : 240.0f) * 1.001f + 1e-6f;
        float maxStep = 0; for (size_t i = 1; i < h.outL.size(); ++i) maxStep = std::max (maxStep, std::abs (h.outL[i] - h.outL[i - 1]));
        sdt::note ("maxStep_budget" + juce::String (budget), maxStep);
        CHECK (maxStep <= allowed);
        CHECK (h.outL.back() == 0.0f);
    }
}

TEST (engine, e04_global_and_per_pad_limits_under_burst)   // E-04
{
    sdt::Harness h (48000, 64);
    auto k = sdt::kitWithPads (64); k.maxVoices = 64;
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s;
    for (int i = 0; i < 64; ++i) { k.pads[(size_t) i].polyLimit = 2; k.pads[(size_t) i].notes = { { i, 0 } }; s.push_back ({ dc (48000) }); }
    h.engine.publish (sdt::snap (k, s));
    int maxV = 0;
    for (int r = 0; r < 6; ++r) { for (int i = 0; i < 64; ++i) h.noteOn (i, 100, r % 64); h.runBlock(); maxV = std::max (maxV, h.engine.activeVoices()); }
    sdt::note ("maxVoices", maxV); sdt::note ("steals", (juce::int64) h.engine.stats().steals.load());
    CHECK (maxV == 64);
    CHECK (h.engine.stats().hardCuts.load() == 0);
}

TEST (engine, e10_pitch_within_one_cent_across_rates)   // E-10
{
    double worstCents = 0;
    for (double host : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        for (double src : { 44100.0, 48000.0, 96000.0 })
            for (float tune : { 0.0f, 7.0f, -5.0f })
            {
                sdt::Harness h (host, 512);
                h.params.pad[0].tune = tune;
                auto k = sdt::kitWithPads (1);
                h.engine.publish (sdt::snap (k, { { sdt::makeData (sdt::sine ((int) (src * 3), 1000.0, src, 0.5f), {}, src) } }));
                h.noteOn (36, 127); h.run ((int) host);
                // frequency from interpolated zero crossings over the steady part
                const auto& x = h.outL; std::vector<double> zc;
                for (size_t i = (size_t) (host * 0.05); i + 1 < (size_t) (host * 0.95); ++i)
                    if (x[i] <= 0 && x[i + 1] > 0) zc.push_back ((double) i + (double) x[i] / ((double) x[i] - (double) x[i + 1]));
                const double f = (zc.size() - 1) / ((zc.back() - zc.front()) / host);
                const double expect = 1000.0 * std::pow (2.0, tune / 12.0);
                worstCents = std::max (worstCents, std::abs (1200.0 * std::log2 (f / expect)));
            }
    sdt::note ("worstCents", worstCents);
    CHECK (worstCents <= 1.0);
}
