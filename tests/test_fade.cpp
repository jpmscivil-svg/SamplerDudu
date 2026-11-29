// Fade trackers (spec 13 §4.4, GPT-M0-06): exactness against the ideal engine, work budget, exhaustion, automation.
// Model-level versions of T-FADE-1..6. The real-PC gates (deadline misses, p99.9) use the plugin benchmark in REAPER.
#include "TestUtil.h"
#include <chrono>

using namespace sd;

namespace
{
struct Rig
{
    sdt::Harness h;
    sd::Kit kit;
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s;
    Rig (double rate, int block, int pads, EngineConfig cfg = {}) : h (rate, block, cfg)
    {
        kit = sdt::kitWithPads (pads);
        kit.maxVoices = 128;
        for (int i = 0; i < pads; ++i)
        {
            kit.pads[(size_t) i].polyLimit = 1; kit.pads[(size_t) i].velSens = 0; kit.pads[(size_t) i].notes = { { i, 0 } };
            const int len = (int) rate * 2;
            s.push_back ({ sdt::makeData (sdt::noiseBurst (len, (unsigned) i, 0.3f, 1.0, 44100), sdt::noiseBurst (len, (unsigned) i + 999, 0.3f, 1.0, 44100), 44100) });
        }
        h.engine.publish (sdt::snap (kit, s));
        h.t.hasPosition = true; h.t.playing = true;
    }
    void hitAll (int n, int offset = 0) { for (int i = 0; i < n; ++i) h.noteOn (i, 100, offset); }
};

// renders "pads voices, then all are faded at once by a seek", returns main L
std::vector<float> seekFadeScenario (double rate, int block, int voices, bool ideal, EngineStats* statsOut = nullptr, double* maxBlockUs = nullptr)
{
    EngineConfig cfg; cfg.ideal = ideal;
    Rig r (rate, block, voices, cfg);
    r.hitAll (voices); r.h.run (block * 8);
    r.h.t.timeInSamples += 100000;                      // seek: every voice becomes a fade tracker
    double worst = 0;
    for (int b = 0; b < (int) (0.02 * rate) / block + 2; ++b)
    {
        const auto t0 = std::chrono::steady_clock::now();
        r.h.runBlock();
        worst = std::max (worst, std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t0).count());
    }
    if (statsOut != nullptr) { statsOut->shortened = r.h.engine.stats().shortened.load(); statsOut->hardCuts = r.h.engine.stats().hardCuts.load(); statsOut->trackersStarted = r.h.engine.stats().trackersStarted.load(); statsOut->overflowed = r.h.engine.stats().overflowed.load(); }
    if (maxBlockUs != nullptr) *maxBlockUs = worst;
    return r.h.outL;
}
} // namespace

TEST (fade, tracker_fade_is_an_exact_5ms_linear_ramp)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (2);
    k.pads[0].chokeGroup = 1; k.pads[1].chokeGroup = 1; k.pads[0].velSens = 0;
    h.engine.publish (sdt::snap (k, { { sdt::makeData (std::vector<float> (48000, 0.5f), {}, 48000) }, { sdt::makeData (std::vector<float> (10, 0.0f), {}, 48000) } }));
    h.noteOn (36); h.run (640);
    h.noteOn (37, 100, 0); h.run (640);
    double maxErr = 0;
    for (int k2 = 0; k2 < 240; ++k2) maxErr = std::max (maxErr, (double) std::abs (h.outL[(size_t) (640 + k2)] - 0.5f * (1.0f - (float) k2 / 240.0f)));
    sdt::note ("maxErrVsAnalyticRamp", maxErr);
    CHECK (maxErr < 1e-5);
    CHECK (h.outL[640 + 240] == 0.0f);
}

TEST (fade, simultaneous_steals_match_ideal_up_to_64)   // T-FADE-1..3 (model), T-FADE-8 rates
{
    juce::String rep;
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int block : { 32, 64, 128, 512 })
            for (int n : { 32, 64, 128 })
            {
                EngineStats st; double us = 0;
                const auto real = seekFadeScenario (rate, block, n, false, &st, &us);
                const auto ideal = seekFadeScenario (rate, block, n, true);
                const double d = sdt::diffDb (ideal, real);
                rep << juce::String (rate / 1000.0, 1) << "k b" << block << " n" << n << ": diff " << juce::String (d, 1) << " dB, shortened " << (int) st.shortened.load()
                    << ", hardCuts " << (int) st.hardCuts.load() << ", worst block " << juce::String (us, 0) << " us [CLOUD]\n";
                CHECK (st.hardCuts.load() == 0);
                if (n <= 64) CHECK_MSG (d <= -600.0 + 1e-9, "n=" + juce::String (n) + " rate " + juce::String (rate) + " block " + juce::String (block) + " diff " + juce::String (d));
                else if (block < 512 || rate > 48000) CHECK (st.shortened.load() > 0);   // 128 at once: budget shortens the oldest fades to 0.5 ms (reported)
            }
    sdt::log (rep);
    sdt::note ("report", rep);
}

TEST (fade, repeated_steal_bursts_stay_bounded)   // T-FADE-4 (model)
{
    Rig r (48000, 64, 64);
    double worst = 0, sum = 0; int blocks = 0;
    float maxStep = 0, prev = 0;
    for (int b = 0; b < (int) (10.0 * 48000 / 64); ++b)
    {
        if (b % 2 == 0) r.hitAll (64, b % 64);           // every 2 blocks all 64 pads retrigger: 64 steals within the 5 ms fade
        const auto t0 = std::chrono::steady_clock::now();
        r.h.runBlock();
        const double us = std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t0).count();
        worst = std::max (worst, us); sum += us; ++blocks;
        for (size_t i = r.h.outL.size() - 64; i < r.h.outL.size(); ++i) { maxStep = std::max (maxStep, std::abs (r.h.outL[i] - prev)); prev = r.h.outL[i]; }
        if (r.h.outL.size() > 48000) { r.h.outL.clear(); r.h.outR.clear(); }
    }
    const auto& st = r.h.engine.stats();
    sdt::note ("steals", (juce::int64) st.steals.load()); sdt::note ("shortened", (juce::int64) st.shortened.load());
    sdt::note ("overflowed", (juce::int64) st.overflowed.load()); sdt::note ("hardCuts", (juce::int64) st.hardCuts.load());
    sdt::note ("maxActiveTrackers", (juce::int64) st.maxActiveTrackers.load());
    sdt::note ("meanBlockUs_CLOUD", sum / blocks); sdt::note ("worstBlockUs_CLOUD", worst);
    CHECK (st.hardCuts.load() == 0);
    CHECK (st.maxActiveTrackers.load() <= 512 + 1024);
}

TEST (fade, exhaustion_uses_overflow_ramps_then_counts_hard_cuts)   // T-FADE-5 (model, reduced capacities)
{
    EngineConfig cfg; cfg.trackerCapacity = 16; cfg.overflowCapacity = 32;
    Rig r (48000, 256, 64, cfg);
    r.hitAll (64); r.h.run (256 * 4);
    r.h.t.timeInSamples += 50000;   // seek: 64 fades at once, 16 trackers, 32 overflow, 16 hard cuts
    r.h.run (256 * 4);
    const auto& st = r.h.engine.stats();
    sdt::note ("trackers", (juce::int64) st.trackersStarted.load()); sdt::note ("overflow", (juce::int64) st.overflowed.load()); sdt::note ("hardCuts", (juce::int64) st.hardCuts.load());
    CHECK (st.trackersStarted.load() == 16 && st.overflowed.load() == 32 && st.hardCuts.load() == 16);
    // full capacities (512 + 1024): 128 voices faded 16 times in quick succession never hard-cut
    Rig big (48000, 64, 128);
    for (int k = 0; k < 16; ++k) { big.hitAll (128); big.h.runBlock(); big.h.t.timeInSamples += 10000; big.h.runBlock(); }
    CHECK (big.h.engine.stats().hardCuts.load() == 0);
    sdt::note ("bigShortened", (juce::int64) big.h.engine.stats().shortened.load());
    sdt::note ("bigMaxTrackers", (juce::int64) big.h.engine.stats().maxActiveTrackers.load());
}

TEST (fade, automation_during_fades_matches_ideal)   // T-FADE-6 (model)
{
    auto scenario = [] (bool ideal)
    {
        EngineConfig cfg; cfg.ideal = ideal;
        Rig r (48000, 64, 32, cfg);
        r.hitAll (32); r.h.run (640);
        r.h.t.timeInSamples += 9999;   // fade all 32
        for (int b = 0; b < 8; ++b)
        {
            for (int p = 0; p < 32; ++p) { r.h.params.pad[(size_t) p].tune = (float) b * 0.7f - 2; r.h.params.pad[(size_t) p].level = -1.0f * (float) b; r.h.params.pad[(size_t) p].pan = 0.1f * (float) b - 0.4f; }
            r.h.runBlock();
        }
        return r.h.outL;
    };
    const double d = sdt::diffDb (scenario (true), scenario (false));
    sdt::note ("diffDb", d);
    CHECK (d <= -100.0);
}

TEST (bench, voice_render_cost)   // informational [CLOUD]; the PC numbers decide (T-PERF-1)
{
    for (double ratio : { 1.0, 44100.0 / 48000.0, 1.5 })
        for (Quality q : { Quality::High, Quality::Draft })
        {
            sdt::Harness h (48000, 64);
            auto k = sdt::kitWithPads (64); k.maxVoices = 64; k.quality = q;
            std::vector<std::vector<std::shared_ptr<const SampleData>>> s;
            for (int i = 0; i < 64; ++i) { k.pads[(size_t) i].notes = { { i, 0 } }; s.push_back ({ sdt::makeData (sdt::noiseBurst (200000, (unsigned) i, 0.3f, 10.0), sdt::noiseBurst (200000, (unsigned) i + 7, 0.3f, 10.0), 48000 * ratio) }); }
            h.engine.publish (sdt::snap (k, s));
            for (int i = 0; i < 64; ++i) h.noteOn (i);
            h.runBlock();
            std::vector<double> t;
            for (int b = 0; b < 1500; ++b)
            {
                const auto t0 = std::chrono::steady_clock::now();
                h.runBlock();
                t.push_back (std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t0).count());
                if (h.outL.size() > 48000) { h.outL.clear(); h.outR.clear(); }
            }
            std::sort (t.begin(), t.end());
            const auto key = juce::String (q == Quality::High ? "high" : "draft") + "_r" + juce::String (ratio, 3);
            sdt::note (key + "_median_us", t[t.size() / 2]);
            sdt::note (key + "_nsPerVoiceSample", t[t.size() / 2] * 1000.0 / (64.0 * 64.0));
            CHECK (h.engine.activeVoices() == 64);
        }
}

TEST (bench, b05_memory_per_instance)   // B-05: RAM beyond sample data
{
    Engine e;
    size_t tables = 0; for (int b = 0; b < SincBank::kBands; ++b) tables += SincBank::get().band (b).table.size() * sizeof (float);
    auto k = sdt::kitWithPads (64);
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s (64, { sdt::makeData (std::vector<float> (10, 0.0f), {}, 48000) });
    auto snapBytes = sizeof (KitSnapshot) + 64 * sizeof (RtLayer);
    sdt::note ("engineBytes", (juce::int64) e.memoryFootprintBytes());
    sdt::note ("snapshotBytes64pads", (juce::int64) snapBytes);
    sdt::note ("sincTablesBytesSharedPerProcess", (juce::int64) tables);
    sdt::note ("sampleStorage", "float32 planar + 2x128 frames padding per channel (int16 option not implemented in M1)");
    CHECK (e.memoryFootprintBytes() < 4 * 1024 * 1024);
}

// GPT-M1-10: the T-FADE-1..3 REAPER fixture in the model – kitF (64 pads, poly 1, 2 s stereo 44.1 kHz samples), a burst
// of 64 notes every 50 ms (64 steals -> 64 trackers + 64 new voices), 64-sample pieces. Informational on the cloud
// machine (its CPU differs from the PC): the per-piece cost ratio before/after an optimisation is what carries over.
TEST (bench, fade_burst_like_reaper_t_fade)
{
    for (double rate : { 48000.0, 96000.0 })
    {
        sdt::Harness h (rate, 64);
        auto k = sdt::kitWithPads (64); k.maxVoices = 128; k.quality = Quality::High; k.layout = 64;
        std::vector<std::vector<std::shared_ptr<const SampleData>>> s;
        for (int i = 0; i < 64; ++i)
        {
            auto& p = k.pads[(size_t) i]; p.notes = { { i, 0 } }; p.polyLimit = 1;
            s.push_back ({ sdt::makeData (sdt::noiseBurst (88200, (unsigned) (i % 32), 0.3f, 0.9, 44100), sdt::noiseBurst (88200, (unsigned) (i % 32) + 50, 0.3f, 0.9, 44100), 44100) });
        }
        h.engine.publish (sdt::snap (k, s));
        const int burstEvery = (int) std::lround (0.05 * rate / 64.0);   // pieces between bursts
        std::vector<double> t;
        for (int b = 0; b < 4000; ++b)
        {
            if (b % burstEvery == 0) for (int i = 0; i < 64; ++i) h.noteOn (i);
            const auto t0 = std::chrono::steady_clock::now();
            h.runBlock();
            t.push_back (std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t0).count());
            if (h.outL.size() > 48000) { h.outL.clear(); h.outR.clear(); }
        }
        const double period = 64.0 / rate * 1e6;
        double sum = 0; for (double x : t) sum += x;
        std::sort (t.begin(), t.end());
        const auto key = "sr" + juce::String ((int) rate);
        sdt::note (key + "_meanUs", sum / (double) t.size());
        sdt::note (key + "_p99pct", 100.0 * t[(size_t) (0.99 * (double) t.size())] / period);
        sdt::note (key + "_p999pct", 100.0 * t[(size_t) (0.999 * (double) t.size())] / period);
        sdt::note (key + "_maxPct", 100.0 * t.back() / period);
        CHECK (h.engine.stats().hardCuts.load() == 0);
    }
}
