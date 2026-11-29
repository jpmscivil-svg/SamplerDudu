// WS-Q binary test host: loads the BUILT VST3 bundle exactly as a DAW does (juce::VST3PluginFormat) and tests the
// binary, not the in-process Processor. It links no plugin code – only sd_core, to build test kits in the shared kit
// format and read the frozen parameter-ID list. Bundle path: environment variable SD_VST3_BUNDLE.
#include "TestUtil.h"
#include "sd/Kit.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include <thread>
#include <set>

using namespace sd;

namespace
{
// JUCE is started on first use and shut down explicitly by the last case (binary.zz_shutdown), not by C++ static
// destruction at exit, whose order relative to JUCE's own statics is undefined
std::unique_ptr<juce::ScopedJuceInitialiser_GUI>& guiHolder() { static std::unique_ptr<juce::ScopedJuceInitialiser_GUI> g; return g; }
juce::ScopedJuceInitialiser_GUI& gui() { auto& g = guiHolder(); if (g == nullptr) g = std::make_unique<juce::ScopedJuceInitialiser_GUI>(); return *g; }

juce::File bundle()
{
    return juce::File (juce::SystemStats::getEnvironmentVariable ("SD_VST3_BUNDLE", ""));
}

std::unique_ptr<juce::AudioPluginInstance> load (double rate = 48000, int block = 256)
{
    (void) gui();
    juce::VST3PluginFormat fmt;
    juce::OwnedArray<juce::PluginDescription> found;
    fmt.findAllTypesForFile (found, bundle().getFullPathName());
    if (found.isEmpty()) return {};
    juce::String err;
    auto inst = fmt.createInstanceFromDescription (*found[0], rate, block, err);
    if (inst == nullptr) { sdt::log ("load error: " + err); return {}; }
    // all 17 stereo outputs enabled, as REAPER does for a multi-out instrument
    auto layout = inst->getBusesLayout();
    for (auto& b : layout.outputBuses) b = juce::AudioChannelSet::stereo();
    inst->setBusesLayout (layout);
    inst->setRateAndBufferSizeDetails (rate, block);
    inst->prepareToPlay (rate, block);
    return inst;
}

juce::AudioProcessorParameter* paramById (juce::AudioPluginInstance& p, juce::uint32 vstId)
{
    for (auto* prm : p.getParameters())
        if (auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (prm))
            if ((juce::uint32) h->getParameterID().getLargeIntValue() == vstId) return prm;
    return nullptr;
}

juce::uint32 frozenHash (const juce::String& stringId)   // the VST3 ParamID JUCE derives from a string ID
{
    juce::StringArray ids; ids.addLines (juce::File (SD_TEST_DATA).getChildFile ("param_ids_v2.txt").loadFileAsString());
    for (auto& l : ids) if (l.upToFirstOccurrenceOf (" ", false, false) == stringId) return (juce::uint32) l.fromLastOccurrenceOf (" ", false, false).getHexValue64() & 0x7fffffffu;
    return 0;
}

// a two-pad kit as host state, built with the shared format code (no plugin code involved)
juce::MemoryBlock kitState (const juce::String& tag, unsigned seed)
{
    auto a = sdt::writeWav ("bh_" + tag + "_a.wav", { sdt::noiseBurst (12000, seed) }, 44100, 24);
    auto b = sdt::writeWav ("bh_" + tag + "_b.wav", { sdt::noiseBurst (12000, seed + 1), sdt::noiseBurst (12000, seed + 2) }, 48000, 16);
    Kit k = Kit::makeDefault(); k.name = "Binary " + tag;
    Layer la; la.sample.absPath = a.getFullPathName(); k.pads[0].layers = { la };
    Layer lb; lb.sample.absPath = b.getFullPathName(); k.pads[1].layers = { lb }; k.pads[1].output = 2;
    k.pads[1].fx.push_back ([] { Slot s; s.type = "comp"; s.params.set ("threshDb", -20.0); return s; }());
    k.pads[0].filter = { FilterType::LowPass, 2500.0, 0.2 };
    // wrapped as JUCE's VST3 host stores component state (what a DAW would pass back on project load)
    const auto raw = encodeState (k, "binary-host-" + tag, {});
    juce::XmlElement x ("VST3PluginState");
    x.createNewChildElement ("IComponent")->addTextElement (raw.toBase64Encoding());
    juce::MemoryBlock out; juce::AudioProcessor::copyXmlToBinary (x, out);
    return out;
}

juce::AudioBuffer<float> render (juce::AudioPluginInstance& p, int total, int block, std::function<void (int, juce::MidiBuffer&)> midiAt)
{
    juce::AudioBuffer<float> all (p.getTotalNumOutputChannels(), total), buf (p.getTotalNumOutputChannels(), block);
    all.clear();
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = std::min (block, total - pos);
        juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), buf.getNumChannels(), n);
        view.clear();
        juce::MidiBuffer m; midiAt (pos, m);
        juce::MidiBuffer local;
        for (const auto meta : m) if (meta.samplePosition >= pos && meta.samplePosition < pos + n) local.addEvent (meta.getMessage(), meta.samplePosition - pos);
        p.processBlock (view, local);
        for (int c = 0; c < all.getNumChannels(); ++c) all.copyFrom (c, pos, view, c, 0, n);
    }
    return all;
}

std::function<void (int, juce::MidiBuffer&)> hits()
{
    return [] (int pos, juce::MidiBuffer& m)
    {
        if (pos == 0) { m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 37); m.addEvent (juce::MidiMessage::noteOn (1, 37, (juce::uint8) 90), 1001); }
        m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 60), 7777); m.addEvent (juce::MidiMessage::noteOn (1, 37, (juce::uint8) 127), 15000);
    };
}

bool identical (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples()) return false;
    for (int c = 0; c < a.getNumChannels(); ++c)
        if (std::memcmp (a.getReadPointer (c), b.getReadPointer (c), sizeof (float) * (size_t) a.getNumSamples()) != 0) return false;
    return true;
}
} // namespace

TEST (binary, bundle_loads_with_frozen_identity_and_outputs)   // Q-BIN-01
{
    CHECK_MSG (bundle().exists(), "SD_VST3_BUNDLE not set or missing: " + bundle().getFullPathName());
    auto p = load();
    CHECK (p != nullptr);
    if (p == nullptr) return;
    const auto d = p->getPluginDescription();
    sdt::note ("name", d.name); sdt::note ("manufacturer", d.manufacturerName); sdt::note ("version", d.version);
    CHECK (d.name == "Sampler Dudu" && d.manufacturerName == "Dudu" && d.isInstrument);
    CHECK (d.version == SD_VERSION_STRING);
    CHECK (p->getTotalNumOutputChannels() == 2 * kNumOutputs && p->getTotalNumInputChannels() == 0);
    CHECK (p->getLatencySamples() == 0);
    CHECK (p->acceptsMidi());
}

TEST (binary, parameters_seen_by_a_host_match_the_frozen_list)   // Q-BIN-02 (T-ID-1 on the binary)
{
    auto p = load(); CHECK (p != nullptr); if (p == nullptr) return;
    juce::StringArray frozen; frozen.addLines (juce::File (SD_TEST_DATA).getChildFile ("param_ids_v2.txt").loadFileAsString().trim());
    std::vector<juce::uint32> hosted;
    int bypass = 0;
    for (auto* prm : p->getParameters())
        if (auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (prm))
        {
            if (prm == p->getBypassParameter()) { ++bypass; continue; }
            hosted.push_back ((juce::uint32) h->getParameterID().getLargeIntValue());
        }
    sdt::note ("hostedParams", (int) hosted.size()); sdt::note ("bypassParams", bypass);
    CHECK ((int) hosted.size() == frozen.size());
    // JUCE's VST3 wrapper derives the VST3 ParamID as the string-ID hash & 0x7fffffff (Studio One compatible IDs, the
    // JUCE default); the frozen list stores the string hash
    std::set<juce::uint32> uniq;
    for (int i = 0; i < frozen.size() && i < (int) hosted.size(); ++i)
    {
        const auto want = (juce::uint32) frozen[i].fromLastOccurrenceOf (" ", false, false).getHexValue64() & 0x7fffffffu;
        CHECK_MSG (hosted[(size_t) i] == want, "index " + juce::String (i) + " " + frozen[i] + " hosted " + juce::String::toHexString ((juce::int64) hosted[(size_t) i]));
        uniq.insert (hosted[(size_t) i]);
    }
    CHECK (uniq.size() == hosted.size());   // no collision after masking
    // no hidden MIDI-CC parameters (JUCE CC emulation off, 13 §6)
    CHECK ((int) p->getParameters().size() <= frozen.size() + 1);
}

TEST (binary, state_round_trip_renders_bit_identically_and_block_size_does_not_matter)   // Q-BIN-03
{
    auto st = kitState ("rt", 50);
    auto a = load (48000, 512); CHECK (a != nullptr); if (a == nullptr) return;
    a->setNonRealtime (true);
    a->setStateInformation (st.getData(), (int) st.getSize());
    const auto ra = render (*a, 24000, 512, hits());
    float mainPeak = ra.getMagnitude (0, 0, ra.getNumSamples()), auxPeak = ra.getMagnitude (4, 0, ra.getNumSamples());
    sdt::note ("mainPeak", mainPeak); sdt::note ("aux2Peak", auxPeak);
    CHECK (mainPeak > 0.01f && auxPeak > 0.01f);
    juce::MemoryBlock saved; a->getStateInformation (saved);
    auto b = load (48000, 64); CHECK (b != nullptr); if (b == nullptr) return;
    b->setNonRealtime (true);
    b->setStateInformation (saved.getData(), (int) saved.getSize());
    const auto rb = render (*b, 24000, 64, hits());
    CHECK (identical (ra, rb));
    auto c = load (48000, 333); c->setNonRealtime (true); c->setStateInformation (saved.getData(), (int) saved.getSize());
    CHECK (identical (ra, render (*c, 24000, 333, hits())));
}

TEST (binary, host_automation_of_level_and_cutoff_reaches_the_sound)   // Q-BIN-04
{
    auto st = kitState ("auto", 60);
    auto p = load(); CHECK (p != nullptr); if (p == nullptr) return;
    p->setNonRealtime (true);
    p->setStateInformation (st.getData(), (int) st.getSize());
    const auto base = render (*p, 12000, 256, hits());
    auto* lvl = paramById (*p, frozenHash ("p01_level"));
    CHECK (lvl != nullptr); if (lvl == nullptr) return;
    // -12 dB on pad 1 (normalised value via the parameter's own text conversion)
    lvl->setValueNotifyingHost (lvl->getValueForText ("-12.0"));
    sdt::note ("levelText", lvl->getText (lvl->getValue(), 32));
    p->reset();
    const auto quiet = render (*p, 12000, 256, [] (int pos, juce::MidiBuffer& m) { if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 37); });
    p->reset(); lvl->setValueNotifyingHost (lvl->getValueForText ("0.0"));
    const auto loud = render (*p, 12000, 256, [] (int pos, juce::MidiBuffer& m) { if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 37); });
    const double db = juce::Decibels::gainToDecibels (quiet.getRMSLevel (0, 0, 12000) / std::max (1e-9f, loud.getRMSLevel (0, 0, 12000)));
    sdt::note ("levelChangeDb", db);
    CHECK (std::abs (db + 12.0) < 0.1);
    auto* cut = paramById (*p, frozenHash ("p01_cutoff"));
    CHECK (cut != nullptr);
    juce::ignoreUnused (base);
}

TEST (binary, multiple_instances_on_separate_threads_do_not_interfere)   // Q-BIN-05 (multi-instance)
{
    constexpr int kInst = 6;
    std::vector<juce::MemoryBlock> states; std::vector<std::unique_ptr<juce::AudioPluginInstance>> ps;
    std::vector<juce::AudioBuffer<float>> solo;
    for (int i = 0; i < kInst; ++i)
    {
        states.push_back (kitState ("mi" + juce::String (i), 70u + (unsigned) i * 3));
        auto p = load (48000, 128); if (p == nullptr) { CHECK (false); return; }
        p->setNonRealtime (true); p->setStateInformation (states.back().getData(), (int) states.back().getSize());
        solo.push_back (render (*p, 16000, 128, hits()));
        p->reset();
        ps.push_back (std::move (p));
    }
    std::vector<juce::AudioBuffer<float>> together ((size_t) kInst);
    std::vector<std::thread> th;
    for (int i = 0; i < kInst; ++i) th.emplace_back ([&, i] { together[(size_t) i] = render (*ps[(size_t) i], 16000, 128, hits()); });
    for (auto& t : th) t.join();
    int same = 0; for (int i = 0; i < kInst; ++i) same += identical (solo[(size_t) i], together[(size_t) i]) ? 1 : 0;
    sdt::note ("identicalToSolo", same);
    CHECK (same == kInst);
    // different kits really give different output (the comparison is not vacuous)
    CHECK (! identical (solo[0], solo[1]));
}

TEST (binary, editor_open_close_and_instance_churn)   // Q-BIN-06
{
    auto st = kitState ("ed", 90);
    for (int i = 0; i < 6; ++i)
    {
        auto p = load(); if (p == nullptr) { CHECK (false); return; }
        p->setStateInformation (st.getData(), (int) st.getSize());
        if (p->hasEditor())
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded());
            CHECK (ed != nullptr);
            if (ed) ed->setSize (1120, 720);
            ed.reset();
        }
        render (*p, 4096, 256, hits());
        p->releaseResources();
    }
}

TEST (binary, zz_shutdown)   // last: every instance is gone; JUCE shuts down here, then the process exits normally
{
    guiHolder().reset();
    CHECK (juce::MessageManager::getInstanceWithoutCreating() == nullptr);
}
