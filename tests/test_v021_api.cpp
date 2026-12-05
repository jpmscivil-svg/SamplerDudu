// v0.2.1-beta: tests of the new file primitives (no beta-candidate equivalent exists to run them against).
#include "TestUtil.h"
#include "sd/Presets.h"
#include "sd/Render.h"
#if ! JUCE_WINDOWS
 #include <sys/resource.h>
 #include <csignal>
#endif

using namespace sd;

namespace
{
juce::File dirFor (const juce::String& n) { auto d = sdt::tempDir().getChildFile (n); d.deleteRecursively(); d.createDirectory(); return d; }
}

TEST (v021api, move_file_no_replace_never_replaces)   // GPT-BETA-10 primitive
{
    const auto d = dirFor ("v021_mv");
    auto a = d.getChildFile ("a.tmp"), b = d.getChildFile ("b.wav");
    a.replaceWithText ("new"); b.replaceWithText ("user file");
    CHECK (! moveFileNoReplace (a, b));
    CHECK (b.loadFileAsString() == "user file" && a.existsAsFile());
    auto c = d.getChildFile ("c.wav");
    CHECK (moveFileNoReplace (a, c) && c.loadFileAsString() == "new" && ! a.exists());
    auto da = d.getChildFile ("dirA"), db = d.getChildFile ("dirB"), dc = d.getChildFile ("dirC");
    da.createDirectory(); da.getChildFile ("x").replaceWithText ("1"); db.createDirectory(); db.getChildFile ("y").replaceWithText ("2");
    CHECK (! moveFileNoReplace (da, db));
    CHECK (db.getChildFile ("y").existsAsFile() && ! db.getChildFile ("x").exists());
    CHECK (moveFileNoReplace (da, dc) && dc.getChildFile ("x").existsAsFile() && ! da.exists());
}

TEST (v021api, monolith_cache_is_capped_least_recently_used_first)   // GPT decision: cache size cap + cleanup
{
    const auto root = dirFor ("v021_prune");
    std::vector<juce::File> dirs;
    for (int i = 0; i < 4; ++i)
    {
        auto d = root.getChildFile ("cache" + juce::String (i)); d.createDirectory();
        juce::MemoryBlock m (1 << 20, true); d.getChildFile ("1.wav").replaceWithData (m.getData(), m.getSize());
        d.getChildFile ("complete").replaceWithText ("x");
        d.getChildFile ("complete").setLastModificationTime (juce::Time::getCurrentTime() - juce::RelativeTime::hours (10 - i));   // cache0 oldest
        dirs.push_back (d);
    }
    auto oldPart = root.getChildFile ("cacheX.part-1234"); oldPart.createDirectory();
    oldPart.getChildFile ("1.wav").replaceWithText ("x"); oldPart.getChildFile ("1.wav").setLastModificationTime (juce::Time::getCurrentTime() - juce::RelativeTime::hours (2));
    auto newPart = root.getChildFile ("cacheY.part-5678"); newPart.createDirectory(); newPart.getChildFile ("1.wav").replaceWithText ("y");
    const int removed = pruneMonolithCache (root, (juce::int64) 5 << 19, dirs[0]);   // 2.5 MB   // keep the oldest: it is in use
    sdt::note ("removed", removed);
    CHECK (dirs[0].exists());                                  // in use: never removed
    CHECK (! dirs[1].exists() && ! dirs[2].exists());          // least recently used go first
    CHECK (dirs[3].exists());
    CHECK (! oldPart.exists() && newPart.exists());            // an hour-old leftover goes; a fresh one may be in progress
}

// GPT-BETA-07 (core): a collect whose kit file cannot be written says so – `saved` is false, the old kit file is untouched
TEST (v021api, collect_reports_a_failed_save_and_leaves_the_existing_kit_alone)
{
    const auto d = dirFor ("v021_collect");
    auto smp = sdt::writeWav ("v021_collect_src.wav", { sdt::noiseBurst (2400, 7) }, 48000, 16);
    Kit k = Kit::makeDefault(); k.name = "Kit";
    Layer l; l.sample.absPath = smp.getFullPathName(); l.sample.fileHash = fileSha256 (smp); k.pads[0].layers = { l };
    CollectReport r0; CHECK (collectKit (k, d, r0) && r0.saved);          // first collect: samples copied, kit saved
    const auto kitFile = r0.kitFile; const auto before = kitFile.loadFileAsString();
    k.pads[1].layers = { l }; k.pads[1].name = juce::String::repeatedString ("x", 4000);   // a bigger kit file now
    CollectReport r1; bool ok = false;
    { sdt::DiskFullAfter full ((juce::int64) before.length() + 512); ok = collectKit (k, d, r1); }   // disk "full" for the kit file (C1: every platform)
    sdt::note ("errors", r1.errors.joinIntoString (" | "));
    CHECK (! ok && ! r1.saved && ! r1.complete());
    CHECK (kitFile.loadFileAsString() == before);
}
#if ! JUCE_WINDOWS
// GPT-BETA-07 (core): a collect whose kit file cannot be written says so – `saved` is false, the old kit file is untouched
TEST (v021api, collect_reports_a_failed_save_and_leaves_the_existing_kit_alone_rlimit)   // original RLIMIT_FSIZE version
{
    const auto d = dirFor ("v021_collect_rl");
    auto smp = sdt::writeWav ("v021_collect_rl_src.wav", { sdt::noiseBurst (2400, 7) }, 48000, 16);
    Kit k = Kit::makeDefault(); k.name = "Kit";
    Layer l; l.sample.absPath = smp.getFullPathName(); l.sample.fileHash = fileSha256 (smp); k.pads[0].layers = { l };
    CollectReport r0; CHECK (collectKit (k, d, r0) && r0.saved);          // first collect: samples copied, kit saved
    const auto kitFile = r0.kitFile; const auto before = kitFile.loadFileAsString();
    k.pads[1].layers = { l }; k.pads[1].name = juce::String::repeatedString ("x", 4000);   // a bigger kit file now
    struct rlimit old {}; getrlimit (RLIMIT_FSIZE, &old);
    auto oldSig = std::signal (SIGXFSZ, SIG_IGN);
    struct rlimit small = old; small.rlim_cur = (rlim_t) before.length() + 512; setrlimit (RLIMIT_FSIZE, &small);   // disk "full" for the kit file
    CollectReport r1; const bool ok = collectKit (k, d, r1);
    setrlimit (RLIMIT_FSIZE, &old); std::signal (SIGXFSZ, oldSig);
    sdt::note ("errors", r1.errors.joinIntoString (" | "));
    CHECK (! ok && ! r1.saved && ! r1.complete());
    CHECK (kitFile.loadFileAsString() == before);
}
#endif

// a 0.5 MB kit (128 pads x 6 layers) saves quickly: the verified writer once took 20 s here (quadratic CRLF replace,
// caught by the kill-during-save test) – guard
TEST (v021api, large_kit_save_is_fast_and_lf_only)
{
    Kit k = Kit::makeDefault();
    for (int p = 0; p < kMaxPads; ++p)
    {
        auto& pd = k.pads[(size_t) p]; pd.used = true; pd.name = "pad " + juce::String (p);
        for (int l = 0; l < 6; ++l) { Layer ly; ly.sample.absPath = "/some/long/path/to/a/sample/library/folder/sample_" + juce::String (p * 10 + l) + ".wav"; ly.sample.pcmDigest = juce::String::repeatedString ("ab", 32); pd.layers.push_back (ly); }
    }
    const auto f = sdt::tempDir().getChildFile ("dbgbig.dudukit");
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    juce::String e; const bool ok = saveKitFile (k, f, e);
    const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
    sdt::note ("ms", ms); sdt::note ("bytes", (juce::int64) f.getSize());
    CHECK (ok && e.isEmpty());
    CHECK (ms < 2000.0);
    juce::MemoryBlock m; f.loadFileAsData (m);
    CHECK (m.toString().indexOf ("\r") < 0);
    Kit back; LoadReport rep; CHECK (loadKitFile (f, back, rep) && back.pads[127].layers.size() == 6);
}

// CLAUDE-V021-02 for renders: a render that cannot be written completely is refused and nothing is published
TEST (v021api, render_on_a_full_disk_publishes_nothing)
{
    auto k = sdt::kitWithPads (1);
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s { { sdt::makeData (sdt::noiseBurst (48000, 9, 0.5f, 2.0), {}, 48000) } };
    const auto target = dirFor ("v021_render_full").getChildFile ("full.wav");
    RenderPadResult r;
    { sdt::DiskFullAfter full (64 * 1024); r = renderPadToNewFile (k, 0, s, target); }   // the render needs ~300 KB (C1: every platform)
    sdt::note ("error", r.error);
    CHECK (! r.ok && ! target.exists());
    CHECK (target.getParentDirectory().findChildFiles (juce::File::findFiles, false).isEmpty());   // no temp file left
}
#if ! JUCE_WINDOWS
// CLAUDE-V021-02 for renders: a render that cannot be written completely is refused and nothing is published
TEST (v021api, render_on_a_full_disk_publishes_nothing_rlimit)   // original RLIMIT_FSIZE version
{
    auto k = sdt::kitWithPads (1);
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s { { sdt::makeData (sdt::noiseBurst (48000, 9, 0.5f, 2.0), {}, 48000) } };
    const auto target = dirFor ("v021_render_full_rl").getChildFile ("full.wav");
    struct rlimit old {}; getrlimit (RLIMIT_FSIZE, &old);
    auto oldSig = std::signal (SIGXFSZ, SIG_IGN);
    struct rlimit small = old; small.rlim_cur = 64 * 1024; setrlimit (RLIMIT_FSIZE, &small);   // the render needs ~300 KB
    const auto r = renderPadToNewFile (k, 0, s, target);
    setrlimit (RLIMIT_FSIZE, &old); std::signal (SIGXFSZ, oldSig);
    sdt::note ("error", r.error);
    CHECK (! r.ok && ! target.exists());
    CHECK (target.getParentDirectory().findChildFiles (juce::File::findFiles, false).isEmpty());   // no temp file left
}
#endif
