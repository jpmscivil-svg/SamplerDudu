// v0.2.4 (owner trial T-02…T-08): host-level tests on the real sdp::Processor and Editor (headless).
#include "Editor.h"
#include "Processor.h"
#include "TestUtil.h"
#include "sd/DropRules.h"

using namespace sd;

namespace
{
std::unique_ptr<sdp::Processor> proc24()
{
    auto p = std::make_unique<sdp::Processor>();
    p->setRateAndBufferSizeDetails (48000, 256);
    p->prepareToPlay (48000, 256);
    return p;
}
juce::File dir24 (const juce::String& n) { auto d = sdt::tempDir().getChildFile (n); d.deleteRecursively(); d.createDirectory(); return d; }
juce::File wav24 (const juce::File& dir, const juce::String& name, unsigned seed)
{
    auto f = sdt::writeWav (name + "_" + juce::String ((int) seed) + "_v024.wav", { sdt::noiseBurst (4800, seed, 0.5f, 0.05) }, 48000, 24);
    auto dst = dir.getChildFile (name + ".wav"); dst.deleteFile(); f.copyFileTo (dst); return dst;
}
struct UserData24
{
    explicit UserData24 (const juce::File& d) { sdp::Processor::userDataDirForTests = d; }
    ~UserData24() { sdp::Processor::userDataDirForTests = juce::File(); }
};
juce::StringArray hhSeries (const juce::File& d, int n, const juce::String& key = "ClosedHH Garage 1")
{
    juce::StringArray s;
    for (int i = n; i >= 1; --i) s.add (wav24 (d, key + " V" + juce::String (i), (unsigned) (100 + i)).getFullPathName());   // dropped in reverse order
    return s;
}
bool splitOk (const Pad& p)
{
    if (p.layers.empty() || p.layers.front().velLo != 1 || p.layers.back().velHi != 127) return false;
    for (size_t i = 1; i < p.layers.size(); ++i) if (p.layers[i].velLo != p.layers[i - 1].velHi + 1) return false;
    return p.layerMode == LayerMode::Velocity;
}
} // namespace

TEST (host24, t03_plain_drop_groups_a_velocity_series_onto_one_pad)
{
    auto d = dir24 ("t03a");
    auto p = proc24();
    auto files = hhSeries (d, 15);
    files.add (wav24 (d, "airplane", 1).getFullPathName());
    files.add (wav24 (d, "bell01", 2).getFullPathName());
    const auto summary = p->assignFiles (files, 4, false);
    sdt::note ("summary", summary);
    const auto k = p->getKit();
    CHECK (k.pads[4].name == "ClosedHH Garage 1" && k.pads[4].layers.size() == 15 && splitOk (k.pads[4]));
    CHECK (k.pads[5].name == "airplane" && k.pads[6].name == "bell01");
    for (int i = 0; i < 15; ++i) CHECK (juce::File (k.pads[4].layers[(size_t) i].sample.absPath).getFileNameWithoutExtension() == "ClosedHH Garage 1 V" + juce::String (i + 1));
    CHECK (! k.pads[7].used || k.pads[7].layers.empty());   // 17 files -> 3 pads, nothing beyond
    CHECK (summary.contains ("3 pads") && summary.contains ("1 velocity set"));
    CHECK (p->waitForLoads (20000));
}

TEST (host24, t03_shift_drop_on_an_empty_pad_splits_velocity_in_order)
{
    auto d = dir24 ("t03b");
    auto p = proc24();
    p->assignFiles (hhSeries (d, 5, "Ride"), 9, true);
    const auto k = p->getKit();
    CHECK (k.pads[9].layers.size() == 5 && splitOk (k.pads[9]) && k.pads[9].name == "Ride");
    CHECK (juce::File (k.pads[9].layers[0].sample.absPath).getFileNameWithoutExtension() == "Ride V1");
    CHECK (juce::File (k.pads[9].layers[4].sample.absPath).getFileNameWithoutExtension() == "Ride V5");
}

TEST (host24, t05_shift_drop_on_a_filled_pad_stacks_and_says_so)
{
    auto d = dir24 ("t05");
    auto p = proc24();
    p->assignFiles ({ wav24 (d, "kick", 3).getFullPathName() }, 0, false);
    const auto msg = p->assignFiles ({ wav24 (d, "sub", 4).getFullPathName() }, 0, true);
    const auto k = p->getKit();
    CHECK (k.pads[0].layers.size() == 2 && k.pads[0].name == "kick");
    CHECK (k.pads[0].layers[1].velLo == 1 && k.pads[0].layers[1].velHi == 127);   // existing layering is not rearranged
    CHECK (msg.contains ("stacked"));
    // the plain drop still replaces (unchanged behaviour)
    p->assignFiles ({ wav24 (d, "snare", 5).getFullPathName() }, 0, false);
    CHECK (p->getKit().pads[0].layers.size() == 1 && p->getKit().pads[0].name == "snare");
}

TEST (host24, t03_shift_drop_never_exceeds_16_layers)
{
    auto d = dir24 ("t03c");
    auto p = proc24();
    juce::StringArray many; for (int i = 0; i < 20; ++i) many.add (wav24 (d, "perc " + juce::String (i), (unsigned) (200 + i)).getFullPathName());
    const auto msg = p->assignFiles (many, 2, true);
    CHECK (p->getKit().pads[2].layers.size() == (size_t) kV1Layers && msg.contains ("4 not added"));
}

TEST (host24, t07_drag_copy_keeps_the_targets_note_and_mute)
{
    auto d = dir24 ("t07");
    auto p = proc24();
    p->assignFiles (hhSeries (d, 3, "Hat"), 0, false);   // pad 0: 3 velocity layers
    p->editKit ([] (Kit& k) { k.pads[0].chokeGroup = 2; k.pads[0].output = 3; k.pads[0].env.decayMs = 77; k.pads[0].colour = 0xffe4572e; });
    p->editKit ([] (Kit& k) { k.pads[5].used = true; k.pads[5].notes = { { 50, 10 } }; k.pads[5].mute = true; });
    CHECK (p->copyPadTo (0, 5, false));
    const auto k = p->getKit();
    CHECK (k.pads[5].layers.size() == 3 && k.pads[5].chokeGroup == 2 && k.pads[5].output == 3 && k.pads[5].env.decayMs == 77 && k.pads[5].colour == 0xffe4572e);
    CHECK (k.pads[5].notes.size() == 1 && k.pads[5].notes[0].note == 50 && k.pads[5].notes[0].channel == 10);
    CHECK (k.pads[5].mute);
    CHECK (k.pads[0].layers.size() == 3 && k.pads[0].notes[0].note == 36);   // source untouched
    // an unused target gets its default note
    CHECK (p->copyPadTo (0, 20, false) && p->getKit().pads[20].notes[0].note == 56);
    // nothing to copy / same pad / out of range
    CHECK (! p->copyPadTo (30, 1, false) && ! p->copyPadTo (0, 0, false) && ! p->copyPadTo (-1, 2, false) && ! p->copyPadTo (0, kMaxPads, false));
    // undo restores the target
    CHECK (p->undo() && p->undo() && p->getKit().pads[5].layers.empty());
}

TEST (host24, t04_drag_merge_appends_layers_up_to_16)
{
    auto d = dir24 ("t04");
    auto p = proc24();
    p->assignFiles (hhSeries (d, 10, "A"), 0, false);
    p->assignFiles (hhSeries (d, 10, "B"), 1, false);
    CHECK (p->copyPadTo (0, 1, true));
    auto k = p->getKit();
    CHECK (k.pads[1].layers.size() == (size_t) kV1Layers && k.pads[1].name == "B");
    CHECK (juce::File (k.pads[1].layers[10].sample.absPath).getFileNameWithoutExtension() == "A V1");
    // merging into an empty pad creates it with the source's name and its own default note
    CHECK (p->copyPadTo (0, 12, true));
    k = p->getKit();
    CHECK (k.pads[12].used && k.pads[12].layers.size() == 10 && k.pads[12].name == "A" && k.pads[12].notes[0].note == 48);
}

TEST (host24, t08_ui_multi_select_and_menu_actions)
{
    juce::ScopedJuceInitialiser_GUI gui;
    auto d = dir24 ("t08");
    UserData24 ud (dir24 ("t08ud"));
    auto p = proc24();
    juce::StringArray f; for (int i = 0; i < 6; ++i) f.add (wav24 (d, "s" + juce::String (i), (unsigned) (300 + i)).getFullPathName());
    p->assignFiles (f, 0, false);
    CHECK (p->waitForLoads (20000));
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    CHECK (e != nullptr);
    e->clickPad (1, false, false);
    e->clickPad (4, false, true);   // Shift: range 1..4
    auto sel = e->selectedPads();
    CHECK (sel.size() == 4 && sel.front() == 1 && sel.back() == 4 && e->selectedPad == 4);
    e->clickPad (2, true, false);   // Ctrl: remove 2
    sel = e->selectedPads();
    CHECK (sel.size() == 3 && ! e->isPadInSelection (2));
    e->clickPad (5, true, false);   // Ctrl: add 5
    CHECK (e->selectedPads().size() == 4 && e->selectedPad == 5);
    // right click inside the selection acts on all of it; outside it, on that pad only
    const auto targets = e->menuTargets (3);
    CHECK (targets.size() == 4);
    e->runPadMenuAction (sdp::Editor::MMute, targets);
    for (int q : targets) CHECK (e->padMuted (q));
    CHECK (! e->padMuted (0) && ! e->padMuted (2));
    e->runPadMenuAction (sdp::Editor::MMute, targets);   // all muted -> unmute all
    for (int q : targets) CHECK (! e->padMuted (q));
    e->runPadMenuAction (sdp::Editor::MColour0 + 4, targets);
    e->runPadMenuAction (sdp::Editor::MChoke0 + 3, targets);
    e->runPadMenuAction (sdp::Editor::MOutput0 + 2, targets);
    auto k = p->getKit();
    for (int q : targets) CHECK (k.pads[(size_t) q].chokeGroup == 3 && k.pads[(size_t) q].output == 2 && k.pads[(size_t) q].bus == -1 && k.pads[(size_t) q].colour == 0xff29a3d1);
    CHECK (k.pads[2].chokeGroup == 0 && k.pads[0].output == 0);
    // one undo step per action
    CHECK (p->undo() && p->getKit().pads[1].output == 0 && p->getKit().pads[1].chokeGroup == 3);
    const auto single = e->menuTargets (0);
    CHECK (single.size() == 1 && single[0] == 0 && e->selectedPads().size() == 1);
    // clear keeps notes; solo toggles
    e->runPadMenuAction (sdp::Editor::MSolo, { 0 });
    CHECK (e->padSoloed (0));
    e->runPadMenuAction (sdp::Editor::MClear, { 0, 1 });
    k = p->getKit();
    CHECK (! k.pads[0].used && k.pads[0].notes[0].note == 36 && ! k.pads[1].used && k.pads[1].notes[0].note == 37);
    // split velocity on a pad stacked by Shift+drop
    p->assignFiles ({ f[2], f[3] }, 2, true);
    e->runPadMenuAction (sdp::Editor::MSplitVel, { 2 });
    CHECK (splitOk (p->getKit().pads[2]));
    // pad drag through the editor
    e->dropPadOnPad (2, 7, false);
    CHECK (p->getKit().pads[7].layers.size() == p->getKit().pads[2].layers.size() && e->selectedPad == 7 && e->messageText().contains ("copied"));
}

TEST (host24, t06_listen_follow_is_off_by_default_and_remembered)
{
    juce::ScopedJuceInitialiser_GUI gui;
    UserData24 ud (dir24 ("t06ud"));
    CHECK (! sdp::Processor::listenFollowsPreference());
    {
        auto p = proc24();
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        auto* e = dynamic_cast<sdp::Editor*> (ed.get());
        CHECK (! e->listenFollows());
        // a struck pad does not move the panel while following is off
        p->editKit ([] (Kit& k) { k.pads[4].used = true; });
        e->selectPad (10); e->clearPinForTests();
        ListenEvent ev { 40, 1, 100, 1 };
        e->onMidiEvent (ev);
        CHECK (e->selectedPad == 10);
    }
    sdp::Processor::setListenFollowsPreference (true);
    CHECK (sdp::Processor::listenFollowsPreference());
    {
        auto p = proc24();
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        CHECK (dynamic_cast<sdp::Editor*> (ed.get())->listenFollows());
    }
    sdp::Processor::setListenFollowsPreference (false);
    CHECK (! sdp::Processor::listenFollowsPreference());
    // a damaged settings file falls back to the default
    sdp::Processor::userDataDirForTests.getChildFile ("ui-settings.json").replaceWithText ("{ not json");
    CHECK (! sdp::Processor::listenFollowsPreference());
    sdp::Processor::setListenFollowsPreference (true);
    CHECK (sdp::Processor::listenFollowsPreference());
}

TEST (host24, t02_long_path_name_is_identity_without_short_names)
{
    auto d = dir24 ("t02");
    auto f = wav24 (d, "a long sample name", 9).getFullPathName();
    CHECK (sdp::Processor::longPathName (f) == f);
    CHECK (sdp::Processor::longPathName ("C:\\nope\\MISSIN~1.WAV") == "C:\\nope\\MISSIN~1.WAV");   // not found: unchanged
}
