// Layer selection (spec 13 §4.5, GPT-M0-05, T-RAND-1): DUDU-SEL-1 golden vectors, reproducible random across seeks,
// loops and sample rates, no-repeat mode, free mode, round robin resets.
#include "TestUtil.h"

using namespace sd;

namespace
{
// One pad with N layers; each layer is a DC level identifying it. Returns the layer index of each hit.
struct SelRig
{
    sdt::Harness h;
    int nLayers;
    SelRig (double rate, int block, int layers, LayerMode mode, RandomMode rmode = RandomMode::Reproducible) : h (rate, block), nLayers (layers)
    {
        auto k = sdt::kitWithPads (1);
        k.pads[0].layers.clear(); k.pads[0].layerMode = mode; k.pads[0].randomMode = rmode; k.pads[0].velSens = 0; k.pads[0].polyLimit = 16;
        k.rrResetNote = 30;
        std::vector<std::shared_ptr<const SampleData>> s;
        for (int i = 0; i < layers; ++i) { Layer l; l.sample.absPath = "/l" + juce::String (i); k.pads[0].layers.push_back (l); s.push_back (sdt::makeData (std::vector<float> (8, 0.01f * (float) (i + 1)), {}, rate)); }
        h.engine.publish (sdt::snap (k, { s }));
        h.t.hasPosition = true;
    }
    // plays hits at the given project sample positions (absolute), returns chosen layers
    std::vector<int> play (const std::vector<juce::int64>& at, juce::int64 startPos)
    {
        std::vector<int> out;
        h.t.playing = true; h.t.timeInSamples = startPos;
        size_t next = 0;
        while (next < at.size())
        {
            const juce::int64 b0 = h.t.timeInSamples;
            const size_t outStart = h.outL.size();
            std::vector<int> offs;
            while (next < at.size() && at[next] < b0 + h.block) { if (at[next] >= b0) { h.noteOn (36, 100, (int) (at[next] - b0)); offs.push_back ((int) (at[next] - b0)); } ++next; }
            h.runBlock();
            for (int o : offs)
            {
                const float v = h.outL[outStart + (size_t) o];
                out.push_back ((int) std::lround (v / 0.01f) - 1);
            }
        }
        return out;
    }
};
} // namespace

TEST (selection, hash_golden_vectors)
{
    // DUDU-SEL-1 is part of the saved-project behaviour: these values must never change.
    struct V { juce::int64 ms; int pad, group, ord; std::uint64_t h; };
    const V v[] = {
        { 0, 0, 0, 0, 0 }, { 1000, 3, 0, 0, 0 }, { 123456789, 63, 2, 1, 0 }, { -5, 1, 0, 0, 0 }, { 60000, 127, 31, 7, 0 } };
    juce::String s;
    bool frozen = true;
    static const std::uint64_t expected[] = { 0x2130748aaac80268ull, 0x9c87cd3ef4099e40ull, 0x9107c42d8071925dull, 0xf8c377921f9d04a6ull, 0x99c2d008a5330223ull };
    for (size_t i = 0; i < 5; ++i)
    {
        const auto h = selectionHash (v[i].ms, v[i].pad, v[i].group, v[i].ord);
        s << juce::String::toHexString ((juce::int64) h) << " ";
        if (expected[i] != 0 && expected[i] != h) frozen = false;
    }
    sdt::note ("vectors", s);
    CHECK (frozen);
    CHECK (msKeyFromSamples (48000, 48000) == 1000 && msKeyFromSamples (44100, 44100) == 1000 && msKeyFromSamples (96000, 96000) == 1000);
    CHECK (msKeyFromSamples (23, 48000) == 0 && msKeyFromSamples (24, 48000) == 1 && msKeyFromSamples (47, 48000) == 1 && msKeyFromSamples (-1, 48000) == 0);
    CHECK (msKeyFromSamples (4454, 44100) == 101 && msKeyFromSamples (-48, 48000) == -1);
}

TEST (selection, reproducible_random_same_live_after_seek_loop_and_blocksize)
{
    std::vector<juce::int64> hits;
    juce::Random r (9); juce::int64 p = 4800;
    for (int i = 0; i < 80; ++i) { p += 2400 + r.nextInt (24000); hits.push_back (p); }
    SelRig a (48000, 512, 5, LayerMode::Random);
    const auto ref = a.play (hits, 0);
    // same positions, different block size and starting point
    SelRig b (48000, 64, 5, LayerMode::Random);
    const auto blk = b.play (hits, 1000);
    // second pass on the same instance (as after a loop / seek back)
    a.h.t.timeInSamples = 0;
    const auto again = a.play (hits, 0);
    // start in the middle (seek): the remaining hits must match
    SelRig c (48000, 256, 5, LayerMode::Random);
    std::vector<juce::int64> tail (hits.begin() + 40, hits.end());
    const auto mid = c.play (tail, hits[39] + 1);
    int distinct[5] = {}; for (int x : ref) if (x >= 0 && x < 5) distinct[x]++;
    CHECK (ref == blk && ref == again);
    CHECK (std::equal (mid.begin(), mid.end(), ref.begin() + 40));
    int used = 0; for (int d : distinct) used += d > 0 ? 1 : 0;
    CHECK (used == 5);
    sdt::note ("hits", (int) ref.size());
}

TEST (selection, reproducible_across_sample_rates_on_ms_grid)   // T-RAND-1 cross-rate part
{
    std::vector<double> ms; juce::Random r (4); double t = 100;
    for (int i = 0; i < 96; ++i) { t += 50 + r.nextInt (500); ms.push_back (t); }
    std::vector<std::vector<int>> res;
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        std::vector<juce::int64> at; for (double m : ms) at.push_back ((juce::int64) std::llround (m * rate / 1000.0));
        SelRig s (rate, 512, 4, LayerMode::Random);
        res.push_back (s.play (at, 0));
    }
    int same = 0; for (size_t i = 0; i < res[0].size(); ++i) same += (res[0][i] == res[1][i] && res[1][i] == res[2][i]) ? 1 : 0;
    sdt::note ("sameAcrossRates", same); sdt::note ("of", (int) res[0].size());
    CHECK (same == (int) res[0].size());
}

TEST (selection, no_repeat_never_repeats_and_free_varies)
{
    std::vector<juce::int64> hits; for (int i = 0; i < 200; ++i) hits.push_back (1000 + i * 1200);
    SelRig a (48000, 128, 3, LayerMode::Random, RandomMode::ReproducibleNoRepeat);
    const auto x = a.play (hits, 0);
    int repeats = 0; for (size_t i = 1; i < x.size(); ++i) repeats += x[i] == x[i - 1] ? 1 : 0;
    CHECK (repeats == 0);
    SelRig f (48000, 128, 6, LayerMode::Random, RandomMode::Free);
    const auto p1 = f.play (hits, 0);
    f.h.t.timeInSamples = 0;
    const auto p2 = f.play (hits, 0);
    CHECK (p1 != p2);
}

TEST (selection, round_robin_resets_on_start_seek_loop_and_reset_note)
{
    SelRig a (48000, 64, 3, LayerMode::RoundRobin);
    std::vector<juce::int64> hits { 100, 1000, 2000, 3000 };
    const auto r1 = a.play (hits, 0);
    CHECK ((r1 == std::vector<int> { 0, 1, 2, 0 }));
    // seek (non-contiguous position) resets the counter
    const auto r2 = a.play ({ 100000, 101000 }, 99000);
    CHECK ((r2 == std::vector<int> { 0, 1 }));
    // stop / start resets
    a.h.t.playing = false; a.h.runBlock();
    const auto r3 = a.play ({ 200000 + 10 }, 200000);
    CHECK ((r3 == std::vector<int> { 0 }));
    // reset note (Battery style), transport running contiguously
    const auto r4 = a.play ({ 200500 }, a.h.t.timeInSamples);   // continues: layer 1
    a.h.noteOn (30); a.h.runBlock();
    const auto r5 = a.play ({ a.h.t.timeInSamples + 5 }, a.h.t.timeInSamples);
    CHECK ((r4 == std::vector<int> { 1 }) && (r5 == std::vector<int> { 0 }));
    CHECK (a.h.engine.stats().rrResets.load() == 1);
}
