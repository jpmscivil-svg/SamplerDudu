// Sampler Dudu – C1: the test fault gate (see sd/TestFaults.h). Compiles to an empty translation unit unless
// SD_TEST_FAULTS is defined.
#include "sd/TestFaults.h"

#ifdef SD_TEST_FAULTS
#include <mutex>

namespace sd::testfaults
{
namespace
{
std::mutex gateLock;
juce::int64 limit = -1;     // < 0: no limit
juce::int64 written = 0;
} // namespace

void failWritesAfter (juce::int64 bytes)
{
    const std::lock_guard<std::mutex> g (gateLock);
    limit = juce::jmax ((juce::int64) 0, bytes);
    written = 0;
}

void clear()
{
    const std::lock_guard<std::mutex> g (gateLock);
    limit = -1;
    written = 0;
}

juce::int64 bytesWritten()
{
    const std::lock_guard<std::mutex> g (gateLock);
    return written;
}

namespace detail
{
juce::int64 admit (juce::int64 n)
{
    if (n <= 0) return 0;
    const std::lock_guard<std::mutex> g (gateLock);
    const juce::int64 allowed = limit < 0 ? n : juce::jlimit ((juce::int64) 0, n, limit - written);
    written += allowed;
    return allowed;
}
} // namespace detail
} // namespace sd::testfaults
#endif
