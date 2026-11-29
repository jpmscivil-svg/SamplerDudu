#include "Stats.h"
#include <cmath>

namespace sdp
{
void CallbackStats::record (double startMs, double us, int n, double rate, bool offline) noexcept
{
    calls.fetch_add (1, std::memory_order_relaxed);
    if (offline) { offlineCalls.fetch_add (1, std::memory_order_relaxed); prevStartMs = -1; return; }
    const double periodUs = rate > 0 ? 1.0e6 * n / rate : 0;
    lastPeriodUs.store (periodUs, std::memory_order_relaxed); lastBlock.store (n, std::memory_order_relaxed);
    if (periodUs <= 0) return;
    const double load = us / periodUs;
    loadHist[(size_t) juce::jlimit (0, kBins - 1, (int) (load * 100.0 / 3.125))].fetch_add (1, std::memory_order_relaxed);
    if (load > 1.0) deadlineMisses.fetch_add (1, std::memory_order_relaxed);
    if (us > maxUs.load (std::memory_order_relaxed)) maxUs.store (us, std::memory_order_relaxed);
    sumUs.store (sumUs.load (std::memory_order_relaxed) + us, std::memory_order_relaxed);
    if (prevStartMs > 0)
    {
        const double gap = (startMs - prevStartMs) * 1000.0 / periodUs;
        gapHist[(size_t) juce::jlimit (0, kBins - 1, (int) (gap / 0.5))].fetch_add (1, std::memory_order_relaxed);
    }
    prevStartMs = startMs;
}

void CallbackStats::reset() noexcept
{
    for (auto& b : loadHist) b.store (0);
    for (auto& b : gapHist) b.store (0);
    calls = 0; deadlineMisses = 0; offlineCalls = 0; maxUs = 0; sumUs = 0;
}

double CallbackStats::percentile (double p) const noexcept
{
    std::uint64_t total = 0; for (auto& b : loadHist) total += b.load (std::memory_order_relaxed);
    if (total == 0) return 0;
    const double target = p / 100.0 * (double) total; std::uint64_t acc = 0;
    for (int i = 0; i < kBins; ++i) { acc += loadHist[(size_t) i].load (std::memory_order_relaxed); if ((double) acc >= target) return (i + 1) * 3.125; }
    return 200.0;
}

juce::String CallbackStats::report() const
{
    const auto c = calls.load(), off = offlineCalls.load(), rt = c - off;
    juce::String s;
    s << "calls " << (juce::int64) c << " (offline " << (juce::int64) off << "), block " << lastBlock.load() << ", period " << juce::String (lastPeriodUs.load(), 0) << " us\n"
      << "process time: mean " << juce::String (rt > 0 ? sumUs.load() / (double) rt : 0.0, 1) << " us, max " << juce::String (maxUs.load(), 1)
      << " us, p99 <= " << juce::String (percentile (99), 1) << " %, p99.9 <= " << juce::String (percentile (99.9), 1) << " % of period\n"
      << "plugin deadline misses (process > period): " << (juce::int64) deadlineMisses.load() << "  [not a device-dropout measurement]\n";
    return s;
}
} // namespace sdp
