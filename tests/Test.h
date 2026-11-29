// Minimal test framework for sd_tests: TEST(suite, name) { CHECK(...); }  Results are also written as JSON lines.
#pragma once
#include <juce_core/juce_core.h>
#include <functional>
#include <string>
#include <vector>

namespace sdt
{
struct Case { const char* suite; const char* name; std::function<void()> fn; };
std::vector<Case>& registry();
struct Reg { Reg (const char* s, const char* n, std::function<void()> f) { registry().push_back ({ s, n, std::move (f) }); } };
void fail (const char* file, int line, const juce::String& what);
void note (const juce::String& key, const juce::var& value);   // measured value, recorded in the results file
void log (const juce::String& s);
} // namespace sdt

#define SD_CAT2(a, b) a##b
#define SD_CAT(a, b) SD_CAT2 (a, b)
#define TEST(suite, name) static void SD_CAT (t_, SD_CAT (suite, name)) (); \
    static sdt::Reg SD_CAT (r_, SD_CAT (suite, name)) (#suite, #name, SD_CAT (t_, SD_CAT (suite, name))); \
    static void SD_CAT (t_, SD_CAT (suite, name)) ()
#define CHECK(c) do { if (! (c)) sdt::fail (__FILE__, __LINE__, #c); } while (0)
#define CHECK_MSG(c, m) do { if (! (c)) sdt::fail (__FILE__, __LINE__, juce::String (#c) + " – " + (m)); } while (0)
