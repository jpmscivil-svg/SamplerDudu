// v0.2.3-beta (GPT v0.2.2 review): host-level regressions on the real sdp::Processor. Only API present in the v0.2.2
// candidate is used (newer checks behind SD_PROCESSOR_V023), so the same file is compiled into both builds
// (docs/results/v023/*_on_v022_baseline.txt).
#include "Editor.h"
#include "Processor.h"
#include "TestUtil.h"
#include <atomic>
#include <thread>

using namespace sd;

namespace
{
std::unique_ptr<sdp::Processor> proc23 (double rate = 48000, int block = 256)
{
    auto p = std::make_unique<sdp::Processor>();
    p->setRateAndBufferSizeDetails (rate, block);
    p->prepareToPlay (rate, block);
    return p;
}
juce::File fresh23 (const juce::String& n) { auto d = sdt::tempDir().getChildFile (n); d.deleteRecursively(); d.createDirectory(); return d; }
struct UserData23
{
    explicit UserData23 (const juce::File& d) { sdp::Processor::userDataDirForTests = d; }
    ~UserData23() { sdp::Processor::userDataDirForTests = juce::File(); }
};
juce::File cache23() { return sdp::Processor::userDataDirForTests.getChildFile ("Monolith cache"); }
juce::String digestOf (const juce::File& f) { auto d = sd::decodeSample (f); return d.data != nullptr ? juce::String (d.data->pcmDigest) : juce::String(); }
juce::String layerDigest (sdp::Processor& p, int pad) { auto d = p.getLayerData (pad, 0); return d != nullptr ? juce::String (d->pcmDigest) : juce::String(); }
juce::String statusOf (sdp::Processor& p, int pad)
{
    const auto st = p.getLayerStates();
    if ((size_t) pad >= st.size() || st[(size_t) pad].empty()) return "none";
    return sd::statusText (st[(size_t) pad][0].status) + " " + st[(size_t) pad][0].message;
}
bool layerOk (sdp::Processor& p, int pad) { const auto st = p.getLayerStates(); return (size_t) pad < st.size() && ! st[(size_t) pad].empty() && st[(size_t) pad][0].status == SampleStatus::Ok; }

// a portable kit A with three distinct pads (kick, snare, hat), opened in `one`
struct PortableFixture
{
    juce::File dir, kick, snare, hat, kz;
    std::unique_ptr<UserData23> ud;
    explicit PortableFixture (const juce::String& name)
    {
        dir = fresh23 (name); ud = std::make_unique<UserData23> (dir.getChildFile ("userdata"));
        kick = sdt::writeWav (name + "_kick.wav", { sdt::noiseBurst (24000, 401, 0.5f, 1.0) }, 48000, 24);
        snare = sdt::writeWav (name + "_snare.wav", { sdt::noiseBurst (24000, 402, 0.5f, 1.0) }, 48000, 24);
        hat = sdt::writeWav (name + "_hat.wav", { sdt::noiseBurst (24000, 403, 0.5f, 1.0) }, 48000, 24);
        kz = dir.getChildFile ("A.dudukitz");
        auto a = proc23(); a->assignFiles ({ kick.getFullPathName(), snare.getFullPathName(), hat.getFullPathName() }, 0, false);
        a->waitForLoads (10000); juce::String e; a->saveKit (kz, e);
    }
};
} // namespace

// GPT-V022-04: provenance survives every way a sample from a portable kit can be carried on. Each path: the cache is
// cleared, then the carried kit/preset/clipboard is opened; the layer must recover and play the SAME audio (PCM digest).
TEST (host, v023_v022_04_provenance_survives_browse_saves_presets_clipboard_and_portable_save_as)
{
    PortableFixture fx ("v023_prov");
    juce::String err;
    auto one = proc23(); CHECK (one->loadKit (fx.kz, err)); CHECK (one->waitForLoads (10000));
    CHECK (layerOk (*one, 0) && layerOk (*one, 1));
    // 1. sample browsing inside the extracted samples: pad 1 moves from kick to the next extracted file
    const auto next = one->browseSample (0, 0, +1); CHECK (one->waitForLoads (10000));
    const auto browsedDigest = layerDigest (*one, 0);
    sdt::note ("browsed_to", next.getFileName());
    CHECK (browsedDigest.isNotEmpty() && browsedDigest != digestOf (fx.kick));
    // carriers
    CHECK (one->saveKit (fx.dir.getChildFile ("Referenced.dudukit"), err));
    CHECK (one->savePadPreset (0, fx.dir.getChildFile ("Browsed.dudupad"), false, err));
    CHECK (one->savePadPreset (2, fx.dir.getChildFile ("Hat.dudupad"), false, err));
    const auto clip = one->copyPadText (1);
    struct Case { const char* name; std::function<bool (sdp::Processor&)> open; int pad; juce::String want; };
    std::vector<Case> cases {
        { "referenced kit (browsed pad)", [&] (sdp::Processor& q) { juce::String e; return q.loadKit (fx.dir.getChildFile ("Referenced.dudukit"), e); }, 0, browsedDigest },
        { "referenced kit (hat)", [&] (sdp::Processor& q) { juce::String e; return q.loadKit (fx.dir.getChildFile ("Referenced.dudukit"), e); }, 2, digestOf (fx.hat) },
        { "pad preset (browsed pad)", [&] (sdp::Processor& q) { juce::String e; return q.loadPadPreset (5, fx.dir.getChildFile ("Browsed.dudupad"), false, e); }, 5, browsedDigest },
        { "pad preset (hat)", [&] (sdp::Processor& q) { juce::String e; return q.loadPadPreset (6, fx.dir.getChildFile ("Hat.dudupad"), false, e); }, 6, digestOf (fx.hat) },
        { "clipboard (snare)", [&] (sdp::Processor& q) { juce::String e; return q.pastePadText (7, clip, false, e); }, 7, digestOf (fx.snare) },
    };
    for (auto& c : cases)
    {
        cache23().deleteRecursively();
        auto q = proc23(); CHECK (c.open (*q)); CHECK (q->waitForLoads (20000));
        const auto got = layerDigest (*q, c.pad);
        sdt::note (juce::String (c.name), statusOf (*q, c.pad));
        CHECK_MSG (layerOk (*q, c.pad) && got == c.want, c.name);
    }
    // 2. portable Save As after the cache was cleared: the new archive must contain every sample
    cache23().deleteRecursively();
    const auto c2 = fx.dir.getChildFile ("SavedAs.dudukitz");
    juce::String e2; const bool saved = one->saveKit (c2, e2);
    sdt::note ("save_as_ok", saved); sdt::note ("save_as_message", e2);
    CHECK (saved && ! e2.contains ("missing"));
    cache23().deleteRecursively();
    auto r = proc23(); CHECK (r->loadKit (c2, err)); CHECK (r->waitForLoads (20000));
    sdt::note ("saved_as_pad1", statusOf (*r, 0)); sdt::note ("saved_as_pad3", statusOf (*r, 2));
    CHECK (layerOk (*r, 0) && layerDigest (*r, 0) == browsedDigest);
    CHECK (layerOk (*r, 2) && layerDigest (*r, 2) == digestOf (fx.hat));
    // 3. collect after the cache was cleared
    cache23().deleteRecursively();
    CollectReport cr; juce::String e3;
    CHECK (one->collectKit (fx.dir.getChildFile ("Collected"), cr, e3));
    sdt::note ("collect_missing", cr.missing.joinIntoString (" | "));
    CHECK (cr.missing.isEmpty());
}

// GPT-V022-05: the warning says what is actually heard - an earlier verified copy playing, or silence - and unresolved
// archive damage is in the problem badge shown in every view
TEST (ui, v023_v022_05_archive_damage_warning_is_accurate_and_in_the_badge)
{
    juce::ScopedJuceInitialiser_GUI gui;
    PortableFixture fx ("v023_dmg");
    juce::String err; juce::MemoryBlock state;
    { auto one = proc23(); CHECK (one->loadKit (fx.kz, err)); CHECK (one->waitForLoads (10000)); one->getStateInformation (state); }
    // damage the stored snare inside the archive
    juce::MemoryBlock a, s; fx.kz.loadFileAsData (a); fx.snare.loadFileAsData (s);
    int at = -1;
    for (size_t i = 0; i + 64 < a.getSize() && at < 0; ++i) if (std::memcmp ((const char*) a.getData() + i, (const char*) s.getData() + 20000, 64) == 0) at = (int) i + 16;
    CHECK (at > 0);
    for (int k = 0; k < 32; ++k) ((char*) a.getData())[at + k] ^= 0x5a;
    fx.kz.replaceWithData (a.getData(), a.getSize());
    auto badgeOf = [] (sdp::Processor& p)
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* e = dynamic_cast<sdp::Editor*> (ed.get()); e->showView (0); e->refreshForShots();
        return e->problemBadgeText();
    };
    // (a) the earlier verified copy is still cached: it plays, and the warning says so
    {
        auto r = proc23(); r->setStateInformation (state.getData(), (int) state.getSize());
        const auto st = statusOf (*r, 1); const auto badge = badgeOf (*r);
        sdt::note ("cached_copy_layer", st); sdt::note ("cached_copy_badge", badge);
        CHECK (layerOk (*r, 1) && st.contains ("playing"));
        CHECK (badge.contains ("damaged inside the portable kit"));
    }
    // (b) no verified copy left (cache cleared): silent - and never described as playing
    cache23().deleteRecursively();
    {
        auto r = proc23(); r->setStateInformation (state.getData(), (int) state.getSize());
        const auto st = statusOf (*r, 1); const auto badge = badgeOf (*r); const auto rep = r->getLastReport().padErrors.joinIntoString (" | ");
        sdt::note ("no_copy_layer", st); sdt::note ("no_copy_badge", badge); sdt::note ("no_copy_report", rep);
        CHECK (! layerOk (*r, 1));
        CHECK (st.contains ("silent") && ! st.contains ("playing"));
        CHECK (! rep.contains ("playing the earlier"));
        CHECK (badge.contains ("damaged inside the portable kit"));
        CHECK (layerOk (*r, 0) && layerOk (*r, 2));                        // the undamaged pads recovered from the archive
    }
}

// GPT-V022-06 (verification gap): deterministic notification ordering. A host listener records every parameter
// notification. Inside a kit transaction (paused by the test hook) automation and a state capture are attempted from
// other threads. Required order: the capture waits for the transaction; the host hears of the transaction's parameter
// changes only after it ended (no lock held - a capture from the notification completes at once); what it hears equals
// what the kit and a fresh state capture hold.
TEST (host, v023_v022_06_notification_order_is_deterministic_around_a_transaction)
{
    auto p = proc23();
    auto* lvl = p->params().getParameter (sdp::padParamId (0, "level"));
    auto* pan = p->params().getParameter (sdp::padParamId (1, "pan"));
    struct L : juce::AudioProcessorParameter::Listener
    {
        sdp::Processor& p; juce::RangedAudioParameter* lvl;
        juce::CriticalSection cs; juce::StringArray events; std::atomic<int> lockHeldAtNotify { 0 }, kitDisagrees { 0 };
        std::vector<std::thread> waiting;
        L (sdp::Processor& pr, juce::RangedAudioParameter* l) : p (pr), lvl (l) {}
        void parameterValueChanged (int idx, float v) override
        {
            if (idx != lvl->getParameterIndex()) return;
            // is any state lock held right now? a capture on another thread must complete quickly
            auto done = std::make_shared<std::atomic<bool>> (false);
            waiting.emplace_back ([this, done] { juce::MemoryBlock m; p.getStateInformation (m); *done = true; });   // joined at the end
            const auto end = juce::Time::getMillisecondCounter() + 500;
            while (! done->load() && juce::Time::getMillisecondCounter() < end) juce::Thread::sleep (1);
            if (! done->load()) ++lockHeldAtNotify;
            const double plain = lvl->getNormalisableRange().convertFrom0to1 (v);
            if (std::abs (p.getKit().pads[0].levelDb - plain) > 0.01) ++kitDisagrees;
            const juce::ScopedLock sl (cs); events.add ("notify level " + juce::String (plain, 2));
        }
        void parameterGestureChanged (int, bool) override {}
    } l (*p, lvl);
    lvl->addListener (&l);
    std::atomic<int> captureDone { 0 }; juce::MemoryBlock captured; std::thread capture, automation;
    sdp::Processor::duringEditTransactionForTests = [&]
    {
        { const juce::ScopedLock sl (l.cs); l.events.add ("inside transaction"); }
        capture = std::thread ([&] { juce::MemoryBlock m; p->getStateInformation (m); captured = m; captureDone = 1; });
        automation = std::thread ([&] { pan->setValueNotifyingHost (0.9f); });      // host automation of another parameter
        juce::Thread::sleep (150);
        const juce::ScopedLock sl (l.cs); l.events.add (captureDone.load() ? "capture finished inside the transaction" : "capture waiting");
    };
    p->editKit ([] (Kit& k) { k.pads[0].levelDb = -9.0; });
    sdp::Processor::duringEditTransactionForTests = nullptr;
    { const juce::ScopedLock sl (l.cs); l.events.add ("transaction returned"); }
    capture.join(); automation.join();
    lvl->removeListener (&l);
    for (auto& t : l.waiting) t.join();
    Kit ck; juce::String id; juce::var extra; LoadReport rep;
    CHECK (decodeState (captured.getData(), captured.getSize(), ck, id, extra, rep));
    sdt::note ("events", l.events.joinIntoString (" > "));
    sdt::note ("lock_held_at_notification", l.lockHeldAtNotify.load()); sdt::note ("notified_value_not_in_kit", l.kitDisagrees.load());
    sdt::note ("captured_level", ck.pads[0].levelDb);
    CHECK (l.events.indexOf ("capture waiting") >= 0);                            // the capture waited for the transaction
    CHECK (l.events.contains ("notify level -9.00"));
    CHECK (l.events.indexOf ("notify level -9.00") > l.events.indexOf ("capture waiting"));
    CHECK (l.lockHeldAtNotify.load() == 0);                                       // delivered after the lock was released
    CHECK (l.kitDisagrees.load() == 0);                                           // what the host hears is in the kit
    CHECK (std::abs (ck.pads[0].levelDb + 9.0) < 0.01);                           // the capture holds the transaction's result
    CHECK (std::abs (pan->getValue() - 0.9f) < 1e-4f);                            // automation was not lost
}

// GPT-V022-06: concurrent kit transactions, host automation, delayed notifications, state captures and audio
// processing. Each transaction sets pads 1-8 to one level; automation moves pans; every captured state must hold one
// transaction's levels on all 8 pads (never a mixture); at the end kit, parameters, last notification and a final
// capture agree. Audio runs throughout (no locks are taken on the audio thread - checked by the RT hooks elsewhere).
TEST (host, v023_v022_06_concurrent_transactions_automation_captures_and_audio_stay_consistent)
{
    auto p = proc23 (48000, 128);
    auto smp = sdt::writeWav ("v023_conc.wav", { sdt::noiseBurst (4800, 404) }, 48000, 16);
    juce::StringArray files; for (int i = 0; i < 8; ++i) files.add (smp.getFullPathName());
    p->assignFiles (files, 0, false); CHECK (p->waitForLoads (10000));
    std::vector<juce::RangedAudioParameter*> lv, pn;
    for (int i = 0; i < 8; ++i) { lv.push_back (p->params().getParameter (sdp::padParamId (i, "level"))); pn.push_back (p->params().getParameter (sdp::padParamId (i, "pan"))); }
    struct L : juce::AudioProcessorParameter::Listener
    {
        std::atomic<float> last { -1.0f }; int idx;
        explicit L (int i) : idx (i) {}
        void parameterValueChanged (int i, float v) override { if (i == idx) last = v; }
        void parameterGestureChanged (int, bool) override {}
    } l (lv[0]->getParameterIndex());
    lv[0]->addListener (&l);
    std::atomic<bool> stop { false }; std::atomic<int> mixed { 0 }, captures { 0 }, blocks { 0 };
    std::thread audio ([&]
    {
        juce::AudioBuffer<float> buf (p->getTotalNumOutputChannels(), 128); int n = 0;
        while (! stop.load())
        {
            juce::MidiBuffer m; if (n++ % 20 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 36 + n % 8, (juce::uint8) 100), 0);
            buf.clear(); p->processBlock (buf, m); ++blocks;
        }
    });
    std::thread automation ([&] { juce::Random r (7); while (! stop.load()) { pn[(size_t) r.nextInt (8)]->setValueNotifyingHost (r.nextFloat()); juce::Thread::yield(); } });
    std::thread capturer ([&]
    {
        while (! stop.load())
        {
            juce::MemoryBlock m; p->getStateInformation (m); ++captures;
            Kit k; juce::String id; juce::var ex; LoadReport rep;
            if (! decodeState (m.getData(), m.getSize(), k, id, ex, rep)) { ++mixed; continue; }
            for (int i = 1; i < 8; ++i) if (std::abs (k.pads[(size_t) i].levelDb - k.pads[0].levelDb) > 0.01) { ++mixed; break; }
        }
    });
    double lastLevel = 0;
    for (int t = 0; t < 300; ++t)
    {
        lastLevel = -(double) (t % 40);
        p->editKit ([lastLevel] (Kit& k) { for (int i = 0; i < 8; ++i) k.pads[(size_t) i].levelDb = lastLevel; });
    }
    stop = true; audio.join(); automation.join(); capturer.join();
    lv[0]->removeListener (&l);
    juce::MemoryBlock fin; p->getStateInformation (fin);
    Kit k; juce::String id; juce::var ex; LoadReport rep; CHECK (decodeState (fin.getData(), fin.getSize(), k, id, ex, rep));
    const double paramLevel = lv[0]->getNormalisableRange().convertFrom0to1 (lv[0]->getValue());
    const double notified = lv[0]->getNormalisableRange().convertFrom0to1 (l.last.load());
    sdt::note ("captures", captures.load()); sdt::note ("mixed_captures", mixed.load()); sdt::note ("audio_blocks", blocks.load());
    sdt::note ("kit_param_notified_capture", juce::String (p->getKit().pads[0].levelDb) + " / " + juce::String (paramLevel) + " / " + juce::String (notified) + " / " + juce::String (k.pads[0].levelDb));
    CHECK (mixed.load() == 0);
    CHECK (std::abs (p->getKit().pads[0].levelDb - lastLevel) < 0.01);
    CHECK (std::abs (paramLevel - lastLevel) < 0.01);
    CHECK (std::abs (notified - lastLevel) < 0.01);                               // the host's last word is the final value
    CHECK (std::abs (k.pads[0].levelDb - lastLevel) < 0.01);
    CHECK (blocks.load() > 0);
}
