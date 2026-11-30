// Level-3 gate (PROGRAMME §4): large kit (64 pads x 16 layers, 256 voices, 4 buses with chains, master limiter) at
// every supported host rate x block sizes 16 / 64 / 333 / 2048. Checks: finite and bounded output, no allocation or lock
// on the audio thread, and block-size invariance (with the ideal fade configuration - the real tracker budget is per
// callback by design, so steal fades may legitimately differ between block sizes once the budget is exceeded).
#include "TestUtil.h"
#include "sd/RtCheck.h"
namespace sd::rt { bool hooksActive(); }

using namespace sd;

namespace
{
Slot slotOf (const char* type, std::initializer_list<std::pair<const char*, double>> ps)
{
    Slot s; s.type = type; for (auto& p : ps) s.params.set (p.first, p.second); return s;
}
struct Ev { juce::int64 pos; int note, vel; };

Kit largeKit()
{
    Kit k = sdt::kitWithPads (64);
    k.maxVoices = 256;
    for (int b = 0; b < 4; ++b) { k.buses[(size_t) b].used = true; k.buses[(size_t) b].output = b % 2; k.buses[(size_t) b].fx.push_back (slotOf ("comp", { { "threshDb", -24.0 } })); }
    k.masterFx.push_back (slotOf ("limiter", {}));
    for (int p = 0; p < 64; ++p)
    {
        auto& pd = k.pads[(size_t) p];
        pd.layers.clear();
        pd.layerMode = p % 4 == 0 ? LayerMode::Stack : p % 4 == 1 ? LayerMode::Velocity : p % 4 == 2 ? LayerMode::RoundRobin : LayerMode::Probability;
        pd.polyLimit = 8; pd.bus = p % 5 - 1; pd.tuneSemis = (p % 7) - 3;
        if (p % 3 == 0) { pd.filter.type = FilterType::LowPass; pd.filter.cutoffHz = 4000; }
        if (p % 6 == 0) pd.fx.push_back (slotOf ("eq3", { { "midGain", 2.0 } }));
        for (int l = 0; l < 16; ++l)
        {
            Layer L; L.sample.absPath = "/t/" + juce::String (p) + "_" + juce::String (l) + ".wav";
            L.velLo = 1 + l * 8; L.velHi = juce::jmin (127, 8 + l * 8); L.gainDb = -12;
            pd.layers.push_back (L);
        }
    }
    return k;
}

std::vector<std::vector<std::shared_ptr<const SampleData>>> largeSamples()
{
    std::vector<std::shared_ptr<const SampleData>> pool;
    const double rates[] = { 44100, 48000, 96000, 88200 };
    for (int i = 0; i < 8; ++i) pool.push_back (sdt::makeData (sdt::noiseBurst (9000, (unsigned) i + 100), i % 2 ? sdt::noiseBurst (9000, (unsigned) i + 200) : std::vector<float> {}, rates[i % 4]));
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s (64);
    for (int p = 0; p < 64; ++p) for (int l = 0; l < 16; ++l) s[(size_t) p].push_back (pool[(size_t) ((p + l) % 8)]);
    return s;
}

std::vector<float> render (double rate, int block, bool ideal, const Kit& k, const std::vector<std::vector<std::shared_ptr<const SampleData>>>& s,
                           const std::vector<Ev>& evs, juce::int64 frames, bool& rtClean, double& worst)
{
    EngineConfig cfg; cfg.ideal = ideal;
    sdt::Harness h (rate, block, cfg);
    h.engine.publish (sdt::snap (k, s));
    const auto a0 = rt::allocations.load(), l0 = rt::locks.load();
    size_t next = 0;
    for (juce::int64 at = 0; at < frames; at += block)
    {
        const int n = (int) std::min<juce::int64> (block, frames - at);
        while (next < evs.size() && evs[next].pos < at + n) { h.noteOn (evs[next].note, evs[next].vel, (int) (evs[next].pos - at)); ++next; }
        h.runBlock (n);
    }
    rtClean = rt::allocations.load() == a0 && rt::locks.load() == l0;
    worst = 0; bool finite = true;
    for (float x : h.outL) { worst = std::max (worst, (double) std::abs (x)); finite = finite && std::isfinite (x); }
    if (! finite) worst = 1e9;
    return h.outL;
}
} // namespace

TEST (matrix, large_kit_every_rate_and_block_size)   // Level-3: 64 pads x 16 layers, 44.1-192 kHz x 16-2048
{
    const auto k = largeKit(); const auto s = largeSamples();
    juce::Random r (77);
    int combos = 0, rtDirty = 0; double worstPeak = 0, worstDiff = -600;
    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        const auto frames = (juce::int64) (0.25 * rate);
        std::vector<Ev> evs;   // dense: 600 hits in 250 ms on all 64 pads (stack pads start 16 voices each -> steals)
        for (int i = 0; i < 600; ++i) evs.push_back ({ (juce::int64) r.nextInt ((int) frames), 36 + r.nextInt (64), 1 + r.nextInt (127) });
        std::sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b) { return a.pos < b.pos; });
        bool clean = true; double peak = 0;
        const auto ref = render (rate, 2048, true, k, s, evs, frames, clean, peak);
        for (int block : { 16, 64, 333, 2048 })
        {
            bool c1 = true, c2 = true; double p1 = 0, p2 = 0;
            const auto ideal = render (rate, block, true, k, s, evs, frames, c1, p1);
            render (rate, block, false, k, s, evs, frames, c2, p2);   // real configuration: budgeted trackers
            const double d = sdt::diffDb (ref, ideal);
            worstDiff = std::max (worstDiff, d); worstPeak = std::max ({ worstPeak, p1, p2 });
            if (rt::hooksActive() && ! (c1 && c2)) ++rtDirty;
            CHECK (d < -120.0);
            CHECK (p1 < 4.0 && p2 < 4.0);    // finite and bounded (master limiter ceiling ~1; slack for the limiter's look-ahead-free design)
            ++combos;
        }
    }
    sdt::note ("combos", combos); sdt::note ("worst_block_diff_db", worstDiff); sdt::note ("worst_peak", worstPeak);
    sdt::note ("rt_hooks", rt::hooksActive() ? "active" : "inactive");
    CHECK (combos == 24);
    CHECK (rtDirty == 0);
}
