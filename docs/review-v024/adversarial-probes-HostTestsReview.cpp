// adversarial review probes for v0.2.4 (scratch only)
#include "Editor.h"
#include "Processor.h"
#include "TestUtil.h"
#include "sd/DropRules.h"
using namespace sd;
namespace
{
std::unique_ptr<sdp::Processor> procR() { auto p = std::make_unique<sdp::Processor>(); p->setRateAndBufferSizeDetails (48000, 256); p->prepareToPlay (48000, 256); return p; }
juce::File dirR (const juce::String& n) { auto d = sdt::tempDir().getChildFile (n); d.deleteRecursively(); d.createDirectory(); return d; }
juce::File wavR (const juce::File& dir, const juce::String& name, unsigned seed)
{
    auto f = sdt::writeWav (name + "_" + juce::String ((int) seed) + "_rev.wav", { sdt::noiseBurst (4800, seed, 0.5f, 0.05) }, 48000, 24);
    auto dst = dir.getChildFile (name + ".wav"); dst.deleteFile(); f.copyFileTo (dst); return dst;
}
struct UD { explicit UD (const juce::File& d) { sdp::Processor::userDataDirForTests = d; } ~UD() { sdp::Processor::userDataDirForTests = juce::File(); } };
}

TEST (review24, clear_keeps_notes_only_until_the_next_drop_or_save)
{
    juce::ScopedJuceInitialiser_GUI gui;
    UD ud (dirR ("r1ud"));
    auto d = dirR ("r1");
    auto p = procR();
    p->assignFiles ({ wavR (d, "kick", 1).getFullPathName() }, 3, false);
    p->editKit ([] (Kit& k) { k.pads[3].notes = { { 60, 10 } }; });   // e.g. learned from an e-kit
    CHECK (p->waitForLoads (20000));
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->runPadMenuAction (sdp::Editor::MClear, { 3 });
    sdt::note ("after clear", e->messageText());
    CHECK_MSG (p->getKit().pads[3].notes[0].note == 60, "in memory right after Clear");
    // save + reload
    auto kf = d.getChildFile ("r1.dudukit"); juce::String err;
    CHECK (p->saveKit (kf, err));
    auto q = procR(); CHECK (q->loadKit (kf, err)); q->waitForLoads (20000);
    const auto rp = q->getKit().pads[3];
    CHECK_MSG (! rp.notes.empty() && rp.notes[0].note == 60, "learned note survives save/load after Clear: notes=" + juce::String ((int) rp.notes.size()) + (rp.notes.empty() ? juce::String() : " note " + juce::String (rp.notes[0].note)));
    // drop a new sample on the cleared pad (same session)
    p->assignFiles ({ wavR (d, "snare", 2).getFullPathName() }, 3, false);
    CHECK_MSG (p->getKit().pads[3].notes[0].note == 60, "learned note survives a drop on the cleared pad: now " + juce::String (p->getKit().pads[3].notes[0].note));
    // MIDI strip: the 'kept' note is reported unmapped right after Clear
    e->runPadMenuAction (sdp::Editor::MClear, { 3 });
    p->editKit ([] (Kit& k) { k.pads[3].notes = { { 61, 0 } }; k.pads[3].used = false; });
    e->refreshForShots();
    e->onMidiEvent ({ 61, 1, 100, 1 });
    sdt::note ("strip", e->midiStripText());
}

TEST (review24, copy_onto_cleared_pad_drops_its_kept_note)
{
    auto d = dirR ("r1b");
    auto p = procR();
    p->assignFiles ({ wavR (d, "kick", 1).getFullPathName(), wavR (d, "hat", 3).getFullPathName() }, 3, false);
    p->editKit ([] (Kit& k) { k.pads[4].notes = { { 70, 0 } }; });
    p->editPads ({ 4 }, [] (Pad& pd, int pi) { auto notes = pd.notes; pd = Pad(); pd.notes = notes.empty() ? std::vector<NoteMap> { { 36 + pi, 0 } } : notes; });   // = menu Clear
    CHECK (p->copyPadTo (3, 4, false));
    CHECK_MSG (p->getKit().pads[4].notes[0].note == 70, "copy keeps the target's note (cleared target): now " + juce::String (p->getKit().pads[4].notes[0].note));
}

TEST (review24, paste_into_several_pads_is_one_undo_step)
{
    juce::ScopedJuceInitialiser_GUI gui;
    UD ud (dirR ("r2ud"));
    auto d = dirR ("r2");
    auto p = procR();
    p->assignFiles ({ wavR (d, "a", 1).getFullPathName(), wavR (d, "b", 2).getFullPathName(), wavR (d, "c", 3).getFullPathName(), wavR (d, "x", 4).getFullPathName() }, 0, false);
    CHECK (p->waitForLoads (20000));
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    const auto text = p->copyPadText (3);
    juce::SystemClipboard::copyTextToClipboard (text);
    CHECK (juce::SystemClipboard::getTextFromClipboard() == text);
    e->runPadMenuAction (sdp::Editor::MPaste, { 0, 1, 2 });
    auto k = p->getKit();
    CHECK (k.pads[0].name == "x" && k.pads[1].name == "x" && k.pads[2].name == "x");
    CHECK (p->undo());
    k = p->getKit();
    CHECK_MSG (k.pads[0].name == "a" && k.pads[1].name == "b" && k.pads[2].name == "c",
               "one Undo after Paste-into-3 restores all: " + k.pads[0].name + "," + k.pads[1].name + "," + k.pads[2].name);
}

TEST (review24, selection_reaches_pads_hidden_by_a_smaller_layout)
{
    juce::ScopedJuceInitialiser_GUI gui;
    UD ud (dirR ("r3ud"));
    auto p = procR();
    p->editKit ([] (Kit& k) { k.layout = 64; for (int i = 0; i < 64; ++i) { k.pads[(size_t) i].used = true; k.pads[(size_t) i].name = "P" + juce::String (i + 1); k.pads[(size_t) i].notes = { { juce::jmin (127, 36 + i), 0 } }; } });
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->refreshForShots();
    e->clickPad (2, false, false);
    e->clickPad (50, false, true);           // Shift range 2..50 in the 64 view
    e->clickPad (2, true, false);            // Ctrl: drop 50 from... (toggle 2 off, focus moves to 3)
    e->clickPad (2, true, false);            // and back on: focus = 2 (visible)
    // user switches the layout box to 16 (what layoutBox.onChange does: selectedPad 2 < 16, no reset)
    p->editKit ([] (Kit& k) { k.layout = 16; }); e->kit.layout = 16;
    const auto t = e->menuTargets (2);
    sdt::note ("targets", juce::String ((int) t.size()) + " first " + juce::String (t.front()) + " last " + juce::String (t.back()));
    bool hidden = false; for (int x : t) hidden |= x >= 16;
    CHECK_MSG (! hidden, "menu targets include pads hidden by the 16 view");
    e->runPadMenuAction (sdp::Editor::MClear, t);
    CHECK_MSG (p->getKit().pads[40].used, "hidden pad 41 cleared by a menu action in the 16 view");
    sdt::note ("msg", e->messageText());
}

TEST (review24, merge_into_full_pad_reports_source_empty)
{
    juce::ScopedJuceInitialiser_GUI gui;
    UD ud (dirR ("r4ud"));
    auto d = dirR ("r4");
    auto p = procR();
    juce::StringArray many; for (int i = 0; i < 16; ++i) many.add (wavR (d, "l" + juce::String (i), (unsigned) (10 + i)).getFullPathName());
    p->assignFiles (many, 1, true);
    p->assignFiles ({ wavR (d, "src", 99).getFullPathName() }, 0, false);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->dropPadOnPad (0, 1, true);
    sdt::note ("msg", e->messageText());
    CHECK_MSG (! e->messageText().contains ("is empty"), "merge into a full pad says the (non-empty) source is empty");
}

TEST (review24, learn_still_works_with_follow_off)
{
    juce::ScopedJuceInitialiser_GUI gui;
    UD ud (dirR ("r5ud"));
    auto p = procR();
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    CHECK (! e->listenFollows());
    e->selectPad (2); e->startLearn (true);
    e->onMidiEvent ({ 90, 1, 100, 1 });
    CHECK (p->getKit().pads[2].notes.size() == 1 && p->getKit().pads[2].notes[0].note == 90);
}

TEST (review24, mute_toggle_on_pad_above_64_twice)
{
    juce::ScopedJuceInitialiser_GUI gui;
    UD ud (dirR ("r6ud"));
    auto p = procR();
    p->editKit ([] (Kit& k) { k.layout = 64; k.pads[70].used = true; });
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->runPadMenuAction (sdp::Editor::MMute, { 70 });
    CHECK (p->getKit().pads[70].mute);
    sdt::note ("padMuted(70) right after (editor copy)", e->padMuted (70) ? "true" : "false");
}

TEST (review24, ctrl_toggle_can_focus_a_hidden_pad)
{
    juce::ScopedJuceInitialiser_GUI gui;
    UD ud (dirR ("r7ud"));
    auto p = procR();
    p->editKit ([] (Kit& k) { k.layout = 64; for (int i = 0; i < 64; ++i) { k.pads[(size_t) i].used = true; k.pads[(size_t) i].notes = { { juce::jmin (127, 36 + i), 0 } }; } });
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->refreshForShots();
    e->clickPad (2, false, false);
    e->clickPad (50, true, false);           // Ctrl: {2, 50}
    e->clickPad (2, true, false);            // focus back on... (removes 2 -> focus 50)
    e->clickPad (2, true, false);            // re-add 2 -> focus 2, selection {2, 50}
    p->editKit ([] (Kit& k) { k.layout = 16; }); e->kit.layout = 16;   // layout box: selectedPad 2 < 16, no reset
    e->clickPad (2, true, false);            // Ctrl-click 2 off: focus moves to *keep.begin() = 50 (hidden)
    sdt::note ("selectedPad", e->selectedPad);
    CHECK_MSG (e->selectedPad < 16, "focused pad is hidden by the 16 view: " + juce::String (e->selectedPad));
    const auto t = e->menuTargets (e->selectedPad);
    bool hidden = false; for (int x : t) hidden |= x >= 16;
    CHECK_MSG (! hidden, "targets include hidden pad");
}
