// Sampler Dudu – C1: portable write-failure injection ("disk full") for tests. See docs/disk-faults/README.md.
// Everything below exists only when SD_TEST_FAULTS is defined (the sd_tests target). In every other build this header
// declares nothing, so the plugin carries no fault-gate code, symbols or strings.
#pragma once

#ifdef SD_TEST_FAULTS
#include <juce_core/juce_core.h>

namespace sd::testfaults
{
// Present only when SD_TEST_FAULTS is defined (test builds). Thread-safe.
void failWritesAfter (juce::int64 bytes);   // from now on, file writes succeed until `bytes` bytes in total
                                            // have been written by core, then every further write fails
                                            // (the partial write of the crossing call keeps only the allowed bytes)
void clear();                               // no limit (the default)
juce::int64 bytesWritten();                 // bytes written by core since the last failWritesAfter/clear

namespace detail
{
// Used by core's file writers only (sd::CoreFileOutputStream): asks to write `n` bytes, returns how many of them may be
// written (n, or fewer once the limit is reached) and counts them.
juce::int64 admit (juce::int64 n);
} // namespace detail
} // namespace sd::testfaults
#endif
