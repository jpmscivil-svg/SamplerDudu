// WS-Q performance regression. Two kinds of evidence, kept apart:
//  * perf.timing_*: wall-clock per 64-sample block at 48 kHz on whatever machine runs it (CI VMs are noisy) – reported,
//    loosely gated. These numbers are NOT a claim of glitch-free real-time operation (that needs a real host + driver).
//  * perf.workload_*: fixed, deterministic workloads; CI runs them under valgrind (callgrind) and compares the
//    instruction count with docs/results/beta/perf-baseline-ir.txt (+5 % = regression).
#include "TestUtil.h"
#include <algorithm>

using namespace sd;

namespace
{
struct Scenario { const char* name; bool fx; bool notes; };
std::unique_ptr<sdt::Harness> makeScenario (const Scenario& s)
{
    auto h = std::make_unique<sdt::Harness> (48000, 64);
    auto k = sdt::kitWithPads (64);
    k.maxVoices = 64;
    if (s.fx)
    {
        k.buses[0].used = true; k.buses[1].used = true;
        Slot c; c.type = "comp"; Slot e; e.type = "eq3"; e.params.set ("highGain", 3.0); Slot t; t.type = "transient"; Slot l; l.type = "limiter";
        k.buses[0].fx = { c, e }; k.buses[1].fx = { c }; k.masterFx = { l };
        for (int i = 0; i < 16; ++i) { k.pads[(size_t) i].fx = { e, c, t }; k.pads[(size_t) i].bus = i % 2; }
        for (int i = 0; i < 64; ++i) k.pads[(size_t) i].filter = { FilterType::LowPass, 6000.0, 0.2 };
    }
    std::vector<std::vector<std::shared_ptr<const SampleData>>> smp;
    for (int i = 0; i < 64; ++i) smp.push_back ({ sdt::makeData (sdt::noiseBurst (96000, (unsigned) i + 3, 0.3f, 2.0), sdt::noiseBurst (96000, (unsigned) i + 103, 0.3f, 2.0), 44100) });
    h->engine.publish (sdt::snap (k, smp));
    h->runBlock();
    return h;
}
void drive (sdt::Harness& h, const Scenario& s, int blocks, std::vector<double>* us)
{
    for (int b = 0; b < blocks; ++b)
    {
        if (s.notes && b % 12 == 0) for (int v = 0; v < 8; ++v) h.noteOn (36 + (b / 12 * 8 + v) % 64, 90 + v);
        const auto t0 = juce::Time::getHighResolutionTicks();
        h.runBlock();
        if (us) us->push_back (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1e6);
        if (h.outL.size() > 1 << 18) { h.outL.clear(); h.outR.clear(); for (auto& a : h.auxL) a.clear(); }
    }
}
const Scenario kScen[] = { { "idle_kit", false, false }, { "voices64", false, true }, { "voices64_fx", true, true } };
}

TEST (perf, timing_reference_workloads)   // reported; gates only catch gross regressions on a noisy VM
{
    const double periodUs = 64.0 / 48000.0 * 1e6;
    for (auto& s : kScen)
    {
        auto h = makeScenario (s);
        drive (*h, s, 200, nullptr);   // warm-up: voices ramp up to the pool
        std::vector<double> us; drive (*h, s, 3000, &us);
        std::sort (us.begin(), us.end());
        const double med = us[us.size() / 2], p99 = us[us.size() * 99 / 100];
        sdt::note (juce::String (s.name) + "_medianPctOfPeriod", 100.0 * med / periodUs);
        sdt::note (juce::String (s.name) + "_p99PctOfPeriod", 100.0 * p99 / periodUs);
        sdt::note (juce::String (s.name) + "_voices", h->engine.activeVoices());
        if (juce::String (s.name) == "idle_kit") CHECK (100.0 * med / periodUs < 2.0);   // P1: idle kit ~ empty instance
        else CHECK (100.0 * med / periodUs < 60.0);                                        // gross regression only
    }
}

TEST (perf, workload_fixed_for_instruction_counting)   // deterministic: same work every run (callgrind in CI)
{
    for (auto& s : kScen)
    {
        auto h = makeScenario (s);
        drive (*h, s, juce::SystemStats::getEnvironmentVariable ("SD_PERF_BLOCKS", "600").getIntValue(), nullptr);
        double e = 0; for (float v : h->outL) e += (double) v * v;
        sdt::note (juce::String (s.name) + "_energy", e);   // proves the work happened (and is the same work)
    }
}
