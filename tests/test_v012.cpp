// v0.1.2 regression tests for GPT's v0.1.1 review (GPT-V011-04 recorder saturation; renderer boundary coverage).
#include "TestUtil.h"
#include "sd/RtCheck.h"

namespace sd::rt { bool hooksActive(); }
using namespace sd;

namespace
{
std::shared_ptr<const SampleData> dc (int frames, float v = 0.5f, double rate = 48000) { return sdt::makeData (std::vector<float> ((size_t) frames, v), {}, rate); }
} // namespace

#ifdef SD_ENGINE_V012   // v0.1.1 has no drop counter (the finding itself): this test cannot compile there
// GPT-V011-04: with nobody reading, the recorder fills (1,024 events), then drops and counts – no allocation, lock,
// blocking or corruption on the audio thread; the events kept are the first 1,024, in order and intact.
TEST (v012, v011_04_transport_recorder_saturation_is_counted_and_safe)
{
    sdt::Harness h (48000, 64);
    auto k = sdt::kitWithPads (1);
    h.engine.publish (sdt::snap (k, { { dc (64) } }));
    h.engine.setTransportDiagnostics (true);
    Transport t; t.hasPosition = t.playing = t.looping = t.hasPpq = t.hasLoop = true; t.bpm = 120; t.loopStartPpq = 0; t.loopEndPpq = 0.08;
    const auto a0 = rt::allocations.load(), l0 = rt::locks.load();
    const int blocks = 3000;
    for (int b = 0; b < blocks; ++b)
    {
        t.timeInSamples = (b % 2) == 0 ? 0 : 64;   // 0, 64, 0, 64 ...: a loop wrap every second block
        t.ppq = (double) t.timeInSamples / 48000.0 * 2.0;
        juce::MidiBuffer m;
        h.engine.process (h.pl.data(), h.pr.data(), 64, m, t);
        if (b % 500 == 499) { rt::ScopedRealtime g; h.engine.lifecycleReset(); }
    }
    if (rt::hooksActive()) { CHECK (rt::allocations.load() == a0); CHECK (rt::locks.load() == l0); }
    const auto dropped = h.engine.stats().diagDropped.load();
    sdt::note ("dropped", (juce::int64) dropped);
    CHECK (dropped > 0);
    TransportEvent ev[2048]; int n = 0, k2;
    while ((k2 = h.engine.readTransportEvents (ev + n, 2048 - n)) > 0) n += k2;
    sdt::note ("kept", n);
    CHECK (n == 1023 || n == 1024);   // AbstractFifo keeps one slot free
    bool ordered = true, kindsValid = true;
    for (int i = 0; i < n; ++i)
    {
        if (ev[i].kind < TransportEvent::Start || ev[i].kind > TransportEvent::Stale) kindsValid = false;
        if (i > 0 && ev[i].block < ev[i - 1].block) ordered = false;
    }
    CHECK (kindsValid && ordered);
    CHECK ((juce::int64) n + dropped >= (juce::int64) blocks / 2);   // at least one wrap or near-end event per wrap
    // after draining, recording resumes
    h.engine.process (h.pl.data(), h.pr.data(), 64, juce::MidiBuffer(), t);
    t.timeInSamples = 0; h.engine.process (h.pl.data(), h.pr.data(), 64, juce::MidiBuffer(), t);
    CHECK (h.engine.readTransportEvents (ev, 16) >= 1);
}
#endif

// Renderer boundaries (GPT v0.1.1 review, "inspect the chunked renderer"): the chunked renderer restarts at every block
// boundary, so with constant parameters its output must be bit-identical for any block size – block size 1 is the
// per-sample reference. The scenario puts region ends, envelope ends, fade ends and tracker ramps at arbitrary positions
// inside 64-sample chunks: reverse, unity-ratio copies, 44.1 kHz sinc, region fades, a gate released mid-chunk, a choke
// pair (tracker ramps), a pad on a disabled output, polyphony steals.
namespace
{
std::vector<float> boundaryScenario (int block, Quality q, bool auxOff, juce::uint64* hash)
{
    sdt::Harness h (48000, block);
    auto k = sdt::kitWithPads (7);
    k.quality = q;
    auto& P = k.pads;
    P[0].layers[0].reverse = true; P[0].layers[0].start = 37; P[0].layers[0].end = 9001;              // reverse, trimmed
    P[1].layers[0].fadeInMs = 3.3; P[1].layers[0].fadeOutMs = 7.7; P[1].layers[0].end = 7777;         // 44.1 kHz + fades
    P[2].playMode = PlayMode::Gate; P[2].env = { 1.3, 0.7, 3.1, 0.6, 4.9 };                          // AHDSR, released
    P[3].chokeGroup = 2; P[4].chokeGroup = 2;                                                        // tracker ramps
    P[5].output = 6;                                                                                 // disabled bus
    P[6].polyLimit = 1; P[6].layers[0].tuneSemis = 7.3;                                              // steals, odd ratio
    for (auto& p : P) p.velSens = 0.5;
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s = {
        { sdt::makeData (sdt::noiseBurst (12000, 1), sdt::noiseBurst (12000, 2), 48000) },
        { sdt::makeData (sdt::noiseBurst (9000, 3), sdt::noiseBurst (9000, 4), 44100) },
        { sdt::makeData (sdt::sine (20000, 180, 48000), {}, 48000) },              // unity ratio, mono
        { sdt::makeData (sdt::noiseBurst (30000, 5), {}, 96000) },
        { sdt::makeData (sdt::sine (30000, 440, 44100), sdt::sine (30000, 441, 44100), 44100) },
        { sdt::makeData (sdt::noiseBurst (8000, 6), {}, 48000) },
        { sdt::makeData (sdt::noiseBurst (6000, 7), sdt::noiseBurst (6000, 8), 22050) } };
    h.engine.publish (sdt::snap (k, s));
    if (auxOff) { h.enabled[6] = false; h.wire(); }
    h.t.hasPosition = true; h.t.playing = true;
    struct Ev { int at, note, vel; bool off; };
    std::vector<Ev> evs;
    juce::Random r (77);
    for (int i = 0; i < 160; ++i) evs.push_back ({ 37 + r.nextInt (24000), 36 + r.nextInt (7), 1 + r.nextInt (127), false });
    for (int i = 0; i < 40; ++i) evs.push_back ({ 37 + r.nextInt (24000), 38, 0, true });   // gate releases
    std::sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b) { return a.at != b.at ? a.at < b.at : a.note < b.note; });
    const int total = 26000;
    size_t e = 0;
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = std::min (block, total - pos);
        while (e < evs.size() && evs[e].at < pos + n)
        {
            if (evs[e].off) h.noteOff (evs[e].note, evs[e].at - pos); else h.noteOn (evs[e].note, evs[e].vel, evs[e].at - pos);
            ++e;
        }
        h.runBlock (n);
    }
    std::vector<float> out = h.outL; out.insert (out.end(), h.outR.begin(), h.outR.end());
    juce::uint64 x = 1469598103934665603ull;
    for (float f : out) { std::uint32_t u; std::memcpy (&u, &f, 4); x = (x ^ u) * 1099511628211ull; }
    if (hash != nullptr) *hash = x;
    return out;
}
} // namespace

TEST (v012, renderer_is_block_size_invariant_at_chunk_boundaries)
{
    for (Quality q : { Quality::High, Quality::Draft })
    {
        juce::uint64 refHash = 0;
        const auto ref = boundaryScenario (1, q, true, &refHash);   // per-sample reference
        CHECK (sdt::peak (ref.data(), ref.size()) > 0.05);
        for (int b : { 3, 63, 64, 65, 100, 129, 512, 1024 })
        {
            const auto got = boundaryScenario (b, q, true, nullptr);
            const bool same = got.size() == ref.size() && std::memcmp (got.data(), ref.data(), ref.size() * sizeof (float)) == 0;
            if (! same) sdt::note ("mismatch_block_" + juce::String (b) + (q == Quality::High ? "_high" : "_draft"), sdt::diffDb (ref, got));
            CHECK (same);
        }
        // the pad on the disabled bus never reaches the main output: enabling the bus must not change the main mix
        const auto withAux = boundaryScenario (64, q, false, nullptr);
        CHECK (withAux.size() == ref.size() && std::memcmp (withAux.data(), ref.data(), ref.size() * sizeof (float)) == 0);
        sdt::note (juce::String (q == Quality::High ? "high" : "draft") + "_hash", juce::String::toHexString ((juce::int64) refHash));
    }
    sdt::note ("srcKernel", juce::String (srcKernelName()));
}
