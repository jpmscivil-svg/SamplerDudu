// C3b (SamplerDudu register #17, part 2): the keep set for the owner-run cache cleanup, sd::collectCacheReferences.
// Rules K1-K8 of the C3b spec; see docs/cache-cleanup/README.md ("Keep set"). Nothing here is called automatically.
#include "sd/Presets.h"
#include <algorithm>

namespace sd
{
namespace
{
// K4: identifier of a kit file = its full path with a reversible single-line encoding ("%", CR, LF and ": ").
juce::String problemIdentifier (const juce::File& f)
{
    return f.getFullPathName().replace ("%", "%25").replace ("\r", "%0D").replace ("\n", "%0A").replace (": ", "%3A ");
}

// K4: the reason is one line, non-blank and contains a letter.
juce::String problemReason (const juce::String& raw, const juce::String& fallback)
{
    auto r = raw.replaceCharacters ("\r\n", "  ").trim();
    for (auto p = r.getCharPointer(); ! p.isEmpty(); ++p)
        if (juce::CharacterFunctions::isLetter (*p)) return r;
    return fallback;
}

struct Collector
{
    explicit Collector (const juce::File& root)
        : rootPrefix (root.getFullPathName().isEmpty() ? juce::String() : juce::File::addTrailingSeparator (root.getFullPathName())),
          cacheRoot (root) {}

    // K1: a candidate references the direct child F of cacheRoot when it is F or lies inside F. Lexical only: juce::File
    // has already collapsed "." / ".." and normalised separators; links are never resolved. Names compare as juce::File
    // does (case-insensitive on Windows).
    void candidate (const juce::File& c)
    {
        if (rootPrefix.isEmpty()) return;
        const auto& p = c.getFullPathName();   // never has a trailing separator, so cacheRoot itself is not inside
        const bool inside = juce::File::areFileNamesCaseSensitive() ? p.startsWith (rootPrefix) : p.startsWithIgnoreCase (rootPrefix);
        if (! inside) return;
        const auto name = p.substring (rootPrefix.length()).upToFirstOccurrenceOf (juce::File::getSeparatorString(), false, false);
        // E1 (K6): the lexical direct child – never getChildFile, which would expand a leading "~" in the name
        if (name.isNotEmpty()) found.push_back (juce::File::createFileWithoutCheckingPath (rootPrefix + name));
    }

    // K1: an absolute layer path as juce::File reads it. E2 (Windows): a path with exactly one leading separator names
    // no drive, so it is taken on cacheRoot's drive or share (File::getChildFile's rule), never the process working drive.
    juce::File absolute (const juce::String& path) const
    {
       #if JUCE_WINDOWS
        const auto c0 = path[0], c1 = path[1];
        const bool sep0 = c0 == '\\' || c0 == '/', sep1 = c1 == '\\' || c1 == '/';
        if (sep0 && ! sep1) return cacheRoot.getChildFile (path);
       #endif
        return juce::File (path);
    }

    // K1 + K3: every pad and every layer, whatever the pad's state or layer mode; K2: existence never checked.
    void kit (const Kit& k, const juce::File* kitFile)
    {
        for (const auto& pad : k.pads)
            for (const auto& l : pad.layers)
            {
                const auto& s = l.sample;
                if (s.absPath.isNotEmpty() && juce::File::isAbsolutePath (s.absPath)) candidate (absolute (s.absPath));
                if (kitFile != nullptr && s.relPath.isNotEmpty()) candidate (kitFile->getParentDirectory().getChildFile (s.relPath));
            }
    }

    juce::String rootPrefix;
    juce::File cacheRoot;
    std::vector<juce::File> found;
};
} // namespace

CacheReferences collectCacheReferences (const juce::File& cacheRoot, const CacheReferenceSources& sources)
{
    CacheReferences out;
    Collector c (cacheRoot);

    for (const auto& k : sources.openKits)
        c.kit (k, nullptr);

    juce::StringArray seen;   // K4: a kit file supplied more than once (same identifier) is one source
    for (const auto& f : sources.kitFiles)
    {
        const auto id = problemIdentifier (f);
        if (seen.contains (id)) continue;   // case-sensitive: the identifier is the exact path given
        seen.add (id);
        try
        {
            Kit k; LoadReport rep;
            if (! loadKitFile (f, k, rep)) { out.problems.add (id + ": " + problemReason (rep.fatal, "not a usable kit")); continue; }
            c.kit (k, &f);
        }
        catch (...) { out.problems.add (id + ": could not be read"); }
    }

    for (int i = 0; i < sources.stateJson.size(); ++i)
    {
        const auto id = "state " + juce::String (i);
        try
        {
            LoadReport rep;
            const auto k = kitFromJson (sources.stateJson[i], rep);
            if (! rep.ok) { out.problems.add (id + ": " + problemReason (rep.fatal, "not a kit")); continue; }
            c.kit (k, nullptr);
        }
        catch (...) { out.problems.add (id + ": could not be read"); }
    }

    // K6: each folder once (juce::File equality), in juce::File order
    auto& v = c.found;
    std::stable_sort (v.begin(), v.end());   // stable: among names equal on Windows, the first reference wins
    v.erase (std::unique (v.begin(), v.end()), v.end());
    out.keep = std::move (v);
    return out;
}
} // namespace sd
