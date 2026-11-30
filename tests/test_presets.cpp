// WS-B presets: T-PRE-* (pad / fx / map presets, clipboard, collect, monolith, backups, recovery, index) and
// T-Z01..Z03 (hostile monolith archives, fuzzing).
#include "TestUtil.h"
#include "sd/Presets.h"
#include <cstring>

using namespace sd;

namespace
{
juce::File fresh (const juce::String& name) { auto d = sdt::tempDir().getChildFile (name); d.deleteRecursively(); d.createDirectory(); return d; }

juce::File wavIn (const juce::File& dir, const juce::String& name, unsigned seed, int frames = 4800)
{
    auto f = sdt::writeWav (name + juce::String ((int) seed) + "_src.wav", { sdt::noiseBurst (frames, seed) }, 48000, 24);
    auto dst = dir.getChildFile (name); f.copyFileTo (dst); return dst;
}

Layer layerFor (const juce::File& f) { Layer l; l.sample.absPath = f.getFullPathName(); l.sample.fileHash = fileSha256 (f); return l; }

Pad richPad (const juce::File& a, const juce::File& b)
{
    Pad p; p.used = true; p.name = "Snare"; p.colour = 0xff112233;
    p.layers = { layerFor (a), layerFor (b) };
    p.layers[0].velHi = 90; p.layers[1].velLo = 91; p.layers[1].gainDb = -3; p.layers[1].probability = 0.5; p.layers[0].velFadeHi = 10;
    p.layerMode = LayerMode::Velocity; p.randomMode = RandomMode::Free; p.playMode = PlayMode::Gate;
    p.levelDb = -4; p.pan = 0.25; p.tuneSemis = -2; p.env.releaseMs = 120;
    p.filter = { FilterType::HighPass, 180.0, 0.3 }; p.pitchEnv = { -3.0, 1.0, 30.0 };
    Slot s; s.type = "comp"; s.params.set ("threshDb", -18.0); p.fx.push_back (s);
    p.output = 5; p.bus = 2; p.chokeGroup = 7; p.notes = { { 38, 0 }, { 40, 10 } }; p.mute = true;
    p.extra = juce::JSON::parse ("{\"futureField\": 42}");
    return p;
}

juce::String padSig (Pad p)   // comparable form of the "instrument" part of a pad
{
    p.notes.clear(); p.mute = p.solo = false; p.output = 0; p.bus = -1; p.chokeGroup = 0;
    for (auto& l : p.layers) l.sample.relPath = {};
    Kit k; k.pads[0] = p; k.pads[0].used = true;
    return kitToJson (k, {});
}

// ---- raw ZIP builder for hostile archives
struct ZEntry
{
    juce::String name; juce::MemoryBlock data;
    int method = 0, flags = 0x0800, madeBy = 20; juce::uint32 ext = 0;
    juce::int64 declaredSize = -1, declaredCSize = -1; juce::int64 forceOffset = -1;
};
void w16 (juce::MemoryOutputStream& o, int v) { o.writeShort ((short) v); }
void w32 (juce::MemoryOutputStream& o, juce::uint32 v) { o.writeInt ((int) v); }
juce::uint32 crc32 (const void* d, size_t n)
{
    juce::uint32 c = 0xffffffffu; auto* p = (const juce::uint8*) d;
    for (size_t i = 0; i < n; ++i) { c ^= p[i]; for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1; }
    return ~c;
}
juce::MemoryBlock deflateRaw (const juce::MemoryBlock& in)
{
    juce::MemoryOutputStream mo;
    { juce::GZIPCompressorOutputStream z (mo, 9, juce::GZIPCompressorOutputStream::windowBitsRaw); z.write (in.getData(), in.getSize()); z.flush(); }
    return mo.getMemoryBlock();
}
juce::File buildZip (const juce::String& fileName, std::vector<ZEntry> es)
{
    juce::MemoryOutputStream o;
    std::vector<juce::uint32> offs;
    std::vector<juce::MemoryBlock> payload;
    for (auto& e : es)
    {
        auto body = e.method == 8 ? deflateRaw (e.data) : e.data;
        const auto crc = crc32 (e.data.getData(), e.data.getSize());
        const juce::uint32 cs = e.declaredCSize >= 0 ? (juce::uint32) e.declaredCSize : (juce::uint32) body.getSize();
        const juce::uint32 us = e.declaredSize >= 0 ? (juce::uint32) e.declaredSize : (juce::uint32) e.data.getSize();
        offs.push_back (e.forceOffset >= 0 ? (juce::uint32) e.forceOffset : (juce::uint32) o.getPosition());
        if (e.forceOffset >= 0) { payload.push_back ({}); continue; }
        const auto nm = e.name.toUTF8(); const int nl = (int) std::strlen (nm);
        w32 (o, 0x04034b50); w16 (o, 20); w16 (o, e.flags); w16 (o, e.method); w16 (o, 0); w16 (o, 0x21);
        w32 (o, crc); w32 (o, cs); w32 (o, us); w16 (o, nl); w16 (o, 0); o.write (nm, (size_t) nl); o.write (body.getData(), body.getSize());
        payload.push_back (body);
    }
    const auto cdStart = (juce::uint32) o.getPosition();
    for (size_t i = 0; i < es.size(); ++i)
    {
        auto& e = es[i];
        const auto body = e.method == 8 ? deflateRaw (e.data) : e.data;
        const auto crc = crc32 (e.data.getData(), e.data.getSize());
        const juce::uint32 cs = e.declaredCSize >= 0 ? (juce::uint32) e.declaredCSize : (juce::uint32) body.getSize();
        const juce::uint32 us = e.declaredSize >= 0 ? (juce::uint32) e.declaredSize : (juce::uint32) e.data.getSize();
        const auto nm = e.name.toUTF8(); const int nl = (int) std::strlen (nm);
        w32 (o, 0x02014b50); w16 (o, e.madeBy); w16 (o, 20); w16 (o, e.flags); w16 (o, e.method); w16 (o, 0); w16 (o, 0x21);
        w32 (o, crc); w32 (o, cs); w32 (o, us); w16 (o, nl); w16 (o, 0); w16 (o, 0); w16 (o, 0); w16 (o, 0); w32 (o, e.ext); w32 (o, offs[i]);
        o.write (nm, (size_t) nl);
    }
    const auto cdEnd = (juce::uint32) o.getPosition();
    w32 (o, 0x06054b50); w16 (o, 0); w16 (o, 0); w16 (o, (int) es.size()); w16 (o, (int) es.size()); w32 (o, cdEnd - cdStart); w32 (o, cdStart); w16 (o, 0);
    auto f = sdt::tempDir().getChildFile ("zips").getChildFile (fileName); f.getParentDirectory().createDirectory();
    f.replaceWithData (o.getData(), o.getDataSize());
    return f;
}
juce::MemoryBlock textBlock (const juce::String& s) { return juce::MemoryBlock (s.toRawUTF8(), s.getNumBytesAsUTF8()); }
ZEntry kitEntry() { Kit k; k.name = "Z"; return { "kit.json", textBlock (kitToJson (k, {})) }; }
ZEntry wavEntry (const juce::String& name) { juce::MemoryBlock m; sdt::writeWav ("zsrc.wav", { sdt::noiseBurst (200, 3) }, 48000, 16).loadFileAsData (m); return { name, m }; }
} // namespace

// ================================================================================================= pad / fx / map
TEST (presets, pad_preset_round_trip_keeps_instrument_and_excludes_routing_by_default)   // T-PRE-01
{
    const auto dir = fresh ("padpre");
    (void) dir.getChildFile ("Samples").createDirectory();
    const auto a = wavIn (dir.getChildFile ("Samples"), "a.wav", 1), b = wavIn (dir.getChildFile ("Samples"), "b.wav", 2);
    const Pad p = richPad (a, b);
    juce::String err;
    CHECK (savePadPreset (p, dir.getChildFile ("Snare.dudupad"), false, err));
    const auto json = dir.getChildFile ("Snare.dudupad").loadFileAsString();
    CHECK (json.contains ("\"Samples/a.wav\"") && ! json.contains ("\"notes\"") && ! json.contains ("routing") && json.contains ("futureField"));
    PadPreset pp; LoadReport rep;
    CHECK (loadPadPreset (dir.getChildFile ("Snare.dudupad"), pp, rep) && rep.padErrors.isEmpty());
    CHECK (! pp.hasRouting && pp.pad.notes.empty() && ! pp.pad.mute);
    CHECK (padSig (pp.pad) == padSig (p));
    // a pad folder moved elsewhere still finds its samples through the relative paths
    const auto moved = sdt::tempDir().getChildFile ("padpre_moved"); moved.deleteRecursively();
    CHECK (dir.moveFileTo (moved));
    PadPreset p2; LoadReport r2;
    CHECK (loadPadPreset (moved.getChildFile ("Snare.dudupad"), p2, r2));
    CHECK (p2.pad.layers.size() == 2 && p2.pad.layers[0].sample.absPath == moved.getChildFile ("Samples/a.wav").getFullPathName());
    // with routing
    CHECK (savePadPreset (p, moved.getChildFile ("SnareR.dudupad"), true, err));
    PadPreset p3; LoadReport r3;
    CHECK (loadPadPreset (moved.getChildFile ("SnareR.dudupad"), p3, r3) && p3.hasRouting && p3.pad.output == 5 && p3.pad.bus == 2 && p3.pad.chokeGroup == 7);
}

TEST (presets, applying_a_pad_preset_keeps_notes_mute_solo_and_routing_unless_asked)   // T-PRE-02
{
    const auto dir = fresh ("padapply");
    const Pad src = richPad (wavIn (dir, "a.wav", 3), wavIn (dir, "b.wav", 4));
    PadPreset pp; LoadReport rep;
    CHECK (padFromClipboardText (padToClipboardText (src), pp, rep) && pp.hasRouting);
    Kit k = Kit::makeDefault();
    k.pads[4].notes = { { 41, 0 } }; k.pads[4].output = 9; k.pads[4].bus = -1; k.pads[4].chokeGroup = 0; k.pads[4].solo = true;
    Kit k1 = k; applyPadPreset (k1, 4, pp, false);
    CHECK (k1.pads[4].name == "Snare" && k1.pads[4].layers.size() == 2 && k1.pads[4].fx.size() == 1);
    CHECK (k1.pads[4].notes.size() == 1 && k1.pads[4].notes[0].note == 41 && k1.pads[4].output == 9 && k1.pads[4].bus == -1 && k1.pads[4].chokeGroup == 0 && k1.pads[4].solo && ! k1.pads[4].mute);
    Kit k2 = k; applyPadPreset (k2, 4, pp, true);
    CHECK (k2.pads[4].output == 5 && k2.pads[4].bus == 2 && k2.pads[4].chokeGroup == 7 && k2.pads[4].notes[0].note == 41);
    for (int i = 0; i < kMaxPads; ++i) if (i != 4) CHECK (kitToJson ([&] { Kit a; a.pads[0] = k2.pads[(size_t) i]; return a; }(), {}) == kitToJson ([&] { Kit a; a.pads[0] = k.pads[(size_t) i]; return a; }(), {}));
    // an unused pad gets a note so the pasted pad can be played
    Kit k3; applyPadPreset (k3, -1, pp, false); applyPadPreset (k3, kMaxPads, pp, false);   // out of range ignored
    for (auto& pd : k3.pads) CHECK (pd.name != "Snare");
    Kit k4; k4.pads[10].used = false; applyPadPreset (k4, 10, pp, false); CHECK (k4.pads[10].used && k4.pads[10].notes.size() == 1);
}

TEST (presets, clipboard_rejects_foreign_or_damaged_text)   // T-PRE-03
{
    PadPreset pp;
    for (auto* t : { "", "hello", "{\"format\":\"dudu.kit\"}", "{\"format\":\"dudu.pad\",\"pad\":42}", "{\"format\":\"dudu.pad\"", "[1,2,3]" })
    { LoadReport r; CHECK_MSG (! padFromClipboardText (t, pp, r), juce::String (t)); }
    // newer schema: still read (unknown fields preserved), marked read-only
    LoadReport r; CHECK (padFromClipboardText ("{\"format\":\"dudu.pad\",\"schemaVersion\":99,\"pad\":{\"name\":\"X\",\"layers\":[],\"zzz\":1}}", pp, r));
    CHECK (r.readOnlyNewerSchema && pp.pad.name == "X");
}

TEST (presets, fx_preset_changes_processing_only)   // T-PRE-04
{
    const auto dir = fresh ("fxpre");
    const Pad src = richPad (wavIn (dir, "a.wav", 5), wavIn (dir, "b.wav", 6));
    FxPreset fp; LoadReport rep;
    CHECK (fxPresetFromJson (fxPresetToJson (fxPresetFromPad (src)), fp, rep));
    CHECK (fp.hasFilter && fp.filter.type == FilterType::HighPass && fp.filter.cutoffHz == 180.0 && fp.fx.size() == 1 && fp.fx[0].type == "comp" && (double) fp.fx[0].params["threshDb"] == -18.0);
    Kit k = Kit::makeDefault(); const auto before = k.pads[2];
    applyFxPreset (k.pads[2], fp);
    auto after = k.pads[2];
    CHECK (after.fx.size() == 1 && after.filter.type == FilterType::HighPass);
    after.fx = before.fx; after.filter = before.filter;
    { Kit a, b; a.pads[0] = after; b.pads[0] = before; CHECK (kitToJson (a, {}) == kitToJson (b, {})); }   // nothing else changed
    applyFxPresetToChain (k.buses[1].fx, fp); CHECK (k.buses[1].fx.size() == 1);
    LoadReport r2; FxPreset bad; CHECK (! fxPresetFromJson ("{\"format\":\"dudu.pad\"}", bad, r2));
}

TEST (presets, builtin_midi_maps_from_verified_tables)   // T-PRE-05
{
    const auto ids = builtinMidiMapIds();
    sdt::note ("builtinMaps", ids.size());
    CHECK (ids.contains ("general-midi") && ids.contains ("superior-drummer3") && ids.contains ("ggd-halpern-ggd"));
    const auto roles = midiMapRoles();
    CHECK (roles[0] == "Kick" && roles[1] == "Snare");
    Kit k = Kit::makeDefault();
    MidiMap gm; juce::StringArray un;
    CHECK (builtinMidiMap ("general-midi", k, MapAssign::ByPadOrder, gm, un) && un.isEmpty());
    const int gmExpect[] = { 36, 38, 37, 40, 42, 46, 44, 50, 48, 47, 43, 41, 49, 57, 51, 53, 52, 55 };
    for (int r = 0; r < roles.size(); ++r) CHECK_MSG (gm.notes[(size_t) r].size() == 1 && gm.notes[(size_t) r][0].note == gmExpect[r], roles[r]);
    CHECK (! gm.has[20]);   // pads beyond the roles are left alone
    MidiMap sd3; un.clear();
    CHECK (builtinMidiMap ("superior-drummer3", k, MapAssign::ByPadOrder, sd3, un));
    CHECK (sd3.notes[0][0].note == 36 && sd3.notes[1][0].note == 38 && sd3.notes[4][0].note == 42 && sd3.notes[12][0].note == 49 && sd3.notes[14][0].note == 51);
    CHECK (un.size() == 1 && un[0].contains ("Splash"));   // SD3's factory map has no splash: reported, not guessed
    CHECK (sd3.notes[17].empty() && sd3.has[17]);
    // by pad name
    Kit n = Kit::makeDefault();
    for (auto& p : n.pads) p.name = "Pad";
    n.pads[7].name = "Snare top"; n.pads[3].name = "BIG KICK"; n.pads[9].name = "Floor Tom 2"; n.pads[11].name = "hihat closed";
    MidiMap byName; un.clear();
    CHECK (builtinMidiMap ("ggd-halpern-ggd", n, MapAssign::ByPadName, byName, un));
    CHECK (byName.has[7] && byName.notes[7][0].note == 37 && byName.notes[3][0].note == 36 && byName.notes[11][0].note == 48);
    CHECK (byName.has[9] && byName.notes[9].empty());   // GGD map has no floor tom 2
    CHECK (! byName.has[0]);
    CHECK (! builtinMidiMap ("nope", k, MapAssign::ByPadOrder, byName, un));
}

TEST (presets, midi_map_presets_never_touch_sounds)   // T-PRE-06
{
    Kit k = Kit::makeDefault();
    k.pads[0].levelDb = -5; k.pads[0].name = "Kick";
    MidiMap m; juce::StringArray un;
    CHECK (builtinMidiMap ("superior-drummer3", k, MapAssign::ByPadOrder, m, un));
    MidiMap rt; LoadReport rep;
    CHECK (midiMapFromJson (midiMapToJson (m), rt, rep) && rep.padErrors.isEmpty() && rt.name == m.name);
    for (int i = 0; i < kMaxPads; ++i) { CHECK (rt.has[(size_t) i] == m.has[(size_t) i]); CHECK (rt.notes[(size_t) i].size() == m.notes[(size_t) i].size()); }
    Kit after = k; applyMidiMap (after, rt);
    for (int i = 0; i < kMaxPads; ++i)
    {
        auto x = after.pads[(size_t) i], y = k.pads[(size_t) i];
        if (rt.has[(size_t) i] && y.used) CHECK (x.notes.size() == rt.notes[(size_t) i].size());
        x.notes = y.notes;
        Kit a, b; a.pads[0] = x; b.pads[0] = y; CHECK (kitToJson (a, {}) == kitToJson (b, {}));
    }
    // a kit's own map round trip; damaged entries are reported, the rest is kept
    LoadReport r2; MidiMap bad;
    CHECK (midiMapFromJson ("{\"format\":\"dudu.map\",\"pads\":[{\"index\":2,\"notes\":[{\"note\":200},{\"note\":40,\"channel\":3}]},{\"index\":999}]}", bad, r2));
    CHECK (r2.padErrors.size() == 2 && bad.has[2] && bad.notes[2].size() == 1 && bad.notes[2][0].channel == 3);
}

// ================================================================================================= collect / monolith
TEST (presets, collect_copies_verified_samples_and_never_touches_originals)   // T-PRE-07, T-S09
{
    const auto src = fresh ("collect_src"), dst = fresh ("collect_dst");
    auto a = wavIn (src, "kick.wav", 7), b = wavIn (src, "snare.wav", 8);
    auto other = src.getChildFile ("sub"); other.createDirectory();
    auto b2 = wavIn (other, "snare.wav", 9);   // same name, different audio
    auto gone = wavIn (src, "gone.wav", 10), changed = wavIn (src, "changed.wav", 11);
    Kit k = Kit::makeDefault(); k.name = "Collect Me";
    k.pads[0].layers = { layerFor (a) }; k.pads[1].layers = { layerFor (b), layerFor (b2) }; k.pads[2].layers = { layerFor (a) };
    k.pads[3].layers = { layerFor (gone) }; k.pads[4].layers = { layerFor (changed) };
    gone.deleteFile();
    sdt::writeWav ("chg.wav", { sdt::noiseBurst (4800, 99) }, 48000, 24).copyFileTo (changed);
    const auto hA = fileSha256 (a), hB = fileSha256 (b); const auto tA = a.getLastModificationTime();
    CollectReport rep; Kit out;
    collectKit (k, dst, rep, &out);
    sdt::note ("copied", rep.copied); sdt::note ("shared", rep.shared);
    CHECK (rep.copied == 3 && rep.shared == 1 && rep.missing.size() == 1 && rep.changed.size() == 1 && rep.errors.isEmpty());
    CHECK (fileSha256 (a) == hA && fileSha256 (b) == hB && a.getLastModificationTime() == tA);   // originals untouched
    CHECK (dst.getChildFile ("Samples/kick.wav").existsAsFile() && dst.getChildFile ("Samples/snare.wav").existsAsFile() && dst.getChildFile ("Samples/snare (2).wav").existsAsFile());
    CHECK (fileSha256 (dst.getChildFile ("Samples/snare (2).wav")) == fileSha256 (b2));
    CHECK (out.pads[2].layers[0].sample.absPath == out.pads[0].layers[0].sample.absPath);
    CHECK (out.pads[3].layers[0].sample.absPath == gone.getFullPathName() && out.pads[4].layers[0].sample.absPath == changed.getFullPathName());   // no substitution
    // the collected kit stores relative paths and opens from a moved folder
    CHECK (rep.kitFile.loadFileAsString().contains ("\"Samples/kick.wav\""));
    // collecting again into the same folder adds no duplicates
    CollectReport again; collectKit (k, dst, again);
    CHECK (again.copied == 0 && dst.getChildFile ("Samples").getNumberOfChildFiles (juce::File::findFiles) == 3);
}

TEST (presets, monolith_write_validate_open_and_cache)   // T-PRE-08, T-S10
{
    const auto src = fresh ("mono_src"), cache = fresh ("mono_cache");
    // same name except case, in different folders (one folder cannot hold both on Windows/macOS): the monolith must
    // still keep them apart
    auto sub = src.getChildFile ("Alt"); sub.createDirectory();
    auto a = wavIn (src, "kick.wav", 12), b = wavIn (sub, "Kick.WAV", 13), c = wavIn (src, "hat.wav", 14);
    Kit k = Kit::makeDefault(); k.name = "Mono";
    k.pads[0].layers = { layerFor (a) }; k.pads[1].layers = { layerFor (b), layerFor (c) }; k.pads[2].layers = { layerFor (c) };
    const auto file = src.getChildFile ("Mono.dudukitz");
    juce::String err; CollectReport rep;
    CHECK (writeMonolith (k, file, err, &rep)); sdt::note ("error", err);
    CHECK (rep.copied == 3 && rep.shared == 1);
    std::vector<MonolithEntry> es; juce::StringArray probs;
    CHECK (validateMonolith (file, es, probs) && es.size() == 4);
    for (auto& e : es) CHECK (e.method == 0);
    Kit got; LoadReport lr;
    CHECK (openMonolith (file, cache, got, lr) && lr.padErrors.isEmpty());
    CHECK (fileSha256 (juce::File (got.pads[0].layers[0].sample.absPath)) == fileSha256 (a));
    CHECK (fileSha256 (juce::File (got.pads[1].layers[0].sample.absPath)) == fileSha256 (b));   // case-different names kept apart
    CHECK (juce::File (got.pads[1].layers[1].sample.absPath).isAChildOf (cache));
    CHECK (got.pads[1].layers[1].sample.absPath == got.pads[2].layers[0].sample.absPath);
    // generated names only
    for (auto& f : cache.findChildFiles (juce::File::findFiles, true, "*.wav")) CHECK (f.getFileNameWithoutExtension().containsOnly ("0123456789"));
    // reopen uses the cache; deleting the source samples changes nothing
    a.deleteFile(); b.deleteFile(); c.deleteFile();
    Kit again; LoadReport l2; CHECK (openMonolith (file, cache, again, l2) && again.pads[0].layers[0].sample.absPath == got.pads[0].layers[0].sample.absPath);
    // a damaged byte in a sample: that layer is reported, the kit still opens; nothing cached for a damaged archive
    juce::MemoryBlock m; file.loadFileAsData (m);
    int kitPos = -1;
    for (size_t i = 0; i + 4 < m.getSize(); ++i) if (std::memcmp (static_cast<const char*> (m.getData()) + i, "RIFF", 4) == 0) { kitPos = (int) i; break; }
    CHECK (kitPos > 0);
    static_cast<char*> (m.getData())[kitPos + 200] ^= 0x5a;
    const auto dmg = src.getChildFile ("Damaged.dudukitz"); dmg.replaceWithData (m.getData(), m.getSize());
    Kit d; LoadReport l3; CHECK (openMonolith (dmg, cache, d, l3));
    sdt::note ("damagedReport", l3.padErrors.joinIntoString (" | "));
    CHECK (l3.padErrors.joinIntoString ("|").contains ("CRC mismatch"));
    // truncated file: rejected outright
    juce::MemoryBlock t (m.getData(), m.getSize() - 40);
    const auto tr = src.getChildFile ("Trunc.dudukitz"); tr.replaceWithData (t.getData(), t.getSize());
    Kit tk; LoadReport l4; CHECK (! openMonolith (tr, cache, tk, l4)); sdt::note ("truncated", l4.fatal);
}

TEST (presets, z02_hostile_monoliths_are_rejected_with_a_reason)   // T-Z02 (X-06 / 13 §5.6)
{
    MonolithLimits small; small.maxEntries = 5; small.maxEntryBytes = 100000; small.maxTotalBytes = 150000;
    struct Case { const char* what; std::vector<ZEntry> es; const char* expect; MonolithLimits lim; };
    auto big = [] (int n) { juce::MemoryBlock m ((size_t) n, true); return m; };
    std::vector<Case> cases;
    cases.push_back ({ "traversal", { kitEntry(), wavEntry ("samples/../../evil.wav") }, "traversal", {} });
    cases.push_back ({ "absolute", { kitEntry(), wavEntry ("/etc/evil.wav") }, "absolute", {} });
    cases.push_back ({ "drive", { kitEntry(), wavEntry ("C:/evil.wav") }, "drive-letter", {} });
    cases.push_back ({ "backslash", { kitEntry(), wavEntry ("samples\\..\\evil.wav") }, "backslash", {} });
    cases.push_back ({ "reserved", { kitEntry(), wavEntry ("samples/CON.wav") }, "reserved", {} });
    cases.push_back ({ "reserved2", { kitEntry(), wavEntry ("samples/com1.wav") }, "reserved", {} });
    cases.push_back ({ "dotend", { kitEntry(), wavEntry ("samples/a.wav.") }, "dot or space", {} });
    cases.push_back ({ "case", { kitEntry(), wavEntry ("samples/A.wav"), wavEntry ("samples/a.WAV") }, "collides", {} });
    { auto e = wavEntry ("samples/x.wav"); e.flags |= 1; cases.push_back ({ "encrypted", { kitEntry(), e }, "encrypted", {} }); }
    { auto e = wavEntry ("samples/x.wav"); e.madeBy = (3 << 8) | 20; e.ext = 0xA1FFu << 16; cases.push_back ({ "symlink", { kitEntry(), e }, "symbolic link", {} }); }
    cases.push_back ({ "exe", { kitEntry(), { "samples/run.exe", textBlock ("MZ") } }, "file type", {} });
    cases.push_back ({ "nokit", { wavEntry ("samples/x.wav") }, "no kit.json", {} });
    cases.push_back ({ "twokits", { kitEntry(), kitEntry() }, "collides", {} });
    { ZEntry e { "samples/bomb.wav", big (2000000) }; e.method = 8; cases.push_back ({ "ratio", { kitEntry(), e }, "ratio", {} }); }
    cases.push_back ({ "entries", { kitEntry(), wavEntry ("samples/1.wav"), wavEntry ("samples/2.wav"), wavEntry ("samples/3.wav"), wavEntry ("samples/4.wav"), wavEntry ("samples/5.wav") }, "more than 5", small });
    cases.push_back ({ "entrySize", { kitEntry(), { "samples/big.wav", big (120000) } }, "larger than 1 GB", small });
    cases.push_back ({ "total", { kitEntry(), { "samples/b1.wav", big (90000) }, { "samples/b2.wav", big (90000) } }, "larger than 4 GB", small });
    { auto e = wavEntry ("samples/x.wav"); e.declaredSize = 10; e.declaredCSize = 10; cases.push_back ({ "lyingStored", { kitEntry(), e }, "", {} }); }
    { auto e = wavEntry ("samples/x.wav"); e.declaredSize = e.declaredCSize = 50000000; cases.push_back ({ "pastEnd", { kitEntry(), e }, "past the archive", {} }); }
    { auto e = wavEntry ("samples/y.wav"); e.forceOffset = 0; cases.push_back ({ "overlap", { kitEntry(), e }, "", {} }); }
    { auto e = wavEntry ("samples/x.wav"); e.method = 12; cases.push_back ({ "bzip2", { kitEntry(), e }, "compression method", {} }); }
    const auto cache = fresh ("hostile_cache");
    int rejected = 0;
    for (auto& c : cases)
    {
        const auto f = buildZip (juce::String (c.what) + ".dudukitz", c.es);
        std::vector<MonolithEntry> es; juce::StringArray probs;
        const bool ok = validateMonolith (f, es, probs, c.lim);
        Kit k; LoadReport r;
        const bool opened = openMonolith (f, cache, k, r, c.lim);
        const bool layerFail = opened && r.padErrors.size() > 0;   // e.g. lying sizes on a stored entry caught at extraction
        CHECK_MSG (! ok || layerFail || ! opened, juce::String (c.what) + " accepted");
        if (! ok) { ++rejected; CHECK_MSG (juce::String (c.expect).isEmpty() || probs.joinIntoString ("|").contains (c.expect), juce::String (c.what) + ": " + probs.joinIntoString ("|")); }
        sdt::log (juce::String (c.what) + ": " + (ok ? "valid structure; extraction: " + r.padErrors.joinIntoString ("|") + r.fatal : probs.joinIntoString (" | ")));
    }
    sdt::note ("rejected", rejected); sdt::note ("cases", (int) cases.size());
    // nothing was ever written outside the generated cache folders
    for (auto& f : cache.findChildFiles (juce::File::findFiles, true, "*")) CHECK (f.getFileName() == "complete" || f.getFileNameWithoutExtension().containsOnly ("0123456789"));
    CHECK (! sdt::tempDir().getChildFile ("evil.wav").exists() && ! cache.getParentDirectory().getChildFile ("evil.wav").exists());
    // a well-formed deflated (not stored) archive from another tool is accepted
    { ZEntry k = kitEntry(); k.method = 8; auto w = wavEntry ("samples/x.wav"); w.method = 8;
      const auto f = buildZip ("deflated.dudukitz", { k, w }); std::vector<MonolithEntry> es; juce::StringArray probs; CHECK (validateMonolith (f, es, probs));
      Kit kk; LoadReport rr; CHECK (openMonolith (f, cache, kk, rr) && rr.padErrors.isEmpty()); }
}

TEST (presets, z01_fuzzed_monoliths_never_crash_or_escape)   // T-Z01 (time-boxed in CI; long run: SD_FUZZ_SECONDS)
{
    const auto src = fresh ("fuzz_src"), cache = fresh ("fuzz_cache");
    Kit k = Kit::makeDefault(); k.pads[0].layers = { layerFor (wavIn (src, "a.wav", 20, 600)) }; k.pads[1].layers = { layerFor (wavIn (src, "b.wav", 21, 600)) };
    const auto good = src.getChildFile ("good.dudukitz"); juce::String err; CHECK (writeMonolith (k, good, err));
    juce::MemoryBlock base; good.loadFileAsData (base);
    const double seconds = juce::SystemStats::getEnvironmentVariable ("SD_FUZZ_SECONDS", "4").getDoubleValue();
    juce::Random rnd (1234);
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    int runs = 0, valid = 0, opened = 0;
    const auto f = src.getChildFile ("fuzz.dudukitz");
    while (juce::Time::getMillisecondCounterHiRes() - t0 < seconds * 1000.0)
    {
        juce::MemoryBlock m (base);
        auto* p = static_cast<juce::uint8*> (m.getData());
        const int edits = 1 + rnd.nextInt (8);
        for (int e = 0; e < edits; ++e)
        {
            const int kind = rnd.nextInt (4);
            const int at = rnd.nextInt ((int) m.getSize());
            if (kind == 0) p[at] ^= (juce::uint8) (1 << rnd.nextInt (8));
            else if (kind == 1) p[at] = (juce::uint8) rnd.nextInt (256);
            else if (kind == 2) { const int at2 = juce::jmax (0, (int) m.getSize() - 22 - rnd.nextInt (200)); p[at2] = (juce::uint8) rnd.nextInt (256); }   // aim at the directory
            else m.setSize ((size_t) juce::jmax (1, (int) m.getSize() - rnd.nextInt (64)));
            p = static_cast<juce::uint8*> (m.getData());
        }
        f.replaceWithData (m.getData(), m.getSize());
        std::vector<MonolithEntry> es; juce::StringArray probs;
        if (validateMonolith (f, es, probs)) ++valid;
        Kit got; LoadReport r;
        if (openMonolith (f, cache, got, r))
        {
            ++opened;
            for (auto& pd : got.pads) for (auto& l : pd.layers) if (l.sample.absPath.isNotEmpty()) CHECK (juce::File (l.sample.absPath).isAChildOf (cache));
        }
        ++runs;
    }
    sdt::note ("fuzzRuns", runs); sdt::note ("structurallyValid", valid); sdt::note ("opened", opened);
    CHECK (runs > 50);
    for (auto& x : cache.findChildFiles (juce::File::findFiles, true, "*")) CHECK (x.getFileName() == "complete" || x.getFileNameWithoutExtension().containsOnly ("0123456789"));
}

// ================================================================================================= backups / recovery
TEST (presets, rolling_backups_keep_ten_and_orphan_temps_are_cleaned)   // T-PRE-09, T-S11
{
    const auto dir = fresh ("backups");
    const auto f = dir.getChildFile ("Kit.dudukit");
    Kit k = Kit::makeDefault();
    juce::String err;
    for (int i = 0; i < 13; ++i) { k.name = "v" + juce::String (i); CHECK (saveKitWithBackups (k, f, err)); juce::Thread::sleep (2); }
    const auto bs = listBackups (f);
    sdt::note ("backups", bs.size());
    CHECK (bs.size() == 10);
    { Kit b; LoadReport r; CHECK (loadKitFile (bs[0], b, r) && b.name == "v11"); }            // newest backup = previous save
    { Kit b; LoadReport r; CHECK (loadKitFile (bs[9], b, r) && b.name == "v2"); }
    { Kit b; LoadReport r; CHECK (loadKitFile (f.withFileExtension ("dudukit.bak"), b, r) && b.name == "v11"); }
    // orphans from an interrupted save: old ones go, a fresh one (a save in progress elsewhere) and unrelated files stay
    auto old = dir.getChildFile ("Kit_temp1a2b3c.dudukit"); old.replaceWithText ("x"); old.setLastModificationTime (juce::Time::getCurrentTime() - juce::RelativeTime::hours (1));
    auto young = dir.getChildFile ("Kit_temp99ff.dudukit"); young.replaceWithText ("x");
    auto unrelated = dir.getChildFile ("Kit_temp notes.dudukit"); unrelated.replaceWithText ("x"); unrelated.setLastModificationTime (juce::Time::getCurrentTime() - juce::RelativeTime::hours (1));
    auto otherKit = dir.getChildFile ("Other_temp1a2b.dudukit"); otherKit.replaceWithText ("x"); otherKit.setLastModificationTime (juce::Time::getCurrentTime() - juce::RelativeTime::hours (1));
    CHECK (removeOrphanTempFiles (f) == 1);
    CHECK (! old.exists() && young.exists() && unrelated.exists() && otherKit.exists());
}

TEST (presets, backups_keep_save_order_within_the_same_millisecond)   // BETA-B-03 (found as a CI flake)
{
    const auto dir = fresh ("backup_order");
    const auto f = dir.getChildFile ("Kit.dudukit");
    Kit k = Kit::makeDefault(); juce::String err;
    const auto t = juce::Time::getCurrentTime();
    backupClockForTests = [t] { return t; };   // every save in the same millisecond
    for (int i = 0; i < 20; ++i) { k.name = "v" + juce::String (i); CHECK (saveKitWithBackups (k, f, err)); }
    backupClockForTests = nullptr;
    const auto bs = listBackups (f);
    CHECK (bs.size() == 10);
    for (int i = 0; i < bs.size(); ++i) { Kit b; LoadReport r; CHECK (loadKitFile (bs[i], b, r)); CHECK_MSG (b.name == "v" + juce::String (18 - i), bs[i].getFileName() + " holds " + b.name); }
}

TEST (presets, damaged_kit_recovers_from_backups_without_touching_it)   // T-PRE-10, T-S12
{
    const auto dir = fresh ("recover");
    const auto f = dir.getChildFile ("Kit.dudukit");
    Kit k = Kit::makeDefault(); juce::String err;
    k.name = "first"; CHECK (saveKitWithBackups (k, f, err));
    k.name = "second"; CHECK (saveKitWithBackups (k, f, err));
    k.name = "third"; CHECK (saveKitWithBackups (k, f, err));
    f.replaceWithText ("{\"format\":\"dudu.kit\", \"pads\": [ {\"index\": 0, ");   // torn write / disk damage
    const auto damaged = f.loadFileAsString();
    Kit got; LoadReport r; juce::File from;
    CHECK (loadKitWithRecovery (f, got, r, from));
    CHECK (got.name == "second" && from.getFileName() == "Kit.dudukit.bak" && r.padErrors[0].contains ("backup"));
    CHECK (f.loadFileAsString() == damaged);
    f.withFileExtension ("dudukit.bak").replaceWithText ("garbage");
    Kit g2; LoadReport r2; juce::File from2;
    CHECK (loadKitWithRecovery (f, g2, r2, from2) && g2.name == "second" && from2.getParentDirectory().getFileName() == "Kit");
    // partially damaged (valid JSON, some bad pads) is NOT "recovered": it loads with a report (13 §5.4)
    f.replaceWithText ("{\"format\":\"dudu.kit\",\"schemaVersion\":2,\"name\":\"partial\",\"pads\":[{\"index\":0,\"layers\":[{\"sample\":{}}]},{\"index\":-4}]}");
    Kit g3; LoadReport r3; juce::File from3;
    CHECK (loadKitWithRecovery (f, g3, r3, from3) && g3.name == "partial" && from3 == juce::File() && r3.padErrors.size() == 2);
}

// ================================================================================================= index
TEST (presets, preset_index_favourites_recent_tags_search)   // T-PRE-11, T-S13, T-S14
{
    const auto root = fresh ("presets"), idx = fresh ("index").getChildFile ("preset-index.json");
    auto mk = [&] (const juce::String& rel) { auto f = root.getChildFile (rel); f.getParentDirectory().createDirectory(); f.replaceWithText ("{}"); return f; };
    const auto metal = mk ("Kits/Metal Kit.dudukit"), jazz = mk ("Kits/Jazz Brushes.dudukit"), snare = mk ("Pads/Tight Snare.dudupad"), comp = mk ("FX/Snare Crush.dudufx");
    const auto sd3 = mk ("Maps/SD3 custom.dudumap"); mk ("Kits/readme.txt"); mk ("Kits/.dudu-backups/Metal Kit/Metal Kit 1.dudukit");
    {
        PresetIndex pi (idx);
        CHECK (pi.load());
        pi.setFavourite (snare, true); pi.setTags (metal, { "Metal", " heavy ", "metal" }); pi.setTags (comp, { "snare", "heavy" });
        pi.noteUsed (jazz); pi.noteUsed (metal); pi.noteUsed (jazz);
        CHECK (pi.save());
    }
    PresetIndex pi (idx); CHECK (pi.load());
    CHECK (pi.isFavourite (snare) && ! pi.isFavourite (metal) && pi.tags (metal) == juce::StringArray ({ "metal", "heavy" }));
    CHECK (pi.recent().size() == 2 && pi.recent()[0] == jazz);
    auto names = [] (const std::vector<PresetIndex::Hit>& h) { juce::StringArray s; for (auto& x : h) s.add (x.file.getFileName()); return s; };
    CHECK (pi.search ({ root }, "").size() == 5);   // backups and non-presets excluded
    CHECK (names (pi.search ({ root }, "snare")) == juce::StringArray ({ "Tight Snare.dudupad", "Snare Crush.dudufx" }));   // favourites first
    CHECK (names (pi.search ({ root }, "#heavy")) == juce::StringArray ({ "Metal Kit.dudukit", "Snare Crush.dudufx" }));
    CHECK (names (pi.search ({ root }, "heavy kit")) == juce::StringArray ({ "Metal Kit.dudukit" }));
    CHECK (names (pi.search ({ root }, "fav:")) == juce::StringArray ({ "Tight Snare.dudupad" }));
    CHECK (pi.search ({ root }, "sd3").size() == 1 && pi.search ({ root }, "sd3")[0].kind == "dudumap");
    // recent is capped
    for (int i = 0; i < 40; ++i) pi.noteUsed (root.getChildFile ("r" + juce::String (i) + ".dudukit"));
    CHECK (pi.recent().size() == PresetIndex::kMaxRecent && pi.recent()[0].getFileName() == "r39.dudukit");
    CHECK (pi.forgetMissing() >= 30 && pi.isFavourite (snare));
    // corrupt index: kept aside, index starts empty, nothing crashes
    idx.replaceWithText ("{not json");
    PresetIndex bad (idx); CHECK (! bad.load()); CHECK (idx.withFileExtension ("json.corrupt").existsAsFile() && ! bad.isFavourite (snare));
}
