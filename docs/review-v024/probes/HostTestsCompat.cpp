// Cross-version compatibility probe for the v0.2.4 release review (not part of the product test suite).
// Built unchanged into a v0.2.3 (3f72b76) and a v0.2.4 (6a9a8ff) host harness.
//   SD_COMPAT_WRITE=<dir>  writes <dir>/kit/compat.dudukit (+ samples/), <dir>/state.bin and <dir>/expected.json
//   SD_COMPAT_READ=<dir>   (a) restores state.bin into a fresh processor (project recall, same paths)
//                          (b) copies <dir>/kit to <dir>-moved/kit and loads the kit file there (relative sample paths)
//                          and compares both against expected.json, field by field.
#include "Processor.h"
#include "TestUtil.h"

using namespace sd;

namespace
{
juce::var summarise (sdp::Processor& p)
{
    const auto k = p.getKit();
    const auto st = p.getLayerStates();
    auto* root = new juce::DynamicObject();
    root->setProperty ("layout", k.layout);
    juce::Array<juce::var> pads;
    for (int i = 0; i < 8; ++i)
    {
        const auto& pd = k.pads[(size_t) i];
        auto* o = new juce::DynamicObject();
        o->setProperty ("pad", i);
        o->setProperty ("used", pd.used);
        o->setProperty ("name", pd.name);
        juce::Array<juce::var> notes;
        for (auto& n : pd.notes) notes.add (juce::String (n.note) + "/" + juce::String (n.channel));
        o->setProperty ("notes", notes);
        o->setProperty ("layerMode", (int) pd.layerMode);
        o->setProperty ("output", pd.output);
        o->setProperty ("bus", pd.bus);
        o->setProperty ("choke", pd.chokeGroup);
        o->setProperty ("colour", juce::String::toHexString ((juce::int64) pd.colour));
        o->setProperty ("mute", pd.mute);
        o->setProperty ("solo", pd.solo);
        o->setProperty ("levelDb", juce::String (pd.levelDb, 2));
        o->setProperty ("tune", juce::String (pd.tuneSemis, 2));
        juce::Array<juce::var> layers;
        for (size_t l = 0; l < pd.layers.size(); ++l)
        {
            const auto& L = pd.layers[l];
            const auto status = (i < (int) st.size() && l < st[(size_t) i].size()) ? statusText (st[(size_t) i][l].status) : juce::String ("?");
            layers.add (juce::File (L.sample.absPath).getFileName() + " vel " + juce::String (L.velLo) + "-" + juce::String (L.velHi) + " " + status);
        }
        o->setProperty ("layers", layers);
        pads.add (juce::var (o));
    }
    root->setProperty ("pads", pads);
    // host parameters that mirror the kit (what REAPER automates / recalls)
    juce::Array<juce::var> params;
    for (int i = 0; i < 4; ++i)
        for (auto id : { "mute", "solo", "level" })
            if (auto* v = p.params().getRawParameterValue (sdp::padParamId (i, id)))
                params.add (juce::String (i) + "." + id + "=" + juce::String (v->load(), 3));
    root->setProperty ("params", params);
    return juce::var (root);
}

juce::File wavc (const juce::File& dir, const juce::String& name, unsigned seed)
{
    auto f = sdt::writeWav (name + "_" + juce::String ((int) seed) + "_compat.wav", { sdt::noiseBurst (4800, seed, 0.5f, 0.05) }, 48000, 24);
    dir.createDirectory();
    auto dst = dir.getChildFile (name + ".wav"); dst.deleteFile(); f.copyFileTo (dst); return dst;
}

std::unique_ptr<sdp::Processor> procc()
{
    auto p = std::make_unique<sdp::Processor>();
    p->setRateAndBufferSizeDetails (48000, 256);
    p->prepareToPlay (48000, 256);
    return p;
}

void compareSummaries (const juce::var& expected, const juce::var& got, const juce::String& what)
{
    const auto e = juce::JSON::toString (expected, true), g = juce::JSON::toString (got, true);
    if (e != g)
    {
        sdt::note (what + " expected", e);
        sdt::note (what + " got", g);
    }
    CHECK_MSG (e == g, what + ": summary differs");
}
} // namespace

TEST (compat, write_or_read)
{
    const auto writeDir = juce::SystemStats::getEnvironmentVariable ("SD_COMPAT_WRITE", {});
    const auto readDir = juce::SystemStats::getEnvironmentVariable ("SD_COMPAT_READ", {});
    const auto ver = juce::SystemStats::getEnvironmentVariable ("SD_COMPAT_VERSION", "?");
    sdt::note ("version", ver);
    if (writeDir.isNotEmpty())
    {
        const juce::File d (writeDir); d.deleteRecursively(); d.createDirectory();
        const auto kitDir = d.getChildFile ("kit"), smp = kitDir.getChildFile ("samples");
        auto p = procc();
        juce::StringArray vel { wavc (smp, "Hat V1", 1).getFullPathName(), wavc (smp, "Hat V2", 2).getFullPathName(), wavc (smp, "Hat V3", 3).getFullPathName() };
        p->assignFiles (vel, 0, true);   // Shift+drop on an empty pad (v0.2.3: stacked 1-127; v0.2.4: split) – recorded either way
        p->assignFiles ({ wavc (smp.getChildFile ("sub"), "kick", 4).getFullPathName() }, 3, false);
        p->assignFiles ({ wavc (smp, "rr a", 5).getFullPathName(), wavc (smp, "rr b", 6).getFullPathName() }, 2, true);
        p->editKit ([] (Kit& k)
        {
            k.layout = 32;
            k.pads[0].notes = { { 60, 10 } };                                   // learned from an e-kit (MIDI Learn result)
            k.pads[0].layers[0].velLo = 1;  k.pads[0].layers[0].velHi = 40;     // explicit velocity split (same in both versions)
            k.pads[0].layers[1].velLo = 41; k.pads[0].layers[1].velHi = 90;
            k.pads[0].layers[2].velLo = 91; k.pads[0].layers[2].velHi = 127;
            k.pads[0].layerMode = LayerMode::Velocity;
            k.pads[1] = Pad(); k.pads[1].used = true; k.pads[1].name = "Pad 2"; k.pads[1].notes = { { 70, 0 } };   // learned, no sample (Learn / v0.2.4 Clear state)
            k.pads[2].layerMode = LayerMode::RoundRobin; k.pads[2].output = 3; k.pads[2].chokeGroup = 2; k.pads[2].colour = 0xff29a3d1; k.pads[2].mute = true;
            k.pads[3].levelDb = -6.0f; k.pads[3].tuneSemis = 2.5f; k.pads[3].notes = { { 38, 0 }, { 40, 0 } };
        });
        CHECK (p->waitForLoads (20000));
        juce::String err;
        CHECK_MSG (p->saveKit (kitDir.getChildFile ("compat.dudukit"), err), err);
        juce::MemoryBlock mb; p->getStateInformation (mb);
        CHECK (d.getChildFile ("state.bin").replaceWithData (mb.getData(), mb.getSize()));
        const auto sum = summarise (*p);
        CHECK (d.getChildFile ("expected.json").replaceWithText (juce::JSON::toString (sum, false)));
        d.getChildFile ("writer.txt").replaceWithText ("written by " + ver + "\n");
        sdt::note ("wrote", d.getFullPathName());
    }
    if (readDir.isNotEmpty())
    {
        const juce::File d (readDir);
        const auto expected = juce::JSON::parse (d.getChildFile ("expected.json"));
        CHECK (expected.isObject());
        sdt::note ("writer", d.getChildFile ("writer.txt").loadFileAsString().trim());
        // (a) project recall: the host restores the saved plugin state
        {
            juce::MemoryBlock mb; CHECK (d.getChildFile ("state.bin").loadFileAsData (mb));
            auto p = procc();
            p->setStateInformation (mb.getData(), (int) mb.getSize());
            CHECK (p->waitForLoads (20000));
            compareSummaries (expected, summarise (*p), "state recall");
        }
        // (b) kit file moved to another folder: relative sample paths must resolve there
        {
            // a real move: the original folder is gone while the moved kit loads (absolute paths fail, relative ones resolve)
            const auto moved = d.getSiblingFile (d.getFileName() + "-moved");
            moved.deleteRecursively(); moved.createDirectory();
            CHECK (d.getChildFile ("kit").copyDirectoryTo (moved.getChildFile ("kit")));
            const auto hidden = d.getChildFile ("kit-hidden-during-move-test");
            hidden.deleteRecursively();
            CHECK (d.getChildFile ("kit").moveFileTo (hidden));
            auto p = procc();
            juce::String err;
            CHECK_MSG (p->loadKit (moved.getChildFile ("kit/compat.dudukit"), err), err);
            CHECK (p->waitForLoads (20000));
            CHECK (hidden.moveFileTo (d.getChildFile ("kit")));   // restore the original for later readers
            compareSummaries (expected, summarise (*p), "kit file moved");
            const auto k = p->getKit();
            for (int i = 0; i < 4; ++i)
                for (auto& l : k.pads[(size_t) i].layers)
                    CHECK_MSG (juce::File (l.sample.absPath).isAChildOf (moved), "pad " + juce::String (i + 1) + " still points to " + l.sample.absPath);
        }
    }
    if (writeDir.isEmpty() && readDir.isEmpty()) sdt::note ("skipped", "SD_COMPAT_WRITE / SD_COMPAT_READ not set");
}
