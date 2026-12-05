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
    CHECK (k.pads[0].layers.empty() && k.pads[0].notes[0].note == 36 && k.pads[1].layers.empty() && k.pads[1].notes[0].note == 37);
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

// ---------------------------------------------------------------------------------------------- adversarial review (R24-*)
TEST (host24, r24_1_clear_keeps_the_learned_note_through_save_drop_and_copy)
{
    juce::ScopedJuceInitialiser_GUI gui;
    UserData24 ud (dir24 ("r1ud"));
    auto d = dir24 ("r1");
    auto p = proc24();
    p->assignFiles ({ wav24 (d, "kick", 1).getFullPathName(), wav24 (d, "hat", 3).getFullPathName() }, 3, false);
    p->editKit ([] (Kit& k) { k.pads[3].notes = { { 60, 10 } }; k.pads[4].notes = { { 70, 0 } }; });   // learned from an e-kit
    CHECK (p->waitForLoads (20000));
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->runPadMenuAction (sdp::Editor::MClear, { 3, 4 });
    CHECK (p->getKit().pads[3].layers.empty() && p->getKit().pads[3].notes[0].note == 60);
    auto kf = d.getChildFile ("r1.dudukit"); juce::String err;
    CHECK (p->saveKit (kf, err));
    auto q = proc24(); CHECK (q->loadKit (kf, err)); q->waitForLoads (20000);
    const auto rp = q->getKit().pads[3];
    CHECK_MSG (! rp.notes.empty() && rp.notes[0].note == 60 && rp.notes[0].channel == 10, "after save/load");
    p->assignFiles ({ wav24 (d, "snare", 2).getFullPathName() }, 3, false);
    CHECK_MSG (p->getKit().pads[3].notes[0].note == 60, "after a drop on the cleared pad");
    p->assignFiles ({ wav24 (d, "tom", 5).getFullPathName() }, 6, false);
    CHECK (p->copyPadTo (6, 4, false));
    CHECK_MSG (p->getKit().pads[4].notes[0].note == 70, "after a pad copy onto the cleared pad");
    // a cleared pad still answers its note in the MIDI strip (not "unmapped")
    e->runPadMenuAction (sdp::Editor::MClear, { 3 });
    e->refreshForShots();
    e->onMidiEvent ({ 60, 10, 100, 1 });
    CHECK (! e->midiStripText().contains ("unmapped"));
}

TEST (host24, r24_2_paste_into_several_pads_is_one_undo_step)
{
    juce::ScopedJuceInitialiser_GUI gui;
    UserData24 ud (dir24 ("r2ud"));
    auto d = dir24 ("r2");
    auto p = proc24();
    p->assignFiles ({ wav24 (d, "a", 1).getFullPathName(), wav24 (d, "b", 2).getFullPathName(), wav24 (d, "c", 3).getFullPathName(), wav24 (d, "x", 4).getFullPathName() }, 0, false);
    CHECK (p->waitForLoads (20000));
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    const auto text = p->copyPadText (3);
    juce::SystemClipboard::copyTextToClipboard (text);
    if (juce::SystemClipboard::getTextFromClipboard() == text) e->runPadMenuAction (sdp::Editor::MPaste, { 0, 1, 2 });   // the menu path
    else { sdt::note ("clipboard", "not available on this display - processor path tested"); juce::String err; CHECK (p->pastePadTextToPads ({ 0, 1, 2 }, text, err)); }
    auto k = p->getKit();
    CHECK (k.pads[0].name == "x" && k.pads[1].name == "x" && k.pads[2].name == "x");
    CHECK (k.pads[0].notes[0].note == 36 && k.pads[2].notes[0].note == 38);   // notes kept
    CHECK (p->undo());
    k = p->getKit();
    CHECK_MSG (k.pads[0].name == "a" && k.pads[1].name == "b" && k.pads[2].name == "c", k.pads[0].name + "," + k.pads[1].name + "," + k.pads[2].name);
}

TEST (host24, r24_3_selection_never_reaches_pads_hidden_by_a_smaller_view)
{
    juce::ScopedJuceInitialiser_GUI gui;
    UserData24 ud (dir24 ("r3ud"));
    auto p = proc24();
    p->editKit ([] (Kit& k) { k.layout = 64; for (int i = 0; i < 64; ++i) { k.pads[(size_t) i].used = true; k.pads[(size_t) i].name = "P" + juce::String (i + 1); k.pads[(size_t) i].notes = { { juce::jmin (127, 36 + i), 0 } }; } });
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->refreshForShots();
    e->clickPad (2, false, false);
    e->clickPad (50, false, true);   // range 2..50 in the 64 view
    p->editKit ([] (Kit& k) { k.layout = 16; }); e->refreshForShots();   // view switched to 16
    auto t = e->menuTargets (2);
    for (int x : t) CHECK_MSG (x < 16, "range: hidden pad " + juce::String (x));
    e->runPadMenuAction (sdp::Editor::MClear, t);
    CHECK (p->getKit().pads[40].name == "P41");
    // Ctrl focus never moves to a hidden pad
    p->editKit ([] (Kit& k) { k.layout = 64; }); e->refreshForShots();
    e->clickPad (2, false, false); e->clickPad (50, true, false);
    p->editKit ([] (Kit& k) { k.layout = 16; }); e->refreshForShots();
    e->clickPad (2, true, false);
    CHECK_MSG (e->selectedPad < 16, "focus " + juce::String (e->selectedPad));
    t = e->menuTargets (e->selectedPad);
    for (int x : t) CHECK_MSG (x < 16, "ctrl: hidden pad " + juce::String (x));
}

TEST (host24, r24_4_merge_reports_a_full_or_partly_full_target)
{
    juce::ScopedJuceInitialiser_GUI gui;
    UserData24 ud (dir24 ("r4ud"));
    auto d = dir24 ("r4");
    auto p = proc24();
    juce::StringArray many; for (int i = 0; i < 16; ++i) many.add (wav24 (d, "l" + juce::String (i), (unsigned) (10 + i)).getFullPathName());
    p->assignFiles (many, 1, true);
    p->assignFiles ({ wav24 (d, "src", 99).getFullPathName() }, 0, false);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->dropPadOnPad (0, 1, true);
    CHECK_MSG (! e->messageText().contains ("is empty") && e->messageText().contains ("16"), e->messageText());
    // partial: 10 + 10 -> 6 added, said so
    p->assignFiles (hhSeries (d, 10, "A"), 5, false);
    p->assignFiles (hhSeries (d, 10, "B"), 6, false);
    e->dropPadOnPad (5, 6, true);
    CHECK_MSG (e->messageText().contains ("6 of 10"), e->messageText());
}

TEST (host24, r24_6_split_velocity_skips_round_robin_and_random_pads)
{
    juce::ScopedJuceInitialiser_GUI gui;
    UserData24 ud (dir24 ("r6ud"));
    auto d = dir24 ("r6");
    auto p = proc24();
    p->assignFiles ({ wav24 (d, "a", 1).getFullPathName(), wav24 (d, "b", 2).getFullPathName() }, 0, true);
    p->assignFiles ({ wav24 (d, "c", 3).getFullPathName(), wav24 (d, "e", 4).getFullPathName() }, 1, true);
    p->editKit ([] (Kit& k) { k.pads[1].layerMode = LayerMode::RoundRobin; k.pads[1].layers[0].velHi = 90; });
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->runPadMenuAction (sdp::Editor::MSplitVel, { 0, 1 });
    const auto k = p->getKit();
    CHECK (k.pads[1].layerMode == LayerMode::RoundRobin && k.pads[1].layers[0].velHi == 90);
    CHECK (e->messageText().contains ("skipped"));
}

TEST (host24, t06_follow_on_moves_the_panel)
{
    juce::ScopedJuceInitialiser_GUI gui;
    UserData24 ud (dir24 ("t06b"));
    auto p = proc24();
    p->editKit ([] (Kit& k) { k.pads[4].used = true; });
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->setListenFollows (true);
    e->selectPad (10); e->clearPinForTests();
    e->onMidiEvent ({ 40, 1, 100, 1 });
    CHECK (e->selectedPad == 4);
}

#if JUCE_WINDOWS
extern "C" __declspec (dllimport) unsigned long __stdcall GetShortPathNameW (const wchar_t*, wchar_t*, unsigned long);
TEST (host24, t02_a_short_8_3_name_is_expanded_on_drop)
{
    auto d = dir24 ("t02win");
    auto f = wav24 (d, "a really long sample name for the eight dot three test", 7);
    wchar_t buf[1024] = {};
    const auto n = GetShortPathNameW (f.getFullPathName().toWideCharPointer(), buf, 1024);
    const juce::String shortName (buf);
    sdt::note ("short", shortName);
    if (n == 0 || ! shortName.containsChar ('~')) { sdt::note ("skipped", "8.3 names disabled on this volume"); return; }
    const juce::File expanded (sdp::Processor::longPathName (shortName));
    CHECK (expanded.getFileName() == f.getFileName() && expanded.existsAsFile());
    CHECK (expanded.getParentDirectory().getFullPathName() == juce::File (shortName).getParentDirectory().getFullPathName());   // folders untouched
    auto p = proc24();
    p->assignFiles ({ shortName }, 0, false);
    CHECK (p->getKit().pads[0].name == "a really long sample name for the eight dot three test");
    CHECK (juce::File (p->getKit().pads[0].layers[0].sample.absPath).getParentDirectory().getFullPathName() == juce::File (shortName).getParentDirectory().getFullPathName());
}
#endif
