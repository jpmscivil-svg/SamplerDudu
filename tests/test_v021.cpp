// v0.2.1-beta: regression tests for GPT's independent beta review (GPT-BETA-01 … 15). Each test is first run against the
// untouched beta candidate (branch beta-candidate, 4101f66) to show the defect, then against the fix
// (docs/results/v021/baseline_vs_fix_core.txt).
#include "TestUtil.h"
#include "sd/Dsp.h"
#include "sd/Kit.h"

using namespace sd;

namespace
{
Slot slotOf (const char* type, std::initializer_list<std::pair<const char*, double>> ps)
{
    Slot s; s.type = type; for (auto& p : ps) s.params.set (p.first, p.second); return s;
}
std::array<float, dsp::kMaxParams> eqParams (float lowG, float midG, float highG)
{
    std::array<float, dsp::kMaxParams> p {};
    const auto* pi = dsp::paramInfo (dsp::BlockType::Eq3);
    for (int i = 0; i < dsp::paramCount (dsp::BlockType::Eq3); ++i) p[(size_t) i] = pi[i].def;
    p[1] = lowG; p[3] = midG; p[6] = highG;
    return p;
}
bool allFinite (const std::vector<float>& x) { for (float v : x) if (! std::isfinite (v)) return false; return true; }
} // namespace

// GPT-BETA-01: an EQ band taken through 0 dB must not keep (and later replay) its old filter history
TEST (v021, beta01_eq_band_at_zero_gain_never_resurrects_old_audio)
{
    int combos = 0, failures = 0; double worst = 0;
    for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        for (int band = 0; band < 3; ++band)
            for (int block : { 1, 16, 64, 333, 2048 })
            {
                dsp::SlotState st; st.reset (dsp::BlockType::Eq3);
                const float g18[3] = { band == 0 ? 18.0f : 0.0f, band == 1 ? 18.0f : 0.0f, band == 2 ? 18.0f : 0.0f };
                auto on = eqParams (g18[0], g18[1], g18[2]), off = eqParams (0, 0, 0);
                std::vector<float> L ((size_t) block), R ((size_t) block);
                auto run = [&] (const std::array<float, dsp::kMaxParams>& p, int samples, bool impulse, double& peak, int& ran)
                {
                    peak = 0; ran = 0;
                    for (int done = 0; done < samples; done += block)
                    {
                        const int n = std::min (block, samples - done);
                        std::fill (L.begin(), L.end(), 0.0f); std::fill (R.begin(), R.end(), 0.0f);
                        if (impulse && done == 0) { L[0] = 1.0f; R[0] = 1.0f; }
                        ran += dsp::process (st, dsp::BlockType::Eq3, p.data(), fs, L.data(), R.data(), n, (std::uint64_t) done) ? 1 : 0;
                        peak = std::max (peak, sdt::peak (L.data(), (size_t) n)); peak = std::max (peak, sdt::peak (R.data(), (size_t) n));
                    }
                };
                double pk; int ran;
                run (on, 64, true, pk, ran);                                  // impulse through +18 dB: the band rings
                run (off, (int) fs, false, pk, ran);                          // band at 0 dB, one second of silence
                const int ranWhileOff = ran;
                run (on, (int) (fs / 2), false, pk, ran);                     // back to +18 dB, still silence
                ++combos;
                worst = std::max (worst, pk);
                if (pk != 0.0 || ranWhileOff > 1) ++failures;                 // silence in → exact silence out; the block sleeps
            }
    sdt::note ("combos", combos); sdt::note ("worst_resurrected_dbfs", sdt::toDb (worst)); sdt::note ("failures", failures);
    CHECK (combos == 90);
    CHECK (failures == 0);
}

// GPT-BETA-01 through the engine: a macro sweeps a pad EQ band through 0 dB while no voice plays
TEST (v021, beta01_macro_through_zero_gain_after_a_hit_stays_silent)
{
    sdt::Harness h (48000, 64);
    auto k = sdt::kitWithPads (1);
    k.pads[0].fx.push_back (slotOf ("eq3", { { "lowGain", 18.0 }, { "lowFreq", 80.0 } }));
    k.macros[0].targets.push_back ({ "pad.0.fx.0.lowGain", -18.0, 18.0 });
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s { { sdt::makeData (sdt::noiseBurst (2400, 3), {}, 48000) } };
    h.params.macro[0] = 1.0f;                                   // +18 dB
    CHECK (h.engine.publish (sdt::snap (k, s)));
    h.noteOn (36, 127); h.run (4800);                           // hit and ring
    h.params.macro[0] = 0.5f; h.run (48000);                    // exactly 0 dB, 1 s: voice long finished
    const auto mark = h.outL.size();
    h.params.macro[0] = 1.0f; h.run (24000);                    // back to +18 dB, no voice
    double pk = 0; for (size_t i = mark; i < h.outL.size(); ++i) pk = std::max (pk, (double) std::abs (h.outL[i]));
    sdt::note ("output_after_reenable_dbfs", sdt::toDb (pk));
    CHECK (pk == 0.0);
}

// GPT-BETA-11: macro targets are validated before they reach the engine
TEST (v021, beta11_hostile_macro_targets_are_bounded_finite_and_cheap)
{
    constexpr int kCapTotal = 256;   // = kMaxMacroTargetsTotal (Kit.h, v0.2.1)
    // 1. ranges: values far outside every target's range, and an overflowing range (max - min = -inf → NaN at 0)
    Kit src = sdt::kitWithPads (1);
    src.pads[0].fx.push_back (slotOf ("eq3", {}));
    src.buses[0].used = true; src.pads[0].bus = 0;
    src.macros[0].targets = { { "pad.0.level", 1e308, -1e308 }, { "pad.0.tune", 5000, 9000 }, { "pad.0.cutoff", -50, 1e9 },
                              { "pad.0.res", -3, 40 }, { "bus.0.level", 400, 900 }, { "pad.0.fx.0.lowGain", 1e308, -1e308 } };
    LoadReport rep;
    Kit k = kitFromJson (kitToJson (src, {}), rep);
    CHECK (k.macros[0].targets.size() == 6);
    for (auto& t : k.macros[0].targets) { CHECK (std::isfinite (t.min) && std::isfinite (t.max)); }
    CHECK (k.macros[0].targets[0].min <= 12.0 && k.macros[0].targets[0].max >= -96.0);            // pad level dB range
    CHECK (k.macros[0].targets[1].min <= 48.0 && k.macros[0].targets[1].max <= 48.0);             // tune range
    CHECK (k.macros[0].targets[4].max <= 12.0);                                                   // bus level range
    sdt::Harness h (48000, 64);
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s { { sdt::makeData (sdt::noiseBurst (4800, 5), {}, 48000) } };
    CHECK (h.engine.publish (sdt::snap (k, s)));
    for (float mv : { 0.0f, 0.5f, 1.0f }) { h.params.macro[0] = mv; h.noteOn (36, 100); h.run (4800); }
    CHECK (allFinite (h.outL) && allFinite (h.outR));
    double pk = 0; for (float x : h.outL) pk = std::max (pk, (double) std::abs (x));
    sdt::note ("peak_with_hostile_ranges", pk);
    CHECK (pk < 64.0);                                                                             // +12 dB on a 0.5 burst at most, plus slack

    // 2. counts: a kit that asks for 100,000 targets is capped (load report says so), and the engine never sees more
    Kit big = sdt::kitWithPads (1);
    for (int i = 0; i < 100000; ++i) big.macros[(size_t) (i % kNumMacros)].targets.push_back ({ "pad.0.level", -6, 0 });
    LoadReport r2;
    Kit back = kitFromJson (kitToJson (big, {}), r2);
    size_t total = 0; for (auto& m : back.macros) total += m.targets.size();
    sdt::note ("targets_after_load", (int) total);
    CHECK (total <= (size_t) kCapTotal);
    CHECK (r2.padErrors.joinIntoString ("|").contains ("macro"));
    auto snap = sdt::snap (big, { { sdt::makeData (sdt::noiseBurst (480, 1), {}, 48000) } });     // built in code: capped at snapshot build too
    CHECK (snap->macroTargets.size() <= (size_t) kCapTotal);
}

// GPT-BETA-12: identical parameter changes at identical sample positions give identical output at any block size
TEST (v021, beta12_dynamic_parameter_changes_are_block_size_invariant)
{
    auto k = sdt::kitWithPads (2);
    k.buses[0].used = true; k.buses[0].output = 0; k.pads[1].bus = 0;
    k.pads[0].fx.push_back (slotOf ("comp", { { "threshDb", -30.0 } }));
    k.macros[0].targets.push_back ({ "bus.0.level", -24.0, 6.0 }); k.macros[1].targets.push_back ({ "pad.0.pan", -1.0, 1.0 });
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s { { sdt::makeData (sdt::sine (96000, 110, 48000, 0.5f), {}, 48000) },
                                                                    { sdt::makeData (sdt::sine (96000, 220, 48000, 0.4f), {}, 48000) } };
    std::vector<std::vector<float>> outs;
    for (int block : { 16, 64, 128, 512 })
    {
        sdt::Harness h (48000, block);
        CHECK (h.engine.publish (sdt::snap (k, s)));
        h.noteOn (36, 100); h.noteOn (37, 100);
        juce::Random r (5);
        for (int seg = 0; seg < 24; ++seg)               // every 512 samples: new level, pan, master, macros (common block boundary)
        {
            h.params.pad[0].level = -20.0f + 20.0f * r.nextFloat(); h.params.pad[1].pan = r.nextFloat() * 2 - 1;
            h.params.masterDb = -6.0f * r.nextFloat(); h.params.macro[0] = r.nextFloat(); h.params.macro[1] = r.nextFloat();
            h.run (512);
        }
        outs.push_back (h.outL);
    }
    double worst = -600;
    for (size_t i = 1; i < outs.size(); ++i) worst = std::max (worst, sdt::diffDb (outs[0], outs[i]));
    sdt::note ("worst_diff_db_vs_block16", worst);
    CHECK (worst < -120.0);
}

// ------------------------------------------------------------------------------------------------ file safety
#include "sd/Presets.h"
#include "sd/Render.h"
#include <thread>
#include <atomic>
#include <fstream>

namespace
{
juce::File freshDir (const juce::String& name) { auto d = sdt::tempDir().getChildFile (name); d.deleteRecursively(); d.createDirectory(); return d; }
juce::File noiseWav (const juce::File& dir, const juce::String& name, unsigned seed, int frames = 9600)
{
    auto f = sdt::writeWav (name + juce::String ((int) seed) + "_v021.wav", { sdt::noiseBurst (frames, seed) }, 48000, 24);
    auto dst = dir.getChildFile (name); dst.deleteFile(); f.copyFileTo (dst); return dst;
}
Layer layerOf (const juce::File& f) { Layer l; l.sample.absPath = f.getFullPathName(); l.sample.fileHash = fileSha256 (f); return l; }
juce::File monolithOf (const juce::File& dir, std::initializer_list<juce::File> samples, const juce::String& name = "V021")
{
    Kit k = Kit::makeDefault(); k.name = name; int p = 0;
    for (auto& s : samples) k.pads[(size_t) p++].layers = { layerOf (s) };
    auto f = dir.getChildFile (name + ".dudukitz"); f.deleteFile();
    juce::String err; CollectReport rep;
    writeMonolith (k, f, err, &rep);
    return f;
}
// overwrite `count` bytes in the middle of `f`, same size, modification time restored
void damageKeepingSizeAndTime (const juce::File& f, juce::int64 at, int count, juce::uint8 value)
{
    const auto t = f.getLastModificationTime();
    juce::MemoryBlock m; f.loadFileAsData (m);
    for (int i = 0; i < count; ++i) static_cast<juce::uint8*> (m.getData())[at + i] = value;
    f.replaceWithData (m.getData(), m.getSize());
    f.setLastModificationTime (t);
}
} // namespace

// GPT-BETA-08 (a): a cached copy changed on disk (same size, same time) is never used again
TEST (v021, beta08_damaged_cache_files_are_detected_and_extracted_again)
{
    const auto src = freshDir ("v021_m1"), cache = freshDir ("v021_m1_cache");
    auto a = noiseWav (src, "kick.wav", 71);
    const auto file = monolithOf (src, { a });
    Kit k1; LoadReport r1;
    CHECK (openMonolith (file, cache, k1, r1) && r1.padErrors.isEmpty());
    const juce::File cached (k1.pads[0].layers[0].sample.absPath);
    CHECK (fileSha256 (cached) == fileSha256 (a));
    // the cache is reused: a second open must not rewrite the extracted file (CLAUDE-V021-01: it never was reused)
    const juce::Time old (2000, 0, 1, 0, 0);
    cached.setLastModificationTime (old);
    { Kit kr; LoadReport rr; CHECK (openMonolith (file, cache, kr, rr) && rr.padErrors.isEmpty()); }
    sdt::note ("cache_reused", cached.getLastModificationTime() == old);
    CHECK (cached.getLastModificationTime() == old);
    damageKeepingSizeAndTime (cached, 2000, 64, 0x55);                  // the cache file is changed behind our back
    Kit k2; LoadReport r2;
    CHECK (openMonolith (file, cache, k2, r2));
    sdt::note ("reopen_notes", r2.padErrors.joinIntoString (" | "));
    CHECK (fileSha256 (juce::File (k2.pads[0].layers[0].sample.absPath)) == fileSha256 (a));   // the archive's audio, not the damaged copy
    juce::File (k2.pads[0].layers[0].sample.absPath).deleteFile();      // a cached file removed: extracted again too
    Kit k3; LoadReport r3;
    CHECK (openMonolith (file, cache, k3, r3) && fileSha256 (juce::File (k3.pads[0].layers[0].sample.absPath)) == fileSha256 (a));
}

// GPT-BETA-08 (b): an archive whose contents changed with the same size and time is not confused with the old one
TEST (v021, beta08_same_size_same_time_archive_changes_never_reuse_the_wrong_cache)
{
    const auto src = freshDir ("v021_m2"), cache = freshDir ("v021_m2_cache");
    auto a = noiseWav (src, "snare.wav", 81);
    const auto file = monolithOf (src, { a }, "Same");
    Kit k1; LoadReport r1; CHECK (openMonolith (file, cache, k1, r1));
    const auto t = file.getLastModificationTime(); const auto size = file.getSize();
    // 1. a different, valid archive with the same size and time (new audio, new CRCs)
    auto b = noiseWav (src, "snare.wav", 82);
    const auto file2 = monolithOf (src, { b }, "Same");
    file2.setLastModificationTime (t);
    CHECK (file2.getSize() == size);
    Kit k2; LoadReport r2; CHECK (openMonolith (file2, cache, k2, r2));
    CHECK (fileSha256 (juce::File (k2.pads[0].layers[0].sample.absPath)) == fileSha256 (b));
    // 2. the archive's sample bytes damaged in place (CRC no longer matches), size and time kept: the cached copy is the
    //    intact audio the archive declares
    juce::MemoryBlock m; file2.loadFileAsData (m);
    juce::int64 riff = -1; for (size_t i = 0; i + 4 < m.getSize(); ++i) if (std::memcmp (static_cast<const char*> (m.getData()) + i, "RIFF", 4) == 0) { riff = (juce::int64) i; break; }
    CHECK (riff > 0);
    damageKeepingSizeAndTime (file2, riff + 4000, 32, 0x11);
    //    → reported and not loaded, also when an intact extracted copy is still cached (the cache never hides damage)
    Kit k3; LoadReport r3; CHECK (openMonolith (file2, cache, k3, r3));
    sdt::note ("damaged_archive_notes", r3.padErrors.joinIntoString (" | "));
    CHECK (r3.padErrors.joinIntoString ("|").contains ("CRC"));
    CHECK (k3.pads[0].layers[0].sample.absPath.isEmpty());
}

// GPT-BETA-08 (c): two instances opening the same archive at the same time
TEST (v021, beta08_concurrent_opens_share_one_verified_cache)
{
    const auto src = freshDir ("v021_m3");
    auto a = noiseWav (src, "a.wav", 91, 48000), b = noiseWav (src, "b.wav", 92, 48000), c = noiseWav (src, "c.wav", 93, 48000);
    const auto file = monolithOf (src, { a, b, c }, "Conc");
    const juce::String ha = fileSha256 (a), hb = fileSha256 (b), hc = fileSha256 (c);
    int bad = 0;
    for (int it = 0; it < 25; ++it)
    {
        const auto cache = freshDir ("v021_m3_cache_" + juce::String (it));
        std::atomic<int> go { 0 }; std::atomic<int> fails { 0 };
        auto run = [&]
        {
            ++go; while (go.load() < 2) std::this_thread::yield();
            Kit k; LoadReport r;
            const bool ok = openMonolith (file, cache, k, r);
            const bool good = ok && r.padErrors.isEmpty()
                              && fileSha256 (juce::File (k.pads[0].layers[0].sample.absPath)) == ha
                              && fileSha256 (juce::File (k.pads[1].layers[0].sample.absPath)) == hb
                              && fileSha256 (juce::File (k.pads[2].layers[0].sample.absPath)) == hc;
            if (! good) ++fails;
        };
        std::thread t1 (run), t2 (run); t1.join(); t2.join();
        bad += fails.load();
    }
    sdt::note ("failed_opens_of_50", bad);
    CHECK (bad == 0);
}

// GPT-BETA-09: archive metadata is bounded before it is allocated
TEST (v021, beta09_oversized_central_directory_and_kit_json_are_rejected_before_allocation)
{
    const auto src = freshDir ("v021_m4");
    auto a = noiseWav (src, "a.wav", 95);
    const auto good = monolithOf (src, { a }, "Meta");
    // 1. EOCD claiming a 64 MB central directory at offset 0 (sparse file): the reader must refuse to allocate it
    juce::MemoryBlock m; good.loadFileAsData (m);
    const auto big = src.getChildFile ("BigDir.dudukitz");
    {
        const juce::int64 target = (juce::int64) 64 << 20;
        std::ofstream o (big.getFullPathName().toStdString(), std::ios::binary | std::ios::trunc);
        o.write (static_cast<const char*> (m.getData()), (std::streamsize) m.getSize() - 22);
        o.seekp (target - 22);
        juce::uint8 e[22]; std::memcpy (e, static_cast<const char*> (m.getData()) + m.getSize() - 22, 22);
        const juce::uint32 cdSize = (juce::uint32) (target - 22), cdOff = 0;
        std::memcpy (e + 12, &cdSize, 4); std::memcpy (e + 16, &cdOff, 4);
        o.write (reinterpret_cast<const char*> (e), 22);
    }
    std::vector<MonolithEntry> es; juce::StringArray probs;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    CHECK (! validateMonolith (big, es, probs));
    sdt::note ("bigdir_problems", probs.joinIntoString (" | ")); sdt::note ("bigdir_ms", juce::Time::getMillisecondCounterHiRes() - t0);
    CHECK (probs.joinIntoString ("|").contains ("central directory larger than"));
    // 2. a 17 MB kit.json (a 17 MB kit name) is refused before it is read into memory
    Kit k = Kit::makeDefault(); k.name = juce::String::repeatedString ("N", 17 << 20);
    k.pads[0].layers = { layerOf (a) };
    const auto fat = src.getChildFile ("Fat.dudukitz");
    juce::String err; CollectReport rep;
   #ifdef SD_PRESETS_V021
    CHECK (! writeMonolith (k, fat, err, &rep));                         // the writer refuses what the reader would refuse
    MonolithLimits wl; wl.maxKitJsonBytes = (juce::int64) 64 << 20;      // write it anyway (a hostile archive)
    CHECK (writeMonolith (k, fat, err, &rep, wl));
   #else
    CHECK (writeMonolith (k, fat, err, &rep));
   #endif
    std::vector<MonolithEntry> es2; juce::StringArray p2;
    CHECK (! validateMonolith (fat, es2, p2));
    sdt::note ("fat_problems", p2.joinIntoString (" | "));
    CHECK (p2.joinIntoString ("|").contains ("kit.json larger than"));
}

// GPT-BETA-10: two renders to the same new file at the same time – exactly one may succeed, nothing is overwritten
TEST (v021, beta10_simultaneous_renders_to_one_name_never_both_succeed)
{
    auto k = sdt::kitWithPads (1);
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s { { sdt::makeData (sdt::noiseBurst (24000, 4), {}, 48000) } };
    const auto dir = freshDir ("v021_r");
    int both = 0, none = 0;
    for (int it = 0; it < 60; ++it)
    {
        const auto target = dir.getChildFile ("race" + juce::String (it) + ".wav");
        std::atomic<int> go { 0 }; std::atomic<int> ok { 0 };
        auto run = [&] (int vel)
        {
            RenderPadOptions o; o.velocity = vel;
            ++go; while (go.load() < 2) std::this_thread::yield();
            if (renderPadToNewFile (k, 0, s, target, o).ok) ++ok;
        };
        std::thread t1 (run, 100), t2 (run, 60); t1.join(); t2.join();
        both += ok.load() == 2 ? 1 : 0; none += ok.load() == 0 ? 1 : 0;
    }
    sdt::note ("iterations_where_both_reported_success", both); sdt::note ("iterations_where_none_succeeded", none);
    CHECK (both == 0);
    CHECK (none == 0);
}

// CLAUDE-V021-02 (found with GPT's failure-injection advice): a save that hits a full disk must fail and keep the old file.
// C1: runs on every platform through the test fault gate (the RLIMIT_FSIZE original follows, POSIX only).
TEST (v021, disk_full_during_a_kit_save_never_replaces_the_kit_with_a_truncated_file)
{
    const auto d = freshDir ("v021_full");
    const auto f = d.getChildFile ("Kit.dudukit");
    Kit a = Kit::makeDefault(); a.name = "A";
    juce::String err;
    CHECK (saveKitFile (a, f, err));
    const auto before = f.loadFileAsString();
    Kit b = a; b.name = juce::String::repeatedString ("B", 20000);         // the new version is larger than the space left
    juce::String err2; bool ok = false;
    { sdt::DiskFullAfter full ((juce::int64) before.length() + 1024); ok = saveKitFile (b, f, err2); }
    sdt::note ("save_reported_ok", ok); sdt::note ("error", err2);
    sdt::note ("file_bytes_after", (int) f.getSize()); sdt::note ("file_bytes_before", (int) before.length());
    CHECK (! ok);
    CHECK (f.loadFileAsString() == before);
    Kit back; LoadReport rep; CHECK (loadKitFile (f, back, rep) && back.name == "A");
}

#if ! JUCE_WINDOWS
#include <sys/resource.h>
#include <csignal>
// The original RLIMIT_FSIZE version (POSIX only): a real file-size limit from the OS, kept as an additional check
TEST (v021, disk_full_during_a_kit_save_never_replaces_the_kit_with_a_truncated_file_rlimit)
{
    const auto d = freshDir ("v021_full");
    const auto f = d.getChildFile ("Kit.dudukit");
    Kit a = Kit::makeDefault(); a.name = "A";
    juce::String err;
    CHECK (saveKitFile (a, f, err));
    const auto before = f.loadFileAsString();
    Kit b = a; b.name = juce::String::repeatedString ("B", 20000);         // the new version is larger than the space left
    struct rlimit old {}; getrlimit (RLIMIT_FSIZE, &old);
    auto oldSig = std::signal (SIGXFSZ, SIG_IGN);
    struct rlimit small = old; small.rlim_cur = (rlim_t) before.length() + 1024; setrlimit (RLIMIT_FSIZE, &small);
    juce::String err2; const bool ok = saveKitFile (b, f, err2);
    setrlimit (RLIMIT_FSIZE, &old); std::signal (SIGXFSZ, oldSig);
    sdt::note ("save_reported_ok", ok); sdt::note ("error", err2);
    sdt::note ("file_bytes_after", (int) f.getSize()); sdt::note ("file_bytes_before", (int) before.length());
    CHECK (! ok);
    CHECK (f.loadFileAsString() == before);
    Kit back; LoadReport rep; CHECK (loadKitFile (f, back, rep) && back.name == "A");
}
#endif
