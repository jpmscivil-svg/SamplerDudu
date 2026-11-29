// Host harness: drives the real sdp::Processor like a host does (T-ID-1 model part, state recall, missing/changed samples,
// buses, lifecycle, bypass, offline, allocation/lock detection on the whole processBlock).
#include "Editor.h"
#include "Processor.h"
#include "TestUtil.h"
#include "sd/RtCheck.h"

namespace sd::rt { bool hooksActive(); }
using namespace sd;

namespace
{
std::unique_ptr<sdp::Processor> makeProc (double rate = 48000, int block = 256)
{
    auto p = std::make_unique<sdp::Processor>();
    p->setRateAndBufferSizeDetails (rate, block);   // keeps the default 17 stereo buses (setPlayConfigDetails would collapse them)
    p->prepareToPlay (rate, block);
    return p;
}
struct PlayHead : juce::AudioPlayHead
{
    juce::int64 pos = 0; bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i; i.setTimeInSamples (pos); i.setIsPlaying (playing); i.setBpm (120.0); i.setPpqPosition ((double) pos / 48000.0 * 2.0);
        return i;
    }
};
juce::AudioBuffer<float> run (sdp::Processor& p, int blocks, int block, std::function<void (int, juce::MidiBuffer&)> midiFn = {}, bool bypassed = false)
{
    juce::AudioBuffer<float> all (2 * kNumOutputs, blocks * block), buf (p.getTotalNumOutputChannels(), block);
    all.clear();
    for (int b = 0; b < blocks; ++b)
    {
        juce::MidiBuffer m; if (midiFn) midiFn (b, m);
        buf.clear();
        if (bypassed) p.processBlockBypassed (buf, m); else p.processBlock (buf, m);
        for (int c = 0; c < buf.getNumChannels(); ++c) all.copyFrom (c, b * block, buf, c, 0, block);
    }
    return all;
}
} // namespace

TEST (host, parameter_ids_are_frozen)   // T-ID-1 (model): IDs never change; REAPER binds automation to them
{
    sdp::Processor p;
    juce::StringArray ids;
    for (auto* prm : p.getParameters())
        if (auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (prm)) ids.add (h->getParameterID() + " " + juce::String::toHexString (h->getParameterID().hashCode()));
    const auto f = juce::File (SD_TEST_DATA).getChildFile ("param_ids_v1.txt");
    if (! f.existsAsFile()) { f.replaceWithText (ids.joinIntoString ("\n") + "\n"); sdt::log ("written " + f.getFullPathName()); }
    juce::StringArray frozen; frozen.addLines (f.loadFileAsString().trim());
    sdt::note ("count", ids.size());
    CHECK (ids.size() == 1 + 5 * kV1Pads);
    // append-only: every frozen ID must still exist at the same index
    for (int i = 0; i < frozen.size(); ++i) CHECK_MSG (i < ids.size() && ids[i] == frozen[i], "param " + juce::String (i) + " " + frozen[i]);
}

TEST (host, buses_main_plus_16_stereo_aux)
{
    CHECK (makeProc()->getTotalNumOutputChannels() == 2 * kNumOutputs);
    { sdp::Processor q; sdt::note ("defaultChannels", q.getTotalNumOutputChannels()); CHECK (q.getTotalNumOutputChannels() == 2 * kNumOutputs); }
    sdp::Processor p;
    CHECK (p.getBusCount (false) == 17 && p.getBusCount (true) == 0);
    auto layout = p.getBusesLayout();
    CHECK (p.checkBusesLayoutSupported (layout));
    layout.outputBuses.getReference (5) = juce::AudioChannelSet::disabled();
    CHECK (p.checkBusesLayoutSupported (layout));
    layout.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
    CHECK (! p.checkBusesLayoutSupported (layout));
}

TEST (host, state_recall_restores_kit_params_and_sample_status)
{
    const auto dir = sdt::tempDir().getChildFile ("recall"); dir.createDirectory();
    auto kick = sdt::writeWav ("recall_kick.wav", { sdt::noiseBurst (9600, 1) }, 48000, 24);
    auto snare = sdt::writeWav ("recall_snare.wav", { sdt::noiseBurst (9600, 2), sdt::noiseBurst (9600, 3) }, 44100, 16);
    juce::MemoryBlock state;
    juce::String digestKick;
    {
        auto p = makeProc();
        p->assignFiles ({ kick.getFullPathName(), snare.getFullPathName() }, 0, false);
        CHECK (p->waitForLoads (10000));
        p->editKit ([] (Kit& k) { k.pads[1].output = 4; k.pads[1].chokeGroup = 3; k.pads[0].env.releaseMs = 77; k.name = "Recall"; });
        p->params().getParameter (sdp::padParamId (0, "level"))->setValueNotifyingHost (p->params().getParameter (sdp::padParamId (0, "level"))->convertTo0to1 (-7.5f));
        p->params().getParameter (sdp::padParamId (1, "tune"))->setValueNotifyingHost (p->params().getParameter (sdp::padParamId (1, "tune"))->convertTo0to1 (3.25f));
        p->getStateInformation (state);
        digestKick = p->getKit().pads[0].layers[0].sample.pcmDigest;
        CHECK (digestKick.length() == 64);
    }
    sdt::note ("stateBytes", (int) state.getSize());
    {
        auto p = makeProc();
        p->setStateInformation (state.getData(), (int) state.getSize());
        const auto k = p->getKit();
        CHECK (k.name == "Recall" && k.pads[1].output == 4 && k.pads[1].chokeGroup == 3 && k.pads[0].env.releaseMs == 77);
        CHECK (std::abs (p->params().getRawParameterValue (sdp::padParamId (0, "level"))->load() + 7.5f) < 0.02f);
        CHECK (std::abs (p->params().getRawParameterValue (sdp::padParamId (1, "tune"))->load() - 3.25f) < 0.02f);
        CHECK (p->getLayerStates()[0][0].status == SampleStatus::Ok && p->getLayerStates()[1][0].status == SampleStatus::Ok);
        // synchronous recall: the very first block after setState already plays (offline render straight after load)
        p->setNonRealtime (true);
        auto out = run (*p, 4, 256, [] (int b, juce::MidiBuffer& m) { if (b == 0) m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 0); });
        CHECK (out.getMagnitude (0, 0, 256) > 0.01f);
    }
    // the kick disappears, the snare's audio changes (same name): references are kept, nothing is substituted
    dir.getChildFile ("sub").createDirectory();
    kick.moveFileTo (dir.getChildFile ("sub/recall_kick.wav"));   // moved to another folder (search folders match by file name + audio digest)
    sdt::writeWav ("recall_snare.wav", { sdt::noiseBurst (9600, 9), sdt::noiseBurst (9600, 3) }, 44100, 16);
    {
        auto p = makeProc();
        p->setStateInformation (state.getData(), (int) state.getSize());
        auto st = p->getLayerStates();
        CHECK (st[0][0].status == SampleStatus::Missing && st[1][0].status == SampleStatus::Changed);
        auto out = run (*p, 8, 256, [] (int b, juce::MidiBuffer& m) { if (b == 0) { m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 0); m.addEvent (juce::MidiMessage::noteOn (1, 37, (juce::uint8) 100), 0); } });
        CHECK (out.getMagnitude (0, 8 * 256) == 0.0f && out.getMagnitude (8, 0, 8 * 256) == 0.0f);   // neither plays (aux 4 = ch 8/9)
        juce::MemoryBlock again; p->getStateInformation (again);
        auto p2 = makeProc(); p2->setStateInformation (again.getData(), (int) again.getSize());
        CHECK (p2->getKit().pads[0].layers[0].sample.pcmDigest == digestKick);           // reference kept through a save
        // search folder finds the moved kick (same audio digest); Accept takes the changed snare
        p->setSearchFolders ({ dir.getFullPathName() });
        CHECK (p->waitForLoads (10000));
        p->acceptChangedAudio (1, 0);
        CHECK (p->waitForLoads (10000));
        st = p->getLayerStates();
        CHECK (st[0][0].status == SampleStatus::Ok && st[1][0].status == SampleStatus::Ok);
        CHECK (p->getKit().pads[0].layers[0].sample.absPath == dir.getChildFile ("sub/recall_kick.wav").getFullPathName());
    }
    // damaged state: rejected, the current kit stays
    {
        auto p = makeProc();
        juce::MemoryBlock bad (state); ((char*) bad.getData())[bad.getSize() / 2] ^= 0x33;
        const auto before = kitToJson (p->getKit(), {});
        p->setStateInformation (bad.getData(), (int) bad.getSize());
        CHECK (kitToJson (p->getKit(), {}) == before && ! p->getLastReport().ok);
    }
}

TEST (host, process_bypass_offline_and_no_rt_allocations)
{
    auto p = makeProc (48000, 128);
    PlayHead ph; ph.playing = true; p->setPlayHead (&ph);
    auto f = sdt::writeWav ("host_tone.wav", { sdt::sine (48000, 200, 48000, 0.5f) }, 48000, 24);
    p->assignFiles ({ f.getFullPathName(), f.getFullPathName() }, 0, false);
    CHECK (p->waitForLoads (10000));
    p->editKit ([] (Kit& k) { k.pads[1].output = 2; });
    // aux 2 disabled -> pad 1 falls back to main
    auto layout = p->getBusesLayout(); layout.outputBuses.getReference (2) = juce::AudioChannelSet::disabled();
    CHECK (p->setBusesLayout (layout));
    p->prepareToPlay (48000, 128);
    const auto a0 = sd::rt::allocations.load(), l0 = sd::rt::locks.load();
    auto out = run (*p, 200, 128, [&] (int b, juce::MidiBuffer& m)
    {
        ph.pos += 128;
        if (b % 10 == 0) { m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 5); m.addEvent (juce::MidiMessage::noteOn (1, 37, (juce::uint8) 90), 9); }
        if (b % 10 == 5) m.addEvent (juce::MidiMessage::noteOff (1, 36), 0);
        if (b == 100) ph.pos += 99999;   // seek
    });
    if (sd::rt::hooksActive())
    {
        sdt::note ("allocations", (juce::int64) (sd::rt::allocations.load() - a0)); sdt::note ("locks", (juce::int64) (sd::rt::locks.load() - l0));
        CHECK (sd::rt::allocations.load() == a0 && sd::rt::locks.load() == l0);
    }
    CHECK (out.getMagnitude (0, 0, out.getNumSamples()) > 0.1f);
    sdt::note ("seeks", (juce::int64) p->engine().stats().seeks.load());
    CHECK (p->engine().stats().seeks.load() == 1);
    // bypass: silent output, old voices do not resume afterwards
    auto byp = run (*p, 4, 128, {}, true);
    CHECK (byp.getMagnitude (0, 4 * 128) == 0.0f && p->engine().activeVoices() == 0);
    // offline render start/end clears
    const auto clears = p->engine().stats().lifecycleClears.load();
    p->setNonRealtime (true); p->setNonRealtime (false);
    CHECK (p->engine().stats().lifecycleClears.load() == clears + 2);
    p->setPlayHead (nullptr);
    sdt::log (p->callbackStats().report());
}

TEST (host, destruction_while_loading_and_rapid_kit_changes)
{
    std::vector<juce::File> files;
    for (int i = 0; i < 24; ++i) files.push_back (sdt::writeWav ("many_" + juce::String (i) + ".wav", { sdt::noiseBurst (96000, (unsigned) i) }, 48000, 24));
    for (int trial = 0; trial < 5; ++trial)
    {
        auto p = makeProc();
        juce::StringArray s; for (auto& f : files) s.add (f.getFullPathName());
        p->assignFiles (s, 0, false);
        for (int e = 0; e < 20; ++e) p->editKit ([e] (Kit& k) { k.pads[0].env.attackMs = e; });
        run (*p, 3, 256, [] (int, juce::MidiBuffer& m) { m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 0); });
        if (trial % 2 == 0) CHECK (p->waitForLoads (20000));
        p.reset();   // destroyed with or without a load in flight
    }
}

TEST (host, kit_file_save_load_with_relative_paths)
{
    const auto kitDir = sdt::tempDir().getChildFile ("portable_kit"); kitDir.getChildFile ("samples").createDirectory();
    auto src = sdt::writeWav ("portable.wav", { sdt::noiseBurst (4800, 4) }, 48000, 24);
    src.copyFileTo (kitDir.getChildFile ("samples/portable.wav"));
    auto p = makeProc();
    p->assignFiles ({ kitDir.getChildFile ("samples/portable.wav").getFullPathName() }, 3, false);
    CHECK (p->waitForLoads (10000));
    juce::String err;
    CHECK (p->saveKit (kitDir.getChildFile ("Portable.dudukit"), err));
    // move the whole kit folder (USB stick / other PC): the relative path still resolves
    const auto moved = sdt::tempDir().getChildFile ("moved_kit");
    CHECK (kitDir.moveFileTo (moved));
    auto q = makeProc();
    CHECK (q->loadKit (moved.getChildFile ("Portable.dudukit"), err));
    CHECK (q->waitForLoads (10000));
    CHECK (q->getLayerStates()[3][0].status == SampleStatus::Ok);
    CHECK (q->getKit().pads[3].layers[0].sample.absPath == moved.getChildFile ("samples/portable.wav").getFullPathName());
}

TEST (host, e11_e14_latency_zero_and_offline_equals_realtime)   // E-11, E-14
{
    auto f = sdt::writeWav ("e14.wav", { sdt::noiseBurst (20000, 31), sdt::noiseBurst (20000, 32) }, 44100, 24);
    auto renderWith = [&] (bool offline)
    {
        auto p = makeProc (48000, 256);
        CHECK (p->getLatencySamples() == 0);
        p->assignFiles ({ f.getFullPathName() }, 0, false);
        CHECK (p->waitForLoads (10000));
        p->setNonRealtime (offline);
        p->prepareToPlay (48000, 256);
        return run (*p, 60, 256, [] (int b, juce::MidiBuffer& m) { if (b % 7 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) (40 + b)), b % 256); });
    };
    const auto a = renderWith (false), b = renderWith (true);
    bool same = true;
    for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) same &= a.getSample (c, i) == b.getSample (c, i);
    CHECK (same && a.getMagnitude (0, 0, a.getNumSamples()) > 0.01f);
}

TEST (host, s07_sources_never_modified_and_e12_state_changes_while_playing)   // T-S07, E-12
{
    auto f1 = sdt::writeWav ("s07a.wav", { sdt::noiseBurst (30000, 41) }, 48000, 24);
    auto f2 = sdt::writeWav ("s07b.wav", { sdt::noiseBurst (30000, 42), sdt::noiseBurst (30000, 43) }, 44100, 16);
    auto hashOf = [] (const juce::File& f) { return decodeSample (f, false).fileHash; };
    const auto h1 = hashOf (f1), h2 = hashOf (f2);
    const auto t1 = f1.getLastModificationTime(), t2 = f2.getLastModificationTime();
    auto p = makeProc (48000, 128);
    p->assignFiles ({ f1.getFullPathName(), f2.getFullPathName() }, 0, false);
    CHECK (p->waitForLoads (10000));
    juce::MemoryBlock st; p->getStateInformation (st);
    const auto a0 = sd::rt::allocations.load(), l0 = sd::rt::locks.load();
    for (int b = 0; b < 300; ++b)
    {
        juce::MidiBuffer m; if (b % 3 == 0) { m.addEvent (juce::MidiMessage::noteOn (1, 36 + b % 2, (juce::uint8) 100), 1); }
        juce::AudioBuffer<float> buf (p->getTotalNumOutputChannels(), 128); buf.clear();
        { sd::rt::ScopedNonRealtime off; }   // (buffers are allocated outside the realtime scope)
        p->processBlock (buf, m);
        // message-thread work between callbacks: edits (start/end, fades, reverse, tune), state set, kit edits
        if (b % 10 == 0) p->editKit ([b] (Kit& k) { auto& l = k.pads[0].layers[0]; l.start = b * 10; l.end = 20000 + b; l.fadeOutMs = 3; l.reverse = (b / 10) % 2 == 1; l.tuneSemis = b % 5; });
        if (b % 37 == 0) p->setStateInformation (st.getData(), (int) st.getSize());
        if (b % 53 == 0) p->editKit ([] (Kit& k) { k.pads[1].chokeGroup = 2; k.pads[0].chokeGroup = 2; });
    }
    if (sd::rt::hooksActive())
    {
        sdt::note ("allocations", (juce::int64) (sd::rt::allocations.load() - a0)); sdt::note ("locks", (juce::int64) (sd::rt::locks.load() - l0));
        CHECK (sd::rt::allocations.load() == a0 && sd::rt::locks.load() == l0);
    }
    juce::String err; CHECK (p->saveKit (sdt::tempDir().getChildFile ("s07.dudukit"), err));
    CHECK (hashOf (f1) == h1 && hashOf (f2) == h2 && f1.getLastModificationTime() == t1 && f2.getLastModificationTime() == t2);
}

TEST (ui, listen_and_learn_headless)   // T-M01, M02, M04, M05, M06, M07, M08 (UI logic driven without a window)
{
    juce::ScopedJuceInitialiser_GUI gui;
    auto p = makeProc();
    p->editKit ([] (Kit& k) { k.pads[6].notes = { { 36, 0 } }; });   // note 36 shared by pads 1 and 7
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    auto ev = [] (int n, int ch = 1) { ListenEvent x { (std::uint8_t) n, (std::uint8_t) ch, 100, 1 }; return x; };
    e->selectPad (10); e->clearPinForTests();
    e->onMidiEvent (ev (40));                                  // pad 5 (note 40)
    CHECK (e->selectedPad == 4);                               // T-M01
    CHECK (e->midiStripText().contains ("40 E1 ch1 v100"));     // T-M07: number, name, channel, velocity
    e->onMidiEvent (ev (36));
    CHECK (e->selectedPad == 0 && e->midiStripText().contains ("x2"));   // T-M04: shared note -> lowest pad, xN shown
    e->noteUserInteraction();                                  // T-M02: user is working on the panel
    e->onMidiEvent (ev (41));
    CHECK (e->selectedPad == 0);
    e->clearPinForTests(); e->onMidiEvent (ev (41));
    CHECK (e->selectedPad == 5);
    e->onMidiEvent (ev (100));                                 // T-M05: unmapped note
    CHECK (e->canAssignLast() && e->midiStripText().contains ("unmapped"));
    e->selectPad (40); e->assignLastNoteToSelected();
    CHECK (e->kit.pads[40].used && e->kit.pads[40].notes.size() == 1 && e->kit.pads[40].notes[0].note == 100);
    // T-M06: Learn assigns, advances, and asks Move/Share on a conflict
    e->selectPad (2); e->startLearn (true);
    e->onMidiEvent (ev (70, 3));
    CHECK (e->kit.pads[2].notes[0].note == 70 && e->kit.pads[2].notes[0].channel == 3 && e->selectedPad == 3 && e->isLearning());
    e->onMidiEvent (ev (36));                                  // used by pads 1 and 7
    CHECK (e->hasLearnConflict());
    e->resolveLearnConflict (true);                            // Move
    CHECK (e->kit.pads[3].notes[0].note == 36 && e->kit.pads[0].notes.empty() && e->kit.pads[6].notes.empty());
    e->startLearn (false); CHECK (! e->isLearning());
    p->waitForLoads (5000);
    CHECK (p->getKit().pads[3].notes[0].note == 36 && p->getKit().pads[2].notes[0].note == 70);
    // T-M08: no Listen FIFO traffic once the editor is closed
    ed.reset();
    juce::AudioBuffer<float> buf (p->getTotalNumOutputChannels(), 256); juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 40, (juce::uint8) 100), 0);
    p->processBlock (buf, m);
    ListenEvent got[4];
    CHECK (p->engine().readListen (got, 4) == 0);
}

TEST (host, browse_previous_next_random_sample_in_folder)
{
    const auto dir = sdt::tempDir().getChildFile ("browse"); dir.createDirectory();
    for (int i = 0; i < 4; ++i) sdt::writeWav ("browse_" + juce::String (i) + ".wav", { sdt::noiseBurst (2000, (unsigned) (60 + i)) }, 48000, 16).moveFileTo (dir.getChildFile ("snare " + juce::String (i + 1) + ".wav"));
    auto p = makeProc();
    p->assignFiles ({ dir.getChildFile ("snare 2.wav").getFullPathName() }, 0, false);
    CHECK (p->waitForLoads (5000));
    p->editKit ([] (Kit& k) { k.pads[0].layers[0].fadeOutMs = 12; k.pads[0].layers[0].end = 500; });
    CHECK (p->browseSample (0, 0, +1).getFileName() == "snare 3.wav");
    CHECK (p->browseSample (0, 0, +1).getFileName() == "snare 4.wav");
    CHECK (p->browseSample (0, 0, +1).getFileName() == "snare 1.wav");   // wraps
    CHECK (p->browseSample (0, 0, -1).getFileName() == "snare 4.wav");
    const auto r = p->browseSample (0, 0, 0);
    CHECK (r.existsAsFile() && r.getFileName() != "snare 4.wav");
    CHECK (p->waitForLoads (5000));
    const auto k = p->getKit();
    CHECK (k.pads[0].layers[0].fadeOutMs == 12 && k.pads[0].layers[0].end == -1 && k.pads[0].name == r.getFileNameWithoutExtension());
    CHECK (p->getLayerStates()[0][0].status == SampleStatus::Ok);
}

// ================================================================================================ v0.1.1 (GPT-M1 review)
#include <thread>
// GPT-M1-06 [fails on v0.1.0]: a project saved while a sample is still loading stores the committed kit with the complete
// sample identity (audio digest), also after successive replacements, and reopens to the same audio. A missing file is
// saved as a reference without identity and reopens as missing.
TEST (host, v011_m1_06_state_saved_during_a_load_is_coherent)
{
    auto a = sdt::writeWav ("load06_a.wav", { sdt::noiseBurst (48000 * 30, 11, 0.5f, 5.0), sdt::noiseBurst (48000 * 30, 12, 0.5f, 5.0) }, 48000, 24);
    auto b = sdt::writeWav ("load06_b.wav", { sdt::noiseBurst (48000 * 30, 13, 0.5f, 5.0), sdt::noiseBurst (48000 * 30, 14, 0.5f, 5.0) }, 48000, 24);
   #ifdef SD_ENGINE_V011
    sdp::Processor::loadDelayMsForTests = 250;   // deterministic: the save always lands inside the load
   #endif
    juce::MemoryBlock st1, st2;
    juce::String digestB;
    {
        auto p = makeProc();
        p->assignFiles ({ a.getFullPathName() }, 0, false);   // background load
        p->assignFiles ({ b.getFullPathName() }, 0, false);   // replaced again before the first load finished
        p->getStateInformation (st1);                           // host saves straight away
        p->assignFiles ({ "/no/such/dir/missing06.wav" }, 1, false);
        p->getStateInformation (st2);
       #ifdef SD_ENGINE_V011
        sdp::Processor::loadDelayMsForTests = 0;
       #endif
        CHECK (p->waitForLoads (30000));
        digestB = p->getKit().pads[0].layers[0].sample.pcmDigest;
        CHECK (digestB.length() == 64);
        CHECK (p->getKit().pads[0].layers[0].sample.absPath == b.getFullPathName());
    }
    Kit k; juce::String id; juce::var extra; LoadReport rep;
    CHECK (decodeState (st1.getData(), st1.getSize(), k, id, extra, rep));
    CHECK (k.pads[0].layers[0].sample.absPath == b.getFullPathName());
    CHECK (k.pads[0].layers[0].sample.pcmDigest == digestB);          // identity of what was committed and audible
    CHECK (! (bool) extra.getProperty ("loadPending", false));
    CHECK (decodeState (st2.getData(), st2.getSize(), k, id, extra, rep));
    CHECK (k.pads[0].layers[0].sample.pcmDigest == digestB && k.pads[1].layers[0].sample.pcmDigest.isEmpty());
    auto p = makeProc();
    p->setStateInformation (st2.getData(), (int) st2.getSize());
    CHECK (p->getLayerStates()[0][0].status == SampleStatus::Ok && p->getLayerStates()[1][0].status == SampleStatus::Missing);
    CHECK (p->getKit().pads[0].layers[0].sample.pcmDigest == digestB);
}

#ifdef SD_ENGINE_V011
// GPT-M1-05 (host level): two threads apply kit edits; the first stalls between building and publishing its snapshot.
// The newest edit must stay audible.
TEST (host, v011_m1_05_concurrent_publishers_newest_edit_wins)
{
    auto w = sdt::writeWav ("pub05.wav", { std::vector<float> (48000, 0.5f) }, 48000, 24);
    auto p = makeProc();
    p->assignFiles ({ w.getFullPathName() }, 0, false);
    CHECK (p->waitForLoads (10000));
    p->editKit ([] (Kit& k) { k.pads[0].velSens = 0; });
    juce::WaitableEvent aBuilt, bDone;
    std::atomic<bool> armed { true };
    sdp::Processor::afterSnapshotBuildForTests = [&]
    {
        if (! armed.exchange (false)) return;
        aBuilt.signal();
        bDone.wait (300);   // with the fix B cannot publish now (it waits for this publish); without it, B overtakes
    };
    std::thread ta ([&] { p->editKit ([] (Kit& k) { k.pads[0].layers[0].gainDb = -20; }); });   // older edit
    aBuilt.wait (5000);
    p->editKit ([] (Kit& k) { k.pads[0].layers[0].gainDb = 0; });                                // newer edit
    bDone.signal();
    ta.join();
    sdp::Processor::afterSnapshotBuildForTests = nullptr;
    CHECK (p->getKit().pads[0].layers[0].gainDb == 0);
    auto out = run (*p, 2, 256, [] (int b, juce::MidiBuffer& m) { if (b == 0) m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 0); });
    sdt::note ("peak", out.getMagnitude (0, 0, 512));
    CHECK (std::abs (out.getMagnitude (0, 0, 512) - 0.5f) < 1e-3f);   // 0 dB edit audible, not the -20 dB one
}

// GPT-M1-09 (host level): a disabled aux bus is silent and is not mixed into the main output
TEST (host, v011_m1_09_disabled_bus_is_silent)
{
    auto w = sdt::writeWav ("bus09.wav", { std::vector<float> (48000, 0.5f) }, 48000, 24);
    auto p = std::make_unique<sdp::Processor>();
    auto layout = p->getBusesLayout();
    layout.outputBuses.getReference (3) = juce::AudioChannelSet::disabled();
    CHECK (p->setBusesLayout (layout));
    p->setRateAndBufferSizeDetails (48000, 256); p->prepareToPlay (48000, 256);
    CHECK (! p->isOutputEnabled (3) && p->isOutputEnabled (2));
    p->assignFiles ({ w.getFullPathName() }, 0, false);
    CHECK (p->waitForLoads (10000));
    p->editKit ([] (Kit& k) { k.pads[0].output = 3; });
    auto out = run (*p, 2, 256, [] (int b, juce::MidiBuffer& m) { if (b == 0) m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 0); });
    float any = 0; for (int c = 0; c < out.getNumChannels(); ++c) any = std::max (any, out.getMagnitude (c, 0, 512));
    CHECK (any == 0.0f);
    CHECK (p->engine().stats().discardedOutputVoices.load() == 1);
}
#endif
