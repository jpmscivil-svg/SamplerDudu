// C3 (SamplerDudu register #17): owner-run monolith cache cleanup, sd::cleanMonolithCache. One or more tests per rule
// S1-S12 of the C3 spec (docs/cache-cleanup/README.md). Deterministic: a fixed `now`, every file and folder time set by
// the test, no network.
#include "TestUtil.h"
#include "sd/Presets.h"
#include <map>
#if JUCE_WINDOWS
 #include <windows.h>
#else
 #include <fcntl.h>
 #include <sys/stat.h>
 #include <unistd.h>
#endif

using namespace sd;
using juce::File;
using juce::String;
using juce::StringArray;

namespace
{
constexpr juce::int64 kNow = 1767225600000LL;   // 2026-01-01 00:00 UTC
constexpr juce::int64 kHour = 3600000LL, kDay = 24 * kHour;
String rep (int n, char c) { return String::repeatedString (String::charToString ((juce::juce_wchar) c), n); }
String hex32 (char c) { return rep (32, c); }
const String A = hex32 ('a');

struct Root
{
    explicit Root (const String& name)
    {
        top = sdt::tempDir().getChildFile ("cc_" + name);
        top.deleteRecursively();
        cache = top.getChildFile ("cache"); outside = top.getChildFile ("outside");
        cache.createDirectory(); outside.createDirectory();
    }
    File top, cache, outside;
    File c (const String& rel) const { return cache.getChildFile (rel); }
};

void setTime (const File& f, juce::int64 ms)   // files and folders, never through a link
{
   #if JUCE_WINDOWS
    auto h = CreateFileW (f.getFullPathName().toWideCharPointer(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                          nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    CHECK_MSG (h != INVALID_HANDLE_VALUE, f.getFullPathName());
    ULARGE_INTEGER u; u.QuadPart = (ULONGLONG) (ms + 11644473600000LL) * 10000ULL;
    FILETIME ft; ft.dwLowDateTime = u.LowPart; ft.dwHighDateTime = u.HighPart;
    CHECK (SetFileTime (h, nullptr, &ft, &ft) != 0); CloseHandle (h);
   #else
    struct timespec ts[2]; ts[0].tv_sec = ts[1].tv_sec = (time_t) (ms / 1000); ts[0].tv_nsec = ts[1].tv_nsec = (long) (ms % 1000) * 1000000L;
    CHECK_MSG (utimensat (AT_FDCWD, f.getFullPathName().toRawUTF8(), ts, AT_SYMLINK_NOFOLLOW) == 0, f.getFullPathName());
   #endif
}

File file (const File& f, int bytes, juce::int64 mtime)
{
    f.getParentDirectory().createDirectory();
    CHECK (f.replaceWithData (String::repeatedString ("x", bytes).toRawUTF8(), (size_t) bytes));
    setTime (f, mtime);
    return f;
}
// a complete cache folder: one sample + a `complete` marker, both (and the folder) at `mtime`
File folder (const File& d, int sampleBytes, juce::int64 mtime, int markerBytes = 40)
{
    file (d.getChildFile ("1.wav"), sampleBytes, mtime);
    file (d.getChildFile ("complete"), markerBytes, mtime);
    setTime (d, mtime);
    return d;
}

bool isLink (const File& f)
{
   #if JUCE_WINDOWS
    const auto a = GetFileAttributesW (f.getFullPathName().toWideCharPointer());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
   #else
    struct stat st; return lstat (f.getFullPathName().toRawUTF8(), &st) == 0 && S_ISLNK (st.st_mode);
   #endif
}
bool present (const File& f) { return isLink (f) || f.exists(); }

bool dirLink (const File& link, const File& target)   // false: this platform/account cannot make one (test notes a skip)
{
    return target.createSymbolicLink (link, false) && isLink (link);
}

// whole tree: relative path -> kind, size, time, content (links: their entry only)
using Snap = std::map<String, String>;
void snapRec (const File& root, const File& d, Snap& s)
{
    for (auto& f : d.findChildFiles (File::findFilesAndDirectories, false, "*", File::FollowSymlinks::no))
    {
        const auto rel = f.getRelativePathFrom (root).replaceCharacter ('\\', '/');
        if (isLink (f)) { s[rel] = "link"; continue; }
        const auto t = String (f.getLastModificationTime().toMilliseconds());
        if (f.isDirectory()) { s[rel] = "dir " + t; snapRec (root, f, s); continue; }
        s[rel] = "file " + String (f.getSize()) + " " + t + " " + fileSha256 (f);
    }
}
Snap snapshot (const File& root) { Snap s; snapRec (root, root, s); return s; }

CacheCleanupOptions opts (juce::int64 maxBytes = -1)
{
    CacheCleanupOptions o; o.now = juce::Time (kNow); o.minAge = juce::RelativeTime::hours (24); o.maxBytes = maxBytes; return o;
}
String names (const CacheCleanupReport& r) { return r.removedNames.joinIntoString (","); }

struct FailRemovalOf   // makes removal of the named entries fail, like a file held open on Windows; always lifted again
{
    explicit FailRemovalOf (std::vector<File> f) { cacheCleanupRemoveFailsForTests = [f] (const File& x) { for (auto& y : f) if (x == y) return true; return false; }; }
    ~FailRemovalOf() { cacheCleanupRemoveFailsForTests = nullptr; }
};
} // namespace

// ------------------------------------------------------------------------------------------------ S1 scope
TEST (cache_cleanup, s1_only_cache_named_folders_are_removed)
{
    Root t ("s1");
    const auto old = kNow - 10 * kDay;
    const StringArray cacheNames { A, hex32 ('b') + ".part-0123456789ab", hex32 ('c') + ".old-0123456789ab", hex32 ('d') + "-partial-0123456789ab" };
    for (auto& n : cacheNames) folder (t.c (n), 100, old);
    const StringArray other { hex32 ('F'),                              // upper-case hex
                              rep (31, 'e'), rep (33, 'e'),        // wrong length
                              hex32 ('e') + ".part-0123456789a",          // short suffix
                              hex32 ('e') + ".part-0123456789AB",         // upper-case suffix
                              hex32 ('e') + ".tmp-0123456789ab", hex32 ('e') + "-partial-", hex32 ('e') + "x",
                              "Samples", "." + hex32 ('e'), "g" + rep (31, 'e') };
    for (auto& n : other) folder (t.c (n), 100, old);
    file (t.c (hex32 ('9')), 100, old);                                  // a cache-named FILE
    file (t.c ("notes.txt"), 10, old);
    folder (t.c ("Samples/" + hex32 ('8')), 100, old);                   // nested: not a direct child
    setTime (t.c ("Samples"), old);

    const auto r = cleanMonolithCache (t.cache, opts());
    CHECK_MSG (r.removed == 4 && r.removedNames.size() == 4, names (r));
    for (auto& n : cacheNames) CHECK_MSG (! present (t.c (n)) && r.removedNames.contains (n), n);
    for (auto& n : other) CHECK_MSG (t.c (n + "/1.wav").existsAsFile() && t.c (n + "/complete").existsAsFile(), n);
    CHECK (t.c (hex32 ('9')).existsAsFile() && t.c ("notes.txt").existsAsFile());
    CHECK (t.c ("Samples/" + hex32 ('8') + "/complete").existsAsFile());
    CHECK (t.cache.isDirectory() && r.problems.isEmpty());
    CHECK_MSG (r.kept == 0 && r.bytesKept == 0, String (r.kept));   // other names are not cache folders: not counted
}

// ------------------------------------------------------------------------------------------------ S2 links
TEST (cache_cleanup, s2_links_inside_a_cache_folder_are_never_followed)
{
    Root t ("s2in");
    const auto old = kNow - 10 * kDay;
    file (t.outside.getChildFile ("big/x.wav"), 5000, old);
    file (t.outside.getChildFile ("one.wav"), 700, old);
    folder (t.c (A), 100, old);
    if (! dirLink (t.c (A + "/l"), t.outside.getChildFile ("big"))) { sdt::log ("SKIP: symbolic links not available"); return; }
    const bool fileLink = t.outside.getChildFile ("one.wav").createSymbolicLink (t.c (A + "/f.wav"), false);
    setTime (t.c (A), old);
    const auto before = snapshot (t.outside);

    auto dry = opts(); dry.dryRun = true;
    const auto d = cleanMonolithCache (t.cache, dry);
    CHECK_MSG (d.bytesRemoved == 140, String (d.bytesRemoved));                         // S7: the link targets are not counted

    const auto r = cleanMonolithCache (t.cache, opts());
    CHECK_MSG (names (r) == A && r.bytesRemoved == 140, names (r) + " " + String (r.bytesRemoved));
    CHECK (! present (t.c (A)));
    CHECK_MSG (snapshot (t.outside) == before, "something outside the cache changed");
    CHECK (t.outside.getChildFile ("big/x.wav").getSize() == 5000);
    if (fileLink) CHECK (t.outside.getChildFile ("one.wav").getSize() == 700);
}

TEST (cache_cleanup, s2_cache_named_link_is_skipped_and_reported)
{
    Root t ("s2top");
    const auto old = kNow - 10 * kDay;
    folder (t.outside.getChildFile ("real"), 3000, old);
    if (! dirLink (t.c (A), t.outside.getChildFile ("real"))) { sdt::log ("SKIP: symbolic links not available"); return; }
    folder (t.c (hex32 ('b')), 100, old);
    const auto before = snapshot (t.outside);

    const auto r = cleanMonolithCache (t.cache, opts (0));
    CHECK_MSG (names (r) == hex32 ('b'), names (r));
    CHECK (isLink (t.c (A)));                                                            // never removed
    CHECK (snapshot (t.outside) == before);                                              // never entered
    CHECK_MSG (r.problems.size() == 1 && r.problems[0].contains (A), r.problems.joinIntoString ("|"));
    CHECK_MSG (r.kept == 0 && r.bytesKept == 0, String (r.bytesKept));                   // nothing outside counted
}

TEST (cache_cleanup, s2_linked_cache_root_is_skipped_and_reported)
{
    Root t ("s2root");
    const auto old = kNow - 10 * kDay;
    folder (t.outside.getChildFile ("real/" + A), 100, old);
    const auto linkRoot = t.top.getChildFile ("linked cache");
    if (! dirLink (linkRoot, t.outside.getChildFile ("real"))) { sdt::log ("SKIP: symbolic links not available"); return; }
    const auto before = snapshot (t.outside);
    const auto r = cleanMonolithCache (linkRoot, opts());
    CHECK_MSG (r.removed == 0 && r.removedNames.isEmpty() && r.kept == 0 && r.bytesKept == 0, names (r));
    CHECK_MSG (r.problems.size() == 1, r.problems.joinIntoString ("|"));
    CHECK (isLink (linkRoot) && snapshot (t.outside) == before);
}

#if JUCE_WINDOWS
TEST (cache_cleanup, s2_junctions_are_never_followed)
{
    Root t ("s2j");
    const auto old = kNow - 10 * kDay;
    folder (t.outside.getChildFile ("real"), 3000, old);
    folder (t.c (A), 100, old);
    auto junction = [&] (const File& link, const File& target)
    {
        juce::ChildProcess p;
        return p.start (juce::StringArray { "cmd", "/c", "mklink", "/J", link.getFullPathName(), target.getFullPathName() })
               && p.waitForProcessToFinish (20000) && p.getExitCode() == 0 && isLink (link);
    };
    CHECK (junction (t.c (A + "/j"), t.outside.getChildFile ("real")));
    CHECK (junction (t.c (hex32 ('b')), t.outside.getChildFile ("real")));
    setTime (t.c (A), old);
    const auto before = snapshot (t.outside);
    const auto r = cleanMonolithCache (t.cache, opts());
    CHECK_MSG (names (r) == A && r.bytesRemoved == 140, names (r));
    CHECK (isLink (t.c (hex32 ('b'))) && r.problems.size() == 1);
    CHECK (snapshot (t.outside) == before);
}
#endif

// ------------------------------------------------------------------------------------------------ S3 missing root
TEST (cache_cleanup, s3_missing_root_is_an_empty_report_and_creates_nothing)
{
    Root t ("s3");
    const auto missing = t.top.getChildFile ("no such cache");
    const auto r = cleanMonolithCache (missing, opts());
    CHECK (r.removed == 0 && r.kept == 0 && r.bytesRemoved == 0 && r.bytesKept == 0 && r.removedNames.isEmpty() && r.problems.isEmpty());
    CHECK (! missing.exists());
    const auto notDir = file (t.top.getChildFile ("plain file"), 10, kNow - 10 * kDay);
    const auto r2 = cleanMonolithCache (notDir, opts());
    CHECK (r2.removed == 0 && r2.problems.isEmpty() && notDir.existsAsFile() && notDir.getSize() == 10);
}

// ------------------------------------------------------------------------------------------------ S4 keep
TEST (cache_cleanup, s4_keep_protects_a_folder)
{
    Root t ("s4");
    const auto old = kNow - 10 * kDay;
    folder (t.c (A), 1000, old);
    folder (t.c (hex32 ('b') + ".part-0123456789ab"), 100, old);
    folder (t.c (hex32 ('c')), 100, old);
    auto o = opts (0);
    o.keep = { t.c (A), t.c (hex32 ('b') + ".part-0123456789ab"), t.outside };
    const auto r = cleanMonolithCache (t.cache, o);
    CHECK_MSG (names (r) == hex32 ('c'), names (r));
    CHECK (t.c (A + "/complete").existsAsFile() && t.c (hex32 ('b') + ".part-0123456789ab/1.wav").existsAsFile());
    CHECK_MSG (r.kept == 2 && r.bytesKept == 1040 + 140, String (r.bytesKept));
    CHECK (r.problems.isEmpty());                                                        // budget not met: no problem line
}

// ------------------------------------------------------------------------------------------------ S5 age
TEST (cache_cleanup, s5_age_boundary_is_inclusive)
{
    Root t ("s5b");
    folder (t.c (A), 100, kNow - kDay);             // exactly minAge old: eligible
    folder (t.c (hex32 ('b')), 100, kNow - kDay + 1);   // one millisecond younger: kept
    folder (t.c (hex32 ('c') + ".old-0123456789ab"), 100, kNow - kDay + 1);
    const auto r = cleanMonolithCache (t.cache, opts());
    CHECK_MSG (names (r) == A, names (r));
    CHECK (r.kept == 2 && t.c (hex32 ('b') + "/complete").existsAsFile());
}

TEST (cache_cleanup, s5_marker_time_decides_over_sample_times)
{
    Root t ("s5m");
    const auto old = kNow - 10 * kDay, young = kNow - kHour;
    file (t.c (A + "/1.wav"), 100, young);   file (t.c (A + "/complete"), 40, old);   setTime (t.c (A), young);
    file (t.c (hex32 ('b') + "/1.wav"), 100, old); file (t.c (hex32 ('b') + "/complete"), 40, young); setTime (t.c (hex32 ('b')), old);
    const auto r = cleanMonolithCache (t.cache, opts());
    CHECK_MSG (names (r) == A, names (r));
    CHECK (t.c (hex32 ('b') + "/1.wav").existsAsFile());
}

TEST (cache_cleanup, s5_without_marker_the_newest_file_decides)
{
    Root t ("s5n");
    const auto old = kNow - 10 * kDay, young = kNow - kHour;
    const auto p = hex32 ('a') + ".part-0123456789ab", q = hex32 ('b') + ".part-0123456789ab";
    file (t.c (p + "/1.wav"), 100, old); file (t.c (p + "/2.wav"), 100, young); setTime (t.c (p), old);   // one young file
    file (t.c (q + "/1.wav"), 100, old); file (t.c (q + "/2.wav"), 100, old + 1);
    file (t.c (q + "/sub/3.wav"), 100, young); setTime (t.c (q + "/sub"), young); setTime (t.c (q), young);  // only nested/folder young
    const auto r = cleanMonolithCache (t.cache, opts());
    CHECK_MSG (names (r) == q, names (r));
    CHECK (t.c (p + "/2.wav").existsAsFile());
}

TEST (cache_cleanup, s5_empty_folder_uses_its_own_time)
{
    Root t ("s5e");
    t.c (A).createDirectory(); setTime (t.c (A), kNow - 10 * kDay);
    t.c (hex32 ('b')).createDirectory(); setTime (t.c (hex32 ('b')), kNow - kHour);
    const auto r = cleanMonolithCache (t.cache, opts());
    CHECK_MSG (names (r) == A && r.bytesRemoved == 0, names (r));
    CHECK (t.c (hex32 ('b')).isDirectory() && r.kept == 1);
}

// ------------------------------------------------------------------------------------------------ S6 budget
TEST (cache_cleanup, s6_budget_removes_leftovers_first_then_oldest)
{
    Root t ("s6");
    folder (t.c (hex32 ('c')), 3000, kNow - 4 * kDay);
    folder (t.c (hex32 ('a')), 3000, kNow - 9 * kDay);
    folder (t.c (hex32 ('b')), 3000, kNow - 9 * kDay);            // same time as a: name decides
    folder (t.c (hex32 ('d')), 3000, kNow - 2 * kDay);
    file (t.c (hex32 ('e') + ".part-00000000000a/1.wav"), 500, kNow - 3 * kDay);
    file (t.c (hex32 ('f') + "-partial-00000000000b/1.wav"), 500, kNow - 20 * kDay);
    folder (t.c (hex32 ('0')), 3000, kNow - 20 * kDay);           // the oldest, but kept
    auto o = opts (6200 + 3040);
    o.keep = { t.c (hex32 ('0')) };
    const auto r = cleanMonolithCache (t.cache, o);
    const StringArray want { hex32 ('f') + "-partial-00000000000b", hex32 ('e') + ".part-00000000000a", hex32 ('a'), hex32 ('b') };
    CHECK_MSG (r.removedNames == want, names (r));
    CHECK (r.removed == 4 && r.bytesRemoved == 1000 + 2 * 3040);
    CHECK (r.kept == 3 && r.bytesKept == 3 * 3040);
    CHECK (t.c (hex32 ('c') + "/complete").existsAsFile() && t.c (hex32 ('d') + "/complete").existsAsFile());
}

TEST (cache_cleanup, s6_under_budget_removes_only_eligible_leftovers)
{
    Root t ("s6u");
    folder (t.c (A), 100, kNow - 9 * kDay);
    file (t.c (hex32 ('b') + ".old-0123456789ab/1.wav"), 100, kNow - 9 * kDay);
    file (t.c (hex32 ('c') + ".part-0123456789ab/1.wav"), 100, kNow - kHour);   // young leftover: stays
    const auto r = cleanMonolithCache (t.cache, opts (1 << 20));
    CHECK_MSG (names (r) == hex32 ('b') + ".old-0123456789ab", names (r));
    CHECK (t.c (A + "/complete").existsAsFile() && t.c (hex32 ('c') + ".part-0123456789ab/1.wav").existsAsFile());
}

TEST (cache_cleanup, s6_zero_budget_and_no_budget_remove_every_eligible_folder)
{
    for (auto budget : { (juce::int64) -1, (juce::int64) 0 })
    {
        Root t ("s6z" + String (budget));
        folder (t.c (A), 100, kNow - 9 * kDay);
        folder (t.c (hex32 ('b')), 100, kNow - 8 * kDay);
        folder (t.c (hex32 ('c')), 100, kNow - kHour);   // young: stays, budget or not
        const auto r = cleanMonolithCache (t.cache, opts (budget));
        CHECK_MSG (names (r) == A + "," + hex32 ('b'), names (r));
        CHECK (r.kept == 1 && r.problems.isEmpty());
    }
}

// ------------------------------------------------------------------------------------------------ S7 bytes
TEST (cache_cleanup, s7_bytes_are_counted_recursively_and_only_for_cache_folders)
{
    Root t ("s7");
    const auto old = kNow - 10 * kDay;
    file (t.c (A + "/sub/deeper/1.wav"), 4000, old);
    file (t.c (A + "/2.wav"), 300, old);
    file (t.c (A + "/complete"), 10, old);
    folder (t.c (hex32 ('b')), 50, kNow - kHour);   // young: kept
    file (t.c ("other/x.wav"), 99999, old);         // not a cache folder: never counted
    file (t.c ("loose.bin"), 77777, old);
    const auto r = cleanMonolithCache (t.cache, opts());
    CHECK_MSG (r.bytesRemoved == 4310 && r.removed == 1, String (r.bytesRemoved));
    CHECK_MSG (r.bytesKept == 90 && r.kept == 1, String (r.bytesKept));
    CHECK (t.c ("other/x.wav").existsAsFile() && t.c ("loose.bin").existsAsFile());
}

// ------------------------------------------------------------------------------------------------ S8 dry run
TEST (cache_cleanup, s8_dry_run_changes_nothing_and_reports_the_real_plan)
{
    auto build = [] (const Root& t)
    {
        folder (t.c (A), 3000, kNow - 9 * kDay);
        folder (t.c (hex32 ('b')), 3000, kNow - 5 * kDay);
        folder (t.c (hex32 ('c')), 3000, kNow - kHour);
        file (t.c (hex32 ('d') + ".part-0123456789ab/1.wav"), 500, kNow - 3 * kDay);
        setTime (t.c (hex32 ('d') + ".part-0123456789ab"), kNow - 3 * kDay);
        file (t.c ("x.txt"), 5, kNow - 9 * kDay);
        setTime (t.cache, kNow - 9 * kDay);
    };
    Root d ("s8dry"), real ("s8real");
    build (d); build (real);
    const auto before = snapshot (d.top);
    auto o = opts (3100); o.dryRun = true;
    const auto rd = cleanMonolithCache (d.cache, o);
    CHECK_MSG (snapshot (d.top) == before, "the dry run changed the disk");
    o.dryRun = false;
    const auto rr = cleanMonolithCache (real.cache, o);
    CHECK_MSG (rd.removedNames == rr.removedNames && rd.removed == rr.removed && rd.bytesRemoved == rr.bytesRemoved
               && rd.kept == rr.kept && rd.bytesKept == rr.bytesKept && rd.problems == rr.problems, names (rd) + " vs " + names (rr));
    CHECK_MSG (names (rr) == hex32 ('d') + ".part-0123456789ab," + A + "," + hex32 ('b'), names (rr));
    CHECK (! real.c (A).exists() && real.c (hex32 ('c') + "/complete").existsAsFile());
}

// ------------------------------------------------------------------------------------------------ S9 half-deleted
TEST (cache_cleanup, s9_folder_that_cannot_be_removed_is_never_left_trusted)
{
    Root t ("s9");
    const auto old = kNow - 10 * kDay;
    folder (t.c (A), 100, old);
    file (t.c (A + "/2.wav"), 100, old);
    folder (t.c (hex32 ('b')), 100, old);
    setTime (t.c (A), old);
    CacheCleanupReport r;
    { FailRemovalOf blocked ({ t.c (A + "/2.wav") }); r = cleanMonolithCache (t.cache, opts()); }
    CHECK_MSG (! t.c (A + "/complete").exists(), "a half-removed folder still holds its marker");
    CHECK (! r.removedNames.contains (A) && names (r) == hex32 ('b') && r.removed == 1);   // S10
    CHECK_MSG (r.problems.size() == 1 && r.problems[0].contains (A), r.problems.joinIntoString ("|"));
    CHECK (r.kept == 1 && r.bytesKept == 100);   // what is left
}

TEST (cache_cleanup, s9_marker_that_cannot_be_removed_leaves_the_folder_intact)
{
    Root t ("s9m");
    const auto old = kNow - 10 * kDay;
    folder (t.c (A), 100, old);
    file (t.c (A + "/2.wav"), 100, old);
    CacheCleanupReport r;
    { FailRemovalOf blocked ({ t.c (A + "/complete") }); r = cleanMonolithCache (t.cache, opts()); }
    CHECK (t.c (A + "/complete").existsAsFile() && t.c (A + "/1.wav").existsAsFile() && t.c (A + "/2.wav").existsAsFile());
    CHECK (r.removed == 0 && r.removedNames.isEmpty() && r.problems.size() == 1 && r.kept == 1 && r.bytesKept == 240);
}

TEST (cache_cleanup, s9_real_open_or_protected_file)
{   // the real OS condition: Windows - a file held open without delete sharing; POSIX - a read-only folder (not as root)
    Root t ("s9os");
    const auto old = kNow - 10 * kDay;
    folder (t.c (A), 100, old);
    file (t.c (A + "/sub/2.wav"), 100, old);
    setTime (t.c (A + "/sub"), old); setTime (t.c (A), old);
   #if JUCE_WINDOWS
    auto h = CreateFileW (t.c (A + "/sub/2.wav").getFullPathName().toWideCharPointer(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK (h != INVALID_HANDLE_VALUE);
    const auto r = cleanMonolithCache (t.cache, opts());
    CloseHandle (h);
   #else
    if (geteuid() == 0) { sdt::log ("SKIP: root ignores folder permissions (covered by the fault hook tests)"); return; }
    CHECK (chmod (t.c (A + "/sub").getFullPathName().toRawUTF8(), 0555) == 0);
    const auto r = cleanMonolithCache (t.cache, opts());
    chmod (t.c (A + "/sub").getFullPathName().toRawUTF8(), 0755);
   #endif
    CHECK (t.c (A + "/sub/2.wav").existsAsFile() && ! t.c (A + "/complete").exists());
    CHECK (r.removed == 0 && r.problems.size() == 1);
}

// ------------------------------------------------------------------------------------------------ S10 report
TEST (cache_cleanup, s10_report_lists_exactly_the_removed_folders_in_order)
{
    Root t ("s10");
    folder (t.c (hex32 ('c')), 10, kNow - 7 * kDay);
    folder (t.c (hex32 ('a')), 10, kNow - 5 * kDay);
    folder (t.c (hex32 ('b')), 10, kNow - 9 * kDay);
    file (t.c (hex32 ('9') + ".old-0123456789ab/1.wav"), 10, kNow - 2 * kDay);
    CacheCleanupReport r;
    { FailRemovalOf blocked ({ t.c (hex32 ('c') + "/1.wav") }); r = cleanMonolithCache (t.cache, opts()); }
    CHECK_MSG (names (r) == hex32 ('9') + ".old-0123456789ab," + hex32 ('b') + "," + hex32 ('a'), names (r));
    CHECK (r.removed == r.removedNames.size() && r.bytesRemoved == 10 + 50 + 50);
    for (auto& n : r.removedNames) CHECK_MSG (! present (t.c (n)), n);
}

// ------------------------------------------------------------------------------------------------ S11 no side effects
TEST (cache_cleanup, s11_only_options_now_is_the_clock_and_nothing_is_written)
{
    Root t ("s11");
    // folders "used" one hour before the REAL clock: with a `now` far in the past nothing is eligible, with one far in the
    // future everything is - the real time never decides
    const auto real = juce::Time::getCurrentTime().toMilliseconds();
    folder (t.c (A), 100, real - kHour);
    folder (t.c (hex32 ('b')), 100, real - kHour);
    setTime (t.cache, real - kHour);
    const auto before = snapshot (t.top);
    auto o = opts(); o.now = juce::Time (real - 365 * kDay);
    const auto r1 = cleanMonolithCache (t.cache, o);
    CHECK (r1.removed == 0 && r1.kept == 2);
    CHECK_MSG (snapshot (t.top) == before, "nothing removed, yet something was written or re-timed");
    o.now = juce::Time (real + 365 * kDay);
    const auto r2 = cleanMonolithCache (t.cache, o);
    CHECK (r2.removed == 2);
    CHECK (t.cache.findChildFiles (File::findFilesAndDirectories, false).isEmpty());   // no marker, log or temp file left
}

// ------------------------------------------------------------------------------------------------ S12 recoverable
TEST (cache_cleanup, s12_removed_folder_is_restored_from_its_archive)
{
    Root t ("s12");
    const auto kick = sdt::writeWav ("cc_s12_kick.wav", { sdt::noiseBurst (12000, 7, 0.5f, 1.0) }, 48000, 24);
    const auto snare = sdt::writeWav ("cc_s12_snare.wav", { sdt::noiseBurst (9000, 8, 0.5f, 1.0) }, 48000, 24);
    Kit k = Kit::makeDefault(); k.name = "Cleanup";
    for (auto [i, f] : { std::pair<int, File> { 0, kick }, { 1, snare } })
    { Layer l; l.sample.absPath = f.getFullPathName(); l.sample.fileHash = fileSha256 (f); k.pads[(size_t) i].layers = { l }; }
    const auto archive = t.outside.getChildFile ("Cleanup.dudukitz");
    String e;
    CHECK_MSG (writeMonolith (k, archive, e), e);

    Kit opened; LoadReport lr;
    CHECK_MSG (openMonolith (archive, t.cache, opened, lr) && lr.padErrors.isEmpty(), lr.fatal);
    const auto kitFile = t.outside.getChildFile ("saved/Cleanup.dudukit");
    kitFile.getParentDirectory().createDirectory();
    CHECK_MSG (saveKitFile (opened, kitFile, e), e);
    std::map<String, String> want;   // entry -> hash
    for (auto& p : opened.pads) for (auto& l : p.layers) if (l.sample.originEntry.isNotEmpty()) want[l.sample.originEntry] = fileSha256 (File (l.sample.absPath));
    CHECK (want.size() == 2);

    // the kit was last used ten days ago
    for (auto& d : t.cache.findChildFiles (File::findDirectories, false))
    {
        for (auto& f : d.findChildFiles (File::findFiles, true)) setTime (f, kNow - 10 * kDay);
        setTime (d, kNow - 10 * kDay);
    }
    const auto r = cleanMonolithCache (t.cache, opts());
    CHECK_MSG (r.removed == 1 && r.problems.isEmpty(), names (r));

    Kit reloaded; LoadReport rr;
    CHECK (loadKitFile (kitFile, reloaded, rr));
    std::map<String, File> restored; String archiveOf;
    for (auto& p : reloaded.pads) for (auto& l : p.layers)
        if (l.sample.originArchive.isNotEmpty())
        {
            CHECK (! File (l.sample.absPath).existsAsFile());   // the cached copy really is gone
            archiveOf = l.sample.originArchive;
        }
    CHECK (File (archiveOf) == archive);
    restored = restoreArchiveEntries (archiveOf, t.cache, e);   // the existing provenance path the plugin uses on load
    CHECK_MSG (restored.size() == 2 && e.isEmpty(), e);
    for (auto& [entry, hash] : want) CHECK_MSG (restored.count (entry) && fileSha256 (restored[entry]) == hash, entry);
    CHECK (archive.existsAsFile() && kick.existsAsFile() && snare.existsAsFile());   // nothing outside the cache touched
}
