// WS-Q soak: an audio thread renders random notes, transport jumps and odd block sizes while an editor thread
// publishes random kit edits (routing, buses, chains, layer modes, filters, macros, quality). Checks: no NaN/Inf, output
// bounded, no allocation/lock on the audio thread, every snapshot reclaimed, clean shutdown. Default 6 s; long runs:
// SD_SOAK_SECONDS. Run under TSan in CI (filter "soak").
#include "TestUtil.h"
#include "sd/RtCheck.h"
#include <thread>

using namespace sd;

namespace
{
Kit randomKit (juce::Random& r)
{
    auto k = sdt::kitWithPads (16);
    static const char* types[] = { "eq3", "comp", "transient", "sat", "clip", "limiter", "futureBlock" };
    for (int b = 0; b < kMaxBuses; ++b)
    {
        auto& bu = k.buses[(size_t) b];
        bu.used = r.nextInt (3) == 0; bu.output = r.nextInt (kNumOutputs); bu.levelDb = r.nextFloat() * 18 - 12; bu.pan = r.nextFloat() * 2 - 1;
        bu.mute = r.nextInt (8) == 0; bu.solo = r.nextInt (10) == 0;
        for (int s = r.nextInt (4); s > 0; --s) { Slot sl; sl.type = types[r.nextInt (7)]; sl.enabled = r.nextInt (5) != 0; sl.params.set ("threshDb", -40.0 * r.nextFloat()); bu.fx.push_back (sl); }
    }
    for (int i = 0; i < 16; ++i)
    {
        auto& p = k.pads[(size_t) i];
        p.bus = r.nextInt (3) == 0 ? r.nextInt (kMaxBuses) : -1; p.output = r.nextInt (kNumOutputs);
        p.layerMode = (LayerMode) r.nextInt (5); p.randomMode = (RandomMode) r.nextInt (3); p.playMode = r.nextBool() ? PlayMode::OneShot : PlayMode::Gate;
        p.chokeGroup = r.nextInt (4); p.polyLimit = 1 + r.nextInt (8); p.tuneSemis = r.nextFloat() * 48 - 24;
        p.filter = { (FilterType) r.nextInt (3), 20.0 + 19980.0 * r.nextFloat() * r.nextFloat(), r.nextFloat() };
        if (r.nextInt (3) == 0) p.pitchEnv = { r.nextFloat() * 24 - 12, r.nextFloat() * 50, r.nextFloat() * 300 };
        for (int s = r.nextInt (4); s > 0; --s) { Slot sl; sl.type = types[r.nextInt (7)]; sl.enabled = r.nextInt (5) != 0; sl.params.set ("driveDb", 30.0 * r.nextFloat()); p.fx.push_back (sl); }
        Layer l = p.layers.empty() ? Layer() : p.layers[0];
        p.layers.clear();
        for (int li = 0; li < 1 + r.nextInt (4); ++li)
        {
            Layer x = l; x.velLo = 1 + r.nextInt (100); x.velHi = juce::jmin (127, x.velLo + r.nextInt (60)); x.velFadeLo = r.nextInt (10); x.velFadeHi = r.nextInt (10);
            x.probability = r.nextFloat(); x.reverse = r.nextInt (6) == 0; x.fadeInMs = r.nextFloat() * 5; x.fadeOutMs = r.nextFloat() * 50;
            p.layers.push_back (x);
        }
    }
    for (int m = 0; m < kNumMacros; ++m)
        if (r.nextInt (3) == 0) k.macros[(size_t) m].targets = { { "pad." + juce::String (r.nextInt (16)) + ".cutoff", 100.0, 9000.0 }, { "bus." + juce::String (r.nextInt (8)) + ".level", -30.0, 0.0 }, { "nonsense.path", 0, 1 } };
    k.quality = r.nextBool() ? Quality::High : Quality::Draft;
    return k;
}
} // namespace

TEST (soak, random_edits_notes_transport_two_threads)
{
    const double seconds = juce::SystemStats::getEnvironmentVariable ("SD_SOAK_SECONDS", "6").getDoubleValue();
    sdt::Harness h (48000, 512);
    for (int o = 0; o < kNumOutputs; ++o) h.enabled[(size_t) o] = o % 3 != 2;   // some outputs off in the "host"
    h.wire();
    std::vector<std::vector<std::shared_ptr<const SampleData>>> samples;
    for (int i = 0; i < 16; ++i)
    {
        auto d = sdt::makeData (sdt::noiseBurst (2000 + i * 900, (unsigned) i + 70), sdt::noiseBurst (2000 + i * 900, (unsigned) i + 170), i % 2 ? 44100 : 96000);
        samples.push_back ({ d, d, d, d });
    }
    juce::Random r0 (2026);
    h.engine.publish (sdt::snap (randomKit (r0), samples));
    std::atomic<bool> stop { false };
    std::atomic<int> published { 0 };
    std::thread editor ([&]
    {
        juce::Random r (77);
        while (! stop.load())
        {
            auto k = randomKit (r);
            if (h.engine.publish (sdt::snap (k, samples))) ++published;
            h.engine.collectGarbage();
            for (int i = 0; i < 16; ++i) { h.params.pad[(size_t) i].level.store (r.nextFloat() * 20 - 18); h.params.pad[(size_t) i].cutoff.store (20.0f + 19980.0f * r.nextFloat()); }
            for (int m = 0; m < kNumMacros; ++m) h.params.macro[(size_t) m].store (r.nextFloat());
            std::this_thread::sleep_for (std::chrono::milliseconds (1 + r.nextInt (6)));
        }
    });
    const auto allocs0 = rt::allocations.load(), locks0 = rt::locks.load();
    juce::Random r (5);
    const int sizes[] = { 1, 7, 32, 64, 128, 333, 512 };
    double rendered = 0, worst = 0; bool finite = true;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    h.t.playing = true; h.t.hasPosition = true;
    while (juce::Time::getMillisecondCounterHiRes() - t0 < seconds * 1000.0)
    {
        const int n = sizes[r.nextInt (7)];
        for (int e = r.nextInt (4); e > 0; --e)
        {
            const int note = 36 + r.nextInt (20), off = r.nextInt (n);
            if (r.nextInt (5) == 0) h.noteOff (note, off); else h.noteOn (note, 1 + r.nextInt (127), off, 1 + r.nextInt (2));
        }
        if (r.nextInt (400) == 0) h.midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
        if (r.nextInt (300) == 0) h.t.timeInSamples = r.nextInt (10000000);                  // seek
        if (r.nextInt (500) == 0) h.t.playing = ! h.t.playing;                                 // stop/start
        if (r.nextInt (2000) == 0) h.engine.lifecycleReset();                                  // host reset
        h.runBlock (n);
        for (int i = 0; i < n; ++i)
        {
            const float v = h.outL[h.outL.size() - (size_t) n + (size_t) i];
            if (! std::isfinite (v)) finite = false;
            worst = std::max (worst, (double) std::abs (v));
        }
        rendered += n;
        if (h.outL.size() > 1 << 20) { h.outL.clear(); h.outR.clear(); for (auto& a : h.auxL) a.clear(); }
    }
    stop = true; editor.join();
    h.engine.collectGarbage();
    sdt::note ("seconds", seconds); sdt::note ("renderedSeconds", rendered / 48000.0); sdt::note ("snapshotsPublished", published.load());
    sdt::note ("peak", worst); sdt::note ("rtAllocations", (double) (rt::allocations.load() - allocs0)); sdt::note ("rtLocks", (double) (rt::locks.load() - locks0));
    CHECK (finite);
    CHECK (worst < 64.0);                                    // bounded (16 pads x 4 layers, gains, no runaway)
    CHECK (rt::allocations.load() == allocs0 && rt::locks.load() == locks0);
    CHECK (published.load() > 20 && rendered > 48000);
}
