// v0.2.2-beta (GPT v0.2.1 corrective review): core regressions. Every test here uses only API that exists in the
// untouched v0.2.1 baseline, so the same file runs against both (docs/results/v022/baseline_vs_fix_core.txt).
#include "TestUtil.h"
#include "sd/Presets.h"
#include <atomic>
#include <thread>
#if ! JUCE_WINDOWS
 #include <sys/resource.h>
 #include <csignal>
#endif

using namespace sd;

namespace
{
juce::File dir22 (const juce::String& n) { auto d = sdt::tempDir().getChildFile (n); d.deleteRecursively(); d.createDirectory(); return d; }

#if ! JUCE_WINDOWS
struct DiskLimit   // RLIMIT_FSIZE: any file write beyond `bytes` fails (the "disk full" injection used since v0.2.1)
{
    struct rlimit old {}; void (*oldSig) (int) = nullptr;
    explicit DiskLimit (juce::int64 bytes)
    {
        getrlimit (RLIMIT_FSIZE, &old); oldSig = std::signal (SIGXFSZ, SIG_IGN);
        struct rlimit s = old; s.rlim_cur = (rlim_t) bytes; setrlimit (RLIMIT_FSIZE, &s);
    }
    ~DiskLimit() { setrlimit (RLIMIT_FSIZE, &old); std::signal (SIGXFSZ, oldSig); }
};
#endif
}

// GPT-V021-05: two collects into the same folder at the same time, each with a different "snare.wav". Every collected
// kit must reference a file whose bytes are its own source (never the other kit's audio).
TEST (v022, v021_05_concurrent_collect_never_swaps_a_sample)
{
    const auto srcA = dir22 ("v022_colA"), srcB = dir22 ("v022_colB");
    auto a = srcA.getChildFile ("snare.wav"); sdt::writeWav ("v022_snA.wav", { sdt::noiseBurst (48000, 901) }, 48000, 24).copyFileTo (a);
    auto b = srcB.getChildFile ("snare.wav"); sdt::writeWav ("v022_snB.wav", { sdt::noiseBurst (48000, 902) }, 48000, 24).copyFileTo (b);
    const auto ha = fileSha256 (a), hb = fileSha256 (b);
    auto kitFor = [] (const juce::File& f, const juce::String& name)
    {
        Kit k = Kit::makeDefault(); k.name = name;
        Layer l; l.sample.absPath = f.getFullPathName(); l.sample.fileHash = fileSha256 (f); k.pads[0].layers = { l };
        return k;
    };
    const Kit ka = kitFor (a, "KitA"), kb = kitFor (b, "KitB");
    int rounds = 0, wrong = 0, failed = 0;
    for (int r = 0; r < 150; ++r)
    {
        const auto d = dir22 ("v022_col_dst");
        std::atomic<int> go { 0 };
        CollectReport ra, rb; bool oka = false, okb = false;
        std::thread ta ([&] { while (go.load() == 0) {} oka = collectKit (ka, d, ra); });
        std::thread tb ([&] { while (go.load() == 0) {} okb = collectKit (kb, d, rb); });
        go = 1; ta.join(); tb.join();
        ++rounds;
        if (! oka || ! okb)
        {
            if (failed++ < 3) sdt::note ("failure_" + juce::String (failed), (oka ? juce::String() : "A: " + ra.errors.joinIntoString ("; ") + " saved=" + juce::String ((int) ra.saved))
                                                                          + (okb ? juce::String() : " B: " + rb.errors.joinIntoString ("; ") + " saved=" + juce::String ((int) rb.saved)));
            continue;
        }
        Kit la, lb; LoadReport e1, e2;
        if (! loadKitFile (ra.kitFile, la, e1) || ! loadKitFile (rb.kitFile, lb, e2)) { ++failed; continue; }
        auto pathOf = [] (const Kit& k, const juce::File& kf) { auto s = k.pads[0].layers[0].sample; return s.absPath.isNotEmpty() ? juce::File (s.absPath) : kf.getParentDirectory().getChildFile (s.relPath); };
        if (fileSha256 (pathOf (la, ra.kitFile)) != ha) ++wrong;
        if (fileSha256 (pathOf (lb, rb.kitFile)) != hb) ++wrong;
    }
    sdt::note ("rounds", rounds); sdt::note ("kits_with_the_wrong_audio", wrong); sdt::note ("collect_failures", failed);
    CHECK (wrong == 0);
    CHECK (failed == 0);
}

// a deterministic version of the same race: the other kit's file appears under the target name between the check
// and the copy (simulated by creating it first). The collect must not overwrite it, nor reference it.
TEST (v022, v021_05_collect_never_overwrites_or_adopts_a_different_existing_file)
{
    const auto src = dir22 ("v022_col1_src"), d = dir22 ("v022_col1_dst");
    auto a = src.getChildFile ("snare.wav"); sdt::writeWav ("v022_c1a.wav", { sdt::noiseBurst (24000, 911) }, 48000, 24).copyFileTo (a);
    d.getChildFile ("Samples").createDirectory();
    sdt::writeWav ("v022_c1b.wav", { sdt::noiseBurst (24000, 912) }, 48000, 24).copyFileTo (d.getChildFile ("Samples/snare.wav"));
    const auto other = fileSha256 (d.getChildFile ("Samples/snare.wav"));
    Kit k = Kit::makeDefault(); k.name = "K";
    Layer l; l.sample.absPath = a.getFullPathName(); l.sample.fileHash = fileSha256 (a); k.pads[0].layers = { l };
    CollectReport r; CHECK (collectKit (k, d, r));
    Kit back; LoadReport e; CHECK (loadKitFile (r.kitFile, back, e));
    const auto s = back.pads[0].layers[0].sample;
    const auto f = s.absPath.isNotEmpty() ? juce::File (s.absPath) : r.kitFile.getParentDirectory().getChildFile (s.relPath);
    sdt::note ("referenced", f.getFullPathName());
    CHECK (fileSha256 (f) == fileSha256 (a));
    CHECK (fileSha256 (d.getChildFile ("Samples/snare.wav")) == other);   // the existing file is untouched
}

// concurrent kit saves to the same file: the file always loads as one of the two kits, never a mixture or a fragment
TEST (v022, v021_06_concurrent_kit_saves_leave_one_complete_kit)
{
    const auto d = dir22 ("v022_csave");
    const auto f = d.getChildFile ("Same.dudukit");
    Kit a = sdt::kitWithPads (8), b = sdt::kitWithPads (3); a.name = "A"; b.name = "B";
    a.pads[0].name = juce::String::repeatedString ("a", 30000);
    int bad = 0;
    for (int r = 0; r < 60; ++r)
    {
        std::atomic<int> go { 0 }; juce::String ea, eb;
        std::thread ta ([&] { while (go.load() == 0) {} saveKitWithBackups (a, f, ea, 4); });
        std::thread tb ([&] { while (go.load() == 0) {} saveKitWithBackups (b, f, eb, 4); });
        go = 1; ta.join(); tb.join();
        Kit back; LoadReport rep;
        if (! loadKitFile (f, back, rep) || ! (back.name == "A" || back.name == "B")) ++bad;
        for (auto& bk : listBackups (f)) { Kit x; LoadReport rx; if (! loadKitFile (bk, x, rx)) ++bad; }
    }
    sdt::note ("damaged_kit_or_backup_files", bad);
    CHECK (bad == 0);
}

// GPT-V021-07: a rolling backup that cannot be written completely is never published, and older good backups are not
// pruned because of it
TEST (v022, v021_07_failed_rolling_backup_keeps_the_good_backups)
{
    const auto d = dir22 ("v022_bak");
    const auto f = d.getChildFile ("Roll.dudukit");
    Kit big = sdt::kitWithPads (4); big.name = juce::String::repeatedString ("B", 40000);   // ~40 KB kit file
    Kit small = sdt::kitWithPads (2); small.name = "small";
    juce::String e;
    for (int i = 1; i <= 3; ++i) { big.pads[0].name = "version " + juce::String (i); CHECK (saveKitWithBackups (big, f, e, 2)); }
    const auto lastGood = f.loadFileAsString();               // version 3
    auto validBackups = [&] { int n = 0; for (auto& bk : listBackups (f)) { Kit x; LoadReport r; if (loadKitFile (bk, x, r)) ++n; } return n; };
    const int before = validBackups();
    bool ok = false; juce::String err;
    {
        sdt::DiskFullAfter lim ((juce::int64) f.getSize() / 2);   // a copy of the old kit does not fit (C1: every platform)
        ok = saveKitWithBackups (small, f, err, 2);
    }
    juce::String files; for (auto& bk : listBackups (f)) files << bk.getFileName() << " (" << bk.getSize() << ") ";
    sdt::note ("save_ok", ok); sdt::note ("message", err); sdt::note ("valid_backups_before", before);
    sdt::note ("valid_backups_after", validBackups()); sdt::note ("backup_files_after", files);
    CHECK (validBackups() >= before);                          // nothing good was pruned
    bool previousSurvives = f.loadFileAsString() == lastGood || f.withFileExtension ("dudukit.bak").loadFileAsString() == lastGood;
    for (auto& bk : listBackups (f)) previousSurvives = previousSurvives || bk.loadFileAsString() == lastGood;
    sdt::note ("previous_version_survives_complete", previousSurvives);
    CHECK (previousSurvives);
    for (auto& bk : listBackups (f)) { Kit x; LoadReport r; CHECK_MSG (loadKitFile (bk, x, r), bk.getFileName()); }   // no fragment
    Kit back; LoadReport r; CHECK (loadKitFile (f, back, r));
}

// GPT-V021-07: a damaged favourites/recent index that cannot be preserved is never overwritten
TEST (v022, v021_07_damaged_index_is_never_lost)
{
    const auto d = dir22 ("v022_idx");
    const auto f = d.getChildFile ("index.json");
    juce::String garbage = "{ not json " + juce::String::repeatedString ("\x01 user data ", 6000);   // ~70 KB
    f.replaceWithText (garbage);
    bool saved = true;
    {
        sdt::DiskFullAfter lim (16 * 1024);                    // a copy of the damaged index cannot be written (C1: every platform)
        PresetIndex idx (f);
        idx.load();
        idx.setFavourite (d.getChildFile ("x.dudukit"), true);
        saved = idx.save();
    }
    const bool kept = f.loadFileAsString() == garbage || d.getChildFile ("index.json.corrupt").loadFileAsString() == garbage;
    juce::String files; for (auto& x : d.findChildFiles (juce::File::findFiles, false)) files << x.getFileName() << " (" << x.getSize() << ") ";
    sdt::note ("save_reported_ok", saved); sdt::note ("damaged_index_still_somewhere", kept); sdt::note ("files", files);
    CHECK (kept);
}
#if ! JUCE_WINDOWS
// GPT-V021-07: a rolling backup that cannot be written completely is never published, and older good backups are not
// pruned because of it
TEST (v022, v021_07_failed_rolling_backup_keeps_the_good_backups_rlimit)   // original RLIMIT_FSIZE version
{
    const auto d = dir22 ("v022_bak_rl");
    const auto f = d.getChildFile ("Roll.dudukit");
    Kit big = sdt::kitWithPads (4); big.name = juce::String::repeatedString ("B", 40000);   // ~40 KB kit file
    Kit small = sdt::kitWithPads (2); small.name = "small";
    juce::String e;
    for (int i = 1; i <= 3; ++i) { big.pads[0].name = "version " + juce::String (i); CHECK (saveKitWithBackups (big, f, e, 2)); }
    const auto lastGood = f.loadFileAsString();               // version 3
    auto validBackups = [&] { int n = 0; for (auto& bk : listBackups (f)) { Kit x; LoadReport r; if (loadKitFile (bk, x, r)) ++n; } return n; };
    const int before = validBackups();
    bool ok = false; juce::String err;
    {
        DiskLimit lim ((juce::int64) f.getSize() / 2);       // the new kit fits, a copy of the old one does not
        ok = saveKitWithBackups (small, f, err, 2);
    }
    juce::String files; for (auto& bk : listBackups (f)) files << bk.getFileName() << " (" << bk.getSize() << ") ";
    sdt::note ("save_ok", ok); sdt::note ("message", err); sdt::note ("valid_backups_before", before);
    sdt::note ("valid_backups_after", validBackups()); sdt::note ("backup_files_after", files);
    CHECK (validBackups() >= before);                          // nothing good was pruned
    bool previousSurvives = f.loadFileAsString() == lastGood || f.withFileExtension ("dudukit.bak").loadFileAsString() == lastGood;
    for (auto& bk : listBackups (f)) previousSurvives = previousSurvives || bk.loadFileAsString() == lastGood;
    sdt::note ("previous_version_survives_complete", previousSurvives);
    CHECK (previousSurvives);
    for (auto& bk : listBackups (f)) { Kit x; LoadReport r; CHECK_MSG (loadKitFile (bk, x, r), bk.getFileName()); }   // no fragment
    Kit back; LoadReport r; CHECK (loadKitFile (f, back, r));
}

// GPT-V021-07: a damaged favourites/recent index that cannot be preserved is never overwritten
TEST (v022, v021_07_damaged_index_is_never_lost_rlimit)   // original RLIMIT_FSIZE version
{
    const auto d = dir22 ("v022_idx_rl");
    const auto f = d.getChildFile ("index.json");
    juce::String garbage = "{ not json " + juce::String::repeatedString ("\x01 user data ", 6000);   // ~70 KB
    f.replaceWithText (garbage);
    bool saved = true;
    {
        DiskLimit lim (16 * 1024);                             // a copy of the damaged index cannot be written
        PresetIndex idx (f);
        idx.load();
        idx.setFavourite (d.getChildFile ("x.dudukit"), true);
        saved = idx.save();
    }
    const bool kept = f.loadFileAsString() == garbage || d.getChildFile ("index.json.corrupt").loadFileAsString() == garbage;
    juce::String files; for (auto& x : d.findChildFiles (juce::File::findFiles, false)) files << x.getFileName() << " (" << x.getSize() << ") ";
    sdt::note ("save_reported_ok", saved); sdt::note ("damaged_index_still_somewhere", kept); sdt::note ("files", files);
    CHECK (kept);
}
#endif
