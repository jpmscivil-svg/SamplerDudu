// Kit schema, unknown-field preservation, corruption handling, migrations, host state (spec 13 §5).
#include "TestUtil.h"

using namespace sd;

static Kit richKit()
{
    Kit k = Kit::makeDefault();
    k.name = "Rich"; k.layout = 64; k.masterDb = -3; k.maxVoices = 96; k.quality = Quality::Draft; k.rrResetNote = 24;
    auto& p = k.pads[3];
    p.playMode = PlayMode::Gate; p.layerMode = LayerMode::Random; p.randomMode = RandomMode::ReproducibleNoRepeat;
    p.levelDb = -6.5; p.pan = 0.25; p.tuneSemis = 2; p.tuneCents = -12; p.velSens = 0.5; p.env = { 1, 2, 30, 0.5, 120 };
    p.chokeGroup = 2; p.polyLimit = 3; p.output = 5; p.mute = true;
    p.notes.push_back ({ 60, 10 });
    for (int i = 0; i < 3; ++i)
    {
        Layer l; l.sample.absPath = "D:/s/snare_" + juce::String (i) + ".wav"; l.sample.pcmDigest = juce::String::repeatedString ("ab", 32);
        l.sample.frames = 48000 + i; l.sample.rate = 48000; l.sample.channels = 2;
        l.start = 10 * i; l.end = 40000; l.fadeInMs = 0.5; l.fadeOutMs = 3; l.reverse = i == 1; l.gainDb = -1; l.tuneSemis = 0.5; l.velLo = 1 + 40 * i; l.velHi = 40 + 40 * i;
        p.layers.push_back (l);
    }
    return k;
}

TEST (kit, roundtrip_is_stable)
{
    const auto k = richKit();
    const auto j1 = kitToJson (k, {});
    LoadReport r; const auto k2 = kitFromJson (j1, r);
    CHECK (r.ok); CHECK (r.padErrors.isEmpty());
    const auto j2 = kitToJson (k2, {});
    CHECK_MSG (j1 == j2, j1.substring (0, 200) + " vs " + j2.substring (0, 200));
    CHECK (k2.pads[3].layers.size() == 3 && k2.pads[3].layers[1].reverse && k2.pads[3].output == 5 && k2.pads[3].env.releaseMs == 120);
    CHECK (k2.layout == 64 && k2.quality == Quality::Draft && k2.rrResetNote == 24);
}

TEST (kit, unknown_fields_and_library_namespace_survive)
{
    const auto j = kitToJson (richKit(), {});
    juce::var v; juce::JSON::parse (j, v);
    v.getDynamicObject()->setProperty ("futureRoot", "keep me");
    auto* lib = new juce::DynamicObject(); lib->setProperty ("tags", juce::Array<juce::var> { "rock", "dry" }); lib->setProperty ("rating", 4);
    v.getDynamicObject()->setProperty ("library", juce::var (lib));
    auto* pads = v.getProperty ("pads", {}).getArray();
    for (auto& p : *pads)
        if ((int) p.getProperty ("index", -1) == 3)
        {
            p.getDynamicObject()->setProperty ("futurePad", 42);
            p.getProperty ("layers", {}).getArray()->getReference (0).getDynamicObject()->setProperty ("futureLayer", juce::var (true));
        }
    LoadReport r; const auto k = kitFromVar (v, r);
    CHECK (r.ok);
    const auto out = kitToVar (k, {});
    CHECK (out.getProperty ("futureRoot", {}).toString() == "keep me");
    CHECK ((int) out["library"].getProperty ("rating", 0) == 4 && out["library"]["tags"][0].toString() == "rock");
    juce::var pad3; for (auto& p : *out["pads"].getArray()) if ((int) p["index"] == 3) pad3 = p;
    CHECK ((int) pad3.getProperty ("futurePad", 0) == 42);
    CHECK ((bool) pad3["layers"][0].getProperty ("futureLayer", false));
}

TEST (kit, corruption_is_reported_per_pad)
{
    LoadReport r1; kitFromJson ("{not json", r1);
    CHECK (! r1.ok && r1.fatal.startsWith ("JSON error"));
    LoadReport r2; kitFromJson ("[1,2]", r2);
    CHECK (! r2.ok);
    const char* bad = R"({"format":"dudu.kit","schemaVersion":1,"name":"x","pads":[
        {"index":0,"name":"ok","layers":[{"sample":{"path":"/a.wav"}}],"notes":[{"note":36,"channel":0}]},
        {"index":0,"name":"dup"},
        {"index":999},
        {"index":2,"layers":[{"sample":{}} , {"sample":{"path":"/b.wav"},"start":100,"end":50}],"notes":[{"note":200}]}
    ]})";
    LoadReport r3; const auto k = kitFromJson (bad, r3);
    CHECK (r3.ok);
    CHECK (k.pads[0].used && k.pads[0].name == "ok" && k.pads[0].layers.size() == 1);
    CHECK (k.pads[2].used && k.pads[2].layers.size() == 1 && k.pads[2].layers[0].end == -1);
    CHECK (k.pads[2].notes.empty());
    sdt::note ("errors", r3.padErrors.joinIntoString (" | "));
    CHECK (r3.padErrors.size() == 5);
    LoadReport r4; const auto k4 = kitFromJson (R"({"schemaVersion":1,"pads":{"a":1}})", r4);
    CHECK (r4.ok && r4.padErrors.size() == 1); juce::ignoreUnused (k4);
}

TEST (kit, newer_schema_opens_read_only)
{
    LoadReport r; const auto k = kitFromJson (R"({"format":"dudu.kit","schemaVersion":7,"name":"future","pads":[{"index":1,"name":"p","layers":[{"sample":{"path":"/x.wav"}}]}],"newThing":{"a":1}})", r);
    CHECK (r.ok && r.readOnlyNewerSchema);
    CHECK (k.pads[1].used && k.name == "future");
    CHECK ((int) kitToVar (k, {})["newThing"].getProperty ("a", 0) == 1);
}

TEST (kit, migration_v0_fixture)
{
    const auto in = juce::File (SD_TEST_DATA).getChildFile ("fixtures/kit_v0.json");
    // v0.1.x fixture kit_v0_migrated_v1.json (the v1 writer's output) is kept unchanged as a stored v1 document; schema v2
    // (beta programme) adds kit_v0_migrated_v2.json. Both v0 -> v2 and the stored v1 document -> v2 must give the same kit.
    const auto expectedFile = juce::File (SD_TEST_DATA).getChildFile ("fixtures/kit_v0_migrated_v2.json");
    LoadReport r; const auto k = kitFromJson (in.loadFileAsString(), r);
    CHECK (r.ok);
    const auto out = kitToJson (k, {});
    LoadReport r1; const auto k1 = kitFromJson (juce::File (SD_TEST_DATA).getChildFile ("fixtures/kit_v0_migrated_v1.json").loadFileAsString(), r1);
    CHECK (r1.ok && ! r1.readOnlyNewerSchema);
    CHECK (kitToJson (k1, {}) == out);
    if (! expectedFile.existsAsFile()) { expectedFile.replaceWithText (out); sdt::log ("created fixture " + expectedFile.getFullPathName()); }
    CHECK_MSG (out == expectedFile.loadFileAsString().trim(), out);
    CHECK (k.pads[0].layers.size() == 1 && k.pads[0].notes[0].note == 36 && k.pads[1].name == "Snare" && k.pads[5].layers.empty());
}

TEST (kit, host_state_roundtrip_and_manifest)
{
    auto k = richKit();
    k.pads[0].output = 1; k.pads[1].output = 1; k.pads[2].output = 16;
    auto* ps = new juce::DynamicObject(); ps->setProperty ("editorView", 32);
    const auto mb = encodeState (k, "inst-123", juce::var (ps));
    const auto manifest = routingManifest (k, "inst-123");
    CHECK (manifest.startsWith ("DUDU-ROUTING-V1") && manifest.endsWith ("DUDU-END"));
    // parse it as JSON (the script does too): channels 3 (out 2), 33 (out 17), 11 (pad 3 -> output 5)
    const auto mj = juce::JSON::parse (manifest.fromFirstOccurrenceOf ("DUDU-ROUTING-V1", false, false).upToLastOccurrenceOf ("DUDU-END", false, false));
    CHECK (mj.getProperty ("instance", "").toString() == "inst-123");
    juce::Array<int> chs; if (auto* a = mj.getProperty ("outs", {}).getArray()) for (auto& o : *a) chs.add ((int) o.getProperty ("ch", 0));
    CHECK (chs.contains (3) && chs.contains (33) && chs.contains (11) && chs.size() == 3);
    // awkward names survive (quotes, backslash, non-ASCII) and buses give their name and colour
    auto km = richKit(); km.pads[0].output = 2; km.pads[0].name = "Kick \"In\" \\ D" + juce::String::fromUTF8 ("\xc3\xa9");
    km.buses[1].used = true; km.buses[1].name = "Drums"; km.buses[1].colour = 0xff112233; km.buses[1].output = 4; km.pads[1].bus = 1;
    const auto mm = juce::JSON::parse (routingManifest (km, "x").fromFirstOccurrenceOf ("DUDU-ROUTING-V1", false, false).upToLastOccurrenceOf ("DUDU-END", false, false));
    bool sawKick = false, sawBus = false;
    if (auto* a = mm.getProperty ("outs", {}).getArray())
        for (auto& o : *a)
        {
            if ((int) o.getProperty ("ch", 0) == 5) sawKick = o.getProperty ("name", "").toString() == "Dudu 3 " + km.pads[0].name;
            if ((int) o.getProperty ("ch", 0) == 9) sawBus = o.getProperty ("name", "").toString() == "Dudu 5 Drums" && o.getProperty ("color", "").toString() == "#112233";
        }
    CHECK (sawKick && sawBus);
    // the manifest must be findable as plain bytes in the state blob (the REAPER script reads it without decompressing)
    const char* mp = (const char*) mb.getData(); bool found = false;
    for (size_t i = 0; i + 15 < mb.getSize(); ++i) if (std::memcmp (mp + i, "DUDU-ROUTING-V1", 15) == 0) { found = true; break; }
    CHECK (found);
    Kit k2; juce::String id; juce::var extra; LoadReport r;
    CHECK (decodeState (mb.getData(), mb.getSize(), k2, id, extra, r));
    CHECK (id == "inst-123" && (int) extra.getProperty ("editorView", 0) == 32);
    CHECK (kitToJson (k2, {}) == kitToJson (k, {}));
    sdt::note ("stateBytes", (int) mb.getSize());
    // truncated / damaged state is rejected, never half-applied
    LoadReport r2; Kit k3;
    CHECK (! decodeState (mb.getData(), mb.getSize() - 7, k3, id, extra, r2));
    juce::MemoryBlock damaged (mb); ((char*) damaged.getData())[damaged.getSize() - 20] ^= 0x5a;
    LoadReport r3; Kit k4;
    const bool ok = decodeState (damaged.getData(), damaged.getSize(), k4, id, extra, r3);
    CHECK (! ok);
}

TEST (kit, file_save_is_atomic_with_backup)
{
    auto f = sdt::tempDir().getChildFile ("kits/My Kit.dudukit");
    f.getParentDirectory().createDirectory();
    juce::String err;
    auto k = richKit();
    // a layer inside the kit folder gets a relative path
    k.pads[3].layers[0].sample.absPath = f.getParentDirectory().getChildFile ("samples/a.wav").getFullPathName();
    CHECK (saveKitFile (k, f, err));
    CHECK (f.loadFileAsString().contains ("\"rel\": \"samples/a.wav\""));   // kit files are pretty-printed
    k.name = "Second";
    CHECK (saveKitFile (k, f, err));
    CHECK (f.withFileExtension ("dudukit.bak").existsAsFile());
    Kit k2; LoadReport r; CHECK (loadKitFile (f, k2, r) && k2.name == "Second");
}

TEST (kit, reaper_script_fixtures_are_real_plugin_state)   // WS-D: the companion-script tests run on states this code writes
{
    // Fixtures for tests/reaper/test_routing_sync.lua: base64 of a REAPER-style VST3 chunk (opaque header + the plugin's
    // component state + trailer). Regenerated by this test so they always match the current format; the Lua test runs
    // on them (CI) – the script must never depend on anything but the DUDU-ROUTING-V1 manifest inside.
    const auto dir = juce::File (SD_TEST_DATA).getChildFile ("reaper"); dir.createDirectory();
    auto write = [&] (const juce::String& name, const Kit& k, const juce::String& inst)
    {
        juce::MemoryOutputStream o;
        const char hdr[] = "VST3\x01\x00\x00\x00 REAPER-like header"; o.write (hdr, sizeof (hdr));
        const auto st = encodeState (k, inst, {}); o.writeInt ((int) st.getSize()); o.write (st.getData(), st.getSize());
        o.writeInt (0); o.write ("trailer", 7);
        dir.getChildFile (name).replaceWithText (juce::Base64::toBase64 (o.getData(), o.getDataSize()) + "\n");   // standard base64, as REAPER
    };
    Kit a = Kit::makeDefault();
    a.pads[0].name = "Kick"; a.pads[0].output = 1; a.pads[1].name = "Snare \"Top\""; a.pads[1].output = 2;
    a.buses[0].used = true; a.buses[0].name = "Toms"; a.buses[0].colour = 0xff9bc53d; a.buses[0].output = 3;
    for (int p : { 6, 7, 8 }) a.pads[(size_t) p].bus = 0;
    write ("kitA.chunk", a, "inst-A");
    Kit b = Kit::makeDefault(); b.pads[4].name = "Hat"; b.pads[4].output = 5;
    write ("kitB.chunk", b, "inst-B");
    Kit a2 = a; a2.pads[1].output = 0;   // snare back on main: output 3 no longer used
    write ("kitA_less.chunk", a2, "inst-A");
    write ("kitNone.chunk", Kit::makeDefault(), "inst-N");   // everything on main
    CHECK (dir.getChildFile ("kitA.chunk").getSize() > 100);
    // REAPER's chunk is base64 – the manifest must still be findable after decoding
    juce::MemoryOutputStream dec; CHECK (juce::Base64::convertFromBase64 (dec, dir.getChildFile ("kitA.chunk").loadFileAsString().trim()));
    const juce::MemoryBlock mb = dec.getMemoryBlock();
    CHECK (mb.toString().contains ("DUDU-ROUTING-V1") || [&] { const char* p = (const char*) mb.getData(); for (size_t i = 0; i + 15 < mb.getSize(); ++i) if (std::memcmp (p + i, "DUDU-ROUTING-V1", 15) == 0) return true; return false; }());
}

TEST (kit, v2_fields_round_trip_completely)   // mutation testing found no core test guarding the v2 fields (M03, M10)
{
    Kit k = Kit::makeDefault();
    k.buses[2].used = true; k.buses[2].name = "Toms \"room\""; k.buses[2].colour = 0xff123456; k.buses[2].output = 7; k.buses[2].levelDb = -4.5; k.buses[2].pan = 0.25; k.buses[2].mute = true;
    Slot s; s.type = "comp"; s.enabled = false; s.params.set ("threshDb", -21.0); s.params.set ("futureParam", 3.0);
    k.buses[2].fx = { s }; k.masterFx = { s };
    auto& p = k.pads[5];
    p.bus = 2; p.output = 9; p.filter = { FilterType::HighPass, 333.0, 0.4 }; p.pitchEnv = { -7.0, 3.0, 45.0 }; p.fx = { s, s };
    p.layerMode = LayerMode::Probability;
    Layer l; l.sample.absPath = "/x/a.wav"; l.velFadeLo = 5; l.velFadeHi = 9; l.probability = 0.3; p.layers = { l, l };
    k.macros[4].name = "Room"; k.macros[4].value = 0.62; k.macros[4].targets = { { "bus.2.level", -24.0, 0.0 }, { "pad.5.cutoff", 200.0, 8000.0 } };
    k.highQualityRender = true; k.quality = Quality::Draft;
    LoadReport r;
    const Kit back = kitFromJson (kitToJson (k, {}), r);
    CHECK (r.ok && r.padErrors.isEmpty());
    CHECK (kitToJson (back, {}) == kitToJson (k, {}));   // everything, including unknown slot params
    const auto& bp = back.pads[5];
    CHECK (bp.bus == 2 && bp.output == 9 && bp.filter.type == FilterType::HighPass && bp.filter.cutoffHz == 333.0 && bp.pitchEnv.decayMs == 45.0);
    CHECK (bp.layerMode == LayerMode::Probability && bp.layers[1].velFadeHi == 9 && bp.layers[1].probability == 0.3 && bp.fx.size() == 2 && ! bp.fx[0].enabled);
    CHECK (back.buses[2].used && back.buses[2].name == "Toms \"room\"" && back.buses[2].output == 7 && back.buses[2].mute && back.buses[2].fx.size() == 1);
    CHECK (back.macros[4].value == 0.62 && back.macros[4].targets.size() == 2 && back.highQualityRender && back.quality == Quality::Draft);
    CHECK ((double) back.masterFx[0].params["futureParam"] == 3.0);
}
