// v0.2.1-beta: regression tests for GPT's independent beta review (GPT-BETA-01 … 15). Each test is first run against the
// untouched beta candidate (branch beta-candidate, 4101f66) to show the defect, then against the fix
// (docs/results/v021/baseline_vs_fix_core.txt).
#include "TestUtil.h"
#include "sd/Dsp.h"
#include "sd/Kit.h"

using namespace sd;

namespace
{
Slot slotOf (const char* type, std::initializer_list<std::pair<const char*, double>> ps)
{
    Slot s; s.type = type; for (auto& p : ps) s.params.set (p.first, p.second); return s;
}
std::array<float, dsp::kMaxParams> eqParams (float lowG, float midG, float highG)
{
    std::array<float, dsp::kMaxParams> p {};
    const auto* pi = dsp::paramInfo (dsp::BlockType::Eq3);
    for (int i = 0; i < dsp::paramCount (dsp::BlockType::Eq3); ++i) p[(size_t) i] = pi[i].def;
    p[1] = lowG; p[3] = midG; p[6] = highG;
    return p;
}
bool allFinite (const std::vector<float>& x) { for (float v : x) if (! std::isfinite (v)) return false; return true; }
} // namespace

// GPT-BETA-01: an EQ band taken through 0 dB must not keep (and later replay) its old filter history
TEST (v021, beta01_eq_band_at_zero_gain_never_resurrects_old_audio)
{
    int combos = 0, failures = 0; double worst = 0;
    for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        for (int band = 0; band < 3; ++band)
            for (int block : { 1, 16, 64, 333, 2048 })
            {
                dsp::SlotState st; st.reset (dsp::BlockType::Eq3);
                const float g18[3] = { band == 0 ? 18.0f : 0.0f, band == 1 ? 18.0f : 0.0f, band == 2 ? 18.0f : 0.0f };
                auto on = eqParams (g18[0], g18[1], g18[2]), off = eqParams (0, 0, 0);
                std::vector<float> L ((size_t) block), R ((size_t) block);
                auto run = [&] (const std::array<float, dsp::kMaxParams>& p, int samples, bool impulse, double& peak, int& ran)
                {
                    peak = 0; ran = 0;
                    for (int done = 0; done < samples; done += block)
                    {
                        const int n = std::min (block, samples - done);
                        std::fill (L.begin(), L.end(), 0.0f); std::fill (R.begin(), R.end(), 0.0f);
                        if (impulse && done == 0) { L[0] = 1.0f; R[0] = 1.0f; }
                        ran += dsp::process (st, dsp::BlockType::Eq3, p.data(), fs, L.data(), R.data(), n, (std::uint64_t) done) ? 1 : 0;
                        peak = std::max (peak, sdt::peak (L.data(), (size_t) n)); peak = std::max (peak, sdt::peak (R.data(), (size_t) n));
                    }
                };
                double pk; int ran;
                run (on, 64, true, pk, ran);                                  // impulse through +18 dB: the band rings
                run (off, (int) fs, false, pk, ran);                          // band at 0 dB, one second of silence
                const int ranWhileOff = ran;
                run (on, (int) (fs / 2), false, pk, ran);                     // back to +18 dB, still silence
                ++combos;
                worst = std::max (worst, pk);
                if (pk != 0.0 || ranWhileOff > 1) ++failures;                 // silence in → exact silence out; the block sleeps
            }
    sdt::note ("combos", combos); sdt::note ("worst_resurrected_dbfs", sdt::toDb (worst)); sdt::note ("failures", failures);
    CHECK (combos == 90);
    CHECK (failures == 0);
}

// GPT-BETA-01 through the engine: a macro sweeps a pad EQ band through 0 dB while no voice plays
TEST (v021, beta01_macro_through_zero_gain_after_a_hit_stays_silent)
{
    sdt::Harness h (48000, 64);
    auto k = sdt::kitWithPads (1);
    k.pads[0].fx.push_back (slotOf ("eq3", { { "lowGain", 18.0 }, { "lowFreq", 80.0 } }));
    k.macros[0].targets.push_back ({ "pad.0.fx.0.lowGain", -18.0, 18.0 });
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s { { sdt::makeData (sdt::noiseBurst (2400, 3), {}, 48000) } };
    h.params.macro[0] = 1.0f;                                   // +18 dB
    CHECK (h.engine.publish (sdt::snap (k, s)));
    h.noteOn (36, 127); h.run (4800);                           // hit and ring
    h.params.macro[0] = 0.5f; h.run (48000);                    // exactly 0 dB, 1 s: voice long finished
    const auto mark = h.outL.size();
    h.params.macro[0] = 1.0f; h.run (24000);                    // back to +18 dB, no voice
    double pk = 0; for (size_t i = mark; i < h.outL.size(); ++i) pk = std::max (pk, (double) std::abs (h.outL[i]));
    sdt::note ("output_after_reenable_dbfs", sdt::toDb (pk));
    CHECK (pk == 0.0);
}

// GPT-BETA-11: macro targets are validated before they reach the engine
TEST (v021, beta11_hostile_macro_targets_are_bounded_finite_and_cheap)
{
    constexpr int kCapTotal = 256;   // = kMaxMacroTargetsTotal (Kit.h, v0.2.1)
    // 1. ranges: values far outside every target's range, and an overflowing range (max - min = -inf → NaN at 0)
    Kit src = sdt::kitWithPads (1);
    src.pads[0].fx.push_back (slotOf ("eq3", {}));
    src.buses[0].used = true; src.pads[0].bus = 0;
    src.macros[0].targets = { { "pad.0.level", 1e308, -1e308 }, { "pad.0.tune", 5000, 9000 }, { "pad.0.cutoff", -50, 1e9 },
                              { "pad.0.res", -3, 40 }, { "bus.0.level", 400, 900 }, { "pad.0.fx.0.lowGain", 1e308, -1e308 } };
    LoadReport rep;
    Kit k = kitFromJson (kitToJson (src, {}), rep);
    CHECK (k.macros[0].targets.size() == 6);
    for (auto& t : k.macros[0].targets) { CHECK (std::isfinite (t.min) && std::isfinite (t.max)); }
    CHECK (k.macros[0].targets[0].min <= 12.0 && k.macros[0].targets[0].max >= -96.0);            // pad level dB range
    CHECK (k.macros[0].targets[1].min <= 48.0 && k.macros[0].targets[1].max <= 48.0);             // tune range
    CHECK (k.macros[0].targets[4].max <= 12.0);                                                   // bus level range
    sdt::Harness h (48000, 64);
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s { { sdt::makeData (sdt::noiseBurst (4800, 5), {}, 48000) } };
    CHECK (h.engine.publish (sdt::snap (k, s)));
    for (float mv : { 0.0f, 0.5f, 1.0f }) { h.params.macro[0] = mv; h.noteOn (36, 100); h.run (4800); }
    CHECK (allFinite (h.outL) && allFinite (h.outR));
    double pk = 0; for (float x : h.outL) pk = std::max (pk, (double) std::abs (x));
    sdt::note ("peak_with_hostile_ranges", pk);
    CHECK (pk < 64.0);                                                                             // +12 dB on a 0.5 burst at most, plus slack

    // 2. counts: a kit that asks for 100,000 targets is capped (load report says so), and the engine never sees more
    Kit big = sdt::kitWithPads (1);
    for (int i = 0; i < 100000; ++i) big.macros[(size_t) (i % kNumMacros)].targets.push_back ({ "pad.0.level", -6, 0 });
    LoadReport r2;
    Kit back = kitFromJson (kitToJson (big, {}), r2);
    size_t total = 0; for (auto& m : back.macros) total += m.targets.size();
    sdt::note ("targets_after_load", (int) total);
    CHECK (total <= (size_t) kCapTotal);
    CHECK (r2.padErrors.joinIntoString ("|").contains ("macro"));
    auto snap = sdt::snap (big, { { sdt::makeData (sdt::noiseBurst (480, 1), {}, 48000) } });     // built in code: capped at snapshot build too
    CHECK (snap->macroTargets.size() <= (size_t) kCapTotal);
}

// GPT-BETA-12: identical parameter changes at identical sample positions give identical output at any block size
TEST (v021, beta12_dynamic_parameter_changes_are_block_size_invariant)
{
    auto k = sdt::kitWithPads (2);
    k.buses[0].used = true; k.buses[0].output = 0; k.pads[1].bus = 0;
    k.pads[0].fx.push_back (slotOf ("comp", { { "threshDb", -30.0 } }));
    k.macros[0].targets.push_back ({ "bus.0.level", -24.0, 6.0 }); k.macros[1].targets.push_back ({ "pad.0.pan", -1.0, 1.0 });
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s { { sdt::makeData (sdt::sine (96000, 110, 48000, 0.5f), {}, 48000) },
                                                                    { sdt::makeData (sdt::sine (96000, 220, 48000, 0.4f), {}, 48000) } };
    std::vector<std::vector<float>> outs;
    for (int block : { 16, 64, 128, 512 })
    {
        sdt::Harness h (48000, block);
        CHECK (h.engine.publish (sdt::snap (k, s)));
        h.noteOn (36, 100); h.noteOn (37, 100);
        juce::Random r (5);
        for (int seg = 0; seg < 24; ++seg)               // every 512 samples: new level, pan, master, macros (common block boundary)
        {
            h.params.pad[0].level = -20.0f + 20.0f * r.nextFloat(); h.params.pad[1].pan = r.nextFloat() * 2 - 1;
            h.params.masterDb = -6.0f * r.nextFloat(); h.params.macro[0] = r.nextFloat(); h.params.macro[1] = r.nextFloat();
            h.run (512);
        }
        outs.push_back (h.outL);
    }
    double worst = -600;
    for (size_t i = 1; i < outs.size(); ++i) worst = std::max (worst, sdt::diffDb (outs[0], outs[i]));
    sdt::note ("worst_diff_db_vs_block16", worst);
    CHECK (worst < -120.0);
}
