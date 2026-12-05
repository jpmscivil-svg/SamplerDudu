// C1: disk-full fault injection on every platform (Windows, Linux, macOS). Every core file writer is driven through the
// test fault gate (sd/TestFaults.h): a failure at the first byte, in the middle and one byte before the end must leave
// the previous file byte-identical (or no file, if there was none), return an error, and leave no partial file under
// the final name. See docs/disk-faults/README.md.
#include "TestUtil.h"
#include "sd/Presets.h"
#include "sd/Render.h"
#include <atomic>
#include <functional>
#include <map>
#include <set>
#include <thread>

using namespace sd;
namespace tf = sd::testfaults;

namespace
{
juce::File dirDf (const juce::String& n) { auto d = sdt::tempDir().getChildFile ("df_" + n); d.deleteRecursively(); d.createDirectory(); return d; }

// relative path -> bytes, every file below `d` (folders are implied by their files; empty folders listed with a "/" key)
using Snapshot = std::map<juce::String, juce::MemoryBlock>;
Snapshot snapshot (const juce::File& d)
{
    Snapshot s;
    if (! d.isDirectory()) return s;
    for (auto& f : d.findChildFiles (juce::File::findFilesAndDirectories, true))
    {
        const auto rel = f.getRelativePathFrom (d).replaceCharacter ('\\', '/');
        if (f.isDirectory()) { if (f.findChildFiles (juce::File::findFilesAndDirectories, false).isEmpty()) s[rel + "/"] = {}; continue; }
        juce::MemoryBlock m; f.loadFileAsData (m); s[rel] = m;
    }
    return s;
}
juce::String describe (const Snapshot& s)
{
    juce::String o; for (auto& [k, v] : s) o << k << " (" << (juce::int64) v.getSize() << ") "; return o;
}

// failure points for a writer that writes `total` bytes: at the start, in the middle, one byte before the end
std::vector<juce::int64> pointsFor (juce::int64 total) { return { 0, total / 2, total - 1 }; }

// runs `op` once without a limit and returns how many bytes core wrote
juce::int64 measure (const std::function<void()>& op) { tf::clear(); op(); const auto n = tf::bytesWritten(); tf::clear(); return n; }

juce::File sampleWav (const juce::String& name, unsigned seed, int frames = 24000)
{
    return sdt::writeWav ("df_" + name + juce::String ((int) seed) + ".wav", { sdt::noiseBurst (frames, seed, 0.5f, 1.0) }, 48000, 24);
}

Kit kitOf (std::initializer_list<juce::File> samples, const juce::String& name)
{
    Kit k = Kit::makeDefault(); k.name = name; int p = 0;
    for (auto& s : samples) { Layer l; l.sample.absPath = s.getFullPathName(); l.sample.fileHash = fileSha256 (s); k.pads[(size_t) p++].layers = { l }; }
    return k;
}

juce::String text (int bytes, char c) { return juce::String::repeatedString (juce::String::charToString (c), bytes); }
} // namespace

// ================================================================================================= the gate itself
TEST (disk_faults, gate_counts_every_byte_core_writes)
{
    const auto d = dirDf ("gate_count");
    tf::clear();
    CHECK (tf::bytesWritten() == 0);
    juce::String e;
    CHECK (writeTextFileVerified (d.getChildFile ("a.txt"), "hello", e));
    CHECK (tf::bytesWritten() == 5);
    CHECK (copyFileVerified (d.getChildFile ("a.txt"), d.getChildFile ("b.txt"), e));
    CHECK (tf::bytesWritten() == 10);
    CHECK (writeTextFileVerified (d.getChildFile ("a.txt"), "hello world", e, d.getChildFile ("a.bak")));   // 11 + backup copy of 5
    CHECK (tf::bytesWritten() == 26);
    tf::clear();
    CHECK (tf::bytesWritten() == 0);
    tf::failWritesAfter (1000);
    CHECK (tf::bytesWritten() == 0);
    CHECK (writeTextFileVerified (d.getChildFile ("c.txt"), "abc", e));
    CHECK (tf::bytesWritten() == 3);
    tf::clear();
}

TEST (disk_faults, gate_keeps_only_the_allowed_bytes_of_the_crossing_write_then_fails_every_write)
{
    const auto d = dirDf ("gate_partial");
    const auto f = d.getChildFile ("p.bin");
    {
        sdt::DiskFullAfter full (3);
        {
            CoreFileOutputStream os (f);
            CHECK (os.openedOk());
            CHECK (os.write ("he", 2));                  // 2 of 3
            CHECK (! os.write ("llo", 3));               // crossing: keeps "l", fails
            CHECK (os.getStatus().failed());
            CHECK (! os.write ("x", 1));                 // every further write fails
            CHECK (! os.writeRepeatedByte ('y', 4));
            CHECK (os.write ("", 0));                    // nothing to write is not a failure
            os.flush();
        }
        CHECK (tf::bytesWritten() == 3);
        CHECK (f.loadFileAsString() == "hel");
        juce::String e;
        CHECK (! writeTextFileVerified (d.getChildFile ("q.txt"), "q", e));
        CHECK (e.isNotEmpty());
        CHECK (! d.getChildFile ("q.txt").exists());
        CHECK (tf::bytesWritten() == 3);
    }
    // limit lifted: writes work again and the counter restarts
    CHECK (tf::bytesWritten() == 0);
    juce::String e;
    CHECK (writeTextFileVerified (d.getChildFile ("q.txt"), "q", e) && d.getChildFile ("q.txt").loadFileAsString() == "q");
    // failWritesAfter (0): nothing at all can be written
    {
        sdt::DiskFullAfter full (0);
        CoreFileOutputStream os (d.getChildFile ("z.bin"));
        CHECK (! os.write ("a", 1));
        CHECK (tf::bytesWritten() == 0);
    }
}

// Codex review (PR #3): repeated-byte writes are charged to the gate once, also when they do not fit the stream buffer
TEST (disk_faults, gate_charges_repeated_byte_writes_once)
{
    const auto d = dirDf ("gate_repeat");
    {   // unbuffered: an allowance of exactly 4 bytes is enough for 4 repeated bytes
        sdt::DiskFullAfter full (4);
        {
            CoreFileOutputStream os (d.getChildFile ("four.bin"), 0);
            CHECK (os.openedOk());
            CHECK (os.writeRepeatedByte ('r', 4));
            CHECK (! os.getStatus().failed());
            CHECK (tf::bytesWritten() == 4);
            CHECK (! os.writeRepeatedByte ('r', 1));       // the allowance is used up
        }
        CHECK (d.getChildFile ("four.bin").loadFileAsString() == "rrrr");
    }
    {   // more than the stream buffer, no limit: counted once, every byte in the file
        tf::clear();
        constexpr size_t n = 100000;
        {
            CoreFileOutputStream os (d.getChildFile ("big.bin"));
            CHECK (os.writeRepeatedByte ('b', n));
            CHECK (! os.getStatus().failed());
        }
        CHECK (tf::bytesWritten() == (juce::int64) n);
        juce::MemoryBlock m; d.getChildFile ("big.bin").loadFileAsData (m);
        CHECK (m.getSize() == n && m[0] == 'b' && m[n - 1] == 'b');
        tf::clear();
    }
    {   // a repeated-byte write that crosses the limit keeps only the allowed bytes
        sdt::DiskFullAfter full (1000);
        {
            CoreFileOutputStream os (d.getChildFile ("cross.bin"));
            CHECK (! os.writeRepeatedByte ('c', 5000));
            CHECK (os.getStatus().failed());
        }
        CHECK (tf::bytesWritten() == 1000);
        CHECK (d.getChildFile ("cross.bin").getSize() == 1000);
    }
}

TEST (disk_faults, gate_is_thread_safe)
{
    const auto d = dirDf ("gate_threads");
    constexpr int kThreads = 4, kWrites = 40, kBytes = 1000;
    auto run = [&] (std::atomic<int>& fails)
    {
        std::vector<std::thread> ts;
        for (int t = 0; t < kThreads; ++t)
            ts.emplace_back ([&, t]
            {
                for (int i = 0; i < kWrites; ++i)
                {
                    juce::String e;
                    if (! writeTextFileVerified (d.getChildFile ("t" + juce::String (t) + ".txt"), text (kBytes, (char) ('a' + t)), e)) ++fails;
                }
            });
        for (auto& t : ts) t.join();
    };
    tf::clear();
    std::atomic<int> fails { 0 };
    run (fails);
    sdt::note ("bytes_unlimited", tf::bytesWritten());
    CHECK (fails == 0);
    CHECK (tf::bytesWritten() == (juce::int64) kThreads * kWrites * kBytes);
    const juce::int64 limit = (juce::int64) kThreads * kWrites * kBytes / 3 + 17;
    {
        sdt::DiskFullAfter full (limit);
        std::atomic<int> f2 { 0 };
        run (f2);
        sdt::note ("bytes_limited", tf::bytesWritten()); sdt::note ("failed_writes", f2.load());
        CHECK (tf::bytesWritten() == limit);     // never more than the limit, and every allowed byte counted once
        CHECK (f2 > 0);
    }
    for (int t = 0; t < kThreads; ++t)            // every file is a complete version (never a fragment)
        CHECK (d.getChildFile ("t" + juce::String (t) + ".txt").loadFileAsString() == text (kBytes, (char) ('a' + t)));
}

// ================================================================================================= writeTextFileVerified
namespace
{
// state: 0 = no previous file, 1 = previous file, 2 = previous file + backup requested (no backup yet),
//        3 = previous file + an older backup
void checkTextWriter (int state)
{
    const auto d = dirDf ("text" + juce::String (state));
    const auto f = d.getChildFile ("Kit.dudukit");
    const auto bak = d.getChildFile ("Kit.dudukit.bak");
    auto setUp = [&]
    {
        d.deleteRecursively(); d.createDirectory();
        juce::String e;
        if (state >= 1) CHECK (writeTextFileVerified (f, "previous " + text (3000, 'p'), e));
        if (state == 3) CHECK (writeTextFileVerified (bak, "older " + text (2000, 'o'), e));
    };
    const auto newText = "new " + text (5000, 'n');
    auto op = [&] (juce::String& e) { return writeTextFileVerified (f, newText, e, state >= 2 ? bak : juce::File()); };
    setUp();
    const auto total = measure ([&] { juce::String e; CHECK (op (e)); });
    CHECK (total > 5000);
    for (auto at : pointsFor (total))
    {
        setUp();
        const auto before = snapshot (d);
        juce::String e; bool ok = true;
        { sdt::DiskFullAfter full (at); ok = op (e); }
        const auto after = snapshot (d);
        CHECK_MSG (! ok && e.isNotEmpty(), "state " + juce::String (state) + " at " + juce::String (at));
        CHECK_MSG (after == before, "state " + juce::String (state) + " at " + juce::String (at) + ": " + describe (after));
    }
}
}

TEST (disk_faults, text_writer_without_previous_file) { checkTextWriter (0); }
TEST (disk_faults, text_writer_keeps_the_previous_file) { checkTextWriter (1); }
TEST (disk_faults, text_writer_with_backup_keeps_the_previous_file) { checkTextWriter (2); }
TEST (disk_faults, text_writer_with_backup_keeps_the_previous_file_and_backup) { checkTextWriter (3); }

// ================================================================================================= copyFileVerified(NoReplace)
namespace
{
void checkCopy (bool noReplace, bool previous)
{
    const auto src = sampleWav ("copysrc", 11, 48000);
    const auto d = dirDf (juce::String ("copy") + (noReplace ? "nr" : "") + (previous ? "prev" : ""));
    const auto dst = d.getChildFile ("copy.wav");
    auto setUp = [&] { d.deleteRecursively(); d.createDirectory(); if (previous) { juce::String e; CHECK (writeTextFileVerified (dst, "previous copy " + text (1000, 'c'), e)); } };
    auto op = [&] (juce::String& e) { return noReplace ? copyFileVerifiedNoReplace (src, dst, e) : copyFileVerified (src, dst, e); };
    setUp();
    if (noReplace && previous)
    {   // never replaces, whatever the disk does
        const auto before = snapshot (d);
        for (auto at : { (juce::int64) 0, src.getSize() / 2, src.getSize() - 1 })
        { juce::String e; bool ok = true; { sdt::DiskFullAfter full (at); ok = op (e); } CHECK (! ok && e.isNotEmpty()); CHECK (snapshot (d) == before); }
        return;
    }
    const auto total = measure ([&] { juce::String e; CHECK (op (e)); });
    CHECK (total == src.getSize());
    for (auto at : pointsFor (total))
    {
        setUp();
        const auto before = snapshot (d);
        juce::String e; bool ok = true;
        { sdt::DiskFullAfter full (at); ok = op (e); }
        const auto after = snapshot (d);
        sdt::note ("error_at_" + juce::String (at), e);
        CHECK_MSG (! ok && e.isNotEmpty(), "at " + juce::String (at));
        CHECK_MSG (after == before, "at " + juce::String (at) + ": " + describe (after));
    }
}
}

TEST (disk_faults, copy_without_previous_file) { checkCopy (false, false); }
TEST (disk_faults, copy_keeps_the_previous_file) { checkCopy (false, true); }
TEST (disk_faults, copy_no_replace_without_previous_file) { checkCopy (true, false); }
TEST (disk_faults, copy_no_replace_never_touches_an_existing_file) { checkCopy (true, true); }

// ================================================================================================= writeMonolith
namespace
{
void checkMonolithWriter (bool previous)
{
    const auto s1 = sampleWav ("mono1", 21), s2 = sampleWav ("mono2", 22);
    const auto d = dirDf (previous ? "monoprev" : "mono");
    const auto f = d.getChildFile ("Kit.dudukitz");
    const Kit k = kitOf ({ s1, s2 }, "Mono");
    auto setUp = [&]
    {
        d.deleteRecursively(); d.createDirectory();
        if (previous) { juce::String e; CHECK (writeMonolith (kitOf ({ s1 }, "Older"), f, e)); }
    };
    setUp();
    const auto total = measure ([&] { juce::String e; CHECK (writeMonolith (k, f, e)); });
    CHECK (total > s1.getSize() + s2.getSize());
    for (auto at : pointsFor (total))
    {
        setUp();
        const auto before = snapshot (d);
        juce::String e; bool ok = true;
        { sdt::DiskFullAfter full (at); ok = writeMonolith (k, f, e); }
        const auto after = snapshot (d);
        sdt::note ("error_at_" + juce::String (at), e);
        CHECK_MSG (! ok && e.isNotEmpty(), "at " + juce::String (at));
        CHECK_MSG (after == before, "at " + juce::String (at) + ": " + describe (after));
    }
    if (previous) { Kit back; LoadReport r; CHECK (openMonolith (f, dirDf ("monoprev_check"), back, r) && back.name == "Older"); }
}
}

TEST (disk_faults, monolith_writer_without_previous_file) { checkMonolithWriter (false); }
TEST (disk_faults, monolith_writer_keeps_the_previous_file) { checkMonolithWriter (true); }

// ================================================================================================= portable-kit extraction
namespace
{
struct Archive { juce::File file; std::set<juce::String> hashes; juce::int64 sampleBytes = 0; juce::File s1, s2; };
Archive makeArchive (const juce::String& name)
{
    Archive a;
    a.s1 = sampleWav (name + "a", 31); a.s2 = sampleWav (name + "b", 32, 30000);
    const auto d = dirDf (name + "_src");
    a.file = d.getChildFile (name + ".dudukitz");
    juce::String e; CHECK (writeMonolith (kitOf ({ a.s1, a.s2 }, name), a.file, e));
    a.hashes = { fileSha256 (a.s1), fileSha256 (a.s2) };
    a.sampleBytes = a.s1.getSize() + a.s2.getSize();
    return a;
}

// no truncated or foreign file anywhere under the cache root; a folder with a "complete" marker holds every sample
void checkCacheHasNoPartialFile (const Archive& a, const juce::File& cacheRoot, const juce::String& where)
{
    for (auto& f : cacheRoot.findChildFiles (juce::File::findFiles, true))
    {
        if (f.getFileName() == "complete")
        {
            std::set<juce::String> have;
            for (auto& x : f.getParentDirectory().findChildFiles (juce::File::findFiles, false)) if (x.getFileName() != "complete") have.insert (fileSha256 (x));
            CHECK_MSG (have == a.hashes, where + ": a folder marked complete is not complete: " + f.getParentDirectory().getFileName());
            continue;
        }
        CHECK_MSG (a.hashes.count (fileSha256 (f)) == 1, where + ": partial file " + f.getRelativePathFrom (cacheRoot));
    }
}

void checkLoadedLayers (const Archive& a, const Kit& k, const juce::String& where)
{
    for (auto& p : k.pads)
        for (auto& l : p.layers)
            if (l.sample.absPath.isNotEmpty() && juce::File (l.sample.absPath).existsAsFile())
                CHECK_MSG (a.hashes.count (fileSha256 (juce::File (l.sample.absPath))) == 1, where + ": a layer points at a partial file");
}
}

TEST (disk_faults, extraction_into_an_empty_cache)
{
    const auto a = makeArchive ("ext");
    const auto cache = dirDf ("ext_cache");
    const auto total = measure ([&] { Kit k; LoadReport r; CHECK (openMonolith (a.file, cache, k, r) && r.padErrors.isEmpty()); });
    CHECK (total > a.sampleBytes);   // the samples, then the "complete" marker
    sdt::note ("bytes_total", total); sdt::note ("bytes_samples", a.sampleBytes);
    // the extracted data (start, middle, one byte before its end) and the marker (one byte before the very end)
    for (auto at : { (juce::int64) 0, a.sampleBytes / 2, a.sampleBytes - 1, total - 1 })
    {
        cache.deleteRecursively(); cache.createDirectory();
        Kit k; LoadReport r; bool ok = true;
        { sdt::DiskFullAfter full (at); ok = openMonolith (a.file, cache, k, r); }
        const auto where = "at " + juce::String (at);
        sdt::note ("errors_" + juce::String (at), r.fatal + " | " + r.padErrors.joinIntoString (" | "));
        CHECK_MSG (! ok || ! r.padErrors.isEmpty(), where + ": the failure was not reported");
        checkCacheHasNoPartialFile (a, cache, where);
        checkLoadedLayers (a, k, where);
        // next time (disk no longer full) the archive opens completely
        Kit k2; LoadReport r2;
        CHECK_MSG (openMonolith (a.file, cache, k2, r2), where);
        int loaded = 0; for (auto& p : k2.pads) for (auto& l : p.layers) loaded += a.hashes.count (fileSha256 (juce::File (l.sample.absPath))) == 1 ? 1 : 0;
        CHECK_MSG (loaded == 2, where + ": " + r2.padErrors.joinIntoString (" | "));
    }
}

TEST (disk_faults, extraction_never_damages_an_existing_cache_folder)
{
    const auto a = makeArchive ("ext2");
    const auto cache = dirDf ("ext2_cache");
    juce::File dir;
    auto setUp = [&]
    {   // a cache folder from an earlier open whose first sample has since been damaged (size kept): it is extracted again
        cache.deleteRecursively(); cache.createDirectory();
        Kit k; LoadReport r; CHECK (openMonolith (a.file, cache, k, r, {}, &dir) && r.padErrors.isEmpty());
        auto one = dir.getChildFile ("1.wav"); juce::MemoryBlock m; one.loadFileAsData (m); ((char*) m.getData())[m.getSize() / 2] ^= 0x5a;
        CHECK (one.replaceWithData (m.getData(), m.getSize()));
    };
    setUp();
    const auto total = measure ([&] { Kit k; LoadReport r; CHECK (openMonolith (a.file, cache, k, r)); });
    CHECK (total > a.sampleBytes);
    for (auto at : { (juce::int64) 0, a.sampleBytes / 2, a.sampleBytes - 1 })
    {
        setUp();
        const auto before = snapshot (dir);
        Kit k; LoadReport r; bool ok = true;
        { sdt::DiskFullAfter full (at); ok = openMonolith (a.file, cache, k, r); }
        const auto where = "at " + juce::String (at);
        CHECK_MSG (! ok || ! r.padErrors.isEmpty(), where);
        CHECK_MSG (snapshot (dir) == before, where + ": the existing folder changed: " + describe (snapshot (dir)));
        checkLoadedLayers (a, k, where);
        for (auto& f : cache.findChildFiles (juce::File::findFiles, true))   // outside the old folder: no partial file
            if (! f.isAChildOf (dir) && f.getFileName() != "complete")
                CHECK_MSG (a.hashes.count (fileSha256 (f)) == 1, where + ": partial file " + f.getRelativePathFrom (cache));
    }
}

TEST (disk_faults, restore_from_archive)
{
    const auto a = makeArchive ("rst");
    const auto cache = dirDf ("rst_cache");
    const auto entry = juce::String ("samples/") + a.s2.getFileName();
    const auto total = measure ([&] { juce::String e; CHECK (restoreFromArchive (a.file.getFullPathName(), entry, cache, e).existsAsFile()); });
    CHECK (total > a.sampleBytes);
    for (auto at : { (juce::int64) 0, a.sampleBytes / 2, a.sampleBytes - 1 })   // the entry is the last sample written
    {
        cache.deleteRecursively(); cache.createDirectory();
        juce::String e; juce::File got;
        { sdt::DiskFullAfter full (at); got = restoreFromArchive (a.file.getFullPathName(), entry, cache, e); }
        const auto where = "at " + juce::String (at);
        sdt::note ("error_" + juce::String (at), e);
        CHECK_MSG (got == juce::File() && e.isNotEmpty(), where + ": " + got.getFullPathName());
        checkCacheHasNoPartialFile (a, cache, where);
        juce::String e2; const auto again = restoreFromArchive (a.file.getFullPathName(), entry, cache, e2);
        CHECK_MSG (again.existsAsFile() && fileSha256 (again) == fileSha256 (a.s2), where + ": " + e2);
    }
    {   // only the cache marker fails: the restored file is complete, and the next open extracts again (never trusted)
        cache.deleteRecursively(); cache.createDirectory();
        juce::String e; juce::File got;
        { sdt::DiskFullAfter full (total - 1); got = restoreFromArchive (a.file.getFullPathName(), entry, cache, e); }
        CHECK (got == juce::File() || fileSha256 (got) == fileSha256 (a.s2));
        checkCacheHasNoPartialFile (a, cache, "marker");
    }
}

// ================================================================================================= renderPadToNewFile
TEST (disk_faults, render_to_a_new_file)
{
    auto k = sdt::kitWithPads (1);
    std::vector<std::vector<std::shared_ptr<const SampleData>>> s { { sdt::makeData (sdt::noiseBurst (24000, 41, 0.5f, 0.5), {}, 48000) } };
    const auto d = dirDf ("render");
    const auto target = d.getChildFile ("pad.wav");
    const auto total = measure ([&] { CHECK (renderPadToNewFile (k, 0, s, target).ok); });
    CHECK (total > target.getSize() - 1);
    sdt::note ("bytes_total", total); sdt::note ("file_bytes", target.getSize());
    for (auto at : pointsFor (total))
    {
        d.deleteRecursively(); d.createDirectory();
        RenderPadResult r;
        { sdt::DiskFullAfter full (at); r = renderPadToNewFile (k, 0, s, target); }
        const auto where = "at " + juce::String (at);
        sdt::note ("error_" + juce::String (at), r.error);
        CHECK_MSG (! r.ok && r.error.isNotEmpty(), where);
        CHECK_MSG (! target.exists(), where);
        CHECK_MSG (d.findChildFiles (juce::File::findFiles, false).isEmpty(), where + ": " + describe (snapshot (d)));
    }
}

// ================================================================================================= built on the writers
TEST (disk_faults, kit_save_with_rolling_backups_keeps_the_kit_and_every_backup)
{
    const auto d = dirDf ("rolling");
    const auto f = d.getChildFile ("Roll.dudukit");
    Kit k = sdt::kitWithPads (3); k.name = "Roll";
    auto setUp = [&]
    {
        d.deleteRecursively(); d.createDirectory();
        juce::String e;
        for (int i = 1; i <= 3; ++i) { k.pads[0].name = "version " + juce::String (i); CHECK (saveKitWithBackups (k, f, e, 3)); }
    };
    setUp();
    k.pads[0].name = "version 4 " + text (4000, 'x');
    const auto total = measure ([&] { juce::String e; CHECK (saveKitWithBackups (k, f, e, 3)); });
    for (auto at : pointsFor (total))
    {
        k.pads[0].name = "version 3"; setUp();
        const auto kitBefore = f.loadFileAsString();
        const auto backupsBefore = listBackups (f);
        k.pads[0].name = "version 4 " + text (4000, 'x');
        juce::String e; bool ok = true;
        { sdt::DiskFullAfter full (at); ok = saveKitWithBackups (k, f, e, 3); }
        const auto where = "at " + juce::String (at);
        CHECK_MSG (! ok && e.isNotEmpty(), where);
        CHECK_MSG (f.loadFileAsString() == kitBefore, where);
        for (auto& b : backupsBefore) CHECK_MSG (b.existsAsFile(), where + ": " + b.getFileName() + " was pruned");
        for (auto& b : listBackups (f)) { Kit x; LoadReport r; CHECK_MSG (loadKitFile (b, x, r), where + ": " + b.getFileName()); }
    }
}

TEST (disk_faults, pad_preset_save_keeps_the_previous_preset)
{
    const auto d = dirDf ("preset");
    const auto f = d.getChildFile ("Snare.dudupad");
    Kit k = sdt::kitWithPads (1);
    auto setUp = [&] { d.deleteRecursively(); d.createDirectory(); k.pads[0].name = "old"; juce::String e; CHECK (savePadPreset (k.pads[0], f, true, e)); };
    setUp();
    k.pads[0].name = "new " + text (3000, 'n');
    const auto total = measure ([&] { juce::String e; CHECK (savePadPreset (k.pads[0], f, true, e)); });
    for (auto at : pointsFor (total))
    {
        setUp();
        const auto before = snapshot (d);
        k.pads[0].name = "new " + text (3000, 'n');
        juce::String e; bool ok = true;
        { sdt::DiskFullAfter full (at); ok = savePadPreset (k.pads[0], f, true, e); }
        CHECK_MSG (! ok && e.isNotEmpty(), "at " + juce::String (at));
        CHECK_MSG (snapshot (d) == before, "at " + juce::String (at));
    }
}
