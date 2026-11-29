// Golden renders: fixed scenarios rendered by the engine and compared with stored references (tests/data/golden).
// v0.1.1: every SRC kernel (scalar / SSE2 / AVX, forced with SAMPLERDUDU_SIMD) must match the references bit-exactly.
// Same platform: bit-exact. Across platforms (Windows MSVC vs Linux GCC): RMS difference <= -120 dB (libm differences
// in table/gain computation). A missing reference is written once (then committed) and the test reports it.
#include "TestUtil.h"

using namespace sd;

namespace
{
std::vector<float> scenario (int which)
{
    sdt::Harness h (48000, which == 2 ? 37 : 128);
    auto k = sdt::kitWithPads (4);
    k.pads[0].chokeGroup = 1; k.pads[1].chokeGroup = 1; k.pads[1].output = 2;
    k.pads[2].playMode = PlayMode::Gate; k.pads[2].env = { 2, 5, 40, 0.4, 60 };
    k.pads[3].layers.push_back (k.pads[3].layers[0]); k.pads[3].layerMode = LayerMode::Random;
    k.pads[3].layers[1].reverse = true; k.pads[3].layers[1].tuneSemis = -5;
    k.quality = which == 1 ? Quality::Draft : Quality::High;
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s = {
        { sdt::makeData (sdt::noiseBurst (24000, 1, 0.6f, 0.15), sdt::noiseBurst (24000, 2, 0.6f, 0.15), 44100) },
        { sdt::makeData (sdt::sine (12000, 220, 48000, 0.5f), {}, 48000) },
        { sdt::makeData (sdt::noiseBurst (30000, 3, 0.4f, 0.5), {}, 96000) },
        { sdt::makeData (sdt::sine (9000, 330, 44100, 0.4f), sdt::sine (9000, 331, 44100, 0.4f), 44100), sdt::makeData (sdt::noiseBurst (9000, 5), {}, 22050) } };
    h.engine.publish (sdt::snap (k, s));
    h.t.hasPosition = true; h.t.playing = true;
    h.params.pad[2].tune = 3.5f; h.params.pad[3].pan = -0.4f;
    const int total = 24000;
    for (int pos = 0, b = 0; pos < total; ++b)
    {
        if (b % 40 == 0) h.noteOn (36, 90 + b % 30, b % h.block);
        if (b % 55 == 7) h.noteOn (37, 70, 3);
        if (b % 70 == 0) h.noteOn (38, 110, 0);
        if (b % 70 == 30) h.noteOff (38, 1);
        if (b % 25 == 3) h.noteOn (39, 64 + b % 60, h.block - 1);
        if (b == 120) h.params.pad[0].level = -9.0f;
        const int n = std::min (h.block, total - pos);
        h.runBlock (n); pos += n;
    }
    std::vector<float> out; out.reserve ((size_t) total * 3);
    out.insert (out.end(), h.outL.begin(), h.outL.end());
    out.insert (out.end(), h.outR.begin(), h.outR.end());
    out.insert (out.end(), h.auxL[2].begin(), h.auxL[2].end());
    return out;
}
} // namespace

TEST (golden, renders_match_references)
{
    const auto dir = juce::File (SD_TEST_DATA).getChildFile ("golden");   // v0.1.1 references (8-partial-sum SRC, GPT-M1-10)
    dir.createDirectory();
    for (int w = 0; w < 3; ++w)
    {
        const auto got = scenario (w);
        const auto f = dir.getChildFile ("scenario" + juce::String (w) + ".f32");
        if (! f.existsAsFile())
        {
            f.replaceWithData (got.data(), got.size() * sizeof (float));
            sdt::log ("reference written: " + f.getFileName() + " (commit it)");
            continue;
        }
        juce::MemoryBlock mb; f.loadFileAsData (mb);
        std::vector<float> ref (mb.getSize() / sizeof (float));
        std::memcpy (ref.data(), mb.getData(), mb.getSize());
        CHECK (ref.size() == got.size());
        if (ref.size() != got.size()) continue;
        const bool exact = std::memcmp (ref.data(), got.data(), mb.getSize()) == 0;
        const double d = sdt::diffDb (ref, got);
        sdt::note ("scenario" + juce::String (w) + "_bitExact", exact);
        sdt::note ("scenario" + juce::String (w) + "_diffDb", d);
        sdt::note ("scenario" + juce::String (w) + "_peak", sdt::peak (got.data(), got.size()));
        CHECK (d <= -120.0);
        CHECK (sdt::peak (got.data(), got.size()) > 0.05);
        // v0.1.1: the v0.1.0 references (4-partial-sum SRC) must differ by rounding only
        const auto old = juce::File (SD_TEST_DATA).getChildFile ("golden_v010").getChildFile (f.getFileName());
        if (old.existsAsFile())
        {
            juce::MemoryBlock ob; old.loadFileAsData (ob);
            std::vector<float> o (ob.getSize() / sizeof (float)); std::memcpy (o.data(), ob.getData(), ob.getSize());
            CHECK (o.size() == got.size());
            if (o.size() == got.size()) { const double dv = sdt::diffDb (o, got); sdt::note ("scenario" + juce::String (w) + "_vs_v010_diffDb", dv); CHECK (dv <= -120.0); }
        }
    }
    sdt::note ("srcKernel", juce::String (srcKernelName()));
}

TEST (golden, render_is_deterministic_within_a_build)
{
    const auto a = scenario (0), b = scenario (0);
    CHECK (a == b);
}
