// Sampler Dudu – AudioProcessor. One instance = one whole kit (spec 13 §2).
// Threads: the audio thread only touches sd::Engine. The message thread owns the Kit; loads run on a worker thread
// and are applied on the message thread. getStateInformation never touches the audio thread.
#pragma once
#include "Stats.h"
#include "sd/Engine.h"
#include "sd/Presets.h"
#include "sd/Render.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <map>

namespace sdp
{
// Frozen parameter IDs (append-only). VST3 parameter IDs are derived from these strings; REAPER binds automation to them.
juce::String padParamId (int pad, const char* what);   // "p01_level" … "p64_solo", v2: "p01_cutoff" … "p64_cutoff"
inline juce::String macroParamId (int m) { return "macro" + juce::String (m + 1); }   // v2: "macro1" … "macro8"
inline const char* kMasterId = "master";

struct LayerState { sd::SampleStatus status = sd::SampleStatus::Missing; juce::String message; juce::String file; bool unverified = false;
                    bool identityPending = false;   // v0.1.2: plays, but its audio identity was never recorded (GPT-V011-02)
                    bool archiveDamaged = false;    // v0.2.3 (GPT-V022-05): its copy inside the portable kit is damaged -
                                                    // Ok = an earlier verified copy plays; Missing = silent
                  };
#define SD_PROCESSOR_V012 1   // lets the v0.1.2 regression tests compile against v0.1.1 too
#define SD_PROCESSOR_V021 1   // v0.2.1 API (stopAllSounds, problem badge, settle refusal in render)

class Processor : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::Timer, private juce::AsyncUpdater
{
public:
    Processor();
    ~Processor() override;

    // AudioProcessor
    const juce::String getName() const override { return "Sampler Dudu"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Kit"; }
    void changeProgramName (int, const juce::String&) override {}
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void prepareToPlay (double sampleRate, int maxBlock) override;
    void releaseResources() override;
    void reset() override;
    void setNonRealtime (bool) noexcept override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- message thread API (editor)
    juce::AudioProcessorValueTreeState& params() { return apvts; }
    sd::Engine& engine() { return eng; }
    const CallbackStats& callbackStats() const { return cbStats; }
    sd::Kit getKit() const;                                             // copy
    std::vector<std::vector<LayerState>> getLayerStates() const;
    std::shared_ptr<const sd::SampleData> getLayerData (int pad, int layer) const;   // for the waveform view
    // WS-F: one hit of the pad (with its own chain, without bus/master processing) into a NEW file; any thread
    // GPT-BETA-05: renders the committed revision only (settles running loads first; refuses while one is still running
    // or when a layer's audio does not match its reference)
    sd::RenderPadResult renderPadToNewFile (int pad, const juce::File& target, int velocity);
    void stopAllSounds() { eng.stopAllSounds(); }     // v0.2.1: panic (fades every voice in 5 ms)
    sd::LoadReport getLastReport() const;
    juce::File getKitFile() const { return kitFile; }
    juce::String getInstanceId() const { return instanceId; }
    bool isReadOnlyKit() const { return readOnly; }
    bool isLoading() const { return pendingJobs.load() > 0; }

    void editKit (const std::function<void (sd::Kit&)>& change);        // non-sample edits apply at once; new samples load async
    void newKit();
    bool loadKit (const juce::File& f, juce::String& error);            // async sample load
    bool saveKit (const juce::File& f, juce::String& error);
    // v0.2.4: plain drop = one pad per file or per velocity series (V1…Vn grouped, velocity split evenly);
    // asLayers (Shift) = added to `pad` as layers, split evenly when the pad had none. Returns a short summary.
    juce::String assignFiles (const juce::StringArray& files, int pad, bool asLayers);
    // v0.2.4 (T-04/T-07): pad drag. Copy: the target gets everything of the source except its own MIDI note(s) and its
    // mute/solo state. Merge: the source's layers are appended to the target (up to 16). Returns false if nothing to do.
    // `added` = layers copied/added, `available` = layers on the source (0: nothing to copy; merge into a full pad: added 0).
    bool copyPadTo (int src, int dst, bool mergeAsLayers, int* added = nullptr, int* available = nullptr);
    // R24-2: a pad from the clipboard into several pads as one undoable step (note, mute/solo and routing kept)
    bool pastePadTextToPads (const std::vector<int>& pads, const juce::String& text, juce::String& error);
    // v0.2.4 (T-08): one undoable edit applied to several pads
    void editPads (const std::vector<int>& pads, const std::function<void (sd::Pad&, int)>& change);
    // v0.2.4 (T-06): whether MIDI Listen makes the editor follow struck pads – remembered for all instances, default off
    static bool listenFollowsPreference();
    static void setListenFollowsPreference (bool on);
    static juce::String longPathName (const juce::String& path);   // Windows 8.3 short name -> real name (T-02)
    void relinkLayer (int pad, int layer, const juce::File& f);
    juce::File browseSample (int pad, int layer, int direction);         // -1 previous, +1 next, 0 random file in the same folder
    void acceptChangedAudio (int pad, int layer);
    void setSearchFolders (const juce::StringArray& folders);
    juce::StringArray getSearchFolders() const;
    void setListening (bool on) { eng.setListening (on); }

    // ---- WS-B presets (UI thread). Every change goes through editKit, so it is undoable and keeps parameters coherent.
    bool savePadPreset (int pad, const juce::File& f, bool withRouting, juce::String& error);
    bool loadPadPreset (int pad, const juce::File& f, bool withRouting, juce::String& error);
    juce::String copyPadText (int pad);                                  // pad JSON (as put on the OS clipboard)
    bool pastePadText (int pad, const juce::String& text, bool withRouting, juce::String& error);
    void copyPadToClipboard (int pad);
    bool pastePadFromClipboard (int pad, bool withRouting, juce::String& error);
    enum class FxTarget { Pad, Bus, Master };
    bool saveFxPreset (int pad, const juce::File& f, juce::String& error);
    bool loadFxPreset (FxTarget target, int index, const juce::File& f, juce::String& error);
    bool saveMidiMap (const juce::File& f, juce::String& error);
    bool loadMidiMap (const juce::File& f, juce::String& error);
    bool applyBuiltinMidiMap (const juce::String& id, sd::MapAssign how, juce::StringArray& unassigned);
    bool collectKit (const juce::File& folder, sd::CollectReport& report, juce::String& error);   // then plays the collected copy
    juce::File getRecoveredFrom() const { const juce::ScopedLock sl (lock); return recoveredFrom; }
    // internal undo/redo of kit edits (host undo still covers host state)
    bool canUndo() const; bool canRedo() const;
    bool undo(); bool redo();
    static constexpr int kMaxUndo = 100;
    static juce::File userDataDir();                // %APPDATA%\Sampler Dudu (never "Documents", 13 §8)
    static juce::File userDataDirForTests;          // host tests: overrides userDataDir() when set

    // test hook: wait for async loads (message thread pump not required)
    bool waitForLoads (int timeoutMs);
    // any non-audio thread: wait (bounded) for running sample loads and apply finished ones; true when none is left
    bool settleLoads (int timeoutMs);
    static constexpr int kStateSettleMs = 5000;
    static std::atomic<int> settleMsForTests;      // host tests: overrides kStateSettleMs when > 0
    static std::function<void()> duringEditForTests;    // host tests: runs inside an edit, while it is applied
    static std::function<void()> duringSetStateForTests; // host tests: runs inside setStateInformation, mid-way
    static std::function<void()> duringEditTransactionForTests;   // host tests: between an edit's kit change and its parameters/undo
    static constexpr juce::int64 kMonolithCacheBytes = (juce::int64) 2 << 30;   // 2 GB, least recently used removed first
    static std::atomic<int> loadDelayMsForTests;   // host tests: slows every load (0 = off)
    static std::function<void()> afterSnapshotBuildForTests;   // host tests: runs between building and publishing
    bool isOutputEnabled (int output) const;       // output bus o (0 = main) is enabled in the host
    // GPT-M1-11: message-thread work, measured separately from the audio thread (microseconds, accumulated)
    struct ThreadCost { std::atomic<double> sumUs { 0 }, maxUs { 0 }; std::atomic<std::int64_t> calls { 0 };
                        void add (double us) { sumUs.store (sumUs.load() + us); calls.fetch_add (1); if (us > maxUs.load()) maxUs.store (us); } };
    ThreadCost maintenanceCost, editorTimerCost;   // processor timer (snapshot reclamation) / editor timer (UI refresh)

private:
    struct LoadResult
    {
        std::uint64_t generation = 0;
        sd::Kit kit;
        std::vector<std::vector<std::shared_ptr<const sd::SampleData>>> data;
        std::vector<std::vector<LayerState>> states;
    };
    void startLoad (sd::Kit k, bool verifyAll, bool synchronous);
    void startLoadImpl (sd::Kit* given, const std::function<void (sd::Kit&)>* change, bool verifyAll, bool synchronous);
    LoadResult runLoad (sd::Kit k, std::uint64_t gen, bool verifyAll, juce::File kitDir, juce::Array<juce::File> search,
                        std::map<juce::String, std::shared_ptr<const sd::SampleData>> reuse);
    void applyLoad (LoadResult r);
    void publishSnapshot();
    void kitToParams (const sd::Kit& k);
    void paramsToKit (sd::Kit& k) const;
    void kitToParamsChanged (const sd::Kit& before, const sd::Kit& after);   // BETA-H-01
    void replaceKit (sd::Kit k);                   // undo/redo: whole kit, parameters follow
    bool openMonolithKit (const juce::File& f, sd::Kit& k, sd::LoadReport& rep);
    juce::CriticalSection undoLock;
    std::vector<sd::Kit> undoStack, redoStack;     // guarded by undoLock
    juce::File monolithCache;                      // guarded by lock: extracted samples of a .dudukitz kit (searched)
    juce::File recoveredFrom;                      // guarded by lock: backup used when the kit file was unreadable
    void timerCallback() override;
    void handleAsyncUpdate() override;
    std::vector<LoadResult> completed;             // guarded by lock
    static juce::AudioProcessor::BusesProperties buses();
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioProcessorValueTreeState apvts;
    sd::Engine eng;
    CallbackStats cbStats;

    mutable juce::CriticalSection lock;            // guards kit/data/states/report (never taken on the audio thread)
    sd::Kit kit;
    std::vector<std::vector<std::shared_ptr<const sd::SampleData>>> data;
    std::vector<std::vector<LayerState>> states;
    sd::LoadReport lastReport;
    juce::File kitFile;
    juce::String instanceId;
    juce::StringArray searchFolders;
    bool readOnly = false;
    std::uint64_t generation = 0;
    std::atomic<int> pendingJobs { 0 };
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("Sampler Dudu loader").withNumberOfThreads (1) };
    std::atomic<bool> nonRealtime { false };
    double rate = 48000;

    sd::Kit liveKit;                               // the kit that `data` and the published snapshot belong to
    std::uint64_t liveRevision = 0;                // load generation of liveKit (snapshot revision)
    juce::CriticalSection publishLock;             // build + publish of a snapshot as one step
    // v0.1.2 (GPT-V011-06): host state save/restore and kit-file save are whole operations: a state is never captured
    // half-way through a restore. Lock order: stateLock -> publishLock -> lock.
    juce::CriticalSection stateLock;
    // GPT-V021-06: every kit-changing entry point is one state transaction. Host notifications of mirrored parameters
    // are sent only after the outermost transaction has released stateLock (the value itself is set inside, so the
    // state stays coherent): a host that takes its own lock in the notification and then asks for the state from another
    // thread can no longer deadlock against us.
    int txnDepth = 0;                                          // guarded by stateLock
    std::vector<juce::AudioProcessorParameter*> deferredNotify; // guarded by stateLock
    struct StateTxn
    {
        explicit StateTxn (Processor& pr) : p (pr) { p.stateLock.enter(); ++p.txnDepth; }
        ~StateTxn()
        {
            std::vector<juce::AudioProcessorParameter*> q;
            if (--p.txnDepth == 0) q.swap (p.deferredNotify);
            p.stateLock.exit();
            for (auto* prm : q) prm->sendValueChangedMessageToListeners (prm->getValue());
        }
        Processor& p;
        JUCE_DECLARE_NON_COPYABLE (StateTxn)
    };
    void setParamFromKit (const juce::String& id, float plainValue);
    // GPT-V022-04: before a sample's file is needed (portable save, collect), a missing one is restored from its archive
    void restoreMissingFromOrigins (sd::Kit& k);
    void startEdit (const std::function<void (sd::Kit&)>& change);   // read-modify-write of the kit under the lock
    int settleTimeoutMs() const;
    static void markUnverified (sd::Kit& k);
   #if SD_TEST_BUILD
    // test identity only (isolated REAPER): autoload, sub-block timing, statistics log
    juce::File testDir() const;
    void testLog (const juce::String& line) const;
    juce::String testStatsLine() const;
    int subBlock = 0;
    CallbackStats subStats;
    double lastLogMs = 0;
   #endif
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
} // namespace sdp
