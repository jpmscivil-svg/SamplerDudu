#include <set>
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
    sdt::note ("count", ids.size());
    CHECK (ids.size() == 1 + 6 * kV1Pads + kNumMacros);   // 393 (13 §6) + JUCE's own bypass, which is not a hosted APVTS parameter
    // append-only: every frozen ID (v1 = v0.1.x, 321; v2 = beta, 393) must still exist at the same index. The v1 file is
    // never rewritten; the v2 file is written once if missing (first beta build) and then frozen too.
    for (auto* name : { "param_ids_v1.txt", "param_ids_v2.txt" })
    {
        const auto f = juce::File (SD_TEST_DATA).getChildFile (name);
        if (! f.existsAsFile()) { CHECK_MSG (juce::String (name) != "param_ids_v1.txt", "v1 list missing"); f.replaceWithText (ids.joinIntoString ("\n") + "\n"); sdt::log ("written " + f.getFullPathName()); }
        juce::StringArray frozen; frozen.addLines (f.loadFileAsString().trim());
        sdt::note (name, frozen.size());
        for (int i = 0; i < frozen.size(); ++i) CHECK_MSG (i < ids.size() && ids[i] == frozen[i], juce::String (name) + " param " + juce::String (i) + " " + frozen[i]);
    }
    // VST3 IDs are hashes of the string IDs: no collisions
    std::set<juce::String> hashes; for (auto& s : ids) hashes.insert (s.fromLastOccurrenceOf (" ", false, false));
    CHECK (hashes.size() == (size_t) ids.size());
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
    e->setListenFollows (true);                                // v0.2.4 (T-06): following is off by default now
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
    p->editKit ([] (Kit& k) { k.pads[0].layers[0].fadeOutMs = 12; k.pads[0].layers[0].end = 500;
                              // T-S11: processing and routing must survive a sample replacement
                              k.buses[1].used = true; k.pads[0].bus = 1; k.pads[0].output = 3; k.pads[0].filter.type = FilterType::HighPass;
                              Slot s; s.type = "eq3"; s.params.set ("midGain", 2.5); k.pads[0].fx.push_back (s); k.pads[0].chokeGroup = 2; });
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
    auto keeps = [] (const Kit& kk) { const auto& q = kk.pads[0]; return q.bus == 1 && q.output == 3 && q.filter.type == FilterType::HighPass && q.fx.size() == 1
                                                                       && q.fx[0].type == "eq3" && (double) q.fx[0].params["midGain"] == 2.5 && q.chokeGroup == 2; };
    CHECK (keeps (k));
    // replacing by dropping a file on the pad keeps them too
    p->assignFiles ({ dir.getChildFile ("snare 1.wav").getFullPathName() }, 0, false); CHECK (p->waitForLoads (5000));
    CHECK (keeps (p->getKit()));
    CHECK (p->getKit().pads[0].layers.size() == 1 && juce::File (p->getKit().pads[0].layers[0].sample.absPath).getFileName() == "snare 1.wav");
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

// ================================================================================================ v0.1.2 (GPT v0.1.1 review)
namespace
{
juce::File writeNoise (const juce::String& name, unsigned seed, int seconds = 20)
{
    return sdt::writeWav (name, { sdt::noiseBurst (48000 * seconds, seed, 0.5f, 5.0), sdt::noiseBurst (48000 * seconds, seed + 1, 0.5f, 5.0) }, 48000, 24);
}
void overwriteWithOtherAudio (const juce::File& f, unsigned seed)
{
    auto t = sdt::writeWav ("tmp_other_" + juce::String (seed) + ".wav", { sdt::noiseBurst (48000, seed, 0.5f, 0.3), sdt::noiseBurst (48000, seed + 1, 0.5f, 0.3) }, 48000, 24);
    t.copyFileTo (f);
}
bool layerPending (const sdp::LayerState& s)
{
   #ifdef SD_PROCESSOR_V012
    return s.identityPending;
   #else
    juce::ignoreUnused (s); return false;
   #endif
}
} // namespace

// GPT-V011-01 [fails on v0.1.1]: a kit preset saved right after a sample assignment stores the sample's audio identity;
// changing the original file afterwards is then detected (Changed), not silently accepted.
TEST (host, v012_v011_01_kit_saved_during_load_keeps_identity)
{
    auto a = writeNoise ("v012_01.wav", 21);
    const auto kitFile = sdt::tempDir().getChildFile ("v012_01.dudukit");
    juce::String committed;
    {
        auto p = makeProc();
        sdp::Processor::loadDelayMsForTests = 250;
        p->assignFiles ({ a.getFullPathName() }, 0, false);
        juce::String e; CHECK (p->saveKit (kitFile, e));          // straight after the drop
        sdp::Processor::loadDelayMsForTests = 0;
        CHECK (p->waitForLoads (20000));
        committed = p->getKit().pads[0].layers[0].sample.pcmDigest;
    }
    Kit k; LoadReport rep;
    CHECK (loadKitFile (kitFile, k, rep));
    CHECK (k.pads[0].layers[0].sample.pcmDigest == committed && committed.length() == 64);
    overwriteWithOtherAudio (a, 99);                                // the original file is replaced later
    auto p2 = makeProc();
    juce::String e; CHECK (p2->loadKit (kitFile, e));
    CHECK (p2->waitForLoads (20000));
    CHECK (p2->getLayerStates()[0][0].status == SampleStatus::Changed);
}

// GPT-V011-02 [fails on v0.1.1]: if a save has to give up waiting for a load, the reference is saved without identity
// and marked pending; a file found for it later is flagged, never silently recorded as the verified identity, also
// through further saves – until the user accepts it.
TEST (host, v012_v011_02_timeout_save_never_silently_verifies)
{
    auto a = writeNoise ("v012_02.wav", 31, 10);
   #ifdef SD_PROCESSOR_V012
    sdp::Processor::settleMsForTests = 300;
    const int delay = 1500;
   #else
    const int delay = sdp::Processor::kStateSettleMs + 1500;
   #endif
    juce::MemoryBlock st;
    {
        auto p = makeProc();
        sdp::Processor::loadDelayMsForTests = delay;
        p->assignFiles ({ a.getFullPathName() }, 0, false);
        p->getStateInformation (st);                                // gives up waiting
        sdp::Processor::loadDelayMsForTests = 0;
        CHECK (p->waitForLoads (30000));
    }
   #ifdef SD_PROCESSOR_V012
    sdp::Processor::settleMsForTests = 0;
   #endif
    Kit k; juce::String id; juce::var extra; LoadReport rep;
    CHECK (decodeState (st.getData(), st.getSize(), k, id, extra, rep));
    CHECK ((bool) extra.getProperty ("loadPending", false));
    CHECK (k.pads[0].layers[0].sample.pcmDigest.isEmpty());
    overwriteWithOtherAudio (a, 77);                                // the file changes before the project is reopened
    auto p = makeProc();
    p->setStateInformation (st.getData(), (int) st.getSize());
    const auto s0 = p->getLayerStates()[0][0];
    CHECK (s0.status == SampleStatus::Ok);                           // it plays ...
    CHECK (layerPending (s0));                                       // ... but is flagged as unverified
    juce::MemoryBlock again; p->getStateInformation (again);        // saved again: still no identity recorded
    CHECK (decodeState (again.getData(), again.getSize(), k, id, extra, rep));
    CHECK (k.pads[0].layers[0].sample.pcmDigest.isEmpty());
    auto p3 = makeProc(); p3->setStateInformation (again.getData(), (int) again.getSize());
    CHECK (layerPending (p3->getLayerStates()[0][0]));
    p3->acceptChangedAudio (0, 0);                                   // the user accepts this audio
    CHECK (p3->waitForLoads (20000));
    CHECK (p3->getKit().pads[0].layers[0].sample.pcmDigest.length() == 64 && ! layerPending (p3->getLayerStates()[0][0]));
}

// GPT-V011-03 [fails on v0.1.1]: two edits of different pads applied at the same time from two threads – both survive;
// an edit racing a host state restore does not resurrect the pre-restore kit.
TEST (host, v012_v011_03_concurrent_edits_are_not_lost)
{
    auto w = sdt::writeWav ("v012_03.wav", { std::vector<float> (4800, 0.3f) }, 48000, 24);
    auto p = makeProc();
    p->assignFiles ({ w.getFullPathName(), w.getFullPathName() }, 0, false);
    CHECK (p->waitForLoads (10000));
    {
        juce::WaitableEvent aInside, bDone;
        std::thread ta ([&] { p->editKit ([&] (Kit& k) { k.pads[0].chokeGroup = 5; aInside.signal(); bDone.wait (300); }); });
        aInside.wait (5000);
        p->editKit ([] (Kit& k) { k.pads[1].chokeGroup = 7; });   // a different pad, while A is mid-edit
        bDone.signal(); ta.join();
        CHECK (p->waitForLoads (10000));
        const auto k = p->getKit();
        CHECK (k.pads[0].chokeGroup == 5);
        CHECK (k.pads[1].chokeGroup == 7);
    }
    {   // edit vs host restore
        juce::MemoryBlock st;
        { auto q = makeProc(); q->editKit ([] (Kit& k) { k.name = "Restored"; }); CHECK (q->waitForLoads (5000)); q->getStateInformation (st); }
        juce::WaitableEvent aInside, bDone;
        std::thread ta ([&] { p->editKit ([&] (Kit& k) { k.pads[2].chokeGroup = 9; aInside.signal(); bDone.wait (300); }); });
        aInside.wait (5000);
        p->setStateInformation (st.getData(), (int) st.getSize());   // the host restores a project meanwhile
        bDone.signal(); ta.join();
        CHECK (p->waitForLoads (10000));
        CHECK (p->getKit().name == "Restored");                    // the restore is the newest operation
    }
}

// GPT-V011-06: a host state captured while another thread restores a state is either the old or the new one – never
// kit content of one with parameters of the other. Deterministic (v0.1.2 hook) and stress (both versions) parts.
TEST (host, v012_v011_06_state_capture_is_never_mixed)
{
    auto makeState = [] (const juce::String& name, float master)
    {
        auto q = makeProc();
        q->editKit ([name] (Kit& k) { k.name = name; }); q->waitForLoads (5000);
        auto* m = q->params().getParameter (sdp::kMasterId); m->setValueNotifyingHost (m->convertTo0to1 (master));
        juce::MemoryBlock b; q->getStateInformation (b); return b;
    };
    const auto A = makeState ("StateA", -3.0f), B = makeState ("StateB", -9.0f);
    auto consistent = [] (const juce::MemoryBlock& b, int& which)
    {
        Kit k; juce::String id; juce::var ex; LoadReport rep;
        if (! decodeState (b.getData(), b.getSize(), k, id, ex, rep)) return false;
        if (k.name == "StateA") { which = 0; return std::abs (k.masterDb + 3.0) < 0.05; }
        if (k.name == "StateB") { which = 1; return std::abs (k.masterDb + 9.0) < 0.05; }
        return false;
    };
    auto p = makeProc();
    p->setStateInformation (A.getData(), (int) A.getSize());
   #ifdef SD_PROCESSOR_V012
    {   // deterministic: capture requested while a restore of B is half done (kit restored, parameters not yet)
        juce::WaitableEvent mid, captured;
        sdp::Processor::duringSetStateForTests = [&] { mid.signal(); captured.wait (300); };
        std::thread tb ([&] { p->setStateInformation (B.getData(), (int) B.getSize()); });
        mid.wait (5000);
        sdp::Processor::duringSetStateForTests = nullptr;
        juce::MemoryBlock got; p->getStateInformation (got);         // must wait for the restore to finish
        captured.signal(); tb.join();
        int which = -1; CHECK (consistent (got, which)); CHECK (which == 1);
    }
   #endif
    std::atomic<bool> stop { false };
    std::thread restorer ([&] { for (int i = 0; ! stop; ++i) { const auto& s = (i % 2) ? A : B; p->setStateInformation (s.getData(), (int) s.getSize()); } });
    int mixed = 0, seen[2] = { 0, 0 };
    for (int i = 0; i < 400; ++i) { juce::MemoryBlock b; p->getStateInformation (b); int w = -1; if (consistent (b, w)) ++seen[w]; else ++mixed; }
    stop = true; restorer.join();
    sdt::note ("mixed", mixed); sdt::note ("seenA", seen[0]); sdt::note ("seenB", seen[1]);
    CHECK (mixed == 0);
}

// T-S08 / P1: a kit save interrupted at a random moment (process killed) leaves the previous valid kit (or the new one)
// – never a damaged file. A child copy of this test binary saves a ~1 MB kit in a loop and is killed 40 times.
TEST (host, zz_saveloop_child)   // the child side: only active when started by the parent with the marker file present
{
    const auto marker = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("samplerdudu_saveloop.txt");
    if (! marker.existsAsFile()) return;
    const juce::File target (marker.loadFileAsString().trim());
    Kit k = Kit::makeDefault();
    for (int p = 0; p < kMaxPads; ++p)
    {
        auto& pd = k.pads[(size_t) p]; pd.used = true; pd.name = "pad " + juce::String (p);
        for (int l = 0; l < 6; ++l) { Layer ly; ly.sample.absPath = "/some/long/path/to/a/sample/library/folder/sample_" + juce::String (p * 10 + l) + ".wav"; ly.sample.pcmDigest = juce::String::repeatedString ("ab", 32); pd.layers.push_back (ly); }
    }
    for (int i = 0;; ++i) { k.name = "SaveLoop " + juce::String (i); juce::String e; saveKitFile (k, target, e); }
}

TEST (host, v012_interrupted_kit_save_never_damages_the_kit)
{
    const auto dir = sdt::tempDir().getChildFile ("saveloop"); dir.createDirectory();
    const auto target = dir.getChildFile ("kit.dudukit");
    const auto marker = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("samplerdudu_saveloop.txt");
    marker.replaceWithText (target.getFullPathName());
    const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    juce::Random r (11);
    int kills = 0, valid = 0, bad = 0, tempsLeft = 0;
    for (int trial = 0; trial < 40; ++trial)
    {
        juce::ChildProcess c;
        if (! c.start (juce::StringArray { exe.getFullPathName(), "--filter", "zz_saveloop_child" }, 0)) continue;
        juce::Thread::sleep (150 + r.nextInt (250));   // past start-up, into the save loop
        c.kill(); ++kills;
        c.waitForProcessToFinish (5000);
        if (! target.existsAsFile()) continue;          // killed before the first save completed
        Kit k; LoadReport rep;
        if (loadKitFile (target, k, rep) && k.name.startsWith ("SaveLoop") && k.pads[127].layers.size() == 6) ++valid; else ++bad;
        tempsLeft += dir.findChildFiles (juce::File::findFiles, false, "*.tmp;*temp*").size();
    }
    marker.deleteFile();
    sdt::note ("kills", kills); sdt::note ("validAfterKill", valid); sdt::note ("damaged", bad); sdt::note ("tempFilesLeft", tempsLeft);
    sdt::note ("kitBytes", (juce::int64) target.getSize());
    CHECK (kills >= 30);
    CHECK (valid >= 30);
    CHECK (bad == 0);
}

// GPT-V011-05 / T-P01: a project state and a kit preset written by v0.1.0 (generated by the v0.1.0 code itself, see
// tests/data/compat_v010) open in this version with the same kit, routing, parameters and sample identities, and
// render within the documented tolerance (SRC rounding: −120 dB; v0.1.1 summation order change).
TEST (host, v012_t_p01_v010_state_and_kit_open_identically)
{
    const auto fx = juce::File (SD_TEST_DATA).getChildFile ("compat_v010");
    juce::MemoryBlock st; CHECK (fx.getChildFile ("state_v010.bin").loadFileAsData (st));
    auto p = makeProc();
    p->setStateInformation (st.getData(), (int) st.getSize());
    p->setSearchFolders ({ fx.getFullPathName() });              // the v0.1.0 sample paths were on another machine
    CHECK (p->waitForLoads (10000));
    const auto states = p->getLayerStates();
    CHECK (states[0][0].status == SampleStatus::Ok && states[1][0].status == SampleStatus::Ok);
    CHECK (! layerPending (states[0][0]) && ! layerPending (states[1][0]));
    // kit: identical to what v0.1.0 had, except the resolved sample paths (new machine)
    auto norm = [] (juce::String j) { return j.replace ("\\\\", "/"); };
    LoadReport rep;
    Kit expect = kitFromJson (fx.getChildFile ("expect_v010_kit.json").loadFileAsString(), rep);
    Kit got = p->getKit();
    // host-parameter mirrors are compared below as parameters (the v0.1.0 reference kit was taken before they were set)
    expect.masterDb = got.masterDb;
    for (int i = 0; i < kMaxPads; ++i) { auto& e = expect.pads[(size_t) i]; const auto& g = got.pads[(size_t) i]; e.levelDb = g.levelDb; e.pan = g.pan; e.tuneSemis = g.tuneSemis; e.mute = g.mute; e.solo = g.solo; }
    for (int i = 0; i < 2; ++i) { got.pads[(size_t) i].layers[0].sample.absPath = expect.pads[(size_t) i].layers[0].sample.absPath; got.pads[(size_t) i].layers[0].sample.relPath = expect.pads[(size_t) i].layers[0].sample.relPath; }
    CHECK (norm (kitToJson (got, {})) == norm (kitToJson (expect, {})));
    CHECK (got.pads[0].output == 3 && got.pads[1].chokeGroup == 2);
    // parameters: every parameter value as v0.1.0 had it
    int paramMismatch = 0;
    juce::StringArray lines; lines.addLines (fx.getChildFile ("expect_v010_params.txt").loadFileAsString());
    for (auto& l : lines)
    {
        if (l.isEmpty()) continue;
        const auto idv = l.upToFirstOccurrenceOf ("=", false, false); const float v = l.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
        auto* q = p->params().getParameter (idv);
        if (q == nullptr || std::abs (q->getValue() - v) > 1e-6f) ++paramMismatch;
    }
    sdt::note ("paramsChecked", lines.size()); CHECK (paramMismatch == 0);
    // audio: same MIDI as the v0.1.0 reference render
    auto r = run (*p, 16, 256, [] (int b, juce::MidiBuffer& m) { if (b == 0) m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 3); if (b == 2) m.addEvent (juce::MidiMessage::noteOn (1, 37, (juce::uint8) 90), 77); if (b == 9) m.addEvent (juce::MidiMessage::noteOff (1, 37), 5); });
    juce::MemoryBlock ref; CHECK (fx.getChildFile ("render_v010_main_out4.f32").loadFileAsData (ref));
    const int n = r.getNumSamples();
    const float* rf = (const float*) ref.getData();
    int ci = 0; double worst = -600;
    for (int c : { 0, 1, 6, 7 })
    {
        std::vector<float> a (rf + (size_t) ci * (size_t) n, rf + (size_t) (ci + 1) * (size_t) n), b (r.getReadPointer (c), r.getReadPointer (c) + n);
        if (sdt::peak (a.data(), a.size()) > 0) worst = std::max (worst, sdt::diffDb (a, b));
        ++ci;
    }
    sdt::note ("renderVsV010_worstDiffDb", worst);
    CHECK (worst <= -120.0);
    // kit preset written by v0.1.0
    auto p2 = makeProc();
    juce::String e; CHECK (p2->loadKit (fx.getChildFile ("kit_v010.dudukit"), e));
    CHECK (p2->waitForLoads (10000));
    CHECK (p2->getKit().name == "Compat v0.1.0" && p2->getLayerStates()[0][0].status == SampleStatus::Ok);
}

// ------------------------------------------------------------------------------------------------ beta: WS-H parameters
TEST (host, beta_h_cutoff_and_macro_parameters_recall_and_drive_the_engine)
{
    auto smp = sdt::writeWav ("beta_h_noise.wav", { sdt::noiseBurst (24000, 5) }, 48000, 24);
    juce::MemoryBlock state;
    auto render = [] (sdp::Processor& p) { p.setNonRealtime (true); return run (p, 40, 256, [] (int b, juce::MidiBuffer& m) { if (b == 0) m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 110), 0); }); };
    {
        auto p = makeProc();
        p->assignFiles ({ smp.getFullPathName() }, 0, false);
        CHECK (p->waitForLoads (10000));
        p->editKit ([] (Kit& k) { k.pads[0].filter.type = FilterType::LowPass; k.pads[0].filter.cutoffHz = 700.0; k.macros[2].name = "Tone"; k.macros[2].value = 0.4;
                                  k.macros[2].targets.push_back ({ "pad.0.level", -24.0, 0.0 }); });
        CHECK (p->waitForLoads (10000));
        CHECK (std::abs (p->params().getRawParameterValue (sdp::padParamId (0, "cutoff"))->load() - 700.0f) < 0.1f);
        CHECK (std::abs (p->params().getRawParameterValue (sdp::macroParamId (2))->load() - 0.4f) < 1e-6f);
        p->getStateInformation (state);
        // a second save of an unchanged instance stores the same kit (no drift through the skewed parameter range)
        juce::MemoryBlock again; p->getStateInformation (again);
        CHECK (p->getKit().pads[0].filter.cutoffHz == 700.0);
    }
    auto p = makeProc();
    p->setStateInformation (state.getData(), (int) state.getSize());
    CHECK (p->getKit().pads[0].filter.cutoffHz == 700.0 && p->getKit().macros[2].value == 0.4 && p->getKit().macros[2].name == "Tone");
    CHECK (std::abs (p->params().getRawParameterValue (sdp::macroParamId (2))->load() - 0.4f) < 1e-6f);
    const auto base = render (*p);
    // host automation of the cutoff parameter changes the sound; it is stored on the next save
    auto* cut = p->params().getParameter (sdp::padParamId (0, "cutoff"));
    cut->setValueNotifyingHost (cut->convertTo0to1 (4000.0f));
    p->reset();
    const auto bright = render (*p);
    const auto hf = [] (const juce::AudioBuffer<float>& b) { double e = 0; const float* x = b.getReadPointer (0); for (int i = 1; i < b.getNumSamples(); ++i) e += (double) (x[i] - x[i - 1]) * (x[i] - x[i - 1]); return e; };
    sdt::note ("hfRatio", hf (bright) / std::max (1e-12, hf (base)));
    CHECK (hf (bright) > 4.0 * hf (base));
    juce::MemoryBlock s2; p->getStateInformation (s2);
    { auto q = makeProc(); q->setStateInformation (s2.getData(), (int) s2.getSize()); CHECK (std::abs (q->getKit().pads[0].filter.cutoffHz - 4000.0) < 0.5); }
    // macro: 0.4 on pad.0.level -24..0 => -14.4 dB; at 1.0 => 0 dB (+14.4 dB louder)
    auto* mac = p->params().getParameter (sdp::macroParamId (2));
    mac->setValueNotifyingHost (1.0f);
    p->reset();
    const auto loud = render (*p);
    const double gainDb = juce::Decibels::gainToDecibels (loud.getRMSLevel (0, 0, loud.getNumSamples()) / std::max (1e-9f, bright.getRMSLevel (0, 0, bright.getNumSamples())));
    sdt::note ("macroGainDb", gainDb);
    CHECK (std::abs (gainDb - 14.4) < 0.05);
}

TEST (host, beta_h_v1_states_load_with_neutral_v2_parameters)
{
    // a v0.1.x state has no cutoff/macro data: cutoff parameters sit at 20 kHz (filter off), macros at 0, nothing else moves
    const auto dir = juce::File (SD_TEST_DATA).getChildFile ("compat_v010");
    juce::MemoryBlock st; CHECK (dir.getChildFile ("state_v010.bin").loadFileAsData (st));
    auto p = makeProc();
    p->setStateInformation (st.getData(), (int) st.getSize());
    for (int i = 0; i < kV1Pads; ++i) CHECK (p->params().getRawParameterValue (sdp::padParamId (i, "cutoff"))->load() == 20000.0f);
    for (int m = 0; m < kNumMacros; ++m) CHECK (p->params().getRawParameterValue (sdp::macroParamId (m))->load() == 0.0f);
}

TEST (host, beta_h01_kit_edits_of_parameter_mirrored_fields_survive_a_save)
{
    // BETA-H-01 (reproduced on beta-cp-01 and v0.1.2): editKit changed pad level/pan/tune/mute/solo in the kit only; the next
    // save took the parameters (unchanged) and reverted the edit
    auto p = makeProc();
    p->editKit ([] (Kit& k) { k.pads[3].levelDb = -6.0; k.pads[3].pan = -0.5; k.pads[3].tuneSemis = 2.0; k.pads[3].mute = true; k.masterDb = -3.0; });
    CHECK (p->waitForLoads (10000));
    juce::MemoryBlock st; p->getStateInformation (st);
    auto q = makeProc(); q->setStateInformation (st.getData(), (int) st.getSize());
    const auto qk = q->getKit(); const auto& pd = qk.pads[3];
    sdt::note ("levelDb", pd.levelDb);
    CHECK (std::abs (pd.levelDb + 6.0) < 0.01 && std::abs (pd.pan + 0.5) < 0.001 && std::abs (pd.tuneSemis - 2.0) < 0.01 && pd.mute && std::abs (q->getKit().masterDb + 3.0) < 0.01);
    // an edit of another field leaves host automation of these parameters alone
    auto* lv = p->params().getParameter (sdp::padParamId (3, "level"));
    lv->setValueNotifyingHost (lv->convertTo0to1 (-12.0f));
    p->editKit ([] (Kit& k) { k.pads[3].env.releaseMs = 123; });
    CHECK (p->waitForLoads (10000));
    CHECK (std::abs (p->params().getRawParameterValue (sdp::padParamId (3, "level"))->load() + 12.0f) < 0.02f);
}

// ------------------------------------------------------------------------------------------------ beta: WS-B presets (host)
namespace
{
float playNote (sdp::Processor& p, int note)
{
    p.setNonRealtime (true); p.reset();
    auto out = run (p, 12, 256, [note] (int b, juce::MidiBuffer& m) { if (b == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 110), 0); });
    float mx = 0; for (int c = 0; c < out.getNumChannels(); ++c) mx = std::max (mx, out.getMagnitude (c, 0, out.getNumSamples()));
    return mx;
}
juce::File freshDir (const juce::String& n) { auto d = sdt::tempDir().getChildFile (n); d.deleteRecursively(); d.createDirectory(); return d; }
}

TEST (host, beta_b_pad_copy_paste_between_instances_and_pad_presets)   // T-PRE-H01
{
    const auto dir = freshDir ("hb_pad");
    sdp::Processor::userDataDirForTests = dir.getChildFile ("userdata");
    auto snare = sdt::writeWav ("hb_snare.wav", { sdt::noiseBurst (9600, 31) }, 48000, 24);
    auto a = makeProc(), b = makeProc();
    a->assignFiles ({ snare.getFullPathName() }, 1, false); CHECK (a->waitForLoads (10000));
    a->editKit ([] (Kit& k) { k.pads[1].name = "Snare"; k.pads[1].output = 3; k.pads[1].fx.push_back ([] { Slot s; s.type = "sat"; s.params.set ("driveDb", 6.0); return s; }()); });
    CHECK (a->waitForLoads (10000));
    const auto text = a->copyPadText (1);
    CHECK (text.contains ("dudu.pad"));
    juce::String err;
    CHECK (b->pastePadText (6, text, false, err)); CHECK (b->waitForLoads (10000));
    const auto bk = b->getKit();
    CHECK (bk.pads[6].name == "Snare" && bk.pads[6].fx.size() == 1 && bk.pads[6].output == 0 && bk.pads[6].notes[0].note == 42);   // routing + notes kept
    CHECK (b->getLayerStates()[6][0].status == SampleStatus::Ok);
    CHECK (playNote (*b, 42) > 0.01f);
    CHECK (! b->pastePadText (6, "not a pad", false, err) && err.isNotEmpty());
    // pad preset file: save from A, load into B pad 9 with routing
    CHECK (a->savePadPreset (1, dir.getChildFile ("Snare.dudupad"), true, err));
    CHECK (b->loadPadPreset (9, dir.getChildFile ("Snare.dudupad"), true, err)); CHECK (b->waitForLoads (10000));
    CHECK (b->getKit().pads[9].output == 3 && b->getKit().pads[9].notes[0].note == 45);
    // dropping preset files on a pad
    b->assignFiles ({ dir.getChildFile ("Snare.dudupad").getFullPathName() }, 12, false); CHECK (b->waitForLoads (10000));
    CHECK (b->getKit().pads[12].name == "Snare" && b->getKit().pads[12].output == 0);
    sdp::Processor::userDataDirForTests = juce::File();
}

TEST (host, beta_b_fx_presets_and_builtin_midi_maps)   // T-PRE-H02
{
    auto p = makeProc();
    p->editKit ([] (Kit& k) { k.pads[0].filter = { FilterType::LowPass, 900.0, 0.2 }; Slot s; s.type = "comp"; k.pads[0].fx = { s }; });
    const auto dir = freshDir ("hb_fx"); juce::String err;
    CHECK (p->saveFxPreset (0, dir.getChildFile ("Crush.dudufx"), err));
    CHECK (p->loadFxPreset (sdp::Processor::FxTarget::Pad, 5, dir.getChildFile ("Crush.dudufx"), err));
    CHECK (p->loadFxPreset (sdp::Processor::FxTarget::Bus, 2, dir.getChildFile ("Crush.dudufx"), err));
    CHECK (p->loadFxPreset (sdp::Processor::FxTarget::Master, 0, dir.getChildFile ("Crush.dudufx"), err));
    CHECK (! p->loadFxPreset (sdp::Processor::FxTarget::Bus, 99, dir.getChildFile ("Crush.dudufx"), err));
    const auto k = p->getKit();
    CHECK (k.pads[5].fx.size() == 1 && k.pads[5].filter.type == FilterType::LowPass && k.buses[2].fx.size() == 1 && k.masterFx.size() == 1);
    CHECK (std::abs (p->params().getRawParameterValue (sdp::padParamId (5, "cutoff"))->load() - 900.0f) < 0.1f);   // mirrored parameter follows
    // GetGood (GGD map): snare on 37, kick 36; pads beyond the 18 roles keep their notes
    auto smp = sdt::writeWav ("hb_map.wav", { sdt::noiseBurst (4800, 33) }, 48000, 24);
    p->assignFiles ({ smp.getFullPathName() }, 1, false); CHECK (p->waitForLoads (10000));
    juce::StringArray un;
    CHECK (p->applyBuiltinMidiMap ("ggd-halpern-ggd", MapAssign::ByPadOrder, un));
    sdt::note ("unassigned", un.joinIntoString (" | "));
    CHECK (p->getKit().pads[1].notes[0].note == 37 && p->getKit().pads[20].notes[0].note == 56);
    CHECK (playNote (*p, 37) > 0.01f && playNote (*p, 38) == 0.0f);
    CHECK (p->saveMidiMap (dir.getChildFile ("GGD.dudumap"), err));
    p->newKit(); CHECK (p->waitForLoads (10000));
    CHECK (p->loadMidiMap (dir.getChildFile ("GGD.dudumap"), err) && p->getKit().pads[1].notes[0].note == 37);
}

TEST (host, beta_b_collect_and_monolith_play_without_the_originals_and_recall)   // T-PRE-H03
{
    const auto dir = freshDir ("hb_mono");
    sdp::Processor::userDataDirForTests = dir.getChildFile ("userdata");
    const auto srcDir = dir.getChildFile ("src"); srcDir.createDirectory();
    auto kick = srcDir.getChildFile ("kick.wav"); sdt::writeWav ("hb_kick.wav", { sdt::noiseBurst (9600, 41) }, 44100, 24).copyFileTo (kick);
    auto hat = srcDir.getChildFile ("hat.wav"); sdt::writeWav ("hb_hat.wav", { sdt::noiseBurst (9600, 42) }, 48000, 16).copyFileTo (hat);
    auto p = makeProc();
    p->assignFiles ({ kick.getFullPathName(), hat.getFullPathName() }, 0, false); CHECK (p->waitForLoads (10000));
    p->editKit ([] (Kit& k) { k.name = "Mono"; });
    juce::String err;
    CHECK (p->saveKit (dir.getChildFile ("Mono.dudukitz"), err)); sdt::note ("saveErr", err);
    CollectReport cr;
    auto c = makeProc(); c->assignFiles ({ kick.getFullPathName(), hat.getFullPathName() }, 0, false); CHECK (c->waitForLoads (10000));
    c->editKit ([] (Kit& k) { k.name = "Collected"; });
    CHECK (c->collectKit (dir.getChildFile ("Collected"), cr, err)); CHECK (c->waitForLoads (10000));
    CHECK (cr.copied == 2 && c->getKitFile() == dir.getChildFile ("Collected/Collected.dudukit"));
    CHECK (juce::File (c->getKit().pads[0].layers[0].sample.absPath).isAChildOf (dir.getChildFile ("Collected")));
    juce::MemoryBlock cstate; c->getStateInformation (cstate);
    // originals gone: both still play
    kick.deleteFile(); hat.deleteFile();
    auto q = makeProc(); CHECK (q->loadKit (dir.getChildFile ("Mono.dudukitz"), err)); CHECK (q->waitForLoads (10000));
    CHECK (q->getLayerStates()[0][0].status == SampleStatus::Ok && q->getLayerStates()[1][0].status == SampleStatus::Ok);
    CHECK (playNote (*q, 36) > 0.01f && playNote (*q, 37) > 0.01f);
    juce::MemoryBlock qstate; q->getStateInformation (qstate);
    { auto r = makeProc(); r->setStateInformation (cstate.getData(), (int) cstate.getSize()); CHECK (r->getLayerStates()[0][0].status == SampleStatus::Ok); }
    // project recall after the monolith cache was wiped: re-extracted from the archive
    dir.getChildFile ("userdata/Monolith cache").deleteRecursively();
    auto r = makeProc(); r->setStateInformation (qstate.getData(), (int) qstate.getSize());
    CHECK (r->getLayerStates()[0][0].status == SampleStatus::Ok && r->getLayerStates()[1][0].status == SampleStatus::Ok);
    CHECK (playNote (*r, 36) > 0.01f);
    sdp::Processor::userDataDirForTests = juce::File();
}

TEST (host, beta_b_undo_redo_and_backup_recovery)   // T-PRE-H04
{
    auto p = makeProc();
    CHECK (! p->canUndo());
    p->editKit ([] (Kit& k) { k.pads[2].levelDb = -9; k.name = "A"; });
    p->editKit ([] (Kit& k) { k.name = "B"; k.pads[2].filter.cutoffHz = 3000; });
    p->editKit ([] (Kit&) {});   // no change: no undo step
    CHECK (p->canUndo());
    CHECK (p->undo()); CHECK (p->waitForLoads (10000));
    CHECK (p->getKit().name == "A" && p->getKit().pads[2].filter.cutoffHz == 20000.0);
    CHECK (std::abs (p->params().getRawParameterValue (sdp::padParamId (2, "cutoff"))->load() - 20000.0f) < 1.0f);
    CHECK (p->undo()); CHECK (p->waitForLoads (10000));
    CHECK (p->getKit().name != "A" && std::abs (p->params().getRawParameterValue (sdp::padParamId (2, "level"))->load()) < 0.02f);
    CHECK (! p->undo());
    CHECK (p->redo() && p->redo()); CHECK (p->waitForLoads (10000));
    CHECK (p->getKit().name == "B" && std::abs (p->params().getRawParameterValue (sdp::padParamId (2, "level"))->load() + 9.0f) < 0.02f);
    p->editKit ([] (Kit& k) { k.name = "C"; }); CHECK (! p->canRedo());
    juce::MemoryBlock st; p->getStateInformation (st); p->setStateInformation (st.getData(), (int) st.getSize());
    CHECK (! p->canUndo());   // project load: host undo owns history
    // damaged kit file: loaded from its backup, user told, damaged file left alone
    const auto dir = freshDir ("hb_recover"); juce::String err;
    CHECK (p->saveKit (dir.getChildFile ("K.dudukit"), err));
    p->editKit ([] (Kit& k) { k.name = "D"; });
    CHECK (p->saveKit (dir.getChildFile ("K.dudukit"), err));
    dir.getChildFile ("K.dudukit").replaceWithText ("{\"format\": \"dudu.kit\", ");
    auto q = makeProc(); err = {};
    CHECK (q->loadKit (dir.getChildFile ("K.dudukit"), err));
    sdt::note ("recoveryMessage", err);
    CHECK (q->getKit().name == "C" && err.contains ("backup") && q->getRecoveredFrom().getFileName() == "K.dudukit.bak");
    CHECK (dir.getChildFile ("K.dudukit").loadFileAsString() == "{\"format\": \"dudu.kit\", ");
}

// ------------------------------------------------------------------------------------------------ beta: WS-C/G UI (headless)
TEST (ui, beta_routing_view_batch_routing_buses_and_warnings)   // T-UI-R01..R05
{
    juce::ScopedJuceInitialiser_GUI gui;
    auto p = makeProc();
    auto smp = sdt::writeWav ("ui_r.wav", { sdt::noiseBurst (4800, 51) }, 48000, 24);
    p->assignFiles ({ smp.getFullPathName(), smp.getFullPathName(), smp.getFullPathName(), smp.getFullPathName() }, 0, false); CHECK (p->waitForLoads (10000));
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->showView (1); e->refreshForShots();
    auto& rv = e->routingView();
    // batch: three selected pads to a new bus in one step (one undo step)
    const int b = rv.addBus(); CHECK (b == 0); CHECK (p->waitForLoads (5000)); e->refreshForShots();
    rv.routePadsTo ({ 0, 1, 2 }, b, -1); CHECK (p->waitForLoads (5000)); e->refreshForShots();
    auto k = p->getKit();
    CHECK (k.buses[0].used && k.buses[0].name == "Bus 1" && k.pads[0].bus == 0 && k.pads[1].bus == 0 && k.pads[2].bus == 0 && k.pads[3].bus == -1);
    CHECK (p->undo()); CHECK (p->waitForLoads (5000));
    CHECK (p->getKit().pads[0].bus == -1 && p->getKit().pads[2].bus == -1 && p->getKit().buses[0].used);   // the whole batch undone at once
    CHECK (p->redo()); CHECK (p->waitForLoads (5000)); e->refreshForShots();
    // bus to aux 3; removing the bus never silences its pads: they go straight to the bus's output
    rv.routeBusTo (0, 3); CHECK (p->waitForLoads (5000)); e->refreshForShots();
    rv.removeBus (0); CHECK (p->waitForLoads (5000)); e->refreshForShots();
    k = p->getKit();
    CHECK (! k.buses[0].used && k.pads[0].bus == -1 && k.pads[0].output == 3 && k.pads[2].output == 3);
    CHECK (rv.warnings().isEmpty());
    // a pad on an output the host switched off: warned, and the audio really is silent there (no fallback to main)
    rv.routePadsTo ({ 3 }, -1, 5); CHECK (p->waitForLoads (5000));
    p->releaseResources();
    auto lay = p->getBusesLayout(); lay.outputBuses.getReference (5) = juce::AudioChannelSet::disabled(); CHECK (p->setBusesLayout (lay));
    p->prepareToPlay (48000, 256); e->refreshForShots();
    sdt::note ("warnings", rv.warnings().joinIntoString (" | "));
    CHECK (rv.warnings().size() == 1 && rv.warnings()[0].contains ("OFF"));
    CHECK (sdp::RoutingView::outputName (0) == "Main 1-2" && sdp::RoutingView::outputName (5) == "Out 6 (11-12)");
    for (int i = 0; i < 8; ++i) rv.addBus();
    CHECK (rv.addBus() == -1);   // 8 buses max
}

TEST (ui, beta_checks_panel_and_render_pad_to_new_file)   // T-UI-R06, T-REN-06
{
    juce::ScopedJuceInitialiser_GUI gui;
    auto p = makeProc();
    p->prepareToPlay (48000, 512);
    auto smp = sdt::writeWav ("ui_chk.wav", { sdt::noiseBurst (9600, 61) }, 48000, 24);
    const auto srcHash = sd::fileSha256 (smp);
    p->assignFiles ({ smp.getFullPathName(), smp.getFullPathName() }, 0, false); CHECK (p->waitForLoads (10000));
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->showView (1); e->refreshForShots();
    auto& rv = e->routingView();
    CHECK (rv.checks().isEmpty());
    const int b = rv.addBus(); CHECK (p->waitForLoads (5000)); e->refreshForShots();
    CHECK (rv.checks().size() == 1 && rv.checks()[0].contains ("has no pads"));
    rv.routePadsTo ({ 0 }, b, -1); CHECK (p->waitForLoads (5000));
    p->editKit ([b] (sd::Kit& k) { k.buses[(size_t) b].mute = true; k.pads[1].notes.clear(); }); CHECK (p->waitForLoads (5000)); e->refreshForShots();
    const auto c = rv.checks();
    sdt::note ("checks", c.joinIntoString (" | "));
    CHECK (c.size() == 2 && c.joinIntoString ("|").contains ("is muted: 1 pad(s) silent") && c.joinIntoString ("|").contains ("no MIDI note"));
    rv.routePadsTo ({ 1 }, -1, 4); rv.routeBusTo (b, 4); CHECK (p->waitForLoads (5000)); e->refreshForShots();
    sdt::note ("checks_shared", rv.checks().joinIntoString (" | "));
    CHECK (rv.checks().joinIntoString ("|").contains ("Out 5 (9-10) is shared by 2 sources (pad 2, Bus 1)"));

    // render pad 1 to a new file: exists afterwards, sources untouched, a second render to the same name is refused
    auto out = sdt::tempDir().getChildFile ("ui_render").getChildFile ("pad1.wav"); out.getParentDirectory().deleteRecursively();
    auto r0 = p->renderPadToNewFile (0, out.getSiblingFile ("pad1_0dB.wav"), 100);
    auto* lv = p->params().getParameter (sdp::padParamId (0, "level")); lv->setValueNotifyingHost (lv->convertTo0to1 (-6.0f));
    auto r = p->renderPadToNewFile (0, out, 100);
    CHECK (r0.ok && r.ok && out.existsAsFile() && r.frames > 9000);
    sdt::note ("render_peaks_db", juce::String (juce::Decibels::gainToDecibels (r0.peak), 2) + " / " + juce::String (juce::Decibels::gainToDecibels (r.peak), 2));
    CHECK (std::abs (juce::Decibels::gainToDecibels (r.peak) - juce::Decibels::gainToDecibels (r0.peak) + 6.0f) < 0.1f);   // level parameter applied
    CHECK (! p->renderPadToNewFile (0, out, 100).ok);
    CHECK (sd::fileSha256 (smp) == srcHash);
    CHECK (! p->renderPadToNewFile (40, out.getSiblingFile ("empty.wav"), 100).ok && ! out.getSiblingFile ("empty.wav").exists());
}

TEST (ui, beta_fx_panel_edits_chains_and_mixer_meters_only_while_open)   // T-UI-F01..F03, T-UI-M01
{
    juce::ScopedJuceInitialiser_GUI gui;
    auto p = makeProc();
    auto smp = sdt::writeWav ("ui_f.wav", { sdt::noiseBurst (24000, 52) }, 48000, 24);
    p->assignFiles ({ smp.getFullPathName() }, 0, false); CHECK (p->waitForLoads (10000));
    // editor closed: the engine computes no meters
    p->setNonRealtime (true);
    run (*p, 8, 256, [] (int bl, juce::MidiBuffer& m) { if (bl == 0) m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 120), 0); });
    CHECK (p->engine().takeOutputPeak (0) == 0.0f);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->showView (2); e->refreshForShots();
    auto& fx = e->mixerView().fx;
    CHECK (fx.target == sdp::FxPanel::Target::Pad && fx.index == 0);
    fx.addSlot ("limiter"); CHECK (p->waitForLoads (5000)); CHECK (p->getKit().pads[0].fx.empty());   // not a pad block
    fx.addSlot ("comp"); fx.addSlot ("sat"); fx.addSlot ("clip"); CHECK (p->waitForLoads (5000)); e->refreshForShots();
    auto k = p->getKit();
    CHECK (k.pads[0].fx.size() == 3 && k.pads[0].fx[1].type == "sat" && (double) k.pads[0].fx[0].params["threshDb"] == (double) dsp::paramInfo (dsp::BlockType::Comp)[0].def);
    fx.moveSlot (2, -1); fx.setSlotEnabled (0, false); fx.setParam (1, "driveDb", 9.5); CHECK (p->waitForLoads (5000)); e->refreshForShots();
    k = p->getKit();
    CHECK (k.pads[0].fx[1].type == "clip" && k.pads[0].fx[2].type == "sat" && ! k.pads[0].fx[0].enabled && (double) k.pads[0].fx[1].params["driveDb"] == 9.5);
    fx.removeSlot (0); CHECK (p->waitForLoads (5000)); e->refreshForShots();
    CHECK (p->getKit().pads[0].fx.size() == 2);
    for (int i = 0; i < 10; ++i) fx.addSlot ("eq3");
    CHECK (p->waitForLoads (5000)); CHECK (p->getKit().pads[0].fx.size() == 8);   // chain capacity
    fx.setTarget (sdp::FxPanel::Target::Master, 0); fx.addSlot ("limiter"); CHECK (p->waitForLoads (5000));
    CHECK (p->getKit().masterFx.size() == 1);
    // editor open (listening): meters see the audio; values decay to zero after reading
    run (*p, 8, 256, [] (int bl, juce::MidiBuffer& m) { if (bl == 0) m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 120), 0); });
    const float pk = p->engine().takeOutputPeak (0);
    sdt::note ("mainPeak", pk);
    CHECK (pk > 0.01f && p->engine().takeOutputPeak (0) == 0.0f);
    e->mixerView().tick();
    ed.reset();
    run (*p, 8, 256, [] (int bl, juce::MidiBuffer& m) { if (bl == 0) m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 120), 0); });
    CHECK (p->engine().takeOutputPeak (0) == 0.0f);   // closed again: no meter work
}

TEST (ui, beta_preset_view_lists_loads_and_applies_maps)   // T-UI-P01..P03
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto dir = freshDir ("ui_presets");
    sdp::Processor::userDataDirForTests = dir;
    auto p = makeProc();
    auto smp = sdt::writeWav ("ui_p.wav", { sdt::noiseBurst (4800, 53) }, 48000, 24);
    p->assignFiles ({ smp.getFullPathName() }, 0, false); CHECK (p->waitForLoads (10000));
    p->editKit ([] (Kit& k) { k.pads[0].name = "Fat Snare"; });
    juce::String err;
    dir.getChildFile ("Presets").createDirectory();
    CHECK (p->savePadPreset (0, dir.getChildFile ("Presets/Fat Snare.dudupad"), false, err));
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->showView (3); e->refreshForShots();
    auto& pv = e->presetView();
    CHECK (pv.hits.size() == 1 && pv.hits[0].kind == "dudupad");
    e->selectPad (7);
    CHECK (pv.loadHit (0, err)); CHECK (p->waitForLoads (5000));
    CHECK (p->getKit().pads[7].name == "Fat Snare" && p->getKit().pads[7].notes[0].note == 43);
    CHECK (pv.index->recent().size() == 1);
    CHECK (! pv.loadHit (5, err) && err.isNotEmpty());
    // the index lives in the user folder and survives a new editor
    ed.reset();
    std::unique_ptr<juce::AudioProcessorEditor> ed2 (p->createEditor());
    auto* e2 = dynamic_cast<sdp::Editor*> (ed2.get());
    CHECK (e2->presetView().index->recent().size() == 1);
    // copy/paste through the editor actions
    e2->selectPad (0); e2->copySelectedPad();
    e2->selectPad (11);
    if (juce::SystemClipboard::getTextFromClipboard().contains ("dudu.pad"))   // headless CI may have no clipboard owner
    { CHECK (e2->pasteToSelectedPad (false)); CHECK (p->waitForLoads (5000)); CHECK (p->getKit().pads[11].name == "Fat Snare"); }
    else sdt::log ("no system clipboard in this environment: clipboard path covered by host.beta_b_pad_copy_paste_between_instances");
    sdp::Processor::userDataDirForTests = juce::File();
}

TEST (ui, beta_waveform_zoom_normalise_and_non_destructive_edits)   // T-UI-W01..W03, T-S07
{
    juce::ScopedJuceInitialiser_GUI gui;
    // a 0.5-peak sine: normalising to -0.3 dBFS is +5.72 dB of layer gain
    std::vector<float> sn ((size_t) 48000); for (size_t i = 0; i < sn.size(); ++i) sn[i] = 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * (double) i / 48000.0);
    auto f = sdt::writeWav ("ui_w.wav", { sn }, 48000, 24);
    const auto before = sd::fileSha256 (f);
    auto p = makeProc();
    p->assignFiles ({ f.getFullPathName() }, 0, false); CHECK (p->waitForLoads (10000));
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->refreshForShots(); e->selectPad (0);
    auto& w = e->waveform();
    CHECK (w.viewStart() == 0 && w.viewEnd() == 48000);
    w.zoomAt ((float) w.getWidth() / 2, 0.25);
    sdt::note ("zoomed", juce::String (w.viewStart()) + ".." + juce::String (w.viewEnd()));
    CHECK (w.viewEnd() - w.viewStart() == 12000 && w.viewStart() > 0);
    for (int i = 0; i < 40; ++i) w.zoomAt (10.0f, 0.5);
    CHECK (w.viewEnd() - w.viewStart() >= 64 && w.viewStart() >= 0);     // never below 64 frames, never outside
    w.setView (-500, 999999); CHECK (w.viewStart() == 0 && w.viewEnd() == 48000);
    const auto data = sdt::makeData (sn, {}, 48000);
    const double g = sdp::Waveform::normaliseGainDb (*data, 0, -1);
    sdt::note ("normaliseDb", g);
    CHECK (std::abs (g - (-0.3 - juce::Decibels::gainToDecibels (0.5))) < 0.01);
    // edits are layer settings only: trims, fades, reverse, gain – the file stays byte-identical
    e->editLayer ([g] (Layer& l) { l.start = 1000; l.end = 30000; l.fadeInMs = 5; l.fadeOutMs = 50; l.reverse = true; l.gainDb = g; });
    CHECK (p->waitForLoads (5000));
    const auto l = p->getKit().pads[0].layers[0];
    CHECK (l.start == 1000 && l.end == 30000 && l.reverse && l.fadeOutMs == 50);
    CHECK (sd::fileSha256 (f) == before);
    e->refreshForShots(); w.zoomToSelection();
    CHECK (w.viewStart() < 1000 && w.viewEnd() > 30000 && w.viewEnd() - w.viewStart() < 35000);
}

TEST (host, beta_r_high_quality_when_rendering_is_opt_in)   // 13 §4.6 switch (opt-in, off by default)
{
    auto smp = sdt::writeWav ("hq_r.wav", { sdt::noiseBurst (24000, 61) }, 44100, 24);   // 44.1k at 48k: interpolation matters
    auto render = [&] (Quality q, bool hqRender, bool offline)
    {
        auto p = makeProc();
        p->assignFiles ({ smp.getFullPathName() }, 0, false); CHECK (p->waitForLoads (10000));
        p->editKit ([&] (Kit& k) { k.quality = q; k.highQualityRender = hqRender; k.pads[0].tuneSemis = 0.37; }); CHECK (p->waitForLoads (5000));
        p->setNonRealtime (offline);
        auto out = run (*p, 40, 256, [] (int b, juce::MidiBuffer& m) { if (b == 0) m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 3); });
        return std::vector<float> (out.getReadPointer (0), out.getReadPointer (0) + out.getNumSamples());
    };
    const auto high = render (Quality::High, false, true), draftOff = render (Quality::Draft, false, true), draftLive = render (Quality::Draft, true, false);
    const auto switched = render (Quality::Draft, true, true);
    sdt::note ("draftVsHighDb", sdt::diffDb (draftOff, high));
    CHECK (sdt::diffDb (draftOff, high) > -120.0);        // Draft really differs from High
    CHECK (draftOff == render (Quality::Draft, false, false));   // default: offline = real time (GPT amendment D)
    CHECK (draftLive == draftOff);                          // switch on, playing live: still Draft
    CHECK (switched == high);                               // switch on, rendering: High
    Kit def; CHECK (! def.highQualityRender);               // off by default
}

// ================================================================================================ v0.2.1 (GPT beta review)
// Each test below was first run against the untouched beta candidate (docs/results/v021/baseline_vs_fix_host.txt).
#if ! JUCE_WINDOWS
 #include <sys/resource.h>
 #include <csignal>
#endif
namespace
{
double correlation (const std::vector<float>& a, const float* b, size_t n)
{
    n = std::min (n, a.size()); double ab = 0, aa = 0, bb = 0;
    for (size_t i = 0; i < n; ++i) { ab += (double) a[i] * b[i]; aa += (double) a[i] * a[i]; bb += (double) b[i] * b[i]; }
    return aa > 0 && bb > 0 ? ab / std::sqrt (aa * bb) : 0.0;
}
std::vector<float> renderedLeft (const juce::File& f)
{
    auto d = sd::decodeSample (f); std::vector<float> v;
    if (d.data != nullptr) v.assign (d.data->data (0), d.data->data (0) + d.data->frames);
    return v;
}
} // namespace

// GPT-BETA-05: a pad rendered straight after its sample was replaced never uses the previous sample's audio
TEST (host, v021_beta05_render_during_a_sample_replacement_never_uses_the_old_audio)
{
    auto a = sdt::writeWav ("v021_r_a.wav", { sdt::noiseBurst (24000, 501, 0.5f, 0.2) }, 48000, 24);
    auto b = sdt::writeWav ("v021_r_b.wav", { sdt::noiseBurst (24000, 777, 0.5f, 0.2) }, 48000, 24);
    const auto da = sd::decodeSample (a), db = sd::decodeSample (b);
    auto p = makeProc (48000, 512);
    p->assignFiles ({ a.getFullPathName() }, 0, false); CHECK (p->waitForLoads (10000));
    const auto dir = sdt::tempDir().getChildFile ("v021_render"); dir.deleteRecursively(); dir.createDirectory();
    sdp::Processor::loadDelayMsForTests = 400;
    p->assignFiles ({ b.getFullPathName() }, 0, false);              // replace A by B: B is still loading
    const auto out = dir.getChildFile ("now.wav");
    const auto r = p->renderPadToNewFile (0, out, 100);
    sdp::Processor::loadDelayMsForTests = 0;
    CHECK (p->waitForLoads (10000));
    double cA = 0, cB = 0;
    if (r.ok) { const auto v = renderedLeft (out); cA = correlation (v, da.data->data (0), 20000); cB = correlation (v, db.data->data (0), 20000); }
    sdt::note ("render_ok", r.ok); sdt::note ("error", r.error); sdt::note ("corr_old_A", cA); sdt::note ("corr_new_B", cB);
    CHECK (! (r.ok && cA > 0.5));                                      // never the old audio under the new reference
    CHECK (! r.ok || cB > 0.9);
    // the short-timeout path: a load that is still running is refused, nothing written
   #ifdef SD_PROCESSOR_V021
    sdp::Processor::settleMsForTests = 50; sdp::Processor::loadDelayMsForTests = 600;
    p->assignFiles ({ a.getFullPathName() }, 0, false);
    const auto out2 = dir.getChildFile ("refused.wav");
    const auto r2 = p->renderPadToNewFile (0, out2, 100);
    sdp::Processor::loadDelayMsForTests = 0; sdp::Processor::settleMsForTests = 0;
    CHECK (p->waitForLoads (10000));
    CHECK (! r2.ok && r2.error.contains ("still loading") && ! out2.exists());
   #endif
}

// GPT-BETA-06: pad presets and the clipboard follow the kit-save identity policy (GPT-V011-01/02)
TEST (host, v021_beta06_pad_preset_and_clipboard_during_a_load_never_verify_changed_audio)
{
    auto a = writeNoise ("v021_pp.wav", 41, 4);
    const auto preset = sdt::tempDir().getChildFile ("v021_pp.dudupad");
    juce::String clip;
    {
        auto p = makeProc();
        sdp::Processor::loadDelayMsForTests = 300;
        p->assignFiles ({ a.getFullPathName() }, 0, false);
        juce::String e; CHECK (p->savePadPreset (0, preset, false, e));   // straight after the drop
        clip = p->copyPadText (0);
        sdp::Processor::loadDelayMsForTests = 0;
        CHECK (p->waitForLoads (20000));
    }
    overwriteWithOtherAudio (a, 123);                                     // the source file is replaced later
    auto check = [&] (const char* what, const std::function<bool (sdp::Processor&)>& apply)
    {
        auto p2 = makeProc();
        CHECK (apply (*p2));
        CHECK (p2->waitForLoads (20000));
        const auto s = p2->getLayerStates()[0][0];
        sdt::note (juce::String (what) + "_status", sd::statusText (s.status) + (layerPending (s) ? " (pending)" : ""));
        CHECK (s.status != SampleStatus::Ok || layerPending (s));          // changed audio is never silently verified
    };
    check ("preset", [&] (sdp::Processor& q) { juce::String e; return q.loadPadPreset (0, preset, false, e); });
    check ("clipboard", [&] (sdp::Processor& q) { juce::String e; return q.pastePadText (0, clip, false, e); });
}

#if ! JUCE_WINDOWS
// GPT-BETA-07 (+ CLAUDE-V021-02): a collect that cannot write its kit file fails, and the active kit and the existing
// kit file stay as they were
TEST (host, v021_beta07_failed_collect_over_an_existing_kit_keeps_everything)
{
    auto smp = sdt::writeWav ("v021_col.wav", { sdt::noiseBurst (4800, 61) }, 48000, 16);
    auto p = makeProc();
    p->assignFiles ({ smp.getFullPathName(), smp.getFullPathName() }, 0, false); CHECK (p->waitForLoads (10000));
    const auto folder = sdt::tempDir().getChildFile ("v021_collect_host"); folder.deleteRecursively();
    CollectReport r0; juce::String e0;
    CHECK (p->collectKit (folder, r0, e0));
    const auto kitFile = r0.kitFile; const auto before = kitFile.loadFileAsString();
    p->editKit ([] (Kit& k) { k.pads[1].name = juce::String::repeatedString ("long name ", 600); });   // a bigger kit file
    CHECK (p->waitForLoads (10000));
    struct rlimit old {}; getrlimit (RLIMIT_FSIZE, &old);
    auto oldSig = std::signal (SIGXFSZ, SIG_IGN);
    struct rlimit small = old; small.rlim_cur = (rlim_t) before.length() + 512; setrlimit (RLIMIT_FSIZE, &small);
    CollectReport r1; juce::String e1;
    const bool ok = p->collectKit (folder, r1, e1);
    setrlimit (RLIMIT_FSIZE, &old); std::signal (SIGXFSZ, oldSig);
    CHECK (p->waitForLoads (10000));
    sdt::note ("collect_ok", ok); sdt::note ("error", e1);
    CHECK (! ok);
    CHECK (kitFile.loadFileAsString() == before);                                         // the old kit file is intact
    CHECK (p->getKit().pads[1].name.startsWith ("long name") && p->getKit().pads[0].layers.size() == 1);   // active kit unchanged
}
#endif

// GPT-BETA-13: an edit racing a host state restore never leaves an undo step that brings the pre-restore kit back,
// and the mirrored parameters always match the kit
TEST (host, v021_beta13_edit_racing_a_host_restore_never_leaves_a_stale_undo_step)
{
    auto smp = sdt::writeWav ("v021_race.wav", { sdt::noiseBurst (4800, 62) }, 48000, 16);
    juce::MemoryBlock stB;
    {
        auto q = makeProc(); q->assignFiles ({ smp.getFullPathName() }, 0, false); CHECK (q->waitForLoads (10000));
        q->editKit ([] (Kit& k) { k.name = "B"; k.pads[0].levelDb = -12; });
        q->getStateInformation (stB);
    }
    auto p = makeProc(); p->assignFiles ({ smp.getFullPathName() }, 0, false); CHECK (p->waitForLoads (10000));
    p->editKit ([] (Kit& k) { k.name = "A"; });
    std::atomic<int> paused { 0 }, release { 0 };
    sdp::Processor::duringSetStateForTests = [&]
    {
        paused = 1;
        const auto end = juce::Time::getMillisecondCounter() + 1500;
        while (release.load() == 0 && juce::Time::getMillisecondCounter() < end) juce::Thread::sleep (1);
    };
    std::thread restore ([&] { p->setStateInformation (stB.getData(), (int) stB.getSize()); });
    while (paused.load() == 0) juce::Thread::sleep (1);
    std::thread edit ([&] { p->editKit ([] (Kit& k) { k.pads[0].levelDb = -3; k.pads[0].name = "edited"; }); });
    juce::Thread::sleep (300);                                          // the edit runs (or waits) while the restore is paused
    release = 1;
    restore.join(); edit.join();
    sdp::Processor::duringSetStateForTests = nullptr;
    CHECK (p->waitForLoads (10000));
    const auto k = p->getKit();
    sdt::note ("kit_after", k.name + " / pad name " + k.pads[0].name);
    CHECK (k.name == "B");                                               // the restore is never lost
    const float lvl = p->params().getRawParameterValue (sdp::padParamId (0, "level"))->load();
    sdt::note ("level_param", lvl); sdt::note ("level_kit", k.pads[0].levelDb);
    if (p->canUndo())
    {
        CHECK (p->undo()); CHECK (p->waitForLoads (10000));
        sdt::note ("kit_after_undo", p->getKit().name);
        CHECK (p->getKit().name == "B");                                 // never back to the pre-restore kit "A"
    }
    Kit pk = p->getKit();
    CHECK (std::abs (p->params().getRawParameterValue (sdp::padParamId (0, "level"))->load() - (float) pk.pads[0].levelDb) < 0.01f);
}

#ifdef SD_PROCESSOR_V021
// R3-01 decision: "Stop all sounds" fades every voice out within the 5 ms fade, one-shots included
TEST (host, v021_stop_all_sounds_silences_everything_within_the_fade)
{
    auto smp = sdt::writeWav ("v021_stop.wav", { sdt::sine (96000, 200, 48000, 0.5f) }, 48000, 24);
    auto p = makeProc (48000, 256);
    p->assignFiles ({ smp.getFullPathName(), smp.getFullPathName() }, 0, false); CHECK (p->waitForLoads (10000));
    juce::AudioBuffer<float> buf (p->getTotalNumOutputChannels(), 256);
    juce::MidiBuffer midi; midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 0); midi.addEvent (juce::MidiMessage::noteOn (1, 37, (juce::uint8) 100), 0);
    p->processBlock (buf, midi); midi.clear();
    for (int i = 0; i < 4; ++i) p->processBlock (buf, midi);
    CHECK (buf.getMagnitude (0, 0, 256) > 0.3f);                         // two long one-shots ringing
    p->stopAllSounds();
    p->processBlock (buf, midi);                                         // the 5 ms fade (240 samples) happens here
    CHECK (buf.getMagnitude (0, 240, 16) < 1e-6f);
    p->processBlock (buf, midi);
    CHECK (buf.getMagnitude (0, 0, 256) == 0.0f);
}

// GPT review §7: serious problems are shown in every view, not only inside Routing › Checks
TEST (ui, v021_problem_badge_is_visible_in_the_kit_view)
{
    juce::ScopedJuceInitialiser_GUI gui;
    auto smp = sdt::writeWav ("v021_badge.wav", { sdt::noiseBurst (4800, 63) }, 48000, 16);
    auto p = makeProc();
    p->assignFiles ({ smp.getFullPathName() }, 0, false); CHECK (p->waitForLoads (10000));
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->showView (0); e->refreshForShots();
    CHECK (e->seriousProblemCount() == 0);
    p->editKit ([] (Kit& k) { k.pads[0].output = 5; }); CHECK (p->waitForLoads (5000));
    auto lay = p->getBusesLayout(); lay.outputBuses.getReference (5) = juce::AudioChannelSet::disabled(); CHECK (p->setBusesLayout (lay));
    e->refreshForShots();
    sdt::note ("badge", e->problemBadgeText());
    CHECK (e->seriousProblemCount() == 1 && e->problemBadgeText().contains ("OFF"));
}
#endif
