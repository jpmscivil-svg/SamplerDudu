// Beta WS-C/E engine: buses, pad/bus/master chains, voice filter, pitch envelope, macros (T-R engine part, T-E19).
#include "TestUtil.h"
#include "sd/RtCheck.h"
namespace sd::rt { bool hooksActive(); }
using namespace sd;

namespace
{
std::shared_ptr<const SampleData> dc (int frames, float v) { return sdt::makeData (std::vector<float> ((size_t) frames, v), {}, 48000); }
Slot slot (const char* type, std::initializer_list<std::pair<const char*, double>> ps)
{
    Slot s; s.type = type; for (auto& p : ps) s.params.set (p.first, p.second); return s;
}
float at (const std::vector<float>& x, size_t i) { return i < x.size() ? x[i] : 0.0f; }
} // namespace

TEST (mix, pad_to_bus_to_aux_output_with_levels)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (2);
    for (auto& p : k.pads) p.velSens = 0;
    k.buses[0].used = true; k.buses[0].name = "Drums"; k.buses[0].output = 3; k.buses[0].levelDb = -6.0;
    k.pads[0].bus = 0; k.pads[1].output = 0;
    h.params.pad[0].level = -6.0f;
    h.engine.publish (sdt::snap (k, { { dc (48000, 0.5f) }, { dc (48000, 0.25f) } }));
    h.noteOn (36); h.noteOn (37); h.run (512);
    const float g = std::pow (10.0f, -6.0f / 20.0f);
    CHECK (std::abs (at (h.auxL[3], 300) - 0.5f * g * g) < 1e-5f);   // pad level x bus level, on aux 3 only
    CHECK (std::abs (at (h.outL, 300) - 0.25f) < 1e-6f);             // main carries pad 2 only
    CHECK (at (h.auxL[1], 300) == 0.0f);
}

TEST (mix, unused_bus_index_falls_back_to_the_pad_output)
{
    sdt::Harness h; auto k = sdt::kitWithPads (1); k.pads[0].velSens = 0; k.pads[0].bus = 2; k.pads[0].output = 4;   // bus 2 not used
    h.engine.publish (sdt::snap (k, { { dc (4800, 0.5f) } }));
    h.noteOn (36); h.run (256);
    CHECK (std::abs (at (h.auxL[4], 100) - 0.5f) < 1e-6f);
}

TEST (mix, bus_mute_and_solo)
{
    sdt::Harness h; auto k = sdt::kitWithPads (2);
    for (int b = 0; b < 2; ++b) { k.buses[(size_t) b].used = true; k.buses[(size_t) b].output = 0; k.pads[(size_t) b].bus = b; k.pads[(size_t) b].velSens = 0; }
    k.buses[1].solo = true;
    h.engine.publish (sdt::snap (k, { { dc (48000, 0.5f) }, { dc (48000, 0.125f) } }));
    h.noteOn (36); h.noteOn (37); h.run (512);
    CHECK (std::abs (at (h.outL, 300) - 0.125f) < 1e-6f);   // only the solo bus
    k.buses[1].solo = false; k.buses[1].mute = true;
    h.engine.publish (sdt::snap (k, { { dc (48000, 0.5f) }, { dc (48000, 0.125f) } }));
    h.run (1024);
    CHECK (std::abs (at (h.outL, 1400) - 0.5f) < 1e-6f);
}

TEST (mix, pad_chain_runs_before_level_and_pan)
{
    sdt::Harness h; auto k = sdt::kitWithPads (1); k.pads[0].velSens = 0;
    k.pads[0].fx.push_back (slot ("clip", { { "ceilingDb", -12.0 } }));
    h.params.pad[0].level = 6.0f;
    h.engine.publish (sdt::snap (k, { { dc (48000, 0.9f) } }));
    h.noteOn (36); h.run (512);
    const float c = std::pow (10.0f, -12.0f / 20.0f), g = std::pow (10.0f, 6.0f / 20.0f);
    CHECK (std::abs (at (h.outL, 300) - c * g) < 1e-4f);    // clipped at -12 dBFS, then +6 dB pad level
}

TEST (mix, disabled_or_unknown_slots_cost_nothing_t_e19)
{
    auto k = sdt::kitWithPads (16); for (auto& p : k.pads) p.velSens = 0;
    auto k2 = k;
    for (auto& p : k2.pads) if (p.used) { auto s = slot ("comp", {}); s.enabled = false; p.fx.push_back (s); p.fx.push_back (slot ("futureReverb", {})); }
    const auto a = sdt::snap (k, std::vector<std::vector<std::shared_ptr<const SampleData>>> (16, { dc (100, 0.1f) }));
    const auto b = sdt::snap (k2, std::vector<std::vector<std::shared_ptr<const SampleData>>> (16, { dc (100, 0.1f) }));
    CHECK (b->fxPads.empty());                      // nothing to run: the direct path, as without slots
    for (int i = 0; i < 16; ++i) CHECK (b->pads[(size_t) i].fx.empty());
    // and the kit keeps them (forward compatibility)
    LoadReport r; const auto k3 = kitFromJson (kitToJson (k2, {}), r);
    CHECK (k3.pads[0].fx.size() == 2 && ! k3.pads[0].fx[0].enabled && k3.pads[0].fx[1].type == "futureReverb");
}

TEST (mix, master_limiter_holds_the_ceiling)
{
    sdt::Harness h; auto k = sdt::kitWithPads (8);
    for (auto& p : k.pads) p.velSens = 0;
    k.masterFx.push_back (slot ("limiter", { { "ceilingDb", -1.0 } }));
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s;
    for (int i = 0; i < 8; ++i) s.push_back ({ sdt::makeData (sdt::noiseBurst (24000, (unsigned) i, 0.9f, 0.5), {}, 48000) });
    h.engine.publish (sdt::snap (k, s));
    for (int i = 0; i < 8; ++i) h.noteOn (36 + i);
    h.run (24000);
    CHECK (sdt::peak (h.outL.data(), h.outL.size()) <= std::pow (10.0, -1.0 / 20.0));
}

TEST (mix, voice_filter_low_pass_and_cutoff_parameter)
{
    auto level = [] (float cutoff)
    {
        sdt::Harness h; auto k = sdt::kitWithPads (1); k.pads[0].velSens = 0;
        k.pads[0].filter.type = FilterType::LowPass; k.pads[0].filter.cutoffHz = 20000;
        h.params.pad[0].cutoff = cutoff;   // the automatable parameter overrides the kit value
        h.engine.publish (sdt::snap (k, { { sdt::makeData (sdt::sine (48000, 8000, 48000, 0.5f), {}, 48000) } }));
        h.noteOn (36); h.run (24000);
        return sdt::rms (h.outL.data() + 12000, 12000);
    };
    const double open = level (20000), closed = level (800);
    sdt::note ("attenuationDb", 20 * std::log10 (closed / open));
    CHECK (20 * std::log10 (closed / open) < -35.0);   // 12 dB/oct, 3.3 octaves above 800 Hz
}

TEST (mix, pitch_envelope_starts_high_and_settles)
{
    sdt::Harness h; auto k = sdt::kitWithPads (1); k.pads[0].velSens = 0;
    k.pads[0].pitchEnv = { 12.0, 0.0, 200.0 };   // +12 st at the start, back to 0 over 200 ms
    h.engine.publish (sdt::snap (k, { { sdt::makeData (sdt::sine (96000, 500, 48000, 0.5f), {}, 48000) } }));
    h.noteOn (36); h.run (30000);
    auto crossings = [&] (size_t a, size_t b) { int c = 0; for (size_t i = a + 1; i < b; ++i) c += (h.outL[i - 1] < 0) != (h.outL[i] < 0); return c; };
    const int early = crossings (0, 480), late = crossings (24000, 24480);   // 10 ms windows
    sdt::note ("earlyCrossings", early); sdt::note ("lateCrossings", late);
    CHECK (std::abs (early - 20) <= 2);   // ~1 kHz at the start (500 Hz + 12 st)
    CHECK (std::abs (late - 10) <= 1);    // 500 Hz after the decay
}

TEST (mix, macros_drive_pad_level_and_slot_parameters)
{
    sdt::Harness h; auto k = sdt::kitWithPads (1); k.pads[0].velSens = 0;
    k.pads[0].fx.push_back (slot ("eq3", {}));
    k.macros[0].name = "Kick level"; k.macros[0].targets.push_back ({ "pad.0.level", -40.0, 0.0 });
    k.macros[1].targets.push_back ({ "pad.0.fx.0.outDb", 0.0, -12.0 });
    k.macros[2].targets.push_back ({ "pad.0.fx.9.nothing", 0, 1 });   // unknown target: ignored
    h.engine.publish (sdt::snap (k, { { dc (96000, 0.5f) } }));
    h.params.macro[0] = 0.5f; h.params.macro[1] = 0.0f;
    h.noteOn (36); h.run (1024);
    CHECK (std::abs (20 * std::log10 (at (h.outL, 1000) / 0.5f) + 20.0) < 0.01);   // -20 dB
    h.params.macro[1] = 1.0f; h.run (2048);
    CHECK (std::abs (20 * std::log10 (at (h.outL, 3000) / 0.5f) + 32.0) < 0.01);   // -20 dB pad, -12 dB eq output
}

TEST (mix, no_allocation_or_lock_with_buses_chains_and_macros)
{
    if (! rt::hooksActive()) return;
    sdt::Harness h (48000, 64); auto k = sdt::kitWithPads (16);
    for (int b = 0; b < 4; ++b) { k.buses[(size_t) b].used = true; k.buses[(size_t) b].output = b; k.buses[(size_t) b].fx.push_back (slot ("comp", {})); }
    k.masterFx.push_back (slot ("limiter", {}));
    for (int i = 0; i < 16; ++i)
    {
        auto& p = k.pads[(size_t) i]; p.bus = i % 5 - 1; p.filter.type = (i % 3) ? FilterType::LowPass : FilterType::Off;
        if (i % 2) { p.fx.push_back (slot ("eq3", { { "midGain", 3.0 } })); p.fx.push_back (slot ("transient", { { "attack", 50.0 } })); p.fx.push_back (slot ("sat", {})); }
        if (i % 4 == 0) p.pitchEnv = { 7.0, 1.0, 30.0 };
    }
    k.macros[0].targets.push_back ({ "bus.0.level", -12, 0 }); k.macros[1].targets.push_back ({ "pad.1.fx.0.midGain", -6, 6 });
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s;
    for (int i = 0; i < 16; ++i) s.push_back ({ sdt::makeData (sdt::noiseBurst (6000, (unsigned) i), sdt::noiseBurst (6000, (unsigned) i + 9), 44100) });
    h.engine.publish (sdt::snap (k, s));
    const auto a0 = rt::allocations.load(), l0 = rt::locks.load();
    juce::Random r (9);
    for (int b = 0; b < 3000; ++b)
    {
        for (int e = 0; e < 4; ++e) h.noteOn (36 + r.nextInt (16), 1 + r.nextInt (127), r.nextInt (64));
        h.params.macro[(size_t) (b % 2)] = r.nextFloat(); h.params.pad[(size_t) (b % 16)].cutoff = 200.0f + 10000.0f * r.nextFloat();
        h.runBlock(); h.outL.clear(); h.outR.clear(); for (auto& x : h.auxL) x.clear();
    }
    CHECK (rt::allocations.load() == a0); CHECK (rt::locks.load() == l0);
}

TEST (mix, block_size_invariance_with_buses_and_chains)
{
    auto render = [] (int block)
    {
        sdt::Harness h (48000, block); auto k = sdt::kitWithPads (6);
        k.buses[0].used = true; k.buses[0].output = 0; k.buses[0].fx.push_back (slot ("comp", { { "threshDb", -24.0 } }));
        k.masterFx.push_back (slot ("eq3", { { "highGain", -4.0 } }));
        for (int i = 0; i < 6; ++i) { auto& p = k.pads[(size_t) i]; p.bus = i < 3 ? 0 : -1; if (i % 2) p.fx.push_back (slot ("transient", { { "attack", 60.0 } })); p.filter.type = i == 4 ? FilterType::HighPass : FilterType::Off; p.filter.cutoffHz = 700; }
        k.pads[5].pitchEnv = { -5.0, 2.0, 40.0 };
        std::vector<std::vector<std::shared_ptr<const SampleData>>> s;
        for (int i = 0; i < 6; ++i) s.push_back ({ sdt::makeData (sdt::noiseBurst (9000, (unsigned) i + 3), {}, 44100) });
        h.engine.publish (sdt::snap (k, s));
        juce::Random r (4);
        std::vector<std::pair<int, int>> ev; for (int i = 0; i < 60; ++i) ev.push_back ({ r.nextInt (30000), 36 + r.nextInt (6) });
        std::sort (ev.begin(), ev.end());
        size_t e = 0;
        for (int pos = 0; pos < 32000; pos += block)
        {
            const int n = std::min (block, 32000 - pos);
            while (e < ev.size() && ev[e].first < pos + n) { h.noteOn (ev[e].second, 100, ev[e].first - pos); ++e; }
            h.runBlock (n);
        }
        return h.outL;
    };
    const auto a = render (1), b = render (64), c = render (333), d = render (4096);   // 4096 > mix buffer: processed in pieces
    CHECK (sdt::peak (a.data(), a.size()) > 0.01);
    CHECK (a == b); CHECK (a == c); CHECK (a == d);
}

TEST (mix, e_disabled_or_idle_processing_does_no_work)   // WS-E: "disabled processing must cost negligible CPU"
{
    // Evidence is structural, not a timing: (1) disabled slots never reach the audio thread (no runtime slot exists, the
    // output is bit-identical to no processing); (2) enabled chains with no input do no work (slot runs counted).
    auto build = [] (int mode)   // 0 none, 1 eight disabled slots on every pad/bus/master, 2 enabled chains
    {
        auto k = sdt::kitWithPads (64);
        for (int b = 0; b < 4; ++b) { k.buses[(size_t) b].used = true; }
        for (int i = 0; i < 64; ++i) k.pads[(size_t) i].bus = i % 5 == 0 ? i % 4 : -1;
        if (mode > 0)
        {
            std::vector<Slot> chain;
            for (auto* t : { "eq3", "comp", "transient", "sat", "clip", "eq3", "comp", "sat" }) { Slot s; s.type = t; s.enabled = mode == 2; chain.push_back (s); }
            for (auto& p : k.pads) p.fx = chain;
            for (auto& b : k.buses) b.fx = chain;
            k.masterFx = chain;
        }
        return k;
    };
    auto render = [&] (int mode, bool notes, std::int64_t& runs, size_t& fxPads)
    {
        sdt::Harness h (48000, 128);
        auto k = build (mode);
        std::vector<std::vector<std::shared_ptr<const SampleData>>> s;
        for (int i = 0; i < 64; ++i) s.push_back ({ sdt::makeData (sdt::noiseBurst (4800, (unsigned) i + 1), {}, 48000) });
        h.engine.publish (sdt::snap (k, s));
        h.runBlock();
        h.engine.slotRuns = 0;
        for (int b = 0; b < 200; ++b) { if (notes && b % 20 == 0) for (int i = 0; i < 8; ++i) h.noteOn (36 + (b / 20 + i * 7) % 64, 100); h.runBlock(); }
        runs = h.engine.slotRuns; fxPads = h.engine.fxPadCount();
        return h.outL;
    };
    std::int64_t r0, r1, r2, r2idle; size_t f0, f1, f2, f2idle;
    const auto none = render (0, true, r0, f0), disabled = render (1, true, r1, f1);
    render (2, true, r2, f2); render (2, false, r2idle, f2idle);
    sdt::note ("slotRunsDisabled", (double) r1); sdt::note ("slotRunsEnabledPlaying", (double) r2); sdt::note ("slotRunsEnabledIdle", (double) r2idle);
    CHECK (f1 == 0 && r1 == 0 && none == disabled);   // disabled = absent: no runtime slots, identical output
    CHECK (f2 == 64 && r2 > 0);                        // the enabled case really works when there is sound
    CHECK (r2idle == 0);                               // silent, settled chains: no work at all
}

TEST (mix, meters_only_while_listening_and_hq_render_switch_engine_level)   // mutation-testing gaps M09, M11 (engine level)
{
    auto run = [] (bool listening, Quality q, bool hqRender, bool offline, float* peak)
    {
        sdt::Harness h (48000, 128);
        auto k = sdt::kitWithPads (1); k.quality = q; k.highQualityRender = hqRender; k.pads[0].tuneSemis = 0.41;
        h.engine.publish (sdt::snap (k, { { sdt::makeData (sdt::noiseBurst (9000, 5), {}, 44100) } }));
        h.engine.setListening (listening); h.engine.setOffline (offline);
        h.noteOn (36, 110); for (int b = 0; b < 40; ++b) h.runBlock();
        if (peak) *peak = h.engine.takeOutputPeak (0);
        return h.outL;
    };
    float closed = -1, open = -1;
    run (false, Quality::High, false, false, &closed); run (true, Quality::High, false, false, &open);
    CHECK (closed == 0.0f && open > 0.01f);
    const auto high = run (false, Quality::High, false, true, nullptr), draft = run (false, Quality::Draft, false, true, nullptr);
    CHECK (high != draft);
    CHECK (run (false, Quality::Draft, true, true, nullptr) == high);    // switch on + offline = High
    CHECK (run (false, Quality::Draft, true, false, nullptr) == draft);  // switch on + live = Draft
}
