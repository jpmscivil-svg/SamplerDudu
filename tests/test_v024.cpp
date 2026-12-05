// v0.2.4 (owner trial T-03/T-05): drop rules – velocity series detection, grouping, ordering and the even split.
#include "TestUtil.h"
#include "sd/DropRules.h"

using namespace sd;

namespace
{
juce::String p24 (const juce::String& dir, const juce::String& name) { return juce::File::getCurrentWorkingDirectory().getChildFile (dir).getChildFile (name).getFullPathName(); }
bool seriesOf (const juce::String& n, juce::String& k, int& v) { k = {}; v = 0; return velocitySeriesKey (n, k, v); }
} // namespace

TEST (v024, velocity_series_names_are_recognised)
{
    juce::String k; int n = 0;
    CHECK (seriesOf ("ClosedHH Garage 1 V12", k, n) && k == "ClosedHH Garage 1" && n == 12);
    CHECK (seriesOf ("Kick_v03", k, n) && k == "Kick" && n == 3);
    CHECK (seriesOf ("Snare-Vel5", k, n) && k == "Snare" && n == 5);
    CHECK (seriesOf ("Tom velocity 2", k, n) && k == "Tom" && n == 2);
    CHECK (seriesOf ("Ride.VELO_7", k, n) && k == "Ride" && n == 7);
    CHECK (seriesOf ("Hat V 4", k, n) && k == "Hat" && n == 4);
}

TEST (v024, names_that_are_not_velocity_series_are_left_alone)
{
    juce::String k; int n = 0;
    for (auto name : { "KickV1", "Kick 2", "SN DG-[1]", "V1", " V1", "Snare Rev2", "Kick v0", "Kick v1234", "381BBH~1", "Crash SessionX V2x", "_V3", "Kick9V1", "Hat#v2", "Snare(v3" })
        CHECK_MSG (! seriesOf (name, k, n), name);
}

TEST (v024, a_series_becomes_one_group_in_velocity_order)
{
    juce::StringArray files;
    for (int i = 15; i >= 1; --i) files.add (p24 ("hh", "ClosedHH Garage 1 V" + juce::String (i) + ".wav"));   // dropped backwards
    files.add (p24 ("hh", "airplane.wav"));
    const auto g = groupDroppedFiles (files);
    CHECK (g.size() == 2);
    CHECK (g[0].series && g[0].name == "ClosedHH Garage 1" && g[0].files.size() == 15);
    CHECK (! g[1].series && g[1].name == "airplane");
    for (int i = 0; i < 15; ++i) CHECK (juce::File (g[0].files[i]).getFileNameWithoutExtension() == "ClosedHH Garage 1 V" + juce::String (i + 1));
}

TEST (v024, two_series_and_singles_keep_their_natural_places)
{
    juce::StringArray files;
    for (int i = 1; i <= 9; ++i) files.add (p24 ("hh", "ClosedHH GarageX 1 V" + juce::String (i) + ".wav"));
    for (int i = 1; i <= 15; ++i) files.add (p24 ("hh", "ClosedHH Garage 1 V" + juce::String (i) + ".wav"));
    files.add (p24 ("hh", "Clap Spark-[4].wav")); files.add (p24 ("hh", "bell01.wav")); files.add (p24 ("hh", "amb19.wav"));
    const auto g = groupDroppedFiles (files);
    juce::StringArray names; for (auto& x : g) names.add (x.name + (x.series ? "*" + juce::String (x.files.size()) : juce::String()));
    sdt::note ("groups", names.joinIntoString (" | "));
    CHECK (names.joinIntoString ("|") == "ClosedHH GarageX 1*9|ClosedHH Garage 1*15|Clap Spark-[4]|bell01|amb19");   // drop order kept
}

TEST (v024, ambiguous_series_are_not_grouped)
{
    // duplicate numbers (two folders mixed in one key would be separate; here the same folder, same number twice)
    juce::StringArray dup { p24 ("a", "Kick V1.wav"), p24 ("a", "Kick V2.wav"), p24 ("a", "kick v2.wav") };
    for (auto& g : groupDroppedFiles (dup)) CHECK (! g.series);
    // more than 16 members (UI layer limit)
    juce::StringArray big; for (int i = 1; i <= 17; ++i) big.add (p24 ("a", "Tom V" + juce::String (i) + ".wav"));
    const auto gb = groupDroppedFiles (big);
    CHECK (gb.size() == 17); for (auto& g : gb) CHECK (! g.series);
    // a single member is not a series
    const auto g1 = groupDroppedFiles ({ p24 ("a", "Snare V3.wav") });
    CHECK (g1.size() == 1 && ! g1[0].series && g1[0].name == "Snare V3");
    // same key in two folders: two series, never merged across folders
    juce::StringArray two { p24 ("a", "Hat V1.wav"), p24 ("a", "Hat V2.wav"), p24 ("b", "Hat V1.wav"), p24 ("b", "Hat V2.wav") };
    const auto g2 = groupDroppedFiles (two);
    CHECK (g2.size() == 2 && g2[0].series && g2[1].series && g2[0].files.size() == 2 && g2[1].files.size() == 2);
    CHECK (juce::File (g2[0].files[0]).getParentDirectory() == juce::File (g2[0].files[1]).getParentDirectory());
}

TEST (v024, every_dropped_file_is_used_exactly_once)
{
    juce::StringArray files;
    for (int i = 1; i <= 15; ++i) files.add (p24 ("x", "S V" + juce::String (i) + ".wav"));
    for (int i = 1; i <= 17; ++i) files.add (p24 ("x", "T V" + juce::String (i) + ".wav"));
    files.add (p24 ("x", "U V1.wav")); files.add (p24 ("x", "U V1.wav"));   // the same file twice
    files.add (p24 ("x", "plain.wav"));
    juce::StringArray seen;
    for (auto& g : groupDroppedFiles (files)) seen.addArray (g.files);
    CHECK (seen.size() == files.size());
    juce::StringArray a (files), b (seen); a.sort (false); b.sort (false);
    CHECK (a == b);
}

TEST (v024, shift_drop_order_is_natural_or_by_velocity)
{
    const auto s = orderForLayers ({ p24 ("h", "Hat V10.wav"), p24 ("h", "Hat V2.wav"), p24 ("h", "Hat V1.wav") });
    CHECK (juce::File (s[0]).getFileName() == "Hat V1.wav" && juce::File (s[1]).getFileName() == "Hat V2.wav" && juce::File (s[2]).getFileName() == "Hat V10.wav");
    const auto n = orderForLayers ({ p24 ("h", "kick 10.wav"), p24 ("h", "kick 9.wav") });
    CHECK (juce::File (n[0]).getFileName() == "kick 9.wav");
}

TEST (v024, even_split_covers_1_to_127_without_gaps_or_overlaps)
{
    for (int n = 1; n <= kV1Layers; ++n)
    {
        std::vector<Layer> ls ((size_t) n);
        for (auto& l : ls) { l.velLo = 50; l.velHi = 60; l.velFadeLo = 5; l.velFadeHi = 5; }
        splitVelocityEvenly (ls);
        CHECK (ls.front().velLo == 1 && ls.back().velHi == 127);
        for (int i = 0; i < n; ++i)
        {
            CHECK (ls[(size_t) i].velLo <= ls[(size_t) i].velHi);
            CHECK (ls[(size_t) i].velFadeLo == 0 && ls[(size_t) i].velFadeHi == 0);
            if (i > 0) CHECK (ls[(size_t) i].velLo == ls[(size_t) i - 1].velHi + 1);
        }
        // every velocity selects exactly one layer
        for (int v = 1; v <= 127; ++v)
        {
            int hits = 0;
            for (auto& l : ls) hits += (v >= l.velLo && v <= l.velHi) ? 1 : 0;
            CHECK (hits == 1);
        }
    }
    std::vector<Layer> fifteen (15); splitVelocityEvenly (fifteen);
    CHECK (fifteen[0].velHi == 8 && fifteen[1].velLo == 9 && fifteen[14].velLo == 119);
}
