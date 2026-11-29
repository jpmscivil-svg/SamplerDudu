// Whole-run callback statistics (probe v2 method, GPT-M0-08/11). Single writer (audio thread), lock-free readers.
// Keeps plugin processing time separate from callback-interval gaps: a deadline miss here is "our process call took
// longer than one block period", which is NOT the same as an audio-device dropout (GPT-M0-11).
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <juce_core/juce_core.h>

namespace sdp
{
struct CallbackStats
{
    static constexpr int kBins = 64;                  // 0 .. 200 % of the period, 3.125 % per bin, last bin = overflow
    std::array<std::atomic<std::uint32_t>, kBins> loadHist {};
    std::array<std::atomic<std::uint32_t>, kBins> gapHist {};   // callback interval / period, 0 .. 32 periods (0.5 per bin)
    std::atomic<std::int64_t> calls { 0 }, deadlineMisses { 0 }, offlineCalls { 0 };
    std::atomic<double> maxUs { 0 }, sumUs { 0 }, lastPeriodUs { 0 };
    std::atomic<int> lastBlock { 0 };
    double prevStartMs = -1;                          // audio thread only

    void record (double startMs, double us, int blockSize, double sampleRate, bool offline) noexcept;
    void reset() noexcept;
    double percentile (double p) const noexcept;      // as % of the period
    juce::String report() const;
};
} // namespace sdp
