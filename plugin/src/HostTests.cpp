// Host harness: drives the real sdp::Processor like a host does (T-ID-1 model part, state recall, missing/changed samples,
// buses, lifecycle, bypass, offline, allocation/lock detection on the whole processBlock).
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
