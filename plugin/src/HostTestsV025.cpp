// v0.2.5 – the two corrections GPT required before v0.2.4 may replace v0.2.3 (review document 61):
//   N24-1        Shift+drop splits velocity only for one complete recognised velocity series; an ordinary Shift+drop keeps
//                full 1–127 ranges, the input order and the pad's layer mode (Round robin / Random / Probability keep working).
//   GPT-V024-01  Drag-copy and Clear keep an existing used pad's MIDI mapping exactly – including a deliberately empty one.
#include "Editor.h"
#include "Processor.h"
#include "TestUtil.h"
#include "sd/DropRules.h"
#include "sd/Presets.h"

using namespace sd;

namespace
{
std::unique_ptr<sdp::Processor> proc25()
{
    auto p = std::make_unique<sdp::Processor>();
    p->setRateAndBufferSizeDetails (48000, 256);
    p->prepareToPlay (48000, 256);
    return p;
}
juce::File dir25 (const juce::String& n) { auto d = sdt::tempDir().getChildFile (n); d.deleteRecursively(); d.createDirectory(); return d; }
juce::File wav25 (const juce::File& dir, const juce::String& name, unsigned seed, float amp = 0.5f)
{
    auto f = sdt::writeWav (name + "_" + juce::String ((int) seed) + "_v025.wav", { sdt::noiseBurst (4800, seed, amp, 0.05) }, 48000, 24);
    auto dst = dir.getChildFile (name + ".wav"); dst.deleteFile(); f.copyFileTo (dst); return dst;
}
struct UserData25
{
    explicit UserData25 (const juce::File& d) { sdp::Processor::userDataDirForTests = d; }
    ~UserData25() { sdp::Processor::userDataDirForTests = juce::File(); }
};
juce::String stem25 (const Layer& l) { return juce::File (l.sample.absPath).getFileNameWithoutExtension(); }
bool fullRanges (const Pad& p) { for (auto& l : p.layers) if (l.velLo != 1 || l.velHi != 127) return false; return ! p.layers.empty(); }

// Plays `hits` notes (each followed by silence) and returns the peak of each hit's first 1024 samples on the main output.
std::vector<float> hitPeaks (sdp::Processor& p, int note, int vel, int hits)
{
    juce::AudioBuffer<float> buf (p.getTotalNumOutputChannels(), 256);
    std::vector<float> peaks;
    for (int h = 0; h < hits; ++h)
    {
        float peak = 0;
        for (int blk = 0; blk < 40; ++blk)
        {
            juce::MidiBuffer midi;
            if (blk == 0) midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) vel), 0);
            buf.clear();
            p.processBlock (buf, midi);
            if (blk < 4) peak = juce::jmax (peak, buf.getMagnitude (0, 0, 256), buf.getMagnitude (1, 0, 256));
        }
        peaks.push_back (peak);
    }
    return peaks;
}
juce::String peaksText (const std::vector<float>& v) { juce::StringArray s; for (auto x : v) s.add (juce::String (x, 3)); return s.joinIntoString (" "); }
// loud sample (amp 0.5) vs quiet sample (amp 0.05): 0.239 vs 0.023 at the default pad level in the v0.2.4 probe
char identity (float peak) { return peak > 0.1f ? 'L' : (peak > 0.002f ? 'Q' : '-'); }
juce::String identities (const std::vector<float>& v) { juce::String s; for (auto x : v) s << identity (x); return s; }

// Writes a genuine .dudumap (through the product's own serialiser) that maps pad `pad` to nothing.
juce::File emptyMappingMap (const juce::File& dir, int pad)
{
    MidiMap m; m.name = "unmapped"; m.has[(size_t) pad] = true; m.notes[(size_t) pad].clear();
    auto f = dir.getChildFile ("unmapped.dudumap");
    f.replaceWithText (midiMapToJson (m));
    return f;
}
} // namespace

// ------------------------------------------------------------------------------------------------------------- N24-1
TEST (host25, n24_1_ordinary_shift_drop_keeps_full_ranges_input_order_and_layer_mode)
{
    auto d = dir25 ("n24a");
    auto p = proc25();
    p->editKit ([] (Kit& k) { k.pads[0].layerMode = LayerMode::RoundRobin; k.pads[0].layers.clear(); });   // empty pad, mode chosen first
    const auto msg = p->assignFiles ({ wav25 (d, "snare top", 1).getFullPathName(), wav25 (d, "snare bottom", 2).getFullPathName(), wav25 (d, "snare room", 3).getFullPathName() }, 0, true);
    const auto k = p->getKit();
    CHECK (k.pads[0].layers.size() == 3 && fullRanges (k.pads[0]));
    CHECK_MSG (stem25 (k.pads[0].layers[0]) == "snare top" && stem25 (k.pads[0].layers[1]) == "snare bottom" && stem25 (k.pads[0].layers[2]) == "snare room", "input order kept");
    CHECK (k.pads[0].layerMode == LayerMode::RoundRobin);
    CHECK_MSG (! msg.contains ("split"), msg);
    // default-mode empty pad: layers stack at full velocity (v0.2.3 behaviour), mode untouched
    p->assignFiles ({ wav25 (d, "b", 4).getFullPathName(), wav25 (d, "a", 5).getFullPathName() }, 5, true);
    const auto k2 = p->getKit();
    CHECK (fullRanges (k2.pads[5]) && stem25 (k2.pads[5].layers[0]) == "b" && k2.pads[5].layerMode == Pad().layerMode);
    CHECK (k2.pads[5].name == "b");   // first file, no series name
}

TEST (host25, n24_1_shift_dropped_pair_in_round_robin_alternates)
{
    auto d = dir25 ("n24b");
    auto p = proc25();
    p->assignFiles ({ wav25 (d, "loud", 11, 0.5f).getFullPathName(), wav25 (d, "quiet", 12, 0.05f).getFullPathName() }, 0, true);
    CHECK (p->waitForLoads (20000));
    p->editKit ([] (Kit& k) { k.pads[0].layerMode = LayerMode::RoundRobin; });
    const auto k = p->getKit();
    CHECK (fullRanges (k.pads[0]));
    const auto peaks = hitPeaks (*p, 36, 100, 6);
    sdt::note ("peaks", peaksText (peaks));
    CHECK_MSG (identities (peaks) == "LQLQLQ", "round robin at velocity 100: " + identities (peaks));
}

TEST (host25, n24_1_random_and_probability_keep_every_layer_eligible)
{
    auto d = dir25 ("n24c");
    auto p = proc25();
    p->assignFiles ({ wav25 (d, "loud", 21, 0.5f).getFullPathName(), wav25 (d, "quiet", 22, 0.05f).getFullPathName() }, 0, true);
    CHECK (p->waitForLoads (20000));
    // eligibility, directly: every velocity selects every layer (the engine filters candidates by range first)
    const auto k = p->getKit();
    juce::StringArray narrow;
    for (int v = 1; v <= 127; ++v)
    {
        int eligible = 0;
        for (auto& l : k.pads[0].layers) eligible += (v >= l.velLo && v <= l.velHi) ? 1 : 0;
        if (eligible != 2) narrow.add (juce::String (v) + ":" + juce::String (eligible));
    }
    CHECK_MSG (narrow.isEmpty(), juce::String (narrow.size()) + " velocities with fewer than 2 eligible layers, e.g. " + narrow.joinIntoString (" ").substring (0, 60));
    // and audibly, with deterministic selection (no transport: the engine's free generator, fixed seed)
    for (auto mode : { LayerMode::Random, LayerMode::Probability })
    {
        p->editKit ([mode] (Kit& kk) { kk.pads[0].layerMode = mode; kk.pads[0].randomMode = RandomMode::Free; });
        const auto ids = identities (hitPeaks (*p, 36, 100, 24));
        sdt::note (mode == LayerMode::Random ? "random" : "probability", ids);
        CHECK_MSG (ids.containsChar ('L') && ids.containsChar ('Q'), "both samples are heard: " + ids);
    }
}

TEST (host25, n24_1_only_one_complete_series_is_split)
{
    auto d = dir25 ("n24d");
    auto other = dir25 ("n24d_other");
    auto p = proc25();
    juce::StringArray series; for (int i = 3; i >= 1; --i) series.add (wav25 (d, "Hat V" + juce::String (i), (unsigned) (30 + i)).getFullPathName());
    // complete series on an empty pad: split, velocity order, Velocity mode, series name
    const auto m1 = p->assignFiles (series, 0, true);
    auto k = p->getKit();
    CHECK (k.pads[0].layers.size() == 3 && k.pads[0].layerMode == LayerMode::Velocity && k.pads[0].name == "Hat");
    CHECK (stem25 (k.pads[0].layers[0]) == "Hat V1" && k.pads[0].layers[0].velLo == 1 && k.pads[0].layers[2].velHi == 127 && k.pads[0].layers[1].velLo == k.pads[0].layers[0].velHi + 1);
    CHECK_MSG (m1.contains ("Hat"), m1);
    // series + an unrelated file: not one complete series -> no split, input order
    auto mixed = series; mixed.add (wav25 (d, "clap", 40).getFullPathName());
    p->assignFiles (mixed, 1, true);
    k = p->getKit();
    CHECK (fullRanges (k.pads[1]) && stem25 (k.pads[1].layers[0]) == "Hat V3" && stem25 (k.pads[1].layers[3]) == "clap");
    // the same key in two folders
    p->assignFiles ({ series[0], wav25 (other, "Hat V1", 41).getFullPathName() }, 2, true);
    CHECK (fullRanges (p->getKit().pads[2]));
    // duplicate numbers
    p->assignFiles ({ series[2], series[2] }, 3, true);
    CHECK (fullRanges (p->getKit().pads[3]));
    // more than 16 members: 16 added, nothing split
    juce::StringArray big; for (int i = 1; i <= 17; ++i) big.add (wav25 (d, "Tom V" + juce::String (i), (unsigned) (50 + i)).getFullPathName());
    const auto m2 = p->assignFiles (big, 4, true);
    CHECK (p->getKit().pads[4].layers.size() == (size_t) kV1Layers && fullRanges (p->getKit().pads[4]) && m2.contains ("not added"));
    // a single file is never "a series"
    p->assignFiles ({ series[0] }, 6, true);
    CHECK (fullRanges (p->getKit().pads[6]) && p->getKit().pads[6].name == "Hat V3");
}

TEST (host25, n24_1_occupied_pad_appends_in_input_order_without_split)
{
    auto d = dir25 ("n24e");
    auto p = proc25();
    p->assignFiles ({ wav25 (d, "kick", 60).getFullPathName() }, 0, false);
    p->editKit ([] (Kit& k) { k.pads[0].layers[0].velLo = 10; k.pads[0].layers[0].velHi = 70; k.pads[0].layerMode = LayerMode::Probability; });
    juce::StringArray series; for (int i = 2; i >= 1; --i) series.add (wav25 (d, "Sub V" + juce::String (i), (unsigned) (61 + i)).getFullPathName());
    const auto msg = p->assignFiles (series, 0, true);
    const auto k = p->getKit();
    CHECK (k.pads[0].layers.size() == 3 && k.pads[0].layerMode == LayerMode::Probability && k.pads[0].name == "kick");
    CHECK (k.pads[0].layers[0].velLo == 10 && k.pads[0].layers[0].velHi == 70);   // authored range untouched
    CHECK (stem25 (k.pads[0].layers[1]) == "Sub V2" && k.pads[0].layers[1].velLo == 1 && k.pads[0].layers[2].velHi == 127);
    CHECK_MSG (msg.contains ("stacked"), msg);
    CHECK (p->undo() && p->getKit().pads[0].layers.size() == 1);   // one Undo step
}

// Fresh-context review of 0729a19 (docs/review-v025/02): edges of the same N24-1 behaviour.
TEST (host25, n24_1_review_full_pad_drop_adds_nothing_and_renames_nothing)
{
    auto d = dir25 ("n24r1");
    auto p = proc25();
    p->editKit ([&] (Kit& k)
    {
        auto& pd = k.pads[2]; pd.used = true; pd.name = "Pad 3"; pd.notes = { { 38, 0 } };
        for (int i = 0; i < kV1Layers; ++i) { Layer l; l.sample.absPath = wav25 (d, "fill " + juce::String (i), (unsigned) (70 + i)).getFullPathName(); pd.layers.push_back (l); }
    });
    const auto msg = p->assignFiles ({ wav25 (d, "x", 90).getFullPathName(), wav25 (d, "y", 91).getFullPathName() }, 2, true);
    CHECK_MSG (p->getKit().pads[2].name == "Pad 3", p->getKit().pads[2].name);     // was renamed to "x" in 0729a19
    CHECK_MSG (msg.contains ("0 layers") && msg.contains ("2 not added"), msg);
    CHECK (p->undo() && p->getKit().pads[2].layers.empty());                         // the drop created no Undo step of its own
}

TEST (host25, n24_1_review_series_into_named_round_robin_pad_reports_mode_change_and_undoes)
{
    auto d = dir25 ("n24r2");
    auto p = proc25();
    p->editKit ([] (Kit& k) { auto& pd = k.pads[5]; pd.used = true; pd.name = "My hats"; pd.notes = { { 41, 0 } }; pd.layerMode = LayerMode::RoundRobin; });
    juce::StringArray series; for (int i = 1; i <= 3; ++i) series.add (wav25 (d, "Hat V" + juce::String (i), (unsigned) (80 + i)).getFullPathName());
    const auto msg = p->assignFiles (series, 5, true);
    auto k = p->getKit();
    CHECK (k.pads[5].name == "My hats" && k.pads[5].layerMode == LayerMode::Velocity && k.pads[5].layers.size() == 3);
    CHECK_MSG (msg.contains ("layer mode set to Velocity"), msg);
    CHECK (p->undo());
    k = p->getKit();
    CHECK (k.pads[5].layers.empty() && k.pads[5].layerMode == LayerMode::RoundRobin && k.pads[5].name == "My hats");
}

TEST (host25, n24_1_review_non_velocity_message_and_add_layer_chooser_reports)
{
    juce::ScopedJuceInitialiser_GUI gui;
    auto d = dir25 ("n24r3");
    auto p = proc25();
    p->editKit ([] (Kit& k) { auto& pd = k.pads[0]; pd.used = true; pd.notes = { { 36, 0 } }; pd.layerMode = LayerMode::RoundRobin; });
    const auto msg = p->assignFiles ({ wav25 (d, "a", 95).getFullPathName(), wav25 (d, "b", 96).getFullPathName() }, 0, true);
    CHECK_MSG (msg.contains ("Round robin") && ! msg.contains ("Split velocity"), msg);   // no advice that the menu would ignore
    // the Add layer chooser result goes through the same rules and now shows the same message
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    CHECK (e != nullptr);
    e->clickPad (7, false, false);
    juce::StringArray series; for (int i = 1; i <= 2; ++i) series.add (wav25 (d, "Ride V" + juce::String (i), (unsigned) (97 + i)).getFullPathName());
    e->addLayerFiles (series);
    CHECK_MSG (e->messageText().contains ("split evenly"), e->messageText());
    juce::StringArray many; for (int i = 0; i < 20; ++i) many.add (wav25 (d, "perc " + juce::String (i), (unsigned) (110 + i)).getFullPathName());
    e->clickPad (8, false, false);
    e->addLayerFiles (many);
    CHECK_MSG (e->messageText().contains ("4 not added"), e->messageText());
    CHECK (p->getKit().pads[8].layers.size() == (size_t) kV1Layers);
}

// ------------------------------------------------------------------------------------------------------- GPT-V024-01
TEST (host25, v024_01_an_empty_mapping_survives_copy_clear_drop_save_and_load)
{
    juce::ScopedJuceInitialiser_GUI gui;
    UserData25 ud (dir25 ("v01ud"));
    auto d = dir25 ("v01");
    auto p = proc25();
    p->assignFiles ({ wav25 (d, "source", 70).getFullPathName() }, 0, false);
    p->assignFiles ({ wav25 (d, "mapped", 71).getFullPathName() }, 4, false);   // pad 5: used, default note 40
    juce::String err;
    CHECK_MSG (p->loadMidiMap (emptyMappingMap (d, 4), err), err);            // a real .dudumap: pad 5 -> no notes
    CHECK (p->waitForLoads (20000));
    CHECK (p->getKit().pads[4].used && p->getKit().pads[4].notes.empty());
    // drag-copy onto the unmapped pad
    CHECK (p->copyPadTo (0, 4, false));
    CHECK_MSG (p->getKit().pads[4].notes.empty(), "copy assigned note " + (p->getKit().pads[4].notes.empty() ? juce::String() : juce::String (p->getKit().pads[4].notes[0].note)));
    CHECK (p->waitForLoads (20000));
    // MIDI: note 40 (pad 5's former default) must not trigger it; pad 1 (note 36) still plays
    const auto silent = hitPeaks (*p, 40, 100, 1);
    CHECK_MSG (silent[0] < 1.0e-6f, "note 40 triggered the unmapped pad: " + peaksText (silent));
    CHECK (hitPeaks (*p, 36, 100, 1)[0] > 0.01f);
    // one Undo restores the pre-copy pad (empty mapping, its own sample)
    CHECK (p->undo() && p->getKit().pads[4].notes.empty() && stem25 (p->getKit().pads[4].layers[0]) == "mapped");
    CHECK (p->redo());
    // Clear through the real menu path
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->runPadMenuAction (sdp::Editor::MClear, { 4 });
    CHECK_MSG (p->getKit().pads[4].used && p->getKit().pads[4].layers.empty() && p->getKit().pads[4].notes.empty(), "after Clear");
    // a later plain drop and a Shift+drop do not map it either
    p->assignFiles ({ wav25 (d, "new", 72).getFullPathName() }, 4, false);
    CHECK_MSG (p->getKit().pads[4].notes.empty(), "after drop");
    p->assignFiles ({ wav25 (d, "layer", 73).getFullPathName() }, 4, true);
    CHECK_MSG (p->getKit().pads[4].notes.empty(), "after Shift+drop");
    CHECK (p->waitForLoads (20000));
    // kit file and host state keep the empty mapping
    auto kf = d.getChildFile ("v01.dudukit");
    CHECK (p->saveKit (kf, err));
    auto q = proc25(); CHECK (q->loadKit (kf, err)); CHECK (q->waitForLoads (20000));
    CHECK_MSG (q->getKit().pads[4].used && q->getKit().pads[4].notes.empty() && q->getKit().pads[4].layers.size() == 2, "kit file");
    juce::MemoryBlock mb; p->getStateInformation (mb);
    auto r = proc25(); r->setStateInformation (mb.getData(), (int) mb.getSize()); CHECK (r->waitForLoads (20000));
    CHECK_MSG (r->getKit().pads[4].used && r->getKit().pads[4].notes.empty(), "host state");
    CHECK (hitPeaks (*r, 40, 100, 1)[0] < 1.0e-6f);
}

TEST (host25, v024_01_controls_learned_unused_merge_and_preset)
{
    juce::ScopedJuceInitialiser_GUI gui;
    UserData25 ud (dir25 ("v01cud"));
    auto d = dir25 ("v01c");
    auto p = proc25();
    p->assignFiles ({ wav25 (d, "a", 80).getFullPathName(), wav25 (d, "b", 81).getFullPathName() }, 0, false);
    // learned notes on several channels are kept by copy and by Clear
    p->editKit ([] (Kit& k) { k.pads[1].notes = { { 50, 10 }, { 51, 2 } }; });
    CHECK (p->copyPadTo (0, 1, false));
    auto n = p->getKit().pads[1].notes;
    CHECK (n.size() == 2 && n[0].note == 50 && n[0].channel == 10 && n[1].note == 51 && n[1].channel == 2);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    dynamic_cast<sdp::Editor*> (ed.get())->runPadMenuAction (sdp::Editor::MClear, { 1 });
    n = p->getKit().pads[1].notes;
    CHECK (n.size() == 2 && n[0].note == 50 && n[1].channel == 2);
    // a genuinely unused target gets the existing default mapping
    p->editKit ([] (Kit& k) { k.pads[40] = Pad(); });
    CHECK (p->copyPadTo (0, 40, false) && p->getKit().pads[40].notes.size() == 1 && p->getKit().pads[40].notes[0].note == 76);
    // Shift-merge into an unmapped used pad keeps the empty mapping
    juce::String err;
    CHECK (p->loadMidiMap (emptyMappingMap (d, 3), err));
    p->assignFiles ({ wav25 (d, "c", 82).getFullPathName() }, 3, true);
    CHECK (p->copyPadTo (0, 3, true) && p->getKit().pads[3].notes.empty());
    // pasting a pad preset keeps the target's (empty) mapping, as before
    CHECK (p->pastePadTextToPads ({ 3 }, p->copyPadText (0), err) && p->getKit().pads[3].notes.empty());
}
