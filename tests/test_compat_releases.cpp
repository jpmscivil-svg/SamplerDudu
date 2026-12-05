// C2: release compatibility. tests/data/compat_releases/<release>/ holds files written by each released version's own
// code (tools/compat_releases/regenerate.sh). The current core must open all of them without a fatal, without pad
// errors, with every in-memory value equal to what the release wrote, and must write them back without losing
// anything except the documented migration differences (docs/compat-releases/README.md).
// The expected values come from the same definition the generator used (tests/compat_releases/CompatFixture.h).
#include "Test.h"
#include "TestUtil.h"
#include "sd/Kit.h"
#include "sd/Audio.h"
#include "sd/Presets.h"
#include "sd/Sha256.h"
#define CR_LEVEL 5
#include "compat_releases/CompatFixture.h"
#include <algorithm>
#include <set>

using namespace sd;

namespace
{
using juce::String;
using juce::var;

juce::File compatRoot() { return juce::File (SD_TEST_DATA).getChildFile ("compat_releases"); }
juce::File releaseDir (int level) { return compatRoot().getChildFile (crfix::kReleases[level].name); }

String lf (const String& s) { return s.replace ("\r\n", "\n"); }
String fileText (const juce::File& f) { juce::MemoryBlock mb; f.loadFileAsData (mb); return lf (String::fromUTF8 ((const char*) mb.getData(), (int) mb.getSize())); }
String json (const var& v) { return lf (juce::JSON::toString (v, true)); }

// identity of the committed samples, computed by the CURRENT decoder (DUDU-PCM-2 must not have changed)
crfix::SampleInfoFn currentInfo (const juce::File& dir)
{
    return [dir] (const String& name)
    {
        const auto d = decodeSample (dir.getChildFile ("samples").getChildFile (name), false);
        crfix::SampleInfo si;
        si.fileHash = d.fileHash; si.pcm = d.fp.digest; si.frames = d.frames; si.rate = d.rate; si.channels = d.fileChannels;
        return si;
    };
}
Kit expectedKit (int level) { return crfix::buildKit (level, currentInfo (releaseDir (level))); }

// ------------------------------------------------------------------------------------------------ struct comparison
struct Diffs
{
    juce::StringArray items;
    template <typename T> void eq (const String& where, const T& got, const T& want)
    {
        if (! (got == want)) items.add (where + ": got " + toS (got) + ", want " + toS (want));
    }
    void js (const String& where, const var& got, const var& want)
    {
        if (json (got) != json (want)) items.add (where + ": got " + json (got) + ", want " + json (want));
    }
    static String toS (const String& s) { return "\"" + s + "\""; }
    static String toS (double d) { return String (d, 17); }
    static String toS (bool b) { return b ? "true" : "false"; }
    template <typename T> static String toS (const T& v) { return String ((juce::int64) v); }
    String text() const { return items.size() > 0 ? items.joinIntoString ("\n  ", 0, 30) : String(); }
};

void compareSlots (Diffs& d, const String& w, const std::vector<Slot>& got, const std::vector<Slot>& want)
{
    d.eq (w + ".size", got.size(), want.size());
    for (size_t i = 0; i < std::min (got.size(), want.size()); ++i)
    {
        const auto ws = w + "[" + String ((int) i) + "]";
        d.eq (ws + ".type", got[i].type, want[i].type);
        d.eq (ws + ".enabled", got[i].enabled, want[i].enabled);
        d.eq (ws + ".params.size", got[i].params.size(), want[i].params.size());
        for (int k = 0; k < std::min (got[i].params.size(), want[i].params.size()); ++k)
        {
            d.eq (ws + ".params[" + String (k) + "].name", got[i].params.getName (k).toString(), want[i].params.getName (k).toString());
            d.eq (ws + ".params[" + String (k) + "].value", (double) got[i].params.getValueAt (k), (double) want[i].params.getValueAt (k));
        }
        d.js (ws + ".extra", got[i].extra, want[i].extra);
    }
}

void compareSample (Diffs& d, const String& w, const SampleRef& g, const SampleRef& e)
{
    d.eq (w + ".absPath", g.absPath, e.absPath);
    d.eq (w + ".relPath", g.relPath, e.relPath);
    d.eq (w + ".fileHash", g.fileHash, e.fileHash);
    d.eq (w + ".pcmDigest", g.pcmDigest, e.pcmDigest);
    d.eq (w + ".identityPending", g.identityPending, e.identityPending);
    d.eq (w + ".frames", g.frames, e.frames);
    d.eq (w + ".rate", g.rate, e.rate);
    d.eq (w + ".channels", g.channels, e.channels);
    d.eq (w + ".originArchive", g.originArchive, e.originArchive);
    d.eq (w + ".originEntry", g.originEntry, e.originEntry);
}

void compareLayer (Diffs& d, const String& w, const Layer& g, const Layer& e)
{
    compareSample (d, w + ".sample", g.sample, e.sample);
    d.eq (w + ".start", g.start, e.start); d.eq (w + ".end", g.end, e.end);
    d.eq (w + ".fadeInMs", g.fadeInMs, e.fadeInMs); d.eq (w + ".fadeOutMs", g.fadeOutMs, e.fadeOutMs);
    d.eq (w + ".reverse", g.reverse, e.reverse);
    d.eq (w + ".gainDb", g.gainDb, e.gainDb); d.eq (w + ".tuneSemis", g.tuneSemis, e.tuneSemis);
    d.eq (w + ".velLo", g.velLo, e.velLo); d.eq (w + ".velHi", g.velHi, e.velHi);
    d.eq (w + ".velFadeLo", g.velFadeLo, e.velFadeLo); d.eq (w + ".velFadeHi", g.velFadeHi, e.velFadeHi);
    d.eq (w + ".probability", g.probability, e.probability);
    d.js (w + ".extra", g.extra, e.extra);
}

void comparePad (Diffs& d, const String& w, const Pad& g, const Pad& e, bool withNotesAndMix = true)
{
    d.eq (w + ".used", g.used, e.used);
    d.eq (w + ".name", g.name, e.name);
    d.eq (w + ".colour", g.colour, e.colour);
    d.eq (w + ".playMode", (int) g.playMode, (int) e.playMode);
    d.eq (w + ".layerMode", (int) g.layerMode, (int) e.layerMode);
    d.eq (w + ".randomMode", (int) g.randomMode, (int) e.randomMode);
    d.eq (w + ".levelDb", g.levelDb, e.levelDb); d.eq (w + ".pan", g.pan, e.pan);
    d.eq (w + ".tuneSemis", g.tuneSemis, e.tuneSemis); d.eq (w + ".tuneCents", g.tuneCents, e.tuneCents);
    d.eq (w + ".velSens", g.velSens, e.velSens);
    d.eq (w + ".env.attackMs", g.env.attackMs, e.env.attackMs); d.eq (w + ".env.holdMs", g.env.holdMs, e.env.holdMs);
    d.eq (w + ".env.decayMs", g.env.decayMs, e.env.decayMs); d.eq (w + ".env.sustain", g.env.sustain, e.env.sustain);
    d.eq (w + ".env.releaseMs", g.env.releaseMs, e.env.releaseMs);
    d.eq (w + ".chokeGroup", g.chokeGroup, e.chokeGroup); d.eq (w + ".polyLimit", g.polyLimit, e.polyLimit);
    d.eq (w + ".output", g.output, e.output); d.eq (w + ".bus", g.bus, e.bus);
    d.eq (w + ".filter.type", (int) g.filter.type, (int) e.filter.type);
    d.eq (w + ".filter.cutoffHz", g.filter.cutoffHz, e.filter.cutoffHz); d.eq (w + ".filter.resonance", g.filter.resonance, e.filter.resonance);
    d.eq (w + ".pitchEnv.amountSemis", g.pitchEnv.amountSemis, e.pitchEnv.amountSemis);
    d.eq (w + ".pitchEnv.attackMs", g.pitchEnv.attackMs, e.pitchEnv.attackMs); d.eq (w + ".pitchEnv.decayMs", g.pitchEnv.decayMs, e.pitchEnv.decayMs);
    compareSlots (d, w + ".fx", g.fx, e.fx);
    if (withNotesAndMix)
    {
        d.eq (w + ".notes.size", g.notes.size(), e.notes.size());
        for (size_t i = 0; i < std::min (g.notes.size(), e.notes.size()); ++i)
        { d.eq (w + ".notes[" + String ((int) i) + "].note", g.notes[i].note, e.notes[i].note); d.eq (w + ".notes[" + String ((int) i) + "].channel", g.notes[i].channel, e.notes[i].channel); }
        d.eq (w + ".mute", g.mute, e.mute); d.eq (w + ".solo", g.solo, e.solo);
    }
    d.eq (w + ".layers.size", g.layers.size(), e.layers.size());
    for (size_t i = 0; i < std::min (g.layers.size(), e.layers.size()); ++i) compareLayer (d, w + ".layers[" + String ((int) i) + "]", g.layers[i], e.layers[i]);
    d.js (w + ".extra", g.extra, e.extra);
}

void compareKit (Diffs& d, const Kit& g, const Kit& e)
{
    d.eq ("name", g.name, e.name); d.eq ("layout", g.layout, e.layout); d.eq ("masterDb", g.masterDb, e.masterDb);
    d.eq ("maxVoices", g.maxVoices, e.maxVoices); d.eq ("quality", (int) g.quality, (int) e.quality);
    d.eq ("rrResetNote", g.rrResetNote, e.rrResetNote); d.eq ("highQualityRender", g.highQualityRender, e.highQualityRender);
    d.js ("library", g.library, e.library); d.js ("unknown", g.unknown, e.unknown);
    for (int i = 0; i < kMaxPads; ++i)
    {
        const auto w = "pads[" + String (i) + "]";
        d.eq (w + ".used", g.pads[(size_t) i].used, e.pads[(size_t) i].used);
        if (g.pads[(size_t) i].used || e.pads[(size_t) i].used) comparePad (d, w, g.pads[(size_t) i], e.pads[(size_t) i]);
    }
    for (int b = 0; b < kMaxBuses; ++b)
    {
        const auto& gb = g.buses[(size_t) b]; const auto& eb = e.buses[(size_t) b]; const auto w = "buses[" + String (b) + "]";
        d.eq (w + ".used", gb.used, eb.used); d.eq (w + ".name", gb.name, eb.name); d.eq (w + ".colour", gb.colour, eb.colour);
        d.eq (w + ".output", gb.output, eb.output); d.eq (w + ".levelDb", gb.levelDb, eb.levelDb); d.eq (w + ".pan", gb.pan, eb.pan);
        d.eq (w + ".mute", gb.mute, eb.mute); d.eq (w + ".solo", gb.solo, eb.solo);
        compareSlots (d, w + ".fx", gb.fx, eb.fx);
        d.js (w + ".extra", gb.extra, eb.extra);
    }
    compareSlots (d, "masterFx", g.masterFx, e.masterFx);
    for (int m = 0; m < kNumMacros; ++m)
    {
        const auto& gm = g.macros[(size_t) m]; const auto& em = e.macros[(size_t) m]; const auto w = "macros[" + String (m) + "]";
        d.eq (w + ".name", gm.name, em.name); d.eq (w + ".value", gm.value, em.value);
        d.eq (w + ".targets.size", gm.targets.size(), em.targets.size());
        for (size_t t = 0; t < std::min (gm.targets.size(), em.targets.size()); ++t)
        {
            const auto wt = w + ".targets[" + String ((int) t) + "]";
            d.eq (wt + ".path", gm.targets[t].path, em.targets[t].path);
            d.eq (wt + ".min", gm.targets[t].min, em.targets[t].min); d.eq (wt + ".max", gm.targets[t].max, em.targets[t].max);
        }
    }
}

// ------------------------------------------------------------------------------------------------ JSON helpers
var sortedCopy (const var& v)
{
    if (auto* o = v.getDynamicObject())
    {
        std::vector<std::pair<String, var>> kv;
        for (auto& p : o->getProperties()) kv.push_back ({ p.name.toString(), p.value });
        std::sort (kv.begin(), kv.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });
        auto* n = new juce::DynamicObject();
        for (auto& [k, x] : kv) n->setProperty (k, sortedCopy (x));
        return var (n);
    }
    if (auto* a = v.getArray()) { juce::Array<var> n; for (auto& x : *a) n.add (sortedCopy (x)); return n; }
    return v;
}

// The documented v1 -> v2 migration of a kit document (docs/compat-releases/README.md, "Migration differences"):
// schemaVersion becomes 2 and every pad gains "bus": -1 (direct to its output). Nothing else may change.
var migrateV1Document (const var& doc)
{
    auto* root = doc.getDynamicObject()->clone().release();
    root->setProperty ("schemaVersion", 2);
    juce::Array<var> pads;
    if (auto* a = root->getProperty ("pads").getArray())
        for (auto& p : *a) { auto* po = p.getDynamicObject()->clone().release(); if (! po->hasProperty ("bus")) po->setProperty ("bus", -1); pads.add (var (po)); }
    root->setProperty ("pads", pads);
    return var (root);
}

// key paths of a document ("pads[].layers[].sample.rel"), for the coverage check
void keyPaths (const var& v, const String& prefix, std::set<String>& out)
{
    if (auto* o = v.getDynamicObject())
        for (auto& p : o->getProperties())
        {
            const auto k = prefix + (prefix.isEmpty() ? "" : ".") + p.name.toString();
            out.insert (k);
            if (! p.name.toString().startsWith ("x_") && k != "library") keyPaths (p.value, k, out);
        }
    else if (auto* a = v.getArray())
        for (auto& x : *a) keyPaths (x, prefix + "[]", out);
}

struct StateParts { String header, manifest, instance; var wrapper; bool ok = false; };
StateParts readStateParts (const juce::MemoryBlock& mb)
{
    StateParts s;
    juce::MemoryInputStream is (mb, false);
    s.header = is.readString(); s.manifest = is.readString(); s.instance = is.readString();
    const auto n = is.readInt64();
    if (n <= 0 || n > is.getNumBytesRemaining()) return s;
    juce::MemoryBlock z ((size_t) n); is.read (z.getData(), (int) n);
    juce::MemoryInputStream zs (z, false);
    juce::GZIPDecompressorInputStream gz (zs);
    s.wrapper = juce::JSON::parse (gz.readEntireStreamAsString());
    s.ok = s.wrapper.isObject();
    return s;
}

var expectDoc (int level) { return juce::JSON::parse (releaseDir (level).getChildFile ("expect.json").loadFileAsString()); }

juce::StringArray expectedFiles (int level)
{
    juce::StringArray f { "expect.json", "kit.dudukit", "state.bin" };
    for (auto& s : crfix::kSamples) f.add (String ("samples/") + s.file);
    if (crfix::hasPresets (level)) f.addArray ({ "pad.dudupad", "chain.dudufx", "map.dudumap", "kit.dudukitz" });
    f.sort (false);
    return f;
}

juce::StringArray filesIn (const juce::File& dir)
{
    juce::StringArray out;
    for (auto& f : dir.findChildFiles (juce::File::findFiles, true, "*", juce::File::FollowSymlinks::no))
        out.add (f.getRelativePathFrom (dir).replaceCharacter ('\\', '/'));
    out.sort (false);
    return out;
}

// the stored entry `name` of a .dudukitz (validated first)
String monolithEntryText (const juce::File& archive, const String& name)
{
    std::vector<MonolithEntry> es; juce::StringArray probs;
    if (! validateMonolith (archive, es, probs)) return {};
    juce::MemoryBlock all; archive.loadFileAsData (all);
    const auto* b = (const juce::uint8*) all.getData();
    for (auto& e : es)
        if (e.name == name && e.method == 0)
        {
            const auto off = (size_t) e.localOffset;
            const size_t start = off + 30 + (size_t) (b[off + 26] | (b[off + 27] << 8)) + (size_t) (b[off + 28] | (b[off + 29] << 8));
            return String::fromUTF8 ((const char*) b + start, (int) e.size);
        }
    return {};
}

// sha256 of a committed file. A text file (no NUL byte) is hashed with "\n" line endings, so that a checkout that
// converts line endings (core.autocrlf on Windows) still matches the manifest, which is made from the LF originals.
String committedSha256 (const juce::File& f)
{
    juce::MemoryBlock mb; f.loadFileAsData (mb);
    const auto* b = (const char*) mb.getData(); const size_t n = mb.getSize();
    std::string bytes (b, n);
    if (bytes.find ('\0') == std::string::npos)
    {
        std::string t; t.reserve (n);
        for (size_t i = 0; i < n; ++i) if (! (bytes[i] == '\r' && i + 1 < n && bytes[i + 1] == '\n')) t.push_back (bytes[i]);
        bytes.swap (t);
    }
    Sha256 h; h.update (bytes.data(), bytes.size()); return h.finishHex();
}

juce::File freshDir (const String& name) { auto d = sdt::tempDir().getChildFile (name); d.deleteRecursively(); d.createDirectory(); return d; }

#define FOR_RELEASES(levelVar) for (int levelVar = 0; levelVar < crfix::kNumReleases; ++levelVar)
#define REL(levelVar) (String (crfix::kReleases[levelVar].name) + ": ")
} // namespace

// ================================================================================================= manifest and files
TEST (compat_releases, manifest_lists_every_file_with_matching_hashes)
{
    const auto mf = compatRoot().getChildFile ("MANIFEST.json");
    CHECK_MSG (mf.existsAsFile(), "MANIFEST.json missing");
    const var m = juce::JSON::parse (mf.loadFileAsString());
    CHECK (m.getProperty ("format", "").toString() == "dudu.compat-releases.manifest");
    const var rels = m.getProperty ("releases", {});
    CHECK (rels.isObject() && rels.getDynamicObject()->getProperties().size() == crfix::kNumReleases);
    // nothing but the six release folders and the manifest
    juce::StringArray top;
    for (auto& f : compatRoot().findChildFiles (juce::File::findFilesAndDirectories, false)) top.add (f.getFileName());
    top.sort (false);
    juce::StringArray wantTop { "MANIFEST.json" }; FOR_RELEASES (l) wantTop.add (crfix::kReleases[l].name); wantTop.sort (false);
    CHECK_MSG (top == wantTop, top.joinIntoString (", "));
    FOR_RELEASES (level)
    {
        const var r = rels.getProperty (crfix::kReleases[level].name, {});
        CHECK_MSG (r.getProperty ("commit", "").toString() == crfix::kReleases[level].commit, REL (level) + "commit");
        const var files = r.getProperty ("files", {});
        CHECK_MSG (files.isObject(), REL (level) + "no file list");
        if (! files.isObject()) continue;
        juce::StringArray listed;
        for (auto& p : files.getDynamicObject()->getProperties()) listed.add (p.name.toString());
        listed.sort (false);
        CHECK_MSG (listed == expectedFiles (level), REL (level) + "manifest lists " + listed.joinIntoString (", "));
        CHECK_MSG (filesIn (releaseDir (level)) == listed, REL (level) + "folder holds " + filesIn (releaseDir (level)).joinIntoString (", "));
        for (auto& name : listed)
            CHECK_MSG (committedSha256 (releaseDir (level).getChildFile (name)) == files.getProperty (juce::Identifier (name), "").toString(), REL (level) + name + " hash");
    }
}

TEST (compat_releases, expect_json_names_its_release)
{
    FOR_RELEASES (level)
    {
        const var e = expectDoc (level);
        CHECK_MSG (e.getProperty ("format", "").toString() == "dudu.compat-releases.expect", REL (level) + "format");
        CHECK_MSG (e.getProperty ("release", "").toString() == crfix::kReleases[level].name, REL (level) + "release");
        CHECK_MSG (e.getProperty ("commit", "").toString() == crfix::kReleases[level].commit, REL (level) + "commit");
        CHECK_MSG (e.getProperty ("instanceId", "").toString() == crfix::instanceId (level), REL (level) + "instance id");
        CHECK_MSG (json (e.getProperty ("extraState", {})) == json (crfix::extraState (level)), REL (level) + "extra state");
    }
}

// The fixture is only as strong as its content: every field the release serialises is present in the file and has a
// non-default value somewhere.
TEST (compat_releases, fixtures_cover_every_serialised_field)
{
    // key paths each release writes (from its kitToVar); "x_" keys are the unknown future fields
    juce::StringArray v1 { "format", "schemaVersion", "name", "layout", "masterDb", "maxVoices", "quality", "rrResetNote", "library",
        "pads", "pads[].index", "pads[].name", "pads[].colour", "pads[].playMode", "pads[].layerMode", "pads[].randomMode",
        "pads[].levelDb", "pads[].pan", "pads[].tuneSemis", "pads[].tuneCents", "pads[].velSens", "pads[].env", "pads[].env.attackMs",
        "pads[].env.holdMs", "pads[].env.decayMs", "pads[].env.sustain", "pads[].env.releaseMs", "pads[].chokeGroup", "pads[].polyLimit",
        "pads[].output", "pads[].mute", "pads[].solo", "pads[].notes", "pads[].notes[].note", "pads[].notes[].channel", "pads[].layers",
        "pads[].layers[].sample", "pads[].layers[].sample.path", "pads[].layers[].sample.rel", "pads[].layers[].sample.fileHash",
        "pads[].layers[].sample.pcm", "pads[].layers[].sample.frames", "pads[].layers[].sample.rate", "pads[].layers[].sample.channels",
        "pads[].layers[].start", "pads[].layers[].end", "pads[].layers[].fadeInMs", "pads[].layers[].fadeOutMs", "pads[].layers[].reverse",
        "pads[].layers[].gainDb", "pads[].layers[].tuneSemis", "pads[].layers[].velLo", "pads[].layers[].velHi",
        "x_futureRoot", "x_futureRootNumber", "x_futureRootText", "pads[].x_futurePad", "pads[].x_futurePadFlag", "pads[].layers[].x_futureLayer" };
    juce::StringArray v012 { "pads[].layers[].sample.identity" };
    juce::StringArray v2 { "highQualityRender", "pads[].bus", "pads[].filter", "pads[].filter.type", "pads[].filter.cutoffHz", "pads[].filter.resonance",
        "pads[].pitchEnv", "pads[].pitchEnv.amountSemis", "pads[].pitchEnv.attackMs", "pads[].pitchEnv.decayMs",
        "pads[].fx", "pads[].fx[].type", "pads[].fx[].enabled", "pads[].fx[].params", "pads[].fx[].params.lowGain", "pads[].fx[].params.midFreq",
        "pads[].fx[].params.highGain", "pads[].fx[].params.attack", "pads[].fx[].params.sustain", "pads[].fx[].params.threshDb",
        "pads[].fx[].params.ratio", "pads[].fx[].params.mix", "pads[].fx[].x_futureSlot",
        "pads[].layers[].velFadeLo", "pads[].layers[].velFadeHi", "pads[].layers[].probability",
        "buses", "buses[].index", "buses[].name", "buses[].colour", "buses[].output", "buses[].levelDb", "buses[].pan", "buses[].mute",
        "buses[].solo", "buses[].fx", "buses[].fx[].type", "buses[].fx[].enabled", "buses[].fx[].params", "buses[].fx[].params.driveDb",
        "buses[].fx[].params.outDb", "buses[].x_futureBus",
        "masterFx", "masterFx[].type", "masterFx[].enabled", "masterFx[].params", "masterFx[].params.ceilingDb", "masterFx[].params.releaseMs",
        "masterFx[].params.amount", "masterFx[].x_futureSlotField",
        "macros", "macros[].index", "macros[].name", "macros[].value", "macros[].targets", "macros[].targets[].path", "macros[].targets[].min",
        "macros[].targets[].max" };
    juce::StringArray v022 { "pads[].layers[].sample.origin", "pads[].layers[].sample.origin.archive", "pads[].layers[].sample.origin.entry" };
    FOR_RELEASES (level)
    {
        std::set<String> have;
        keyPaths (juce::JSON::parse (releaseDir (level).getChildFile ("kit.dudukit").loadFileAsString()), {}, have);
        juce::StringArray want (v1);
        if (crfix::hasIdentityPending (level)) want.addArray (v012);
        if (crfix::hasSchema2 (level)) want.addArray (v2);
        if (crfix::hasOrigin (level)) want.addArray (v022);
        juce::StringArray got; for (auto& k : have) got.add (k);
        got.sort (false); want.sort (false);
        juce::StringArray missing, extra;
        for (auto& k : want) if (! got.contains (k)) missing.add (k);
        for (auto& k : got) if (! want.contains (k)) extra.add (k);
        CHECK_MSG (missing.isEmpty() && extra.isEmpty(), REL (level) + "missing [" + missing.joinIntoString (", ") + "] unexpected [" + extra.joinIntoString (", ") + "]");
    }

    // non-default values: every struct field differs from its default somewhere in the expected kit
    FOR_RELEASES (level)
    {
        const Kit k = expectedKit (level); const Kit dk; const Pad dp; const Layer dl; const Bus db; const Macro dm;
        juce::StringArray dflt;
        auto any = [&] (const char* what, const std::function<bool (const Pad&)>& f) { bool hit = false; for (auto& p : k.pads) hit = hit || (p.used && f (p)); if (! hit) dflt.add (what); };
        auto anyL = [&] (const char* what, const std::function<bool (const Layer&)>& f) { any (what, [&] (const Pad& p) { for (auto& l : p.layers) if (f (l)) return true; return false; }); };
        if (k.name == dk.name) dflt.add ("name");
        if (k.layout == dk.layout) dflt.add ("layout");
        if (k.masterDb == dk.masterDb) dflt.add ("masterDb");
        if (k.maxVoices == dk.maxVoices) dflt.add ("maxVoices");
        if (k.quality == dk.quality) dflt.add ("quality");
        if (k.rrResetNote == dk.rrResetNote) dflt.add ("rrResetNote");
        if (k.library.isVoid()) dflt.add ("library");
        if (k.unknown.isVoid()) dflt.add ("unknown");
        any ("pad.name", [&] (const Pad& p) { return p.name != dp.name; });
        any ("pad.colour", [&] (const Pad& p) { return p.colour != dp.colour; });
        any ("pad.playMode", [&] (const Pad& p) { return p.playMode != dp.playMode; });
        any ("pad.layerMode roundRobin", [&] (const Pad& p) { return p.layerMode == LayerMode::RoundRobin; });
        any ("pad.layerMode random", [&] (const Pad& p) { return p.layerMode == LayerMode::Random; });
        any ("pad.randomMode", [&] (const Pad& p) { return p.randomMode != dp.randomMode; });
        any ("pad.levelDb", [&] (const Pad& p) { return p.levelDb != dp.levelDb; });
        any ("pad.pan", [&] (const Pad& p) { return p.pan != dp.pan; });
        any ("pad.tuneSemis", [&] (const Pad& p) { return p.tuneSemis != dp.tuneSemis; });
        any ("pad.tuneCents", [&] (const Pad& p) { return p.tuneCents != dp.tuneCents; });
        any ("pad.velSens", [&] (const Pad& p) { return p.velSens != dp.velSens; });
        any ("pad.env.attackMs", [&] (const Pad& p) { return p.env.attackMs != dp.env.attackMs; });
        any ("pad.env.holdMs", [&] (const Pad& p) { return p.env.holdMs != dp.env.holdMs; });
        any ("pad.env.decayMs", [&] (const Pad& p) { return p.env.decayMs != dp.env.decayMs; });
        any ("pad.env.sustain", [&] (const Pad& p) { return p.env.sustain != dp.env.sustain; });
        any ("pad.env.releaseMs", [&] (const Pad& p) { return p.env.releaseMs != dp.env.releaseMs; });
        any ("pad.chokeGroup", [&] (const Pad& p) { return p.chokeGroup != dp.chokeGroup; });
        any ("pad.polyLimit", [&] (const Pad& p) { return p.polyLimit != dp.polyLimit; });
        any ("pad.output", [&] (const Pad& p) { return p.output != dp.output; });
        any ("pad.mute", [&] (const Pad& p) { return p.mute != dp.mute; });
        any ("pad.solo", [&] (const Pad& p) { return p.solo != dp.solo; });
        any ("pad.notes channel", [&] (const Pad& p) { for (auto& n : p.notes) if (n.channel != 0) return true; return false; });
        any ("pad.extra", [&] (const Pad& p) { return ! p.extra.isVoid(); });
        any ("pad with 2+ layers", [&] (const Pad& p) { return p.layers.size() >= 2; });
        if (! k.pads[(size_t) kMaxPads - 1].used) dflt.add ("highest pad index");
        anyL ("layer.start", [&] (const Layer& l) { return l.start != dl.start; });
        anyL ("layer.end", [&] (const Layer& l) { return l.end != dl.end; });
        anyL ("layer.fadeInMs", [&] (const Layer& l) { return l.fadeInMs != dl.fadeInMs; });
        anyL ("layer.fadeOutMs", [&] (const Layer& l) { return l.fadeOutMs != dl.fadeOutMs; });
        anyL ("layer.reverse", [&] (const Layer& l) { return l.reverse != dl.reverse; });
        anyL ("layer.gainDb", [&] (const Layer& l) { return l.gainDb != dl.gainDb; });
        anyL ("layer.tuneSemis", [&] (const Layer& l) { return l.tuneSemis != dl.tuneSemis; });
        anyL ("layer.velLo", [&] (const Layer& l) { return l.velLo != dl.velLo; });
        anyL ("layer.velHi", [&] (const Layer& l) { return l.velHi != dl.velHi; });
        anyL ("layer.extra", [&] (const Layer& l) { return ! l.extra.isVoid(); });
        anyL ("sample.absPath", [&] (const Layer& l) { return l.sample.absPath.isNotEmpty(); });
        anyL ("sample.relPath", [&] (const Layer& l) { return l.sample.relPath.isNotEmpty(); });
        anyL ("sample.fileHash", [&] (const Layer& l) { return l.sample.fileHash.isNotEmpty(); });
        anyL ("sample.pcmDigest", [&] (const Layer& l) { return l.sample.pcmDigest.isNotEmpty(); });
        anyL ("sample.frames/rate/channels", [&] (const Layer& l) { return l.sample.frames != 0 && l.sample.rate != 0 && l.sample.channels != 0; });
        if (crfix::hasIdentityPending (level)) anyL ("sample.identityPending", [&] (const Layer& l) { return l.sample.identityPending; });
        if (crfix::hasOrigin (level)) anyL ("sample.origin", [&] (const Layer& l) { return l.sample.originArchive.isNotEmpty() && l.sample.originEntry.isNotEmpty(); });
        if (crfix::hasSchema2 (level))
        {
            if (! k.highQualityRender) dflt.add ("highQualityRender");
            if (k.masterFx.empty()) dflt.add ("masterFx");
            any ("pad.layerMode stack", [&] (const Pad& p) { return p.layerMode == LayerMode::Stack; });
            any ("pad.layerMode probability", [&] (const Pad& p) { return p.layerMode == LayerMode::Probability; });
            any ("pad.bus", [&] (const Pad& p) { return p.bus != dp.bus; });
            any ("pad.filter.type", [&] (const Pad& p) { return p.filter.type != dp.filter.type; });
            any ("pad.filter.cutoffHz", [&] (const Pad& p) { return p.filter.cutoffHz != dp.filter.cutoffHz; });
            any ("pad.filter.resonance", [&] (const Pad& p) { return p.filter.resonance != dp.filter.resonance; });
            any ("pad.pitchEnv.amountSemis", [&] (const Pad& p) { return p.pitchEnv.amountSemis != dp.pitchEnv.amountSemis; });
            any ("pad.pitchEnv.attackMs", [&] (const Pad& p) { return p.pitchEnv.attackMs != dp.pitchEnv.attackMs; });
            any ("pad.pitchEnv.decayMs", [&] (const Pad& p) { return p.pitchEnv.decayMs != dp.pitchEnv.decayMs; });
            any ("slot.enabled false + extra", [&] (const Pad& p) { bool off = false, ex = false; for (auto& s : p.fx) { off |= ! s.enabled; ex |= ! s.extra.isVoid(); } return off && ex; });
            anyL ("layer.velFadeLo", [&] (const Layer& l) { return l.velFadeLo != dl.velFadeLo; });
            anyL ("layer.velFadeHi", [&] (const Layer& l) { return l.velFadeHi != dl.velFadeHi; });
            anyL ("layer.probability", [&] (const Layer& l) { return l.probability != dl.probability; });
            bool busAll = false, busHigh = k.buses[(size_t) kMaxBuses - 1].used;
            for (auto& b : k.buses)
                busAll = busAll || (b.used && b.name != db.name && b.colour != db.colour && b.output != db.output && b.levelDb != db.levelDb
                                    && b.pan != db.pan && b.mute != db.mute && ! b.fx.empty() && ! b.extra.isVoid());
            bool busSolo = false; for (auto& b : k.buses) busSolo = busSolo || b.solo != db.solo;
            if (! busAll || ! busHigh || ! busSolo) dflt.add ("bus fields");
            bool macroAll = false; for (auto& m : k.macros) macroAll = macroAll || (m.name != dm.name && m.value != dm.value && ! m.targets.empty());
            if (! macroAll || k.macros[(size_t) kNumMacros - 1].targets.empty()) dflt.add ("macro fields");
        }
        CHECK_MSG (dflt.isEmpty(), REL (level) + "fields left at their defaults: " + dflt.joinIntoString (", "));
    }
}

TEST (compat_releases, samples_keep_their_identity)
{
    FOR_RELEASES (level)
    {
        const var e = expectDoc (level);
        auto* arr = e.getProperty ("samples", {}).getArray();
        CHECK_MSG (arr != nullptr && arr->size() == crfix::kNumSamples, REL (level) + "sample list");
        if (arr == nullptr) continue;
        for (int i = 0; i < arr->size() && i < crfix::kNumSamples; ++i)
        {
            const auto& spec = crfix::kSamples[i];
            const auto f = releaseDir (level).getChildFile ((*arr)[i].getProperty ("file", "").toString());
            const auto d = decodeSample (f, false);
            CHECK_MSG (d.status == SampleStatus::Ok, REL (level) + f.getFileName() + ": " + d.message);
            CHECK_MSG (String (d.fileHash) == (*arr)[i].getProperty ("fileHash", "").toString(), REL (level) + spec.file + " file hash");
            CHECK_MSG (String (d.fp.digest) == (*arr)[i].getProperty ("pcm", "").toString(), REL (level) + spec.file + " DUDU-PCM-2 digest changed");
            CHECK_MSG (d.frames == spec.frames && d.rate == spec.rate && d.fileChannels == spec.channels, REL (level) + spec.file + " format");
            juce::MemoryBlock bytes; f.loadFileAsData (bytes);
            CHECK_MSG (bytes == crfix::makeWav (spec), REL (level) + spec.file + " bytes differ from the synthetic definition");
        }
    }
}

// ================================================================================================= kit file
TEST (compat_releases, kit_file_loads_with_every_value)
{
    FOR_RELEASES (level)
    {
        Kit k; LoadReport r;
        const bool ok = loadKitFile (releaseDir (level).getChildFile ("kit.dudukit"), k, r);
        CHECK_MSG (ok && r.ok && r.fatal.isEmpty(), REL (level) + r.fatal);
        CHECK_MSG (r.padErrors.isEmpty(), REL (level) + r.padErrors.joinIntoString ("; "));
        CHECK_MSG (! r.readOnlyNewerSchema, REL (level) + "opened read-only");
        Diffs d; compareKit (d, k, expectedKit (level));
        CHECK_MSG (d.items.isEmpty(), REL (level) + "\n  " + d.text());
        // the layers resolve through their relative paths (the absolute ones are deliberately missing)
        for (auto& p : k.pads)
            for (auto& l : p.layers)
                CHECK_MSG (releaseDir (level).getChildFile (l.sample.relPath).existsAsFile() && ! juce::File::isAbsolutePath (l.sample.relPath),
                           REL (level) + "relative sample path " + l.sample.relPath);
    }
}

TEST (compat_releases, kit_file_writes_back_losslessly)
{
    FOR_RELEASES (level)
    {
        const auto file = releaseDir (level).getChildFile ("kit.dudukit");
        Kit k; LoadReport r;
        CHECK (loadKitFile (file, k, r));
        const String again = lf (juce::JSON::toString (kitToVar (k, file.getParentDirectory()), false));   // what saveKitFile writes
        const String orig = fileText (file);
        if (crfix::hasSchema2 (level))
            CHECK_MSG (again == orig, REL (level) + "a schema-2 kit must be written back byte for byte");
        else
        {
            const var od = juce::JSON::parse (orig);
            CHECK_MSG (json (sortedCopy (juce::JSON::parse (again))) == json (sortedCopy (migrateV1Document (od))),
                       REL (level) + "v1 kit changed beyond the documented migration");
            CHECK_MSG (json (sortedCopy (juce::JSON::parse (again))) != json (sortedCopy (od)), REL (level) + "the v1 -> v2 migration did not run");
        }
        // and the written copy loads to the same values (a second round trip changes nothing)
        Kit k2; LoadReport r2;
        k2 = kitFromJson (again, r2);
        CHECK_MSG (r2.ok && r2.padErrors.isEmpty(), REL (level) + "second load");
        Diffs d; compareKit (d, k2, expectedKit (level));
        CHECK_MSG (d.items.isEmpty(), REL (level) + "second load\n  " + d.text());
    }
}

// ================================================================================================= host state
TEST (compat_releases, host_state_decodes_with_every_value)
{
    FOR_RELEASES (level)
    {
        juce::MemoryBlock mb; releaseDir (level).getChildFile ("state.bin").loadFileAsData (mb);
        Kit k; String id; var extra; LoadReport r;
        const bool ok = decodeState (mb.getData(), mb.getSize(), k, id, extra, r);
        CHECK_MSG (ok && r.ok && r.fatal.isEmpty(), REL (level) + r.fatal);
        CHECK_MSG (r.padErrors.isEmpty(), REL (level) + r.padErrors.joinIntoString ("; "));
        const var e = expectDoc (level);
        CHECK_MSG (id.isNotEmpty() && id == e.getProperty ("instanceId", "").toString(), REL (level) + "instance id " + id);
        CHECK_MSG (extra.isObject() && json (extra) == json (e.getProperty ("extraState", {})), REL (level) + "extra state " + json (extra));
        Diffs d; compareKit (d, k, expectedKit (level));
        CHECK_MSG (d.items.isEmpty(), REL (level) + "\n  " + d.text());
    }
}

TEST (compat_releases, host_state_writes_back_losslessly)
{
    FOR_RELEASES (level)
    {
        juce::MemoryBlock mb; releaseDir (level).getChildFile ("state.bin").loadFileAsData (mb);
        Kit k; String id; var extra; LoadReport r;
        CHECK (decodeState (mb.getData(), mb.getSize(), k, id, extra, r));
        const auto again = encodeState (k, id, extra);
        const auto orig = readStateParts (mb), back = readStateParts (again);
        CHECK_MSG (orig.ok && back.ok && orig.header == "SAMPLERDUDU-STATE-1", REL (level) + "state layout");
        CHECK_MSG (orig.instance == back.instance, REL (level) + "instance id");
        CHECK_MSG (json (orig.wrapper.getProperty ("plugin", {})) == json (back.wrapper.getProperty ("plugin", {})), REL (level) + "plugin state");
        if (crfix::hasSchema2 (level))
            CHECK_MSG (again == mb, REL (level) + "a schema-2 state must be written back byte for byte");
        else
        {
            CHECK_MSG (json (sortedCopy (back.wrapper.getProperty ("kit", {}))) == json (sortedCopy (migrateV1Document (orig.wrapper.getProperty ("kit", {})))),
                       REL (level) + "v1 state kit changed beyond the documented migration");
            // documented: the routing manifest (for the REAPER script) is regenerated in the current format
            CHECK_MSG (orig.manifest.startsWith ("DUDU-ROUTING-V1") && orig.manifest.endsWith ("DUDU-END") && orig.manifest.contains (id),
                       REL (level) + "old routing manifest");
            CHECK (back.manifest == routingManifest (k, id));
        }
    }
}

// ================================================================================================= presets (v0.2.0+)
TEST (compat_releases, pad_preset_loads_and_writes_back)
{
    FOR_RELEASES (level)
    {
        if (! crfix::hasPresets (level)) continue;
        const auto dir = releaseDir (level); const auto file = dir.getChildFile ("pad.dudupad");
        PadPreset pp; LoadReport r;
        CHECK_MSG (loadPadPreset (file, pp, r) && r.ok && r.padErrors.isEmpty(), REL (level) + r.fatal + r.padErrors.joinIntoString ("; "));
        CHECK_MSG (pp.hasRouting, REL (level) + "routing");
        // documented load behaviour: relative paths become absolute ones next to the preset; notes, mute and solo stay the
        // target pad's
        Pad want = crfix::presetPad (expectedKit (level));
        for (auto& l : want.layers) { l.sample.absPath = dir.getChildFile (l.sample.relPath).getFullPathName(); l.sample.relPath = {}; }
        want.notes.clear(); want.mute = want.solo = false;
        Diffs d; comparePad (d, "pad", pp.pad, want);
        CHECK_MSG (d.items.isEmpty(), REL (level) + "\n  " + d.text());
        // writing it back from the stored references gives the same bytes
        Pad back = pp.pad; const Pad src = crfix::presetPad (expectedKit (level));
        for (size_t i = 0; i < back.layers.size() && i < src.layers.size(); ++i) { back.layers[i].sample.absPath = src.layers[i].sample.absPath; back.layers[i].sample.relPath = src.layers[i].sample.relPath; }
        CHECK_MSG (lf (padPresetToJson (back, dir, true)) == fileText (file), REL (level) + "pad preset not written back byte for byte");
    }
}

TEST (compat_releases, fx_preset_loads_and_writes_back)
{
    FOR_RELEASES (level)
    {
        if (! crfix::hasPresets (level)) continue;
        const auto file = releaseDir (level).getChildFile ("chain.dudufx");
        FxPreset fp; LoadReport r;
        CHECK_MSG (fxPresetFromJson (file.loadFileAsString(), fp, r) && r.ok && r.padErrors.isEmpty(), REL (level) + r.fatal + r.padErrors.joinIntoString ("; "));
        const Pad pad = crfix::presetPad (expectedKit (level));
        CHECK_MSG (fp.hasFilter, REL (level) + "filter");
        Diffs d; compareSlots (d, "fx", fp.fx, pad.fx);
        d.eq ("filter.type", (int) fp.filter.type, (int) pad.filter.type);
        d.eq ("filter.cutoffHz", fp.filter.cutoffHz, pad.filter.cutoffHz); d.eq ("filter.resonance", fp.filter.resonance, pad.filter.resonance);
        CHECK_MSG (d.items.isEmpty(), REL (level) + "\n  " + d.text());
        CHECK_MSG (lf (fxPresetToJson (fp)) == fileText (file), REL (level) + "fx preset not written back byte for byte");
    }
}

TEST (compat_releases, midi_map_loads_and_writes_back)
{
    FOR_RELEASES (level)
    {
        if (! crfix::hasPresets (level)) continue;
        const auto file = releaseDir (level).getChildFile ("map.dudumap");
        MidiMap m; LoadReport r;
        CHECK_MSG (midiMapFromJson (file.loadFileAsString(), m, r) && r.ok && r.padErrors.isEmpty(), REL (level) + r.fatal + r.padErrors.joinIntoString ("; "));
        const Kit k = expectedKit (level);
        CHECK_MSG (m.name == crfix::mapName (level), REL (level) + "name " + m.name);
        Diffs d;
        for (int i = 0; i < kMaxPads; ++i)
        {
            d.eq ("has[" + String (i) + "]", m.has[(size_t) i], k.pads[(size_t) i].used);
            const auto& g = m.notes[(size_t) i]; const auto& w = k.pads[(size_t) i].notes;
            d.eq ("notes[" + String (i) + "].size", g.size(), k.pads[(size_t) i].used ? w.size() : (size_t) 0);
            if (k.pads[(size_t) i].used)
                for (size_t n = 0; n < std::min (g.size(), w.size()); ++n)
                { d.eq ("notes[" + String (i) + "][" + String ((int) n) + "].note", g[n].note, w[n].note); d.eq ("notes[" + String (i) + "][" + String ((int) n) + "].channel", g[n].channel, w[n].channel); }
        }
        CHECK_MSG (d.items.isEmpty(), REL (level) + "\n  " + d.text());
        CHECK_MSG (lf (midiMapToJson (m)) == fileText (file), REL (level) + "MIDI map not written back byte for byte");
    }
}

TEST (compat_releases, portable_kit_opens_with_every_value)
{
    FOR_RELEASES (level)
    {
        if (! crfix::hasPresets (level)) continue;
        const auto archive = releaseDir (level).getChildFile ("kit.dudukitz");
        std::vector<MonolithEntry> es; juce::StringArray probs;
        CHECK_MSG (validateMonolith (archive, es, probs), REL (level) + probs.joinIntoString ("; "));
        juce::StringArray names; for (auto& e : es) names.add (e.name);
        juce::StringArray wantNames { "kit.json" }; for (auto& s : crfix::kSamples) wantNames.add (String ("samples/") + s.file);
        names.sort (false); wantNames.sort (false);
        CHECK_MSG (names == wantNames, REL (level) + names.joinIntoString (", "));

        const auto cache = freshDir ("compat_releases_cache_" + String (level));
        Kit k; LoadReport r;
        const bool ok = openMonolith (archive, cache, k, r);
        CHECK_MSG (ok && r.ok && r.padErrors.isEmpty(), REL (level) + r.fatal + r.padErrors.joinIntoString ("; "));
        // documented: an opened portable kit points at its extracted copies and records where they came from
        Kit want = expectedKit (level);
        for (int pi = 0; pi < kMaxPads; ++pi)
            for (size_t li = 0; li < want.pads[(size_t) pi].layers.size() && li < k.pads[(size_t) pi].layers.size(); ++li)
            {
                auto& ws = want.pads[(size_t) pi].layers[li].sample; const auto& gs = k.pads[(size_t) pi].layers[li].sample;
                const juce::File extracted (gs.absPath);
                CHECK_MSG (extracted.isAChildOf (cache) && fileSha256 (extracted) == ws.fileHash, REL (level) + "extracted copy of " + ws.relPath);
                ws.originArchive = archive.getFullPathName(); ws.originEntry = ws.relPath;
                ws.absPath = gs.absPath; ws.relPath = {};
            }
        Diffs d; compareKit (d, k, want);
        CHECK_MSG (d.items.isEmpty(), REL (level) + "\n  " + d.text());

        // writing the kit back as the archive stores it (paths relative to the archive, no provenance) gives the same bytes
        Kit back = k;
        for (auto& p : back.pads)
            for (auto& l : p.layers) { l.sample.relPath = l.sample.originEntry; l.sample.absPath = {}; l.sample.originArchive = {}; l.sample.originEntry = {}; }
        const auto stored = monolithEntryText (archive, "kit.json");
        CHECK_MSG (stored.isNotEmpty() && juce::JSON::toString (kitToVar (back, juce::File()), false) == stored, REL (level) + "kit.json not written back byte for byte");
        cache.deleteRecursively();
    }
}
