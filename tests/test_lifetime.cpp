// Buffer/snapshot/tracker lifetime (spec 13 §4.3, GPT M1 instruction): sample replacement, preset changes, instance
// destruction and host lifecycle. Run under ASan/UBSan and TSan in CI.
#include "TestUtil.h"
#include <thread>

using namespace sd;

TEST (lifetime, old_buffers_live_until_the_last_voice_and_are_then_freed)
{
    sdt::Harness h (48000, 64);
    auto k = sdt::kitWithPads (1);
    std::weak_ptr<const SampleData> oldW;
    {
        auto a = sdt::makeData (std::vector<float> (4800, 0.5f), {}, 48000);
        oldW = a;
        h.engine.publish (sdt::snap (k, { { a } }));
    }
    h.noteOn (36); h.run (640);
    h.engine.publish (sdt::snap (k, { { sdt::makeData (std::vector<float> (4800, 0.25f), {}, 48000) } }));   // replace while playing
    h.run (640); h.engine.collectGarbage();
    CHECK (! oldW.expired());                          // the playing voice still references the old buffer
    CHECK (std::abs (h.outL.back() - 0.5f * (100.f / 127) * (100.f / 127)) < 1e-6f);   // and keeps playing the old audio
    h.run (4800); h.engine.collectGarbage(); h.run (64); h.engine.collectGarbage();
    CHECK (oldW.expired());                            // freed on the message thread after the voice ended
    CHECK (h.engine.stats().snapshotsRetired.load() >= 1);
    h.noteOn (36); h.outL.clear(); h.run (64);
    CHECK (std::abs (h.outL[10] - 0.25f * (100.f / 127) * (100.f / 127)) < 1e-6f);
}

TEST (lifetime, untaken_pending_snapshot_is_dropped_safely)
{
    sdt::Harness h;
    auto k = sdt::kitWithPads (1);
    for (int i = 0; i < 50; ++i) h.engine.publish (sdt::snap (k, { { sdt::makeData (std::vector<float> (100, (float) i / 100), {}, 48000) } }));
    h.runBlock();
    CHECK (h.engine.stats().snapshotsTaken.load() <= 2);
}

TEST (lifetime, many_replacements_while_voices_hold_old_snapshots)
{
    sdt::Harness h (48000, 64);
    auto k = sdt::kitWithPads (8);
    for (auto& p : k.pads) p.polyLimit = 16;
    std::vector<std::weak_ptr<const SampleData>> all;
    for (int round = 0; round < 200; ++round)
    {
        std::vector<std::vector<std::shared_ptr<const SampleData>>> s;
        for (int i = 0; i < 8; ++i) { auto d = sdt::makeData (std::vector<float> (24000, 0.1f), {}, 48000); all.push_back (d); s.push_back ({ d }); }
        h.engine.publish (sdt::snap (k, s));
        for (int i = 0; i < 8; ++i) h.noteOn (36 + i);
        h.runBlock();
        if (round % 7 == 0) h.engine.collectGarbage();
        h.outL.clear(); h.outR.clear();
    }
    sdt::note ("deferred", (juce::int64) h.engine.stats().snapshotDeferred.load());
    // let everything finish, then everything except the current kit must be gone
    for (int b = 0; b < 1000; ++b) { h.runBlock(); if (b % 10 == 0) h.engine.collectGarbage(); h.outL.clear(); h.outR.clear(); }
    h.engine.collectGarbage();
    int alive = 0; for (auto& w : all) alive += w.expired() ? 0 : 1;
    sdt::note ("aliveBuffers", alive);
    CHECK (alive == 8);
}

TEST (lifetime, concurrent_audio_and_message_threads)   // the TSan job runs this
{
    for (int trial = 0; trial < 3; ++trial)
    {
        auto eng = std::make_unique<Engine>();
        OwnedParams params;
        eng->setParams (params.ptrs());
        eng->prepare (48000, 128);
        auto k = sdt::kitWithPads (16);
        for (auto& p : k.pads) if (p.used) { p.chokeGroup = 1; p.polyLimit = 2; }
        eng->publish (sdt::snap (k, { { sdt::makeData (std::vector<float> (9000, 0.1f), {}, 44100) } }));
        std::atomic<bool> run { true };
        std::atomic<int> blocks { 0 };
        std::thread audio ([&]
        {
            std::vector<std::vector<float>> L (kNumOutputs, std::vector<float> (128)), R = L;
            std::array<float*, kNumOutputs> pl {}, pr {};
            for (int o = 0; o < kNumOutputs; ++o) { pl[(size_t) o] = L[(size_t) o].data(); pr[(size_t) o] = R[(size_t) o].data(); }
            juce::MidiBuffer midi; Transport t; t.hasPosition = true; t.playing = true;
            int b = 0;
            while (run.load())
            {
                midi.clear();
                if (b % 3 == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 36 + (b % 16), (juce::uint8) 100), b % 128);
                eng->process (pl.data(), pr.data(), 128, midi, t);
                t.timeInSamples += (b % 500 == 499) ? 100000 : 128;
                ++b; blocks.store (b);
            }
            eng->releaseResources();   // host: audio stops, then resources are released on the audio side of the contract
        });
        // a second non-audio thread (hosts may call setState from a background thread) publishing and collecting too
        std::thread other ([&]
        {
            for (int i = 0; i < 150; ++i)
            {
                eng->publish (sdt::snap (k, { { sdt::makeData (std::vector<float> (500, 0.02f), {}, 44100) } }));
                eng->collectGarbage();
                std::this_thread::sleep_for (std::chrono::microseconds (300));
            }
        });
        std::vector<std::vector<std::shared_ptr<const SampleData>>> s;
        for (int i = 0; i < 300; ++i)
        {
            s.clear();
            for (int p = 0; p < 16; ++p) s.push_back ({ sdt::makeData (std::vector<float> (2000 + 100 * (size_t) p, 0.05f), {}, 48000) });
            eng->publish (sdt::snap (k, s));
            params.pad[(size_t) (i % 16)].tune = (float) (i % 13) - 6;
            params.pad[(size_t) (i % 16)].level = -(float) (i % 20);
            ListenEvent ev[16]; eng->setListening (i % 2 == 0); eng->readListen (ev, 16);
            juce::ignoreUnused (eng->activeVoices(), eng->activeTrackers(), eng->padActivity (i % 16));
            if (i % 5 == 0) eng->collectGarbage();
            std::this_thread::sleep_for (std::chrono::microseconds (200));
        }
        other.join();
        run.store (false);
        audio.join();
        CHECK (blocks.load() > 10);
        eng.reset();   // instance destruction with voices/trackers possibly still active
    }
}
