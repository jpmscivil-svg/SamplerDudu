#include "sd/DropRules.h"
#include <algorithm>
#include <map>
#include <set>

namespace sd
{
namespace
{
bool isSep (juce::juce_wchar c) { return c == ' ' || c == '_' || c == '-' || c == '.'; }
juce::String stem (const juce::String& path) { return juce::File (path).getFileNameWithoutExtension(); }
bool naturalLess (const juce::String& a, const juce::String& b)
{
    const int c = juce::File (a).getFileName().compareNatural (juce::File (b).getFileName());
    return c != 0 ? c < 0 : a < b;   // full path breaks ties, so the order is total
}
} // namespace

bool velocitySeriesKey (const juce::String& name, juce::String& key, int& number)
{
    const auto s = name.trimEnd();
    int i = s.length();
    int digits = 0;
    while (i > 0 && juce::CharacterFunctions::isDigit (s[i - 1])) { --i; ++digits; }
    if (digits == 0 || digits > 3) return false;
    const int n = s.substring (i).getIntValue();
    if (n < 1) return false;
    if (i > 0 && isSep (s[i - 1])) --i;   // optional separator between token and number ("Vel 5", "v_3")
    int t = i;
    while (t > 0 && juce::CharacterFunctions::isLetter (s[t - 1])) --t;
    const auto token = s.substring (t, i).toLowerCase();
    if (token != "v" && token != "vel" && token != "velo" && token != "velocity") return false;
    if (t == 0 || ! isSep (s[t - 1])) return false;   // the token must stand on its own
    auto k = s.substring (0, t);
    while (k.isNotEmpty() && isSep (k.getLastCharacter())) k = k.dropLastCharacters (1);
    if (k.trim().isEmpty()) return false;
    key = k.trim(); number = n;
    return true;
}

std::vector<DropGroup> groupDroppedFiles (const juce::StringArray& paths)
{
    juce::StringArray sorted (paths);
    std::sort (sorted.begin(), sorted.end(), naturalLess);
    // series candidates: folder + key (case-insensitive)
    struct Cand { juce::String key; std::vector<std::pair<int, juce::String>> members; };
    std::map<juce::String, Cand> cands;
    std::map<juce::String, juce::String> idOf;   // path -> candidate id
    for (auto& p : sorted)
    {
        juce::String key; int num = 0;
        if (! velocitySeriesKey (stem (p), key, num)) continue;
        const auto id = juce::File (p).getParentDirectory().getFullPathName().toLowerCase() + "|" + key.toLowerCase();
        auto& c = cands[id];
        if (c.key.isEmpty()) c.key = key;
        c.members.push_back ({ num, p });
        idOf[p] = id;
    }
    std::set<juce::String> valid;
    for (auto& [id, c] : cands)
    {
        if (c.members.size() < 2 || (int) c.members.size() > kV1Layers) continue;
        std::set<int> nums; for (auto& m : c.members) nums.insert (m.first);
        if (nums.size() != c.members.size()) continue;   // duplicate numbers: ambiguous, leave alone
        valid.insert (id);
    }
    std::vector<DropGroup> out;
    std::set<juce::String> emitted;
    for (auto& p : paths)   // the drop's own order (what the user selected); only series members are reordered
    {
        const auto it = idOf.find (p);
        if (it != idOf.end() && valid.count (it->second))
        {
            if (emitted.count (it->second)) continue;
            emitted.insert (it->second);
            auto members = cands[it->second].members;
            std::sort (members.begin(), members.end(), [] (auto& a, auto& b) { return a.first < b.first; });
            DropGroup g; g.series = true; g.name = cands[it->second].key;
            for (auto& m : members) g.files.add (m.second);
            out.push_back (std::move (g));
            continue;
        }
        DropGroup g; g.files.add (p); g.name = stem (p);
        out.push_back (std::move (g));
    }
    return out;
}

juce::StringArray orderForLayers (const juce::StringArray& paths)
{
    const auto groups = groupDroppedFiles (paths);
    if (groups.size() == 1 && groups[0].series) return groups[0].files;
    juce::StringArray sorted (paths);
    std::sort (sorted.begin(), sorted.end(), naturalLess);
    return sorted;
}

void splitVelocityEvenly (std::vector<Layer>& layers)
{
    const int n = (int) layers.size();
    if (n == 0) return;
    for (int i = 0; i < n; ++i)
    {
        auto& l = layers[(size_t) i];
        l.velLo = 1 + (i * 127) / n;
        l.velHi = ((i + 1) * 127) / n;
        if (i == 0) l.velLo = 1;
        l.velFadeLo = l.velFadeHi = 0;
    }
}
} // namespace sd
