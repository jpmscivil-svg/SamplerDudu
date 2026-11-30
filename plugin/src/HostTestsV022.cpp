// v0.2.2-beta (GPT v0.2.1 corrective review): host-level regressions on the real sdp::Processor. Only API present in
// the untouched v0.2.1 baseline is used, so the same file is compiled into both builds
// (docs/results/v022/baseline_vs_fix_host.txt).
#include "Processor.h"
#include "TestUtil.h"
#include <atomic>
#include <filesystem>
#include <thread>
#if ! JUCE_WINDOWS
 #include <sys/resource.h>
 #include <csignal>
#endif

using namespace sd;

namespace
{
std::unique_ptr<sdp::Processor> proc22 (double rate = 48000, int block = 256)
{
    auto p = std::make_unique<sdp::Processor>();
    p->setRateAndBufferSizeDetails (rate, block);
    p->prepareToPlay (rate, block);
    return p;
}
juce::File fresh22 (const juce::String& n) { auto d = sdt::tempDir().getChildFile (n); d.deleteRecursively(); d.createDirectory(); return d; }
float peak22 (sdp::Processor& p, int note)
{
    p.setNonRealtime (true); p.reset();
    juce::AudioBuffer<float> buf (p.getTotalNumOutputChannels(), 256); float mx = 0;
    for (int b = 0; b < 12; ++b)
    {
        juce::MidiBuffer m; if (b == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 110), 0);
        buf.clear(); p.processBlock (buf, m);
        for (int c = 0; c < buf.getNumChannels(); ++c) mx = std::max (mx, buf.getMagnitude (c, 0, 256));
    }
    return mx;
}
juce::File cacheRoot22() { return sdp::Processor::userDataDirForTests.getChildFile ("Monolith cache"); }
juce::StringArray cacheFolders22()
{
    juce::StringArray s;
    for (auto& d : cacheRoot22().findChildFiles (juce::File::findDirectories, false)) s.add (d.getFileName());
    s.sort (true); return s;
}
// a fake, complete-looking cache folder of `bytes` (sparse: costs no disk), used more recently than anything real
void fakeCacheFolder22 (const juce::String& name, std::uintmax_t bytes)
{
    auto d = cacheRoot22().getChildFile (name); d.createDirectory();
    { juce::FileOutputStream o (d.getChildFile ("1.wav")); }
    std::filesystem::resize_file (d.getChildFile ("1.wav").getFullPathName().toStdString(), bytes);
    d.getChildFile ("complete").replaceWithText ("x");
    d.getChildFile ("complete").setLastModificationTime (juce::Time::getCurrentTime() + juce::RelativeTime::hours (1));
}
#if ! JUCE_WINDOWS
struct DiskLimit22
{
    struct rlimit old {}; void (*oldSig) (int) = nullptr;
    explicit DiskLimit22 (juce::int64 bytes)
    {
        getrlimit (RLIMIT_FSIZE, &old); oldSig = std::signal (SIGXFSZ, SIG_IGN);
        struct rlimit s = old; s.rlim_cur = (rlim_t) bytes; setrlimit (RLIMIT_FSIZE, &s);
    }
    ~DiskLimit22() { setrlimit (RLIMIT_FSIZE, &old); std::signal (SIGXFSZ, oldSig); }
};
#endif
struct UserData22
{
    explicit UserData22 (const juce::File& d) { sdp::Processor::userDataDirForTests = d; }
    ~UserData22() { sdp::Processor::userDataDirForTests = juce::File(); }
};
} // namespace

// GPT-V021-03: opening another portable kit must never delete samples that a saved kit, a pad preset or another
// instance still uses. Three ~1 GB (sparse) cache folders push the cache over the 2 GB cap.
TEST (host, v022_v021_03_cache_eviction_never_removes_samples_still_in_use)
{
    const auto dir = fresh22 ("v022_evict");
    UserData22 ud (dir.getChildFile ("userdata"));
    auto kick = sdt::writeWav ("v022_ev_kick.wav", { sdt::noiseBurst (9600, 51) }, 48000, 24);
    auto hat = sdt::writeWav ("v022_ev_hat.wav", { sdt::noiseBurst (9600, 52) }, 48000, 24);
    juce::String err;
    { auto a = proc22(); a->assignFiles ({ kick.getFullPathName() }, 0, false); CHECK (a->waitForLoads (10000)); CHECK (a->saveKit (dir.getChildFile ("A.dudukitz"), err)); }
    { auto b = proc22(); b->assignFiles ({ hat.getFullPathName() }, 0, false); CHECK (b->waitForLoads (10000)); CHECK (b->saveKit (dir.getChildFile ("B.dudukitz"), err)); }
    // instance 1 plays A from the cache; the user saves it as a plain kit and as a pad preset
    auto one = proc22(); CHECK (one->loadKit (dir.getChildFile ("A.dudukitz"), err)); CHECK (one->waitForLoads (10000));
    CHECK (one->saveKit (dir.getChildFile ("A plain.dudukit"), err));
    CHECK (one->savePadPreset (0, dir.getChildFile ("Kick.dudupad"), false, err));
    const auto cachedA = one->getKit().pads[0].layers[0].sample.absPath;
    sdt::note ("cached_sample_of_A", cachedA);
    for (int i = 0; i < 3; ++i) fakeCacheFolder22 ("fake" + juce::String (i), (std::uintmax_t) 1 << 30);
    // instance 2 opens B
    auto two = proc22(); CHECK (two->loadKit (dir.getChildFile ("B.dudukitz"), err)); CHECK (two->waitForLoads (10000));
    sdt::note ("cache_folders_after_opening_B", cacheFolders22().joinIntoString (" "));
    sdt::note ("cached_sample_of_A_still_there", juce::File (cachedA).existsAsFile());
    auto q = proc22(); CHECK (q->loadKit (dir.getChildFile ("A plain.dudukit"), err)); CHECK (q->waitForLoads (10000));
    const auto st = q->getLayerStates()[0][0];
    sdt::note ("plain_kit_layer", sd::statusText (st.status) + " " + st.message);
    CHECK (st.status == SampleStatus::Ok);
    auto r = proc22(); CHECK (r->loadPadPreset (0, dir.getChildFile ("Kick.dudupad"), false, err)); CHECK (r->waitForLoads (10000));
    sdt::note ("pad_preset_layer", sd::statusText (r->getLayerStates()[0][0].status));
    CHECK (r->getLayerStates()[0][0].status == SampleStatus::Ok);
    CHECK (peak22 (*q, 36) > 0.01f);
}

// GPT-V021-03 (provenance): if the cache is cleared anyway (by the user, a cleaner, a new PC), a kit or pad preset that
// was saved from a portable kit gets its samples back from that archive
TEST (host, v022_v021_03_cleared_cache_is_restored_from_the_portable_kit)
{
    const auto dir = fresh22 ("v022_restore");
    UserData22 ud (dir.getChildFile ("userdata"));
    auto kick = sdt::writeWav ("v022_rs_kick.wav", { sdt::noiseBurst (9600, 53) }, 48000, 24);
    juce::String err;
    { auto a = proc22(); a->assignFiles ({ kick.getFullPathName() }, 0, false); CHECK (a->waitForLoads (10000)); CHECK (a->saveKit (dir.getChildFile ("A.dudukitz"), err)); }
    juce::MemoryBlock state;
    {
        auto one = proc22(); CHECK (one->loadKit (dir.getChildFile ("A.dudukitz"), err)); CHECK (one->waitForLoads (10000));
        CHECK (one->saveKit (dir.getChildFile ("A plain.dudukit"), err));
        CHECK (one->savePadPreset (0, dir.getChildFile ("Kick.dudupad"), false, err));
        one->getStateInformation (state);
    }
    cacheRoot22().deleteRecursively();
    auto q = proc22(); CHECK (q->loadKit (dir.getChildFile ("A plain.dudukit"), err)); CHECK (q->waitForLoads (10000));
    const auto st = q->getLayerStates()[0][0];
    sdt::note ("plain_kit_layer", sd::statusText (st.status) + " " + st.message);
    CHECK (st.status == SampleStatus::Ok);
    CHECK (peak22 (*q, 36) > 0.01f);
    cacheRoot22().deleteRecursively();
    auto r = proc22(); CHECK (r->loadPadPreset (0, dir.getChildFile ("Kick.dudupad"), false, err)); CHECK (r->waitForLoads (10000));
    sdt::note ("pad_preset_layer", sd::statusText (r->getLayerStates()[0][0].status));
    CHECK (r->getLayerStates()[0][0].status == SampleStatus::Ok);
    // the archive itself gone: missing, and the message says why
    cacheRoot22().deleteRecursively();
    dir.getChildFile ("A.dudukitz").moveFileTo (dir.getChildFile ("A moved.bin"));
    auto s = proc22(); CHECK (s->loadKit (dir.getChildFile ("A plain.dudukit"), err)); CHECK (s->waitForLoads (10000));
    const auto ms = s->getLayerStates()[0][0];
    sdt::note ("archive_gone_layer", sd::statusText (ms.status) + " " + ms.message);
    CHECK (ms.status == SampleStatus::Missing);
}

// GPT-V021-04: restoring a project whose portable kit was damaged after the samples were extracted must still show
// the damage (the intact extracted copy may play, but the warning is never dropped)
TEST (host, v022_v021_04_archive_damage_is_reported_on_project_recall)
{
    const auto dir = fresh22 ("v022_damage");
    UserData22 ud (dir.getChildFile ("userdata"));
    auto kick = sdt::writeWav ("v022_dm_kick.wav", { sdt::noiseBurst (24000, 54, 0.5f, 1.0) }, 48000, 24);
    juce::String err;
    const auto kz = dir.getChildFile ("Dmg.dudukitz");
    { auto a = proc22(); a->assignFiles ({ kick.getFullPathName() }, 0, false); CHECK (a->waitForLoads (10000)); CHECK (a->saveKit (kz, err)); }
    juce::MemoryBlock state;
    { auto one = proc22(); CHECK (one->loadKit (kz, err)); CHECK (one->waitForLoads (10000)); one->getStateInformation (state); }
    // flip one byte inside the stored sample (found by its bytes, so the archive layout does not matter)
    juce::MemoryBlock arc, src; kz.loadFileAsData (arc); kick.loadFileAsData (src);
    const auto* a = (const char*) arc.getData(); const auto* s = (const char*) src.getData();
    int at = -1;
    for (size_t i = 0; i + 64 < arc.getSize() && at < 0; ++i) if (std::memcmp (a + i, s + 20000, 64) == 0) at = (int) i + 32;
    CHECK (at > 0);
    if (at > 0) { ((char*) arc.getData())[at] ^= 0x5a; kz.replaceWithData (arc.getData(), arc.getSize()); }
    auto r = proc22(); r->setStateInformation (state.getData(), (int) state.getSize());
    const auto rep = r->getLastReport(); const auto st = r->getLayerStates()[0][0];
    sdt::note ("report", rep.padErrors.joinIntoString (" | "));
    sdt::note ("layer", sd::statusText (st.status) + " " + st.message);
    CHECK (rep.padErrors.joinIntoString (" ").containsIgnoreCase ("damaged") || rep.padErrors.joinIntoString (" ").containsIgnoreCase ("crc"));
    CHECK (st.status != SampleStatus::Ok || st.message.containsIgnoreCase ("damaged"));
}

#if ! JUCE_WINDOWS
// GPT-V021-07: the .dudukitz.bak copy is verified. If it cannot be written completely, the save does not go ahead,
// so the previous portable kit is always still somewhere intact.
TEST (host, v022_v021_07_portable_kit_backup_failure_never_loses_the_previous_version)
{
    const auto dir = fresh22 ("v022_kzbak");
    UserData22 ud (dir.getChildFile ("userdata"));
    auto big = sdt::writeWav ("v022_bk_big.wav", { sdt::noiseBurst (200000, 55, 0.5f, 3.0) }, 48000, 24);
    auto tiny = sdt::writeWav ("v022_bk_tiny.wav", { sdt::noiseBurst (2000, 56) }, 48000, 16);
    const auto kz = dir.getChildFile ("Port.dudukitz");
    juce::String err;
    auto p = proc22(); p->assignFiles ({ big.getFullPathName(), tiny.getFullPathName() }, 0, false); CHECK (p->waitForLoads (10000));
    CHECK (p->saveKit (kz, err));
    juce::MemoryBlock before; kz.loadFileAsData (before);
    p->editKit ([] (Kit& k) { k.pads[0] = Pad(); }); CHECK (p->waitForLoads (10000));   // the big sample is no longer used
    bool ok = false; juce::String e2;
    { DiskLimit22 lim ((juce::int64) before.getSize() / 2); ok = p->saveKit (kz, e2); }
    juce::MemoryBlock now, bak; kz.loadFileAsData (now); kz.withFileExtension ("dudukitz.bak").loadFileAsData (bak);
    sdt::note ("save_ok", ok); sdt::note ("message", e2);
    sdt::note ("kit_bytes_before", (int) before.getSize()); sdt::note ("kit_bytes_now", (int) now.getSize()); sdt::note ("bak_bytes", (int) bak.getSize());
    CHECK (now == before || bak == before);   // the previous version survives somewhere, complete
}
#endif

// GPT-V021-06: a host asking for the state while a kit is being loaded never gets a mixture of the old kit and the
// new kit's parameters
TEST (host, v022_v021_06_state_captured_during_load_kit_is_never_mixed)
{
    const auto dir = fresh22 ("v022_mix");
    auto smp = sdt::writeWav ("v022_mix.wav", { sdt::noiseBurst (4800, 57) }, 48000, 16);
    juce::String err;
    for (auto [name, lvl] : { std::pair<const char*, double> { "Loud", 0.0 }, { "Quiet", -24.0 } })
    {
        auto q = proc22(); q->assignFiles ({ smp.getFullPathName() }, 0, false); CHECK (q->waitForLoads (10000));
        q->editKit ([&] (Kit& k) { k.name = name; k.pads[0].levelDb = lvl; });
        CHECK (q->saveKit (dir.getChildFile (juce::String (name) + ".dudukit"), err));
    }
    auto p = proc22(); CHECK (p->loadKit (dir.getChildFile ("Loud.dudukit"), err)); CHECK (p->waitForLoads (10000));
    std::atomic<bool> stop { false };
    std::thread loader ([&] { for (int i = 0; i < 300; ++i) { juce::String e; p->loadKit (dir.getChildFile (i % 2 ? "Loud.dudukit" : "Quiet.dudukit"), e); } stop = true; });
    int captures = 0, mixed = 0; juce::String example;
    while (! stop.load())
    {
        juce::MemoryBlock m; p->getStateInformation (m); ++captures;
        auto r = proc22(); r->setStateInformation (m.getData(), (int) m.getSize());
        const auto k = r->getKit();
        const double want = k.name == "Loud" ? 0.0 : -24.0;
        if (std::abs (k.pads[0].levelDb - want) > 0.01) { if (mixed++ == 0) example = k.name + " with level " + juce::String (k.pads[0].levelDb); }
    }
    loader.join(); CHECK (p->waitForLoads (10000));
    sdt::note ("captures", captures); sdt::note ("mixed_states", mixed); sdt::note ("example", example);
    CHECK (mixed == 0);
}

// GPT-V021-06: changing the search folders retries the CURRENT kit – an edit made at the same time is never reverted
TEST (host, v022_v021_06_search_folder_change_never_reverts_a_concurrent_edit)
{
    auto smp = sdt::writeWav ("v022_sf.wav", { sdt::noiseBurst (4800, 58) }, 48000, 16);
    auto p = proc22(); p->assignFiles ({ smp.getFullPathName() }, 0, false); CHECK (p->waitForLoads (10000));
    std::atomic<bool> stop { false };
    std::thread folders ([&] { while (! stop.load()) p->setSearchFolders ({ sdt::tempDir().getFullPathName() }); });
    for (int i = 0; i < 400; ++i) p->editKit ([i] (Kit& k) { k.pads[0].name = "edit " + juce::String (i); });
    stop = true; folders.join(); CHECK (p->waitForLoads (10000));
    sdt::note ("pad_name_after", p->getKit().pads[0].name);
    CHECK (p->getKit().pads[0].name == "edit 399");
}

// GPT-V021-06: undo after New Kit / Load Kit never applies the previous kit's history to the new kit
TEST (host, v022_v021_06_undo_after_new_or_load_kit_never_brings_back_the_old_kit)
{
    const auto dir = fresh22 ("v022_undo");
    auto smp = sdt::writeWav ("v022_un.wav", { sdt::noiseBurst (4800, 59) }, 48000, 16);
    juce::String err;
    { auto q = proc22(); q->editKit ([] (Kit& k) { k.name = "Other"; }); CHECK (q->saveKit (dir.getChildFile ("Other.dudukit"), err)); }
    auto p = proc22(); p->assignFiles ({ smp.getFullPathName() }, 0, false); CHECK (p->waitForLoads (10000));
    p->editKit ([] (Kit& k) { k.name = "Mine"; });
    CHECK (p->loadKit (dir.getChildFile ("Other.dudukit"), err)); CHECK (p->waitForLoads (10000));
    if (p->canUndo()) { p->undo(); CHECK (p->waitForLoads (10000)); }
    sdt::note ("after_load_then_undo", p->getKit().name + " (kit file " + p->getKitFile().getFileName() + ")");
    CHECK (p->getKit().name == "Other");
    p->editKit ([] (Kit& k) { k.name = "Other edited"; });
    p->newKit(); CHECK (p->waitForLoads (10000));
    if (p->canUndo()) { p->undo(); CHECK (p->waitForLoads (10000)); }
    sdt::note ("after_new_then_undo", p->getKit().name + " (kit file " + p->getKitFile().getFileName() + ")");
    CHECK (p->getKitFile() == juce::File() && ! p->getKit().name.startsWith ("Other"));
}

// GPT-V021-06 (host notification re-entrancy): a host whose parameter notification waits for a state capture on
// another thread (as a host holding its own lock would) must not deadlock against a kit change
TEST (host, v022_v021_06_parameter_notification_waiting_for_the_state_never_deadlocks)
{
    auto p = proc22();
    struct L : juce::AudioProcessorParameter::Listener
    {
        sdp::Processor& p; std::atomic<int> calls { 0 }, timeouts { 0 }; bool inside = false;
        std::vector<std::thread> waiting;   // joined at the end (a capture that timed out finishes once the lock is free)
        explicit L (sdp::Processor& pr) : p (pr) {}
        void parameterValueChanged (int, float) override
        {
            if (inside) return;
            inside = true; ++calls;
            auto done = std::make_shared<std::atomic<bool>> (false);
            waiting.emplace_back ([this, done] { juce::MemoryBlock m; p.getStateInformation (m); *done = true; });
            const auto end = juce::Time::getMillisecondCounter() + 1500;
            while (! done->load() && juce::Time::getMillisecondCounter() < end) juce::Thread::sleep (1);
            if (! done->load()) ++timeouts;   // a real host would now be deadlocked (it keeps waiting while holding its lock)
            inside = false;
        }
        void parameterGestureChanged (int, bool) override {}
    } l (*p);
    auto* prm = p->params().getParameter (sdp::padParamId (0, "level"));
    prm->addListener (&l);
    p->editKit ([] (Kit& k) { k.pads[0].levelDb = -6; });
    p->newKit();
    prm->removeListener (&l);
    for (auto& t : l.waiting) t.join();
    sdt::note ("notifications", l.calls.load()); sdt::note ("would_have_deadlocked", l.timeouts.load());
    CHECK (l.calls.load() >= 1);
    CHECK (l.timeouts.load() == 0);
}

// ---------------------------------------------------------------------------------------------- Stop all sounds
namespace
{
struct StopRig
{
    std::unique_ptr<sdp::Processor> p = proc22 (48000, 256);
    juce::AudioBuffer<float> buf { p->getTotalNumOutputChannels(), 256 };
    void block (juce::MidiBuffer m = {}) { buf.clear(); p->processBlock (buf, m); }
    float mag (int from = 0, int n = 256) const { float x = 0; for (int c = 0; c < buf.getNumChannels(); ++c) x = std::max (x, buf.getMagnitude (c, from, n)); return x; }
};
}

// Stop all with processing chains on pads, buses and master, pads on auxiliary outputs, the pool at its voice limit
// and fade trackers already running (from steals): silent on every output within the 5 ms fade, and it stays silent
TEST (host, v022_stop_all_with_chains_aux_outputs_max_voices_and_running_trackers)
{
    StopRig r;
    auto smp = sdt::writeWav ("v022_stop.wav", { sdt::sine (96000, 150, 48000, 0.6f) }, 48000, 24);
    juce::StringArray files; for (int i = 0; i < 16; ++i) files.add (smp.getFullPathName());
    r.p->assignFiles (files, 0, false); CHECK (r.p->waitForLoads (10000));
    r.p->editKit ([] (Kit& k)
    {
        k.maxVoices = 8;
        auto slot = [] (const char* t, std::initializer_list<std::pair<const char*, double>> ps) { Slot s; s.type = t; for (auto& [n, v] : ps) s.params.set (n, v); return s; };
        for (int i = 0; i < 16; ++i)
        {
            auto& pd = k.pads[(size_t) i]; pd.polyLimit = 4; pd.output = i % 4 == 0 ? 0 : 1 + i % 16;
            pd.filter = { FilterType::LowPass, 2000.0, 0.9 };
            pd.fx = { slot ("sat", { { "driveDb", 18.0 } }), slot ("comp", { { "threshDb", -30.0 }, { "ratio", 8.0 }, { "releaseMs", 1500.0 } }), slot ("eq3", {}) };
            if (i >= 12) pd.bus = i - 12;
        }
        for (int b = 0; b < 4; ++b) { k.buses[(size_t) b].used = true; k.buses[(size_t) b].output = 5 + b; k.buses[(size_t) b].fx = { slot ("comp", { { "threshDb", -40.0 } }), slot ("limiter", {}) }; }
        k.masterFx = { slot ("clip", { { "driveDb", 12.0 } }), slot ("limiter", {}) };
    });
    CHECK (r.p->waitForLoads (10000));
    juce::MidiBuffer m;
    for (int i = 0; i < 16; ++i) m.addEvent (juce::MidiMessage::noteOn (1, 36 + i, (juce::uint8) 120), 0);   // 16 notes, 8 voices: steals
    r.block (m);
    juce::MidiBuffer m2; for (int i = 0; i < 8; ++i) m2.addEvent (juce::MidiMessage::noteOn (1, 36 + i, (juce::uint8) 100), 100);
    r.block (m2);                                                     // more steals: fade trackers are running now
    const int trackers = r.p->engine().activeTrackers();
    r.block();
    const float ringing = r.mag();
    r.p->stopAllSounds();
    r.block();
    const float tailInFade = r.mag (240, 16);
    float later = 0; for (int i = 0; i < 40; ++i) { r.block(); later = std::max (later, r.mag()); }
    sdt::note ("trackers_running_at_stop", trackers); sdt::note ("peak_before_stop", ringing);
    sdt::note ("peak_after_5ms", tailInFade); sdt::note ("peak_next_200ms", later);
    CHECK (ringing > 0.1f);
    CHECK (tailInFade < 1e-4f);
    CHECK (later < 1e-4f);
}

// ---------------------------------------------------------------------------------------------- performance workload
// continuously changing gain, pan and macro targets (host automation every block) while 32 pads play: the processing
// time per block is recorded (a measurement, not a glitch-free claim; the perf gate in test_perf.cpp is unchanged)
TEST (host, v022_perf_continuous_gain_pan_and_macro_automation)
{
    auto smp = sdt::writeWav ("v022_perf.wav", { sdt::noiseBurst (48000, 60, 0.4f, 0.8) }, 48000, 24);
    auto p = proc22 (48000, 128);
    juce::StringArray files; for (int i = 0; i < 32; ++i) files.add (smp.getFullPathName());
    p->assignFiles (files, 0, false); CHECK (p->waitForLoads (20000));
    p->editKit ([] (Kit& k)
    {
        for (int m = 0; m < 4; ++m)
            for (int i = 0; i < 16; ++i)
                k.macros[(size_t) m].targets.push_back ({ "pad." + juce::String (m * 8 + i % 8) + (i % 2 ? ".level" : ".pan"), i % 2 ? -12.0 : -1.0, i % 2 ? 0.0 : 1.0 });
    });
    CHECK (p->waitForLoads (10000));
    juce::AudioBuffer<float> buf (p->getTotalNumOutputChannels(), 128);
    std::vector<double> us; us.reserve (3000);
    for (int b = 0; b < 3000; ++b)
    {
        for (int i = 0; i < 16; ++i)
        {
            const float ph = (float) (b * 0.05 + i);
            p->params().getParameter (sdp::padParamId (i, "level"))->setValue (0.5f + 0.4f * std::sin (ph));
            p->params().getParameter (sdp::padParamId (i, "pan"))->setValue (0.5f + 0.5f * std::sin (ph * 1.3f));
        }
        for (int m = 0; m < 4; ++m) p->params().getParameter (sdp::macroParamId (m))->setValue (0.5f + 0.5f * std::sin ((float) b * 0.07f + (float) m));
        juce::MidiBuffer midi; if (b % 6 == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 36 + (b / 6) % 32, (juce::uint8) 100), 0);
        buf.clear();
        const auto t0 = juce::Time::getHighResolutionTicks();
        p->processBlock (buf, midi);
        us.push_back (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1e6);
    }
    std::sort (us.begin(), us.end());
    const double budget = 128.0 / 48000.0 * 1e6;
    sdt::note ("blocks", (int) us.size()); sdt::note ("budget_us", budget);
    sdt::note ("median_us", us[us.size() / 2]); sdt::note ("p99_us", us[us.size() * 99 / 100]); sdt::note ("max_us", us.back());
    CHECK (us[us.size() / 2] < budget * 0.5);   // same 50 %-of-budget median rule as the existing perf gate
}
