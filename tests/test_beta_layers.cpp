// Beta programme WS-A: layer modes Stack / Probability and velocity crossfades (T-L-SEL-1…4).
#include "TestUtil.h"
using namespace sd;

namespace
{
std::shared_ptr<const SampleData> dc (int frames, float v) { return sdt::makeData (std::vector<float> ((size_t) frames, v), {}, 48000); }
Kit layered (LayerMode mode, std::vector<std::pair<int, int>> ranges)
{
    auto k = sdt::kitWithPads (1);
    auto& p = k.pads[0]; p.layerMode = mode; p.velSens = 0; p.polyLimit = 16; p.layers.clear();
    for (size_t i = 0; i < ranges.size(); ++i) { Layer l; l.sample.absPath = "/l" + juce::String ((int) i); l.velLo = ranges[i].first; l.velHi = ranges[i].second; p.layers.push_back (l); }
    return k;
}
} // namespace

TEST (layers, t_l_sel_1_stack_plays_every_layer_regardless_of_velocity)
{
    sdt::Harness h;
    auto k = layered (LayerMode::Stack, { { 1, 40 }, { 41, 80 }, { 81, 127 } });
    h.engine.publish (sdt::snap (k, { { dc (500, 0.1f), dc (500, 0.2f), dc (500, 0.4f) } }));
    for (int vel : { 1, 64, 127 }) { h.outL.clear(); h.noteOn (36, vel); h.run (256); CHECK (std::abs (h.outL[100] - 0.7f) < 1e-6f); h.run (1024); }
}

TEST (layers, t_l_sel_2_velocity_crossfade_is_linear_inside_the_range_edges)
{
    sdt::Harness h;
    auto k = layered (LayerMode::Velocity, { { 1, 80 }, { 60, 127 } });
    k.pads[0].layers[0].velFadeHi = 20; k.pads[0].layers[1].velFadeLo = 20;
    h.engine.publish (sdt::snap (k, { { dc (500, 0.25f), dc (500, 0.5f) } }));
    struct C { int vel; float expect; };
    for (C c : { C { 30, 0.25f }, C { 60, 0.25f * 21 / 21 + 0.5f * 1 / 21 }, C { 70, 0.25f * 11 / 21 + 0.5f * 11 / 21 }, C { 80, 0.25f * 1 / 21 + 0.5f * 21 / 21 }, C { 100, 0.5f } })
    {
        h.outL.clear(); h.noteOn (36, c.vel); h.run (256);
        CHECK_MSG (std::abs (h.outL[100] - c.expect) < 1e-6f, "vel " + juce::String (c.vel) + " got " + juce::String (h.outL[100], 7));
        h.run (1024);
    }
}

TEST (layers, t_l_sel_3_probability_weights_and_zero_weight_never_plays)
{
    sdt::Harness h (48000, 64);
    auto k = layered (LayerMode::Probability, { { 1, 127 }, { 1, 127 }, { 1, 127 }, { 1, 127 } });
    const double w[4] = { 0.7, 0.2, 0.1, 0.0 };
    for (int i = 0; i < 4; ++i) k.pads[0].layers[(size_t) i].probability = w[i];
    k.pads[0].randomMode = RandomMode::Free;
    h.engine.publish (sdt::snap (k, { { dc (16, 0.001f), dc (16, 0.002f), dc (16, 0.004f), dc (16, 0.008f) } }));
    int hist[4] = {}; const int N = 20000;
    for (int i = 0; i < N; ++i)
    {
        h.outL.clear(); h.noteOn (36, 100); h.runBlock (32);
        const float v = h.outL[5];
        for (int j = 0; j < 4; ++j) if (std::abs (v - 0.001f * (float) (1 << j)) < 1e-7f) ++hist[j];
    }
    for (int j = 0; j < 4; ++j) sdt::note ("share" + juce::String (j), (double) hist[j] / N);
    CHECK (hist[0] + hist[1] + hist[2] + hist[3] == N);
    CHECK (std::abs ((double) hist[0] / N - 0.7) < 0.015 && std::abs ((double) hist[1] / N - 0.2) < 0.015 && std::abs ((double) hist[2] / N - 0.1) < 0.015);
    CHECK (hist[3] == 0);
}

TEST (layers, t_l_sel_4_reproducible_probability_is_identical_on_every_pass)
{
    auto render = [] (int block)
    {
        sdt::Harness h (48000, block);
        auto k = layered (LayerMode::Probability, { { 1, 127 }, { 1, 127 }, { 1, 127 } });
        k.pads[0].layers[0].probability = 0.5; k.pads[0].layers[1].probability = 0.3; k.pads[0].layers[2].probability = 0.2;
        h.engine.publish (sdt::snap (k, { { dc (32, 0.1f), dc (32, 0.2f), dc (32, 0.4f) } }));
        h.t.hasPosition = true; h.t.playing = true;
        std::vector<int> picks;
        for (int i = 0; i < 300; ++i)
        {
            const int at = 37 + i * 731;   // notes on arbitrary sample positions
            while ((int) h.outL.size() + h.block <= at) h.runBlock();
            const int off = at - (int) h.outL.size();
            h.noteOn (36, 100, off); h.runBlock();
            const float v = h.outL[(size_t) at];
            picks.push_back (v < 0.15f ? 0 : v < 0.3f ? 1 : 2);
        }
        return picks;
    };
    const auto a = render (64), b = render (64), c = render (100);
    CHECK (a == b);
    CHECK (a == c);   // independent of the block size
}
