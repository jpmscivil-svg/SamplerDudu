#include "Processor.h"
#include "sd/DropRules.h"
#include <set>
#include "sd/Presets.h"
#include "Editor.h"
#include "sd/RtCheck.h"
#if JUCE_WINDOWS
extern "C" __declspec (dllimport) unsigned long __stdcall GetLongPathNameW (const wchar_t*, wchar_t*, unsigned long);
#endif

namespace sdp
{
std::atomic<int> Processor::loadDelayMsForTests { 0 };
std::function<void()> Processor::afterSnapshotBuildForTests;
std::atomic<int> Processor::settleMsForTests { 0 };
std::function<void()> Processor::duringEditForTests;
std::function<void()> Processor::duringSetStateForTests;
std::function<void()> Processor::duringEditTransactionForTests;
void Processor::markUnverified (sd::Kit& k)
{   // GPT-V011-02: a reference saved without its audio identity must never get one silently later
    for (auto& p : k.pads) if (p.used) for (auto& l : p.layers) if (l.sample.pcmDigest.isEmpty()) l.sample.identityPending = true;
}
int Processor::settleTimeoutMs() const { const int t = settleMsForTests.load(); return t > 0 ? t : kStateSettleMs; }

using namespace sd;

juce::String padParamId (int pad, const char* what) { return "p" + juce::String (pad + 1).paddedLeft ('0', 2) + "_" + what; }

juce::AudioProcessor::BusesProperties Processor::buses()
{
    auto b = BusesProperties().withOutput ("Main", juce::AudioChannelSet::stereo(), true);
    for (int i = 1; i <= kNumAux; ++i) b = b.withOutput ("Out " + juce::String (i + 1), juce::AudioChannelSet::stereo(), true);
    return b;
}

juce::AudioProcessorValueTreeState::ParameterLayout Processor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto db = [] (float v, int) { return v <= -95.99f ? juce::String ("-inf dB") : juce::String (v, 1) + " dB"; };
    const juce::NormalisableRange<float> levelRange (-96.0f, 12.0f, 0.01f, 3.0f);
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { kMasterId, 1 }, "Master", levelRange, 0.0f,
                                                        juce::AudioParameterFloatAttributes().withStringFromValueFunction (db)));
    for (int p = 0; p < kV1Pads; ++p)
    {
        const auto n = "Pad " + juce::String (p + 1) + " ";
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { padParamId (p, "level"), 1 }, n + "Level", levelRange, 0.0f,
                                                            juce::AudioParameterFloatAttributes().withStringFromValueFunction (db)));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { padParamId (p, "pan"), 1 }, n + "Pan", juce::NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f,
                                                            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                                                            { return std::abs (v) < 0.005f ? juce::String ("C") : (v < 0 ? "L" : "R") + juce::String (juce::roundToInt (std::abs (v) * 100)); })));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { padParamId (p, "tune"), 1 }, n + "Tune", juce::NormalisableRange<float> (-48.0f, 48.0f, 0.01f), 0.0f,
                                                            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2) + " st"; })));
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { padParamId (p, "mute"), 1 }, n + "Mute", false));
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { padParamId (p, "solo"), 1 }, n + "Solo", false));
    }
    // v2 (beta), append-only after the frozen v1 list (13 §6): per-pad filter cutoff, then 8 macros
    const juce::NormalisableRange<float> cutRange (20.0f, 20000.0f, [] (float s, float e, float v) { return s * std::pow (e / s, v); },
                                                   [] (float s, float e, float x) { return std::log (x / s) / std::log (e / s); },
                                                   [] (float s, float e, float x) { return juce::jlimit (s, e, x); });
    for (int p = 0; p < kV1Pads; ++p)
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { padParamId (p, "cutoff"), 2 }, "Pad " + juce::String (p + 1) + " Cutoff", cutRange, 20000.0f,
                                                            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                                                            { return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; })));
    for (int m = 0; m < kNumMacros; ++m)
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { macroParamId (m), 2 }, "Macro " + juce::String (m + 1), juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f,
                                                            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100)) + "%"; })));
    return l;
}

Processor::Processor() : juce::AudioProcessor (buses()), apvts (*this, nullptr, "SamplerDudu", createLayout())
{
    EngineParamPtrs pp;
    for (int p = 0; p < kV1Pads; ++p)
        pp.pad[(size_t) p] = { apvts.getRawParameterValue (padParamId (p, "level")), apvts.getRawParameterValue (padParamId (p, "pan")),
                               apvts.getRawParameterValue (padParamId (p, "tune")), apvts.getRawParameterValue (padParamId (p, "mute")),
                               apvts.getRawParameterValue (padParamId (p, "solo")), apvts.getRawParameterValue (padParamId (p, "cutoff")) };
    for (int m = 0; m < kNumMacros; ++m) pp.macro[(size_t) m] = apvts.getRawParameterValue (macroParamId (m));
    pp.masterDb = apvts.getRawParameterValue (kMasterId);
    eng.setParams (pp);
    instanceId = juce::Uuid().toString();
    kit = Kit::makeDefault();
    startLoad (kit, true, true);
   #if SD_TEST_BUILD
    if (auto f = testDir().getChildFile ("autoload.dudukit"); f.existsAsFile())
    {
        Kit k; LoadReport rep;
        if (loadKitFile (f, k, rep)) { kitToParams (k); { const juce::ScopedLock sl (lock); kitFile = f; } startLoad (std::move (k), true, true); }
        testLog ("EVENT autoload " + f.getFullPathName() + " ok=" + juce::String ((int) rep.ok));
    }
    else if (auto z = testDir().getChildFile ("autoload.dudukitz"); z.existsAsFile())
    {   // run 4: a portable kit (provenance / cache recovery inside REAPER)
        juce::String e; const bool ok = loadKit (z, e); waitForLoads (20000);
        testLog ("EVENT autoload " + z.getFullPathName() + " ok=" + juce::String ((int) ok) + " " + e);
    }
   #endif
   #if SD_TEST_BUILD
    eng.setTransportDiagnostics (true);   // test identity only
    startTimerHz (20);                    // drain the diagnostics FIFO often enough
   #else
    startTimerHz (4);
   #endif
}

#if SD_TEST_BUILD
juce::File Processor::testDir() const
{
    return juce::File (juce::SystemStats::getEnvironmentVariable ("USERPROFILE", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName()))
        .getChildFile ("Documents").getChildFile ("SamplerDudu-M0").getChildFile ("m1");
}

void Processor::testLog (const juce::String& line) const
{
    const auto logs = testDir().getParentDirectory().getChildFile ("logs");
    logs.createDirectory();
    logs.getChildFile ("m1_test_" + instanceId.substring (0, 8) + ".log")
        .appendText (juce::Time::getCurrentTime().toISO8601 (true) + " " + line + "\n", false, false, "\n");
}

juce::String Processor::testStatsLine() const
{
    const auto& s = eng.stats();
    juce::String l;
    l << "STATS noteOns=" << (juce::int64) s.noteOns.load() << " voicesStarted=" << (juce::int64) s.voicesStarted.load() << " steals=" << (juce::int64) s.steals.load()
      << " chokes=" << (juce::int64) s.chokes.load() << " trackers=" << (juce::int64) s.trackersStarted.load() << " shortened=" << (juce::int64) s.shortened.load()
      << " overflowed=" << (juce::int64) s.overflowed.load() << " hardCuts=" << (juce::int64) s.hardCuts.load() << " maxTrackers=" << (juce::int64) s.maxActiveTrackers.load()
      << " seeks=" << (juce::int64) s.seeks.load() << " loopWraps=" << (juce::int64) s.loopWraps.load() << " starts=" << (juce::int64) s.starts.load()
      << " stops=" << (juce::int64) s.stops.load() << " staleFades=" << (juce::int64) s.staleFades.load() << " lifecycleClears=" << (juce::int64) s.lifecycleClears.load()
      << " bypassFades=" << (juce::int64) s.bypassFades.load() << " missingHits=" << (juce::int64) s.missingSampleHits.load() << " rrResets=" << (juce::int64) s.rrResets.load()
      << " loopWrapsViaReset=" << (juce::int64) s.loopWrapsViaReset.load() << " seeksViaReset=" << (juce::int64) s.seeksViaReset.load()
      << " startsViaReset=" << (juce::int64) s.startsViaReset.load() << " stalePublishDropped=" << (juce::int64) s.stalePublishDropped.load()
      << " highRatioVoices=" << (juce::int64) s.highRatioVoices.load() << " discardedOutputVoices=" << (juce::int64) s.discardedOutputVoices.load()
      << " resetsCuttingAudio=" << (juce::int64) s.resetsCuttingAudio.load() << " diagDropped=" << (juce::int64) s.diagDropped.load() << " srcKernel=" << sd::srcKernelName()
      << " maintCalls=" << (juce::int64) maintenanceCost.calls.load() << " maintSumUs=" << juce::String (maintenanceCost.sumUs.load(), 1) << " maintMaxUs=" << juce::String (maintenanceCost.maxUs.load(), 1)
      << " editorCalls=" << (juce::int64) editorTimerCost.calls.load() << " editorSumUs=" << juce::String (editorTimerCost.sumUs.load(), 1) << " editorMaxUs=" << juce::String (editorTimerCost.maxUs.load(), 1)
      << " voicesNow=" << eng.activeVoices() << " calls=" << (juce::int64) cbStats.calls.load() << " offlineCalls=" << (juce::int64) cbStats.offlineCalls.load()
      << " misses=" << (juce::int64) cbStats.deadlineMisses.load() << " maxUs=" << juce::String (cbStats.maxUs.load(), 1)
      << " meanUs=" << juce::String (cbStats.calls.load() - cbStats.offlineCalls.load() > 0 ? cbStats.sumUs.load() / (double) (cbStats.calls.load() - cbStats.offlineCalls.load()) : 0.0, 2)
      << " block=" << cbStats.lastBlock.load()
      << " p99=" << juce::String (cbStats.percentile (99), 2) << " p999=" << juce::String (cbStats.percentile (99.9), 2)
      << " sub=" << subBlock << " subCalls=" << (juce::int64) subStats.calls.load() << " subMisses=" << (juce::int64) subStats.deadlineMisses.load()
      << " subMaxUs=" << juce::String (subStats.maxUs.load(), 1) << " subMeanUs=" << juce::String (subStats.calls.load() > 0 ? subStats.sumUs.load() / (double) subStats.calls.load() : 0.0, 2) << " subP99=" << juce::String (subStats.percentile (99), 2) << " subP999=" << juce::String (subStats.percentile (99.9), 2);
    return l;
}
#endif

Processor::~Processor()
{
    stopTimer();
   #if SD_TEST_BUILD
    testLog ("FINAL " + testStatsLine());
    testLog ("CALLBACKS " + cbStats.report().replace ("\n", " | "));
   #endif
    cancelPendingUpdate();
    pool.removeAllJobs (true, 10000);
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }

bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l.outputBuses.isEmpty() || l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    for (int i = 1; i < l.outputBuses.size(); ++i)
        if (! l.outputBuses[i].isDisabled() && l.outputBuses[i] != juce::AudioChannelSet::stereo()) return false;
    return l.inputBuses.isEmpty();
}

void Processor::prepareToPlay (double sr, int maxBlock)
{
    rate = sr;
    eng.prepare (sr, maxBlock);
    cbStats.prevStartMs = -1;
   #if SD_TEST_BUILD
    subBlock = 0;
    if (auto f = testDir().getChildFile ("bench.txt"); f.existsAsFile())
        subBlock = juce::jlimit (0, 4096, f.loadFileAsString().fromFirstOccurrenceOf ("sub=", false, false).getIntValue());
    testLog ("EVENT prepare srcKernel=" + juce::String (sd::srcKernelName()) + " rate=" + juce::String (sr) + " maxBlock=" + juce::String (maxBlock) + " sub=" + juce::String (subBlock) + " nonRealtime=" + juce::String ((int) nonRealtime.load()));
   #endif
}

void Processor::releaseResources()
{
    eng.releaseResources();
   #if SD_TEST_BUILD
    testLog ("EVENT releaseResources " + testStatsLine());
   #endif
}
void Processor::reset() { eng.lifecycleReset(); }

void Processor::setNonRealtime (bool nr) noexcept
{
    const bool was = nonRealtime.exchange (nr);
    juce::AudioProcessor::setNonRealtime (nr);
    eng.setOffline (nr);
    if (was != nr) eng.lifecycleReset();   // offline render start/end (spec 13 §4.8)
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    sd::rt::ScopedRealtime rtScope;   // allocation/lock detector covers the whole callback (test builds)
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    const int n = buffer.getNumSamples();
    Transport t;
    t.wallClockMs = t0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto ts = pos->getTimeInSamples()) { t.hasPosition = true; t.timeInSamples = *ts; }
            t.playing = pos->getIsPlaying(); t.looping = pos->getIsLooping();
            if (auto ppq = pos->getPpqPosition()) { t.hasPpq = true; t.ppq = *ppq; }
            if (auto bpm = pos->getBpm()) t.bpm = *bpm;
            if (auto lp = pos->getLoopPoints()) { t.hasLoop = true; t.loopStartPpq = lp->ppqStart; t.loopEndPpq = lp->ppqEnd; }
        }
    std::array<float*, kNumOutputs> L {}, R {};
    auto main = getBusBuffer (buffer, false, 0);
    L[0] = main.getWritePointer (0); R[0] = main.getWritePointer (1);
    for (int o = 1; o < kNumOutputs; ++o)
    {
        L[(size_t) o] = nullptr; R[(size_t) o] = nullptr;   // disabled output: its pads are silent, never sent to main (GPT-M1-09)
        if (o < getBusCount (false))
            if (auto* bus = getBus (false, o); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0)
            {
                auto b = getBusBuffer (buffer, false, o);
                L[(size_t) o] = b.getWritePointer (0); R[(size_t) o] = b.getNumChannels() > 1 ? b.getWritePointer (1) : L[(size_t) o];
            }
    }
   #if SD_TEST_BUILD
    // test identity only (run 4): a note-on on MIDI channel 16, note 0, velocity 127 presses "Stop all sounds", so
    // REAPER renders can test it (REAPER delivers no CCs to this VST3 - R3-01 - so a CC cannot be used)
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.getChannel() == 16 && m.isNoteOn() && m.getNoteNumber() == 0 && m.getVelocity() == 127) eng.stopAllSounds();
    }
    if (subBlock > 0 && n > subBlock)
    {   // test identity: time each 64-sample (configurable) piece separately – a per-call CPU measure, not a device measure
        std::array<float*, kNumOutputs> sl {}, sr2 {};
        for (int k = 0; k < n; k += subBlock)
        {
            const int m = juce::jmin (subBlock, n - k);
            for (int o = 0; o < kNumOutputs; ++o) { sl[(size_t) o] = L[(size_t) o] != nullptr ? L[(size_t) o] + k : nullptr; sr2[(size_t) o] = R[(size_t) o] != nullptr ? R[(size_t) o] + k : nullptr; }
            Transport ts = t; ts.timeInSamples += k; ts.wallClockMs = juce::Time::getMillisecondCounterHiRes();
            if (ts.hasPpq) ts.ppq += (double) k / rate * t.bpm / 60.0;
            const double s0 = ts.wallClockMs;
            eng.process (sl.data(), sr2.data(), m, midi, ts, k, k + m >= n ? std::numeric_limits<int>::max() : k + m);
            subStats.record (s0, (juce::Time::getMillisecondCounterHiRes() - s0) * 1000.0, m, rate, false);
        }
    }
    else
   #endif
    eng.process (L.data(), R.data(), n, midi, t);
    midi.clear();
    cbStats.record (t0, (juce::Time::getMillisecondCounterHiRes() - t0) * 1000.0, n, rate, nonRealtime.load (std::memory_order_relaxed));
}

void Processor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    std::array<float*, kNumOutputs> L {}, R {};
    auto main = getBusBuffer (buffer, false, 0);
    L[0] = main.getWritePointer (0); R[0] = main.getWritePointer (1);
    for (int o = 1; o < kNumOutputs; ++o) { L[(size_t) o] = L[0]; R[(size_t) o] = R[0]; }
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, buffer.getNumSamples());
    eng.processBypassed (L.data(), R.data(), buffer.getNumSamples());
    midi.clear();
}

// ------------------------------------------------------------------------------------------------ params <-> kit
void Processor::setParamFromKit (const juce::String& id, float v)
{
    auto* p = apvts.getParameter (id);
    if (p == nullptr) return;
    const float n = p->convertTo0to1 (v);
    const juce::ScopedLock stl (stateLock);   // recursive: only to read txnDepth
    if (txnDepth == 0) { p->setValueNotifyingHost (n); return; }
    p->setValue (n);                          // the value is part of this transaction ...
    if (std::find (deferredNotify.begin(), deferredNotify.end(), p) == deferredNotify.end()) deferredNotify.push_back (p);   // ... the host hears of it after
}

void Processor::kitToParams (const Kit& k)
{
    auto set = [this] (const juce::String& id, float v) { setParamFromKit (id, v); };
    set (kMasterId, (float) k.masterDb);
    for (int p = 0; p < kV1Pads; ++p)
    {
        const auto& pd = k.pads[(size_t) p];
        set (padParamId (p, "level"), (float) pd.levelDb); set (padParamId (p, "pan"), (float) pd.pan); set (padParamId (p, "tune"), (float) pd.tuneSemis);
        set (padParamId (p, "mute"), pd.mute ? 1.0f : 0.0f); set (padParamId (p, "solo"), pd.solo ? 1.0f : 0.0f);
        set (padParamId (p, "cutoff"), (float) pd.filter.cutoffHz);
    }
    for (int m = 0; m < kNumMacros; ++m) set (macroParamId (m), (float) k.macros[(size_t) m].value);
}

void Processor::paramsToKit (Kit& k) const
{
    // the parameter's own value (set inside a state transaction even when the host notification - which also updates
    // the APVTS raw copy - is still deferred: GPT-V021-06)
    auto get = [this] (const juce::String& id) { auto* p = apvts.getParameter (id); return p->convertFrom0to1 (p->getValue()); };
    k.masterDb = get (kMasterId);
    for (int p = 0; p < kV1Pads; ++p)
    {
        auto& pd = k.pads[(size_t) p];
        pd.levelDb = get (padParamId (p, "level")); pd.pan = get (padParamId (p, "pan")); pd.tuneSemis = get (padParamId (p, "tune"));
        pd.mute = get (padParamId (p, "mute")) > 0.5f; pd.solo = get (padParamId (p, "solo")) > 0.5f;
        // the skewed range does not round-trip a stored value exactly: keep the kit's value unless the parameter really moved
        const double c = get (padParamId (p, "cutoff"));
        if (std::abs (c - pd.filter.cutoffHz) > 1e-4 * pd.filter.cutoffHz) pd.filter.cutoffHz = c;
    }
    for (int m = 0; m < kNumMacros; ++m)
    {
        const double v = get (macroParamId (m));
        if (std::abs (v - k.macros[(size_t) m].value) > 1e-6) k.macros[(size_t) m].value = v;
    }
}

// ------------------------------------------------------------------------------------------------ loading
Processor::LoadResult Processor::runLoad (Kit k, std::uint64_t gen, bool verifyAll, juce::File kitDir, juce::Array<juce::File> search,
                                          std::map<juce::String, std::shared_ptr<const SampleData>> reuse)
{
    LoadResult r; r.generation = gen;
    if (const int d = loadDelayMsForTests.load(); d > 0) juce::Thread::sleep (d);   // host tests only (slow disk)
    r.data.resize (kMaxPads); r.states.resize (kMaxPads);
    // GPT-V021-03: a sample extracted from a portable kit whose cached copy is gone is re-extracted from its archive
    // (once per archive per load)
    std::map<juce::String, std::map<juce::String, juce::File>> restored; std::map<juce::String, juce::String> restoreErr;
    std::map<juce::String, juce::StringArray> damagedIn;
    for (int p = 0; p < kMaxPads; ++p)
    {
        auto& pd = k.pads[(size_t) p];
        if (! pd.used) continue;
        r.data[(size_t) p].resize (pd.layers.size()); r.states[(size_t) p].resize (pd.layers.size());
        for (size_t li = 0; li < pd.layers.size(); ++li)
        {
            auto& ref = pd.layers[li].sample;
            auto& st = r.states[(size_t) p][li];
            const auto key = ref.absPath + "|" + ref.pcmDigest;
            if (! verifyAll && ref.pcmDigest.isNotEmpty() && ! ref.identityPending)
                if (auto it = reuse.find (key); it != reuse.end() && it->second != nullptr)
                { r.data[(size_t) p][li] = it->second; st.status = SampleStatus::Ok; st.file = ref.absPath; continue; }
            auto rr = resolveSample (ref, kitDir, search);
            if (rr.status == SampleStatus::Missing && ref.originArchive.isNotEmpty() && ref.originEntry.isNotEmpty())
            {
                if (! restored.count (ref.originArchive))
                    restored[ref.originArchive] = restoreArchiveEntries (ref.originArchive, userDataDir().getChildFile ("Monolith cache"), restoreErr[ref.originArchive], &damagedIn[ref.originArchive]);
                const auto& m = restored[ref.originArchive];
                if (auto it = m.find (ref.originEntry); it != m.end())
                {
                    auto copy = ref; copy.absPath = it->second.getFullPathName();
                    auto r2 = resolveSample (copy, kitDir, search);
                    if (r2.status == SampleStatus::Ok) { rr = std::move (r2); rr.decoded.message = {}; }
                }
                else if (damagedIn[ref.originArchive].contains (ref.originEntry))
                {   // GPT-V022-05: say exactly what it is
                    st.archiveDamaged = true;
                    rr.decoded.message = "damaged inside the portable kit " + juce::File (ref.originArchive).getFileName() + " and no verified copy is left - silent";
                }
                else if (restoreErr[ref.originArchive].isNotEmpty()) rr.decoded.message = "could not be restored from its portable kit: " + restoreErr[ref.originArchive];
            }
            st.status = rr.status; st.message = rr.decoded.message; st.file = rr.file.getFullPathName(); st.unverified = rr.decoded.unverified;
            if (rr.status == SampleStatus::Ok)
            {
                r.data[(size_t) p][li] = rr.decoded.data;
                if (rr.file.getFullPathName() != ref.absPath)
                    st.message = "found at " + rr.file.getFullPathName();
                ref.absPath = rr.file.getFullPathName();
                if (ref.identityPending)
                {   // GPT-V011-02: saved before its identity was known – play it, never record its digest silently
                    st.identityPending = true;
                    st.message = "audio identity was not recorded when this was saved (sample still loading) – check it is the right sample, then Accept audio";
                }
                else
                {
                    ref.pcmDigest = rr.decoded.fp.digest; ref.fileHash = rr.decoded.fileHash;
                    ref.frames = rr.decoded.frames; ref.rate = rr.decoded.rate; ref.channels = rr.decoded.fileChannels;
                }
            }
            else if (rr.status == SampleStatus::Changed)
                st.message = "the file's audio differs from the audio saved in the kit – not used. Accept it or locate the original.";
            else if (rr.status == SampleStatus::Missing)
                st.message = "not found (tried " + juce::String (rr.tried.size()) + " locations)" + (st.message.isNotEmpty() ? " - " + st.message : juce::String());
        }
    }
    r.kit = std::move (k);
    return r;
}

void Processor::startLoad (Kit k, bool verifyAll, bool synchronous) { startLoadImpl (&k, nullptr, verifyAll, synchronous); }

void Processor::startEdit (const std::function<void (Kit&)>& change) { startLoadImpl (nullptr, &change, false, false); }

void Processor::startLoadImpl (Kit* given, const std::function<void (Kit&)>* change, bool verifyAll, bool synchronous)
{
    std::map<juce::String, std::shared_ptr<const SampleData>> reuse;
    juce::File kitDir; juce::Array<juce::File> search;
    std::uint64_t gen;
    Kit k;
    {
        const juce::ScopedLock sl (lock);
        if (given != nullptr) k = std::move (*given);
        else
        {   // GPT-V011-03: an edit is read-modify-write of the CURRENT kit under the lock, so concurrent edits (or an
            // edit racing a host state restore) are applied one after the other and none is lost
            k = kit;
            (*change) (k);
            if (duringEditForTests) duringEditForTests();
            // apply synchronously when every sample is already in memory (no file access), otherwise in the background
            bool allInMemory = pendingJobs.load() == 0;
            std::map<juce::String, bool> have;
            for (int p = 0; p < kMaxPads && p < (int) data.size(); ++p)
                for (size_t li = 0; li < data[(size_t) p].size() && li < liveKit.pads[(size_t) p].layers.size(); ++li)
                    if (data[(size_t) p][li] && ! liveKit.pads[(size_t) p].layers[li].sample.identityPending)
                        have[liveKit.pads[(size_t) p].layers[li].sample.absPath + "|" + liveKit.pads[(size_t) p].layers[li].sample.pcmDigest] = true;
            for (auto& pd : k.pads)
                if (pd.used)
                    for (auto& l : pd.layers)
                        if (l.sample.identityPending || ! have.count (l.sample.absPath + "|" + l.sample.pcmDigest)) allInMemory = false;
            synchronous = allInMemory;
        }
        for (int p = 0; p < kMaxPads && p < (int) data.size(); ++p)
            for (size_t li = 0; li < data[(size_t) p].size() && li < liveKit.pads[(size_t) p].layers.size(); ++li)
                if (data[(size_t) p][li] != nullptr)
                {
                    const auto& ref = liveKit.pads[(size_t) p].layers[li].sample;
                    reuse[ref.absPath + "|" + ref.pcmDigest] = data[(size_t) p][li];
                }
        kit = k;                       // the UI sees the edit immediately
        gen = ++generation;
        kitDir = kitFile.getParentDirectory();
        for (auto& f : searchFolders) search.add (juce::File (f));
        if (monolithCache != juce::File()) search.add (monolithCache);
    }
    if (synchronous) { applyLoad (runLoad (std::move (k), gen, verifyAll, kitDir, search, std::move (reuse))); return; }
    ++pendingJobs;
    pool.addJob ([this, k = std::move (k), gen, verifyAll, kitDir, search, reuse = std::move (reuse)]() mutable
    {
        auto r = runLoad (std::move (k), gen, verifyAll, kitDir, search, std::move (reuse));
        { const juce::ScopedLock sl (lock); completed.push_back (std::move (r)); }
        --pendingJobs;
        triggerAsyncUpdate();
    });
}

void Processor::handleAsyncUpdate()
{
    std::vector<LoadResult> done;
    { const juce::ScopedLock sl (lock); done.swap (completed); }
    for (auto& r : done) applyLoad (std::move (r));
}

bool Processor::waitForLoads (int timeoutMs)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    while (pendingJobs.load() > 0 && juce::Time::getMillisecondCounter() < end) juce::Thread::sleep (2);
    handleUpdateNowIfNeeded();
    handleAsyncUpdate();
    return pendingJobs.load() == 0;
}

void Processor::applyLoad (LoadResult r)
{
    {
        const juce::ScopedLock sl (lock);
        if (r.generation != generation) return;   // superseded by a newer edit or load
        // keep the newest UI-side kit fields; take the resolved sample references from the load
        kit = r.kit; liveKit = r.kit; liveRevision = r.generation;
        data = std::move (r.data); states = std::move (r.states);
    }
    publishSnapshot();
    sendChangeMessage();
}

void Processor::publishSnapshot()
{
    // Building and publishing are one step (GPT-M1-05): two threads can apply loads (message thread and a host state
    // thread). Without this lock an older snapshot built first could be published last. The snapshot also carries the
    // kit revision, and the engine refuses one older than a revision it already accepted.
    const juce::ScopedLock pl (publishLock);
    std::unique_ptr<KitSnapshot> s;
    { const juce::ScopedLock sl (lock); s = buildSnapshot (liveKit, data); s->revision = liveRevision; }
    if (afterSnapshotBuildForTests) afterSnapshotBuildForTests();
    eng.publish (std::move (s));
    eng.collectGarbage();
}

bool Processor::settleLoads (int timeoutMs)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) juce::jmax (0, timeoutMs);
    while (pendingJobs.load() > 0 && juce::Time::getMillisecondCounter() < end) juce::Thread::sleep (1);
    std::vector<LoadResult> done;
    { const juce::ScopedLock sl (lock); done.swap (completed); }
    for (auto& r : done) applyLoad (std::move (r));   // only the newest generation is applied (applyLoad)
    return pendingJobs.load() == 0;
}

bool Processor::isOutputEnabled (int o) const
{
    if (o == 0) return true;
    if (o < 0 || o >= getBusCount (false)) return false;
    auto* b = getBus (false, o);
    return b != nullptr && b->isEnabled() && b->getNumberOfChannels() > 0;
}

void Processor::timerCallback()
{
    {   // essential background maintenance: runs with the editor open or closed (GPT-M1-11 measures it separately)
        const double m0 = juce::Time::getMillisecondCounterHiRes();
        eng.collectGarbage();
        maintenanceCost.add ((juce::Time::getMillisecondCounterHiRes() - m0) * 1000.0);
    }
   #if SD_TEST_BUILD
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (now - lastLogMs > 2000) { lastLogMs = now; testLog (testStatsLine()); }
    {   // transport diagnostics (GPT-M1-08): every recorded event, one line each
        static const char* names[] = { "?", "start", "stop", "seek", "wrap", "firstAfterReset", "nearLoopEnd", "reset", "loopFlag", "wrapViaReset", "seekViaReset", "startViaReset", "stale" };
        sd::TransportEvent ev[64]; int k;
        while ((k = eng.readTransportEvents (ev, 64)) > 0)
            for (int i = 0; i < k; ++i)
            {
                const auto& e = ev[i];
                testLog ("TRANSPORT " + juce::String (names[e.kind < 13 ? e.kind : 0]) + " block=" + juce::String ((juce::int64) e.block) + " n=" + juce::String (e.n)
                         + " pos=" + juce::String (e.pos) + " expected=" + juce::String (e.expected) + " ppq=" + juce::String (e.ppq, 6)
                         + " loop=" + juce::String (e.loopStart, 4) + "-" + juce::String (e.loopEnd, 4) + " bpm=" + juce::String (e.bpm, 3)
                         + " playing=" + juce::String (e.flags & 1) + " looping=" + juce::String ((e.flags >> 1) & 1) + " hasPpq=" + juce::String ((e.flags >> 2) & 1)
                         + " hasLoop=" + juce::String ((e.flags >> 3) & 1) + " hasPos=" + juce::String ((e.flags >> 4) & 1)
                         + " cutDb=" + juce::String (e.level > 0 ? 20.0 * std::log10 ((double) e.level) : -999.0, 1));
            }
    }
   #endif
}

// ------------------------------------------------------------------------------------------------ editor API
Kit Processor::getKit() const { const juce::ScopedLock sl (lock); return kit; }
std::vector<std::vector<LayerState>> Processor::getLayerStates() const { const juce::ScopedLock sl (lock); return states; }
std::shared_ptr<const SampleData> Processor::getLayerData (int pad, int layer) const
{
    const juce::ScopedLock sl (lock);
    if (pad < 0 || pad >= (int) data.size() || layer < 0 || layer >= (int) data[(size_t) pad].size()) return {};
    return data[(size_t) pad][(size_t) layer];
}
sd::RenderPadResult Processor::renderPadToNewFile (int pad, const juce::File& target, int velocity)
{
    // GPT-BETA-05: kit and audio must be one committed revision – never a new kit with the previous sample's audio
    const StateTxn stl (*this);
    const bool settled = settleLoads (settleTimeoutMs());
    Kit k; std::vector<std::vector<std::shared_ptr<const SampleData>>> d; bool coherent;
    { const juce::ScopedLock sl (lock); coherent = settled && liveRevision == generation; k = liveKit; d = data; }
    sd::RenderPadResult refused;
    if (! coherent) { refused.error = "a sample is still loading - render again when it has loaded (nothing was written)"; return refused; }
    if (pad >= 0 && pad < kMaxPads && (size_t) pad < d.size())
        for (size_t li = 0; li < k.pads[(size_t) pad].layers.size() && li < d[(size_t) pad].size(); ++li)
        {
            const auto& ref = k.pads[(size_t) pad].layers[li].sample; const auto& sd = d[(size_t) pad][li];
            if (sd != nullptr && ref.pcmDigest.isNotEmpty() && sd->pcmDigest != ref.pcmDigest.toStdString())
            { refused.error = "layer " + juce::String ((int) li + 1) + ": the loaded audio does not match its sample reference (nothing was written)"; return refused; }
        }
    paramsToKit (k);                                   // level/pan/tune/cutoff/macros as the host parameters hold them
    sd::RenderPadOptions o; o.velocity = velocity;
    const double sr = getSampleRate(); if (sr >= 8000) o.sampleRate = sr;
    return sd::renderPadToNewFile (k, pad, d, target, o);
}
LoadReport Processor::getLastReport() const { const juce::ScopedLock sl (lock); return lastReport; }

void Processor::editKit (const std::function<void (Kit&)>& change)
{
    // GPT-V011-03: the change is applied to the current kit under the lock. BETA-H-01: fields mirrored by host parameters
    // (level, pan, tune, mute, solo, cutoff, macros, master) are first taken from the parameters, so the edit sees what
    // plays; whatever the edit changes there is then pushed to those parameters – otherwise the next save's paramsToKit
    // silently reverted it. Fields the edit did not touch are left alone (concurrent automation is not overwritten).
    // GPT-BETA-13: the whole transaction (kit, mirrored parameters, undo entry) is one step for host restores and saves:
    // stateLock is held throughout (never taken on the audio thread)
    const StateTxn stl (*this);
    Kit before, after;
    startEdit ([&] (Kit& k) { paramsToKit (k); before = k; change (k); after = k; });
    if (duringEditTransactionForTests) duringEditTransactionForTests();
    kitToParamsChanged (before, after);
    if (kitToJson (before, {}) != kitToJson (after, {}))
    {
        const juce::ScopedLock ul (undoLock);
        undoStack.push_back (std::move (before));
        if ((int) undoStack.size() > kMaxUndo) undoStack.erase (undoStack.begin());
        redoStack.clear();
    }
}

void Processor::replaceKit (Kit k)
{
    kitToParams (k);
    startLoad (std::move (k), false, false);   // samples still in memory are reused, nothing is re-verified
}

bool Processor::canUndo() const { const juce::ScopedLock ul (undoLock); return ! undoStack.empty(); }
bool Processor::canRedo() const { const juce::ScopedLock ul (undoLock); return ! redoStack.empty(); }

bool Processor::undo()
{
    const StateTxn stl (*this);   // GPT-BETA-13
    Kit cur = getKit(); paramsToKit (cur);
    Kit target;
    { const juce::ScopedLock ul (undoLock); if (undoStack.empty()) return false; target = std::move (undoStack.back()); undoStack.pop_back(); redoStack.push_back (std::move (cur)); }
    replaceKit (std::move (target));
    return true;
}

bool Processor::redo()
{
    const StateTxn stl (*this);   // GPT-BETA-13
    Kit cur = getKit(); paramsToKit (cur);
    Kit target;
    { const juce::ScopedLock ul (undoLock); if (redoStack.empty()) return false; target = std::move (redoStack.back()); redoStack.pop_back(); undoStack.push_back (std::move (cur)); }
    replaceKit (std::move (target));
    return true;
}

juce::File Processor::userDataDirForTests;
juce::File Processor::userDataDir()
{
    if (userDataDirForTests != juce::File()) return userDataDirForTests;
   #if SD_TEST_BUILD
    // test identity (isolated REAPER): its cache and data stay inside the isolated test folder
    return juce::File (juce::SystemStats::getEnvironmentVariable ("USERPROFILE", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName()))
        .getChildFile ("Documents").getChildFile ("SamplerDudu-M0").getChildFile ("m1").getChildFile ("userdata");
   #else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Sampler Dudu");
   #endif
}

void Processor::restoreMissingFromOrigins (Kit& k)
{
    std::map<juce::String, std::map<juce::String, juce::File>> m;
    for (auto& pd : k.pads)
        for (auto& l : pd.layers)
        {
            auto& s = l.sample;
            if (s.originArchive.isEmpty() || s.originEntry.isEmpty() || (s.absPath.isNotEmpty() && juce::File (s.absPath).existsAsFile())) continue;
            if (! m.count (s.originArchive)) { juce::String e; m[s.originArchive] = restoreArchiveEntries (s.originArchive, userDataDir().getChildFile ("Monolith cache"), e); }
            if (auto it = m[s.originArchive].find (s.originEntry); it != m[s.originArchive].end()) s.absPath = it->second.getFullPathName();
        }
}

bool Processor::openMonolithKit (const juce::File& f, Kit& k, LoadReport& rep)
{
    juce::File cache;
    if (! openMonolith (f, userDataDir().getChildFile ("Monolith cache"), k, rep, {}, &cache)) return false;
    // GPT-V021-03: no automatic eviction. Other instances, saved projects, kits and pad presets may still use any cached
    // sample; every sample from a portable kit records its archive and entry, so a cleared cache is restored on load.
    const juce::ScopedLock sl (lock);
    monolithCache = cache;
    return true;
}

// ------------------------------------------------------------------------------------------------ WS-B presets
bool Processor::savePadPreset (int pad, const juce::File& f, bool withRouting, juce::String& error)
{
    if (pad < 0 || pad >= kMaxPads) { error = "no such pad"; return false; }
    // GPT-BETA-06: the same identity policy as kit saves (GPT-V011-01/02): settle loads; a reference still without its
    // audio identity is written as "identity": "pending" and never becomes verified silently
    const StateTxn stl (*this);
    settleLoads (settleTimeoutMs());
    Kit k = getKit(); paramsToKit (k); markUnverified (k);
    if (! k.pads[(size_t) pad].used) { error = "the pad is empty"; return false; }
    return sd::savePadPreset (k.pads[(size_t) pad], f, withRouting, error);
}

bool Processor::loadPadPreset (int pad, const juce::File& f, bool withRouting, juce::String& error)
{
    const StateTxn stl (*this);   // GPT-V021-06
    PadPreset pp; LoadReport rep;
    if (pad < 0 || pad >= kMaxPads) { error = "no such pad"; return false; }
    if (! sd::loadPadPreset (f, pp, rep)) { error = rep.fatal; return false; }
    editKit ([&] (Kit& k) { applyPadPreset (k, pad, pp, withRouting); });
    if (! rep.padErrors.isEmpty()) error = rep.padErrors.joinIntoString ("\n");   // loaded, with notes
    return true;
}

juce::String Processor::copyPadText (int pad)
{
    if (pad < 0 || pad >= kMaxPads) return {};
    const StateTxn stl (*this);   // GPT-BETA-06 (clipboard: same policy as pad presets)
    settleLoads (settleTimeoutMs());
    Kit k = getKit(); paramsToKit (k); markUnverified (k);
    return k.pads[(size_t) pad].used ? padToClipboardText (k.pads[(size_t) pad]) : juce::String();
}

bool Processor::pastePadText (int pad, const juce::String& text, bool withRouting, juce::String& error)
{
    PadPreset pp; LoadReport rep;
    if (pad < 0 || pad >= kMaxPads) { error = "no such pad"; return false; }
    if (! padFromClipboardText (text, pp, rep)) { error = rep.fatal; return false; }
    editKit ([&] (Kit& k) { applyPadPreset (k, pad, pp, withRouting); });
    return true;
}

void Processor::copyPadToClipboard (int pad) { const auto t = copyPadText (pad); if (t.isNotEmpty()) juce::SystemClipboard::copyTextToClipboard (t); }
bool Processor::pastePadFromClipboard (int pad, bool withRouting, juce::String& error) { return pastePadText (pad, juce::SystemClipboard::getTextFromClipboard(), withRouting, error); }

bool Processor::saveFxPreset (int pad, const juce::File& f, juce::String& error)
{
    const StateTxn stl (*this);   // GPT-V021-06
    if (pad < 0 || pad >= kMaxPads) { error = "no such pad"; return false; }
    Kit k = getKit(); paramsToKit (k);
    const auto json = fxPresetToJson (fxPresetFromPad (k.pads[(size_t) pad]));
    if (! sd::writeTextFileVerified (f, json, error)) return false;   // CLAUDE-V021-02
    return true;
}

bool Processor::loadFxPreset (FxTarget target, int index, const juce::File& f, juce::String& error)
{
    const StateTxn stl (*this);   // GPT-V021-06
    FxPreset fp; LoadReport rep;
    if (! f.existsAsFile() || ! fxPresetFromJson (f.loadFileAsString(), fp, rep)) { error = rep.fatal.isNotEmpty() ? rep.fatal : "file not found"; return false; }
    if ((target == FxTarget::Pad && (index < 0 || index >= kMaxPads)) || (target == FxTarget::Bus && (index < 0 || index >= kMaxBuses))) { error = "no such target"; return false; }
    editKit ([&] (Kit& k)
    {
        if (target == FxTarget::Pad) applyFxPreset (k.pads[(size_t) index], fp);
        else if (target == FxTarget::Bus) applyFxPresetToChain (k.buses[(size_t) index].fx, fp);
        else applyFxPresetToChain (k.masterFx, fp);
    });
    return true;
}

bool Processor::saveMidiMap (const juce::File& f, juce::String& error)
{
    const StateTxn stl (*this);   // GPT-V021-06
    const auto json = midiMapToJson (midiMapFromKit (getKit(), f.getFileNameWithoutExtension()));
    if (! sd::writeTextFileVerified (f, json, error)) return false;   // CLAUDE-V021-02
    return true;
}

bool Processor::loadMidiMap (const juce::File& f, juce::String& error)
{
    const StateTxn stl (*this);   // GPT-V021-06
    MidiMap m; LoadReport rep;
    if (! f.existsAsFile() || ! midiMapFromJson (f.loadFileAsString(), m, rep)) { error = rep.fatal.isNotEmpty() ? rep.fatal : "file not found"; return false; }
    editKit ([&] (Kit& k) { applyMidiMap (k, m); });
    if (! rep.padErrors.isEmpty()) error = rep.padErrors.joinIntoString ("\n");
    return true;
}

bool Processor::applyBuiltinMidiMap (const juce::String& id, MapAssign how, juce::StringArray& unassigned)
{
    const StateTxn stl (*this);   // GPT-V021-06
    MidiMap m;
    if (! builtinMidiMap (id, getKit(), how, m, unassigned)) return false;
    editKit ([&] (Kit& k) { applyMidiMap (k, m); });
    return true;
}

bool Processor::collectKit (const juce::File& folder, CollectReport& report, juce::String& error)
{
    const StateTxn stl (*this);
    settleLoads (settleTimeoutMs());
    Kit k = getKit(); paramsToKit (k);
    restoreMissingFromOrigins (k);   // GPT-V022-04
    Kit out;
    const bool ok = sd::collectKit (k, folder, report, &out);
    // GPT-BETA-07: switch to the collected kit only if THIS collect wrote it (an older kit file there proves nothing)
    if (! report.saved) { error = report.errors.joinIntoString ("\n"); return false; }
    { const juce::ScopedLock sl (lock); kitFile = report.kitFile; readOnly = false; monolithCache = juce::File(); }
    startLoad (std::move (out), false, false);   // the same kit with new paths: undo history stays valid
    if (! ok) error = report.errors.joinIntoString ("\n");
    return true;
}

void Processor::kitToParamsChanged (const Kit& a, const Kit& b)
{
    auto set = [this] (const juce::String& id, float v) { setParamFromKit (id, v); };
    if (a.masterDb != b.masterDb) set (kMasterId, (float) b.masterDb);
    for (int p = 0; p < kV1Pads; ++p)
    {
        const auto& x = a.pads[(size_t) p]; const auto& y = b.pads[(size_t) p];
        if (x.levelDb != y.levelDb) set (padParamId (p, "level"), (float) y.levelDb);
        if (x.pan != y.pan) set (padParamId (p, "pan"), (float) y.pan);
        if (x.tuneSemis != y.tuneSemis) set (padParamId (p, "tune"), (float) y.tuneSemis);
        if (x.mute != y.mute) set (padParamId (p, "mute"), y.mute ? 1.0f : 0.0f);
        if (x.solo != y.solo) set (padParamId (p, "solo"), y.solo ? 1.0f : 0.0f);
        if (x.filter.cutoffHz != y.filter.cutoffHz) set (padParamId (p, "cutoff"), (float) y.filter.cutoffHz);
    }
    for (int m = 0; m < kNumMacros; ++m)
        if (a.macros[(size_t) m].value != b.macros[(size_t) m].value) set (macroParamId (m), (float) b.macros[(size_t) m].value);
}

void Processor::newKit()
{
    const StateTxn stl (*this);   // GPT-V021-06: kit, parameters, kit file and history change as one step
    Kit k = Kit::makeDefault();
    kitToParams (k);
    { const juce::ScopedLock sl (lock); kitFile = juce::File(); readOnly = false; lastReport = {}; monolithCache = juce::File(); }
    { const juce::ScopedLock ul (undoLock); undoStack.clear(); redoStack.clear(); }   // undo never applies the old kit's edits to the new one
    startLoad (k, true, true);
}

bool Processor::loadKit (const juce::File& f, juce::String& error)
{
    const StateTxn stl (*this);   // GPT-V021-06 (file reading happens under it, never on the audio thread)
    Kit k; LoadReport rep; juce::File from;
    if (f.hasFileExtension ("dudukitz"))
    {
        if (! openMonolithKit (f, k, rep)) { error = rep.fatal; return false; }
    }
    else
    {
        if (! loadKitWithRecovery (f, k, rep, from)) { error = rep.fatal; return false; }
        const juce::ScopedLock sl (lock); monolithCache = juce::File();
    }
    if (from != juce::File()) error = rep.padErrors[0];   // loaded from a backup: tell the user (returns true)
    kitToParams (k);
    { const juce::ScopedLock sl (lock); kitFile = f; readOnly = rep.readOnlyNewerSchema; lastReport = rep; recoveredFrom = from; }
    { const juce::ScopedLock ul (undoLock); undoStack.clear(); redoStack.clear(); }
    startLoad (std::move (k), true, false);
    return true;
}

bool Processor::saveKit (const juce::File& f, juce::String& error)
{
    // GPT-V011-01: same coherent capture as the host state – finish running sample loads first (bounded), then save the
    // committed kit; a reference still without identity is written as "identity": "pending"
    const StateTxn stl (*this);
    settleLoads (settleTimeoutMs());
    Kit k = getKit();
    paramsToKit (k);
    markUnverified (k);
    if (readOnly && f == kitFile) { error = "this kit was written by a newer version and is read-only – use Save As"; return false; }
    if (f.hasFileExtension ("dudukitz"))
    {
        restoreMissingFromOrigins (k);   // GPT-V022-04: a cleared cache never makes a portable Save As drop samples
        // GPT-V021-07: the previous portable kit is kept as a verified copy, or nothing is written
        if (f.existsAsFile()) { juce::String be; if (! copyFileVerified (f, f.withFileExtension ("dudukitz.bak"), be)) { error = "the previous version could not be backed up (" + be + ") - nothing was changed"; return false; } }
        CollectReport rep;
        if (! writeMonolith (k, f, error, &rep)) return false;
        if (! rep.missing.isEmpty() || ! rep.changed.isEmpty())
            error = "saved without " + juce::String (rep.missing.size() + rep.changed.size()) + " missing or changed sample(s)";
    }
    else
    {
        juce::StringArray warn;
        if (! saveKitWithBackups (k, f, error, 10, &warn)) return false;
        if (! warn.isEmpty()) error = "saved, but " + warn.joinIntoString ("; ");   // GPT-V021-07: reported, not ignored
    }
    const juce::ScopedLock sl (lock);
    kitFile = f; recoveredFrom = juce::File();
    return true;
}

juce::String Processor::longPathName (const juce::String& path)
{
    // T-02: only the file's own name is expanded (it becomes the pad name). The folders are kept exactly as given, so a
    // kit keeps one spelling of its folders and relative sample paths stay valid (a short TEMP / profile path stays short).
   #if JUCE_WINDOWS
    const juce::File f (path);
    if (! f.getFileName().containsChar ('~')) return path;
    wchar_t buf[2048] = {};
    const auto n = GetLongPathNameW (path.toWideCharPointer(), buf, (unsigned long) (sizeof (buf) / sizeof (buf[0])));
    if (n > 0 && n < (unsigned long) (sizeof (buf) / sizeof (buf[0])))
    {
        const auto name = juce::File (juce::String (buf)).getFileName();
        if (name.isNotEmpty()) return f.getParentDirectory().getChildFile (name).getFullPathName();
    }
   #endif
    return path;
}

juce::String Processor::assignFiles (const juce::StringArray& files, int pad, bool asLayers)
{
    juce::StringArray audio;
    for (auto& raw : files)
    {
        const auto f = longPathName (raw);
        if (juce::File (f).hasFileExtension ("dudukit;dudukitz")) { juce::String e; loadKit (juce::File (f), e); return {}; }
        if (juce::File (f).hasFileExtension ("dudupad")) { juce::String e; loadPadPreset (juce::jmax (0, pad), juce::File (f), false, e); return {}; }
        if (juce::File (f).hasFileExtension ("dudufx")) { juce::String e; loadFxPreset (FxTarget::Pad, juce::jmax (0, pad), juce::File (f), e); return {}; }
        if (juce::File (f).hasFileExtension ("dudumap")) { juce::String e; loadMidiMap (juce::File (f), e); return {}; }
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac")) audio.add (f);
    }
    if (audio.isEmpty() || pad < 0 || pad >= kMaxPads) return {};
    juce::String summary;
    auto freshPad = [] (Pad& pd, int p) { if (! pd.used) { pd = Pad(); pd.used = true; pd.notes = { { juce::jmin (127, 36 + p), 0 } }; } };
    editKit ([&] (Kit& k)
    {
        if (asLayers)
        {
            // N24-1 (GPT review 61): the velocity range is split automatically only when the pad had no layers AND the whole
            // drop is exactly one recognised velocity series. Anything else is the v0.2.3 behaviour: layers appended in the
            // order dropped, at full velocity 1–127, with the pad's layer mode untouched (Round robin / Random / Probability
            // keep every layer eligible). Engine semantics and authored ranges are never changed.
            auto& pd = k.pads[(size_t) pad];
            freshPad (pd, pad);
            const bool wasEmpty = pd.layers.empty();
            const auto groups = groupDroppedFiles (audio);
            const bool oneSeries = groups.size() == 1 && groups[0].series && groups[0].files.size() == audio.size();
            const bool split = wasEmpty && oneSeries;
            int added = 0;
            for (auto& f : split ? groups[0].files : audio)
            {
                if ((int) pd.layers.size() >= kV1Layers) break;
                Layer l; l.sample.absPath = f; pd.layers.push_back (l); ++added;
            }
            const bool modeChanged = split && pd.layerMode != LayerMode::Velocity;
            if (split) { pd.layerMode = LayerMode::Velocity; splitVelocityEvenly (pd.layers); }
            if (added > 0 && (pd.name.isEmpty() || pd.name.startsWith ("Pad ")))   // nothing added -> nothing renamed
                pd.name = split ? groups[0].name : juce::File (audio[0]).getFileNameWithoutExtension();
            summary << added << (added == 1 ? " layer" : " layers") << " added to pad " << (pad + 1);
            if (split) summary << " – velocity set \"" << groups[0].name << "\" (" << added << ") split evenly"
                               << (modeChanged ? "; layer mode set to Velocity" : "") << "; Undo if these were not velocity layers";
            else if (added > 0 && ! (wasEmpty && added == 1))
            {
                static const char* modeNames[] = { "Velocity", "Round robin", "Random", "Stack", "Probability" };
                const int m = juce::jlimit (0, 4, (int) pd.layerMode);
                if (pd.layerMode == LayerMode::Velocity)
                    summary << " (stacked at full velocity 1–127: use Split velocity or VEL LOW/HIGH to divide)";
                else
                    summary << " (stacked at full velocity 1–127; layer mode " << modeNames[m] << " unchanged, every layer stays eligible)";
            }
            if (added < audio.size()) summary << "; " << (audio.size() - added) << " not added (16 layers max)";
            return;
        }
        const auto groups = groupDroppedFiles (audio);
        int placed = 0, series = 0;
        juce::StringArray seriesNames;
        for (size_t g = 0; g < groups.size(); ++g)
        {
            const int p = pad + (int) g;
            if (p >= kMaxPads) break;
            auto& pd = k.pads[(size_t) p];
            freshPad (pd, p);
            pd.layers.clear();
            for (auto& f : groups[g].files) { Layer l; l.sample.absPath = f; pd.layers.push_back (l); }
            if (groups[g].series) { pd.layerMode = LayerMode::Velocity; splitVelocityEvenly (pd.layers); ++series; seriesNames.add (groups[g].name + " (" + juce::String (groups[g].files.size()) + ")"); }
            pd.name = groups[g].name;
            ++placed;
        }
        summary << placed << (placed == 1 ? " pad" : " pads") << " filled from pad " << (pad + 1);
        if (series > 0) summary << "; " << series << " velocity " << (series == 1 ? "set" : "sets") << " grouped onto one pad each: "
                                << seriesNames.joinIntoString (", ") << " – Undo if these were not velocity layers";
        if (placed < (int) groups.size()) summary << "; " << ((int) groups.size() - placed) << " left over (no more pads)";
    });
    return summary;
}

bool Processor::copyPadTo (int src, int dst, bool merge, int* addedOut, int* availableOut)
{
    int added = 0, available = 0;
    if (addedOut != nullptr) *addedOut = 0;
    if (availableOut != nullptr) *availableOut = 0;
    if (src < 0 || src >= kMaxPads || dst < 0 || dst >= kMaxPads || src == dst) return false;
    editKit ([&] (Kit& k)
    {
        const Pad s = k.pads[(size_t) src];
        if (! s.used || s.layers.empty()) return;
        available = (int) s.layers.size();
        auto& d = k.pads[(size_t) dst];
        if (merge)
        {
            if ((int) d.layers.size() >= kV1Layers) return;
            if (! d.used) { d = Pad(); d.used = true; d.notes = { { juce::jmin (127, 36 + dst), 0 } }; }
            if (d.layers.empty()) d.name = s.name;   // an empty pad (e.g. "Pad 13" of the default kit) takes the source's name
            for (auto& l : s.layers)
            {
                if ((int) d.layers.size() >= kV1Layers) break;
                Layer c = l; c.extra = l.extra.clone(); d.layers.push_back (c); ++added;
            }
            return;
        }
        // GPT-V024-01: a used target keeps its mapping exactly – an empty one too (a .dudumap or kit can unmap a used pad on
        // purpose; the engine then never triggers it from MIDI). Only a genuinely unused target gets the default note.
        auto notes = d.notes;
        if (! d.used) notes = { { juce::jmin (127, 36 + dst), 0 } };
        const bool mute = d.used && d.mute, solo = d.used && d.solo;
        d = s;
        d.extra = s.extra.clone();
        for (auto& l : d.layers) l.extra = l.extra.clone();
        for (auto& sl : d.fx) sl.extra = sl.extra.clone();
        d.notes = notes; d.mute = mute; d.solo = solo;
        added = available;
    });
    if (addedOut != nullptr) *addedOut = added;
    if (availableOut != nullptr) *availableOut = available;
    return added > 0;
}

bool Processor::pastePadTextToPads (const std::vector<int>& pads, const juce::String& text, juce::String& error)
{
    PadPreset pp; LoadReport rep;
    if (! padFromClipboardText (text, pp, rep)) { error = rep.fatal.isNotEmpty() ? rep.fatal : "The clipboard holds no Sampler Dudu pad"; return false; }
    bool any = false;
    editKit ([&] (Kit& k) { for (int p : pads) if (p >= 0 && p < kMaxPads) { applyPadPreset (k, p, pp, false); any = true; } });
    if (! any) error = "no such pad";
    return any;
}

void Processor::editPads (const std::vector<int>& pads, const std::function<void (Pad&, int)>& change)
{
    editKit ([&] (Kit& k) { for (int p : pads) if (p >= 0 && p < kMaxPads) change (k.pads[(size_t) p], p); });
}

namespace { juce::File uiSettingsFile() { return Processor::userDataDir().getChildFile ("ui-settings.json"); } }

bool Processor::listenFollowsPreference()
{
    const auto v = juce::JSON::parse (uiSettingsFile().loadFileAsString());
    return v.isObject() && (bool) v.getProperty ("listenFollows", false);
}

void Processor::setListenFollowsPreference (bool on)
{
    auto v = juce::JSON::parse (uiSettingsFile().loadFileAsString());
    if (! v.isObject()) v = juce::var (new juce::DynamicObject());
    v.getDynamicObject()->setProperty ("listenFollows", on);
    juce::String err;
    uiSettingsFile().getParentDirectory().createDirectory();
    sd::writeTextFileVerified (uiSettingsFile(), juce::JSON::toString (v), err);   // best effort: a UI preference
}

void Processor::relinkLayer (int pad, int layer, const juce::File& f)
{
    editKit ([&] (Kit& k)
    {
        if (pad < 0 || pad >= kMaxPads || layer < 0 || layer >= (int) k.pads[(size_t) pad].layers.size()) return;
        auto& s = k.pads[(size_t) pad].layers[(size_t) layer].sample;
        s = SampleRef(); s.absPath = f.getFullPathName();   // a deliberately chosen file defines a new identity
    });
}

juce::File Processor::browseSample (int pad, int layer, int direction)
{
    const StateTxn stl (*this);   // GPT-V021-06: the choice and the edit see the same kit
    const Kit k = getKit();
    if (pad < 0 || pad >= kMaxPads || layer < 0 || layer >= (int) k.pads[(size_t) pad].layers.size()) return {};
    const juce::File cur (k.pads[(size_t) pad].layers[(size_t) layer].sample.absPath);
    auto files = cur.getParentDirectory().findChildFiles (juce::File::findFiles, false, "*.wav;*.aif;*.aiff;*.flac");
    if (files.isEmpty()) return {};
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
    int i = files.indexOf (cur);
    if (direction == 0 && files.size() > 1) { int r; do r = juce::Random::getSystemRandom().nextInt (files.size()); while (r == i); i = r; }
    else i = i < 0 ? 0 : (i + direction + files.size()) % files.size();
    const auto next = files[i];
    // GPT-V022-04: browsing inside a portable kit's extracted samples keeps the provenance of the new sample
    juce::String nextArchive, nextEntry;
    {
        const auto& cs = k.pads[(size_t) pad].layers[(size_t) layer].sample;
        if (cs.originArchive.isNotEmpty())
        {
            juce::String e;
            for (auto& [entry, file] : restoreArchiveEntries (cs.originArchive, userDataDir().getChildFile ("Monolith cache"), e))
                if (file == next) { nextArchive = cs.originArchive; nextEntry = entry; }
        }
    }
    editKit ([&] (Kit& kk)
    {
        auto& l = kk.pads[(size_t) pad].layers[(size_t) layer];
        l.sample = SampleRef(); l.sample.absPath = next.getFullPathName();
        l.sample.originArchive = nextArchive; l.sample.originEntry = nextEntry;
        l.start = 0; l.end = -1;   // a different file: the trim no longer applies; fades, gain, tune, velocity stay
        if (layer == 0) kk.pads[(size_t) pad].name = next.getFileNameWithoutExtension();
    });
    return next;
}

void Processor::acceptChangedAudio (int pad, int layer)
{
    editKit ([&] (Kit& k)
    {
        if (pad < 0 || pad >= kMaxPads || layer < 0 || layer >= (int) k.pads[(size_t) pad].layers.size()) return;
        auto& s = k.pads[(size_t) pad].layers[(size_t) layer].sample;
        s.pcmDigest = {}; s.fileHash = {}; s.identityPending = false;   // the user accepts the file's audio as the identity
    });
}

void Processor::setSearchFolders (const juce::StringArray& folders)
{
    // GPT-V021-06: the retry reloads the CURRENT kit inside the transaction, so an edit made meanwhile is never reverted
    const StateTxn stl (*this);
    { const juce::ScopedLock sl (lock); searchFolders = folders; }
    startLoad (getKit(), true, false);   // retry everything that is missing
}

juce::StringArray Processor::getSearchFolders() const { const juce::ScopedLock sl (lock); return searchFolders; }

// ------------------------------------------------------------------------------------------------ host state
void Processor::getStateInformation (juce::MemoryBlock& dest)
{
    // The saved state is the committed kit with complete sample identities (GPT-M1-06): finish any sample load first
    // (bounded wait; the loader never needs this thread). If a load is still running after the wait, the requested kit
    // is saved; its new samples carry no digest yet and are identified when the project is reopened.
    const StateTxn stl (*this);   // GPT-V011-06: never captured half-way through a restore
    const bool settled = settleLoads (settleTimeoutMs());
    Kit k = getKit();
    paramsToKit (k);
    markUnverified (k);
    auto* extra = new juce::DynamicObject();
    {
        const juce::ScopedLock sl (lock);
        extra->setProperty ("kitFile", kitFile.getFullPathName());
        juce::Array<juce::var> sf; for (auto& f : searchFolders) sf.add (f);
        extra->setProperty ("searchFolders", sf);
        extra->setProperty ("version", SD_VERSION_STRING);
        if (! settled) extra->setProperty ("loadPending", true);
    }
   #if SD_TEST_BUILD
    if (! settled) testLog ("EVENT getState loadPending=1");
   #endif
    dest = encodeState (k, instanceId, juce::var (extra));
}

void Processor::setStateInformation (const void* d, int size)
{
    const StateTxn stl (*this);   // GPT-V011-06: a restore is one operation for getStateInformation/saveKit
    Kit k; juce::String id; juce::var extra; LoadReport rep;
    if (! decodeState (d, (size_t) juce::jmax (0, size), k, id, extra, rep))
    {
        const juce::ScopedLock sl (lock);
        lastReport = rep;   // keep the current kit; the UI shows the error
        return;
    }
    {
        const juce::ScopedLock sl (lock);
        if (id.isNotEmpty()) instanceId = id;
        kitFile = juce::File (extra.getProperty ("kitFile", "").toString());
        searchFolders.clear();
        if (auto* a = extra.getProperty ("searchFolders", {}).getArray()) for (auto& v : *a) searchFolders.add (v.toString());
        readOnly = rep.readOnlyNewerSchema; lastReport = rep; monolithCache = juce::File();
    }
    { const juce::ScopedLock ul (undoLock); undoStack.clear(); redoStack.clear(); }   // the host's undo owns project history
    // a kit opened from a monolith plays extracted copies: make sure they exist (re-extracted from the archive if the
    // cache was cleared) and are searched
    std::vector<std::pair<int, size_t>> archiveDamaged;
    if (kitFile.hasFileExtension ("dudukitz") && kitFile.existsAsFile())
    {
        Kit mk; LoadReport mr;
        if (! openMonolithKit (kitFile, mk, mr)) { const juce::ScopedLock sl (lock); lastReport.padErrors.add ("the kit's monolith could not be opened: " + mr.fatal); }
        else
        {
            // GPT-V021-04: the archive's validation result is kept and shown, even when the earlier extracted copies are
            // intact and still play. A layer whose archive entry is damaged keeps its verified copy but is flagged.
            std::set<juce::String> good, bad;
            for (auto& pd : mk.pads) for (auto& l : pd.layers)
                (l.sample.absPath.isNotEmpty() ? good : bad).insert (l.sample.absPath.isNotEmpty() ? l.sample.absPath : l.sample.relPath);
            juce::File cacheDir; { const juce::ScopedLock sl (lock); cacheDir = monolithCache; }
            for (int p = 0; p < kMaxPads; ++p)
            {
                auto& pd = k.pads[(size_t) p];
                if (! pd.used) continue;
                for (size_t li = 0; li < pd.layers.size(); ++li)
                {
                    const auto& s = pd.layers[li].sample;
                    const bool fromCache = cacheDir != juce::File() && juce::File (s.absPath).isAChildOf (cacheDir);
                    if ((s.originEntry.isNotEmpty() && bad.count (s.originEntry) > 0) || (fromCache && good.count (s.absPath) == 0))
                        archiveDamaged.push_back ({ p, li });
                }
            }
            const juce::ScopedLock sl (lock);
            for (auto& e : mr.padErrors) lastReport.padErrors.add ("portable kit " + kitFile.getFileName() + ": " + e);
        }
    }
    if (duringSetStateForTests) duringSetStateForTests();
    kitToParams (k);
    startLoad (std::move (k), true, true);   // synchronous: a render straight after project load must hear every pad
    if (! archiveDamaged.empty())
    {   // GPT-V021-04 / V022-05: flagged from what actually happened - an earlier verified copy playing, or silent
        const juce::ScopedLock sl (lock);
        for (auto& [p, li] : archiveDamaged)
            if ((size_t) p < states.size() && li < states[(size_t) p].size())
            {
                auto& st = states[(size_t) p][li];
                const bool playing = st.status == SampleStatus::Ok;
                st.archiveDamaged = true;
                const juce::String what = playing ? "damaged inside the portable kit - playing the earlier verified copy (re-save the kit to repair it)"
                                                  : "damaged inside the portable kit and no verified copy is left - silent";
                if (! st.message.contains ("damaged inside")) st.message = (st.message.isEmpty() ? juce::String() : st.message + " - ") + what;
                lastReport.padErrors.add ("pad " + juce::String (p + 1) + " layer " + juce::String ((int) li + 1) + ": " + what);
            }
    }
   #if SD_TEST_BUILD
    {
        const auto st = getLayerStates(); int ok = 0, bad = 0;
        for (auto& p : st) for (auto& l : p) (l.status == SampleStatus::Ok ? ok : bad)++;
        testLog ("EVENT setState kit=\"" + getKit().name + "\" layersOk=" + juce::String (ok) + " layersBad=" + juce::String (bad));
    }
   #endif
}
} // namespace sdp

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new sdp::Processor(); }
