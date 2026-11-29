#include "Test.h"
#include <cstdio>

namespace sdt
{
std::vector<Case>& registry() { static std::vector<Case> r; return r; }
static int failures = 0; static juce::String current; static juce::DynamicObject::Ptr notes;
static juce::StringArray msgs;
void fail (const char* file, int line, const juce::String& what)
{
    ++failures;
    const auto m = juce::File (file).getFileName() + ":" + juce::String (line) + " CHECK failed: " + what;
    msgs.add (m); std::printf ("    FAIL %s\n", m.toRawUTF8());
}
void note (const juce::String& key, const juce::var& value)
{
    if (notes != nullptr) notes->setProperty (key, value);
    std::printf ("    %s = %s\n", key.toRawUTF8(), juce::JSON::toString (value, true).toRawUTF8());
}
void log (const juce::String& s) { std::printf ("    %s\n", s.toRawUTF8()); }
} // namespace sdt

int main (int argc, char** argv)
{
    juce::String filter; juce::File results;
    for (int i = 1; i < argc; ++i)
    {
        const juce::String a (argv[i]);
        if (a == "--filter" && i + 1 < argc) filter = argv[++i];
        else if (a == "--results" && i + 1 < argc) results = juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]);
    }
    int total = 0, failedCases = 0;
    juce::String jsonLines;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    for (auto& c : sdt::registry())
    {
        const auto id = juce::String (c.suite) + "." + c.name;
        if (filter.isNotEmpty() && ! id.containsIgnoreCase (filter)) continue;
        ++total;
        const int before = sdt::failures;
        sdt::notes = new juce::DynamicObject(); sdt::msgs.clear();
        std::printf ("[ RUN  ] %s\n", id.toRawUTF8()); std::fflush (stdout);
        const auto s = juce::Time::getMillisecondCounterHiRes();
        try { c.fn(); }
        catch (std::exception& e) { sdt::fail (__FILE__, __LINE__, juce::String ("exception: ") + e.what()); }
        const auto ms = juce::Time::getMillisecondCounterHiRes() - s;
        const bool ok = sdt::failures == before;
        failedCases += ok ? 0 : 1;
        std::printf ("[ %s ] %s (%.0f ms)\n", ok ? " OK " : "FAIL", id.toRawUTF8(), ms); std::fflush (stdout);
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", id); o->setProperty ("ok", ok); o->setProperty ("ms", ms);
        o->setProperty ("values", juce::var (sdt::notes.get()));
        juce::Array<juce::var> m; for (auto& x : sdt::msgs) m.add (x); o->setProperty ("failures", m);
        jsonLines << juce::JSON::toString (juce::var (o), true) << "\n";
    }
    std::printf ("\n%d cases, %d failed (%.1f s)\n", total, failedCases, (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0);
    if (results != juce::File()) results.replaceWithText (jsonLines);
    extern void sdtCleanup(); sdtCleanup();
    return failedCases == 0 && total > 0 ? 0 : 1;
}
