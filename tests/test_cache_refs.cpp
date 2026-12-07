// C3b (SamplerDudu register #17, part 2): the cache-cleanup keep set, sd::collectCacheReferences. One or more tests per
// rule K1-K8 of the C3b spec (docs/cache-cleanup/README.md, "Keep set"). Deterministic, no network.
#include "TestUtil.h"
#include "sd/Presets.h"
#include <algorithm>
#include <chrono>
#include <functional>
#include <map>
#include <set>
#if JUCE_WINDOWS
 #include <windows.h>
#else
 #include <sys/stat.h>
 #include <unistd.h>
#endif

using namespace sd;
using juce::File;
using juce::String;
using juce::StringArray;

namespace
{
String hexN (int i) { return String::toHexString (i).paddedLeft ('0', 32); }   // distinct cache-named folders
File lexChild (const File& cache, const String& name) { return File::createFileWithoutCheckingPath (cache.getFullPathName() + File::getSeparatorString() + name); }
String hex32 (char c) { return String::repeatedString (String::charToString ((juce::juce_wchar) c), 32); }
const String A = hex32 ('a'), B = hex32 ('b'), C = hex32 ('c'), D = hex32 ('d'), E = hex32 ('e');

struct Root
{
    explicit Root (const String& name)
    {
        top = sdt::tempDir().getChildFile ("cr_" + name);
        top.deleteRecursively();
        cache = top.getChildFile ("cache");
        CHECK_MSG (cache.createDirectory().wasOk() && cache.isDirectory(), cache.getFullPathName());   // fixture
    }
    File top, cache;
    String p (const String& rel) const { return top.getChildFile (rel).getFullPathName(); }   // absolute path under top
    String c (const String& rel) const { return cache.getChildFile (rel).getFullPathName(); } // absolute path under cache
    String raw (const String& rel) const { return top.getFullPathName() + "/" + rel; }        // not normalised (dots kept)
};

struct L { String abs, rel; };
Kit kitOf (const std::vector<std::vector<L>>& pads, bool used = true)
{
    Kit k;
    for (size_t i = 0; i < pads.size(); ++i)
    {
        auto& p = k.pads[i];
        p.used = used; p.name = "P" + String ((int) i + 1); p.notes.push_back ({ 36 + (int) i, 0 });
        for (auto& l : pads[i]) { Layer y; y.sample.absPath = l.abs; y.sample.relPath = l.rel; p.layers.push_back (y); }
    }
    return k;
}

File writeKit (const File& f, const Kit& k)   // kit JSON as is (no relative paths derived from absolute ones)
{
    CHECK (f.getParentDirectory().createDirectory().wasOk());
    CHECK (f.replaceWithText (kitToJson (k, File())));
    return f;
}

StringArray names (const CacheReferences& r, const File& cache)
{
    StringArray s;
    for (auto& f : r.keep)
    {
        CHECK_MSG (f.getParentDirectory() == cache, f.getFullPathName());
        CHECK_MSG (f.getFullPathName() == lexChild (cache, f.getFileName()).getFullPathName(), f.getFullPathName());   // K6/E1: lexical child
        s.add (f.getFileName());
    }
    return s;
}

bool keepIs (const CacheReferences& r, const File& cache, const StringArray& want)   // exact, in order (K1-K3, K6)
{
    if ((int) r.keep.size() != want.size()) return false;
    for (int i = 0; i < want.size(); ++i)
        if (r.keep[(size_t) i] != lexChild (cache, want[i])) return false;
    return true;
}
#define CHECK_KEEP(r, root, ...) CHECK_MSG (keepIs (r, (root).cache, StringArray { __VA_ARGS__ }), names (r, (root).cache).joinIntoString (","))

bool ordered (const CacheReferences& r)   // K6: strictly increasing juce::File order
{
    for (size_t i = 1; i < r.keep.size(); ++i)
        if (! (r.keep[i - 1] < r.keep[i])) return false;
    return true;
}

// Sets a file's or folder's modification time, never through a link. juce::File::setLastModificationTime cannot set a
// folder's time on Windows (the handle needs FILE_FLAG_BACKUP_SEMANTICS), so Windows uses the native call.
bool setTimeNoFollow (const File& f, juce::Time t)
{
   #if JUCE_WINDOWS
    auto h = CreateFileW (f.getFullPathName().toWideCharPointer(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                          nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    ULARGE_INTEGER u; u.QuadPart = (ULONGLONG) (t.toMilliseconds() + 11644473600000LL) * 10000ULL;
    FILETIME ft; ft.dwLowDateTime = u.LowPart; ft.dwHighDateTime = u.HighPart;
    const bool ok = SetFileTime (h, nullptr, &ft, &ft) != 0;
    CloseHandle (h);
    return ok;
   #else
    return f.setLastModificationTime (t);
   #endif
}

// K4 identifier of a kit file: its full path with the reversible single-line encoding (%25, %0D, %0A, %3A)
String idOf (const File& f)
{
    return f.getFullPathName().replace ("%", "%25").replace ("\r", "%0D").replace ("\n", "%0A").replace (": ", "%3A ");
}

// K4 ownership: the entries that start with "<identifier>: " and whose reason (the rest) contains a letter
int entriesFor (const CacheReferences& r, const String& id)
{
    int n = 0;
    for (auto& e : r.problems)
        if (e.startsWith (id + ": ") && e.substring (id.length() + 2).containsAnyOf ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ")) ++n;
    return n;
}
bool wellFormed (const CacheReferences& r)   // every entry (recoverable ones included): non-blank and single-line
{
    for (auto& e : r.problems)
        if (e.trim().isEmpty() || e.containsAnyOf ("\r\n")) return false;
    return true;
}

// K5: entries, types, contents, link targets and modification times under the root (links never followed)
std::map<String, String> snapshot (const File& top)
{
    std::map<String, String> m;
    std::function<void (const File&)> walk = [&] (const File& d)
    {
        String v;
       #if ! JUCE_WINDOWS
        struct stat st {};
        if (lstat (d.getFullPathName().toRawUTF8(), &st) == 0)
            v << (int) (st.st_mode & S_IFMT) << " " << (juce::int64) st.st_mtim.tv_sec << "." << (juce::int64) st.st_mtim.tv_nsec << " " << (juce::int64) st.st_size;
       #else
        v << d.getLastModificationTime().toMilliseconds() << " " << d.getSize();
       #endif
        if (d.isSymbolicLink()) { v << " -> " << d.getNativeLinkedTarget(); m[d.getFullPathName()] = v; return; }
        if (d.existsAsFile()) v << " " << fileSha256 (d);
        m[d.getFullPathName()] = v;
        if (d.isDirectory())
            for (auto& c : d.findChildFiles (File::findFilesAndDirectories, false, "*", File::FollowSymlinks::no))
                walk (c);
    };
    walk (top);
    return m;
}
} // namespace

// ------------------------------------------------------------------------------------------------ K1
TEST (cache_refs, k1_absolute_layer_paths_reference_their_cache_folder)
{
    Root r ("k1abs");
    CacheReferenceSources s;
    s.openKits.push_back (kitOf ({ { { r.c (A + "/0.wav") }, { r.c (B + "/deep/er/x.wav") } }, { { r.c (C) } } }));
    const auto res = collectCacheReferences (r.cache, s);
    CHECK_KEEP (res, r, A, B, C);   // inside F (any depth), and F itself
    CHECK (res.problems.isEmpty());
}

TEST (cache_refs, k1_root_outside_and_non_absolute_reference_nothing)
{
    Root r ("k1out");
    CacheReferenceSources s;
    s.openKits.push_back (kitOf ({ {
        { r.cache.getFullPathName() },                      // cacheRoot itself
        { r.cache.getFullPathName() + File::getSeparatorString() },   // cacheRoot with a trailing separator
        { r.p ("cache2/" + A + "/x.wav") },                  // a sibling whose name starts with the root's name
        { r.p ("other/" + B + "/x.wav") },                  // outside
        { r.top.getFullPathName() },                        // the parent
        { "cache/" + C + "/x.wav" },                        // not absolute
        { C + "/x.wav" },                                   // not absolute
        { r.raw ("cache/../outside/" + D + "/x.wav") },     // ".." leaves the cache
        { r.raw ("cache/" + E + "/../..") },                // ".." back to the parent
        { {} } } }));
    const auto res = collectCacheReferences (r.cache, s);
    CHECK_KEEP (res, r);
    CHECK (res.problems.isEmpty());
}

TEST (cache_refs, k1_relative_abs_paths_are_never_read_against_the_working_directory)
{
    // the working directory is set so that a relative path read as juce::File would land inside the fixture cache
    Root r ("k1cwd");
    const auto oldCwd = File::getCurrentWorkingDirectory();
    CacheReferenceSources s;
    s.openKits.push_back (kitOf ({ { { "cache/" + A + "/x.wav" }, { "./cache/" + B + "/x.wav" } } }));
    s.stateJson.add (kitToJson (kitOf ({ { { "cache/" + C + "/x.wav" } } }), File()));
    s.kitFiles.add (writeKit (r.top.getChildFile ("elsewhere/k.dudukit"), kitOf ({ { { "cache/" + D + "/x.wav" } } })));
    CHECK (r.top.setAsCurrentWorkingDirectory());
    const auto res = collectCacheReferences (r.cache, s);
    CacheReferenceSources s2; s2.openKits.push_back (kitOf ({ { { E + "/x.wav" } } }));
    CHECK (r.cache.setAsCurrentWorkingDirectory());
    const auto res2 = collectCacheReferences (r.cache, s2);
    CHECK (oldCwd.setAsCurrentWorkingDirectory());
    CHECK_KEEP (res, r);
    CHECK_KEEP (res2, r);
    CHECK (res.problems.isEmpty() && res2.problems.isEmpty());
}

TEST (cache_refs, k1_dot_segments_are_collapsed)
{
    Root r ("k1dots");
    CacheReferenceSources s;
    s.openKits.push_back (kitOf ({ {
        { r.raw ("cache/" + E + "/../" + A + "/x.wav") },   // E is left again: only A
        { r.raw ("cache/./" + B + "/./x.wav") },
        { r.raw ("elsewhere/../cache/" + C + "/x.wav") },
        { r.raw ("cache/" + D + "/..") } } }));             // back to cacheRoot itself: nothing
    const auto res = collectCacheReferences (r.cache, s);
    CHECK_KEEP (res, r, A, B, C);
}

TEST (cache_refs, k1_file_directly_in_cache_names_that_child)
{
    Root r ("k1loose");
    CacheReferenceSources s;
    s.openKits.push_back (kitOf ({ { { r.c ("loose.wav") } } }));
    const auto res = collectCacheReferences (r.cache, s);
    CHECK_KEEP (res, r, "loose.wav");   // lexical and harmless: cleanup only removes cache-named folders
}

TEST (cache_refs, k1_relative_paths_only_for_kit_files)
{
    Root r ("k1rel");
    // kit file in <top>/kits/sub; relPath "../../cache/<A>/x.wav" resolves into the cache
    const auto kf = writeKit (r.top.getChildFile ("kits/sub/k.dudukit"),
                              kitOf ({ { { {}, "../../cache/" + A + "/x.wav" }, { r.p ("nowhere/y.wav"), "../../cache/" + B + "/y.wav" } } }));
    CacheReferenceSources s;
    s.kitFiles.add (kf);
    // the same relative paths in an open kit and a state reference nothing (no kit folder)
    s.openKits.push_back (kitOf ({ { { {}, "../../cache/" + C + "/x.wav" } } }));
    s.stateJson.add (kitToJson (kitOf ({ { { {}, "../../cache/" + D + "/x.wav" } } }), File()));
    const auto res = collectCacheReferences (r.cache, s);
    CHECK_KEEP (res, r, A, B);
    CHECK (res.problems.isEmpty());
}

TEST (cache_refs, k1_kit_file_beside_cache_absolute_and_relative_both_count)
{
    Root r ("k1both");
    const auto kf = writeKit (r.top.getChildFile ("k.dudukit"), kitOf ({ { { r.c (A + "/x.wav"), "cache/" + B + "/x.wav" } } }));
    CacheReferenceSources s; s.kitFiles.add (kf);
    CHECK_KEEP (collectCacheReferences (r.cache, s), r, A, B);
}

TEST (cache_refs, k1_cache_root_given_with_dots_or_separator)
{
    Root r ("k1rootform");
    CacheReferenceSources s;
    s.openKits.push_back (kitOf ({ { { r.c (A + "/x.wav") } } }));
    const File odd (r.top.getFullPathName() + "/x/../cache/");
    const auto res = collectCacheReferences (odd, s);
    CHECK_MSG (res.keep.size() == 1 && res.keep[0] == r.cache.getChildFile (A), names (res, r.cache).joinIntoString (","));
    CHECK (collectCacheReferences (File(), s).keep.empty());   // no cache root: nothing referenced
}

#if ! JUCE_WINDOWS
TEST (cache_refs, k1_links_are_never_resolved)
{
    Root r ("k1links");
    const auto out = r.top.getChildFile ("outside"); CHECK (out.getChildFile ("f").createDirectory().wasOk());
    // a link inside the cache pointing outside: lexically inside the cache, so its name counts
    CHECK (out.createSymbolicLink (r.cache.getChildFile (A), false));
    // a link outside pointing into the cache: lexically outside, so it references nothing
    CHECK (r.cache.getChildFile (B).createDirectory());
    CHECK (r.cache.getChildFile (B).createSymbolicLink (r.top.getChildFile ("via"), false));
    // a link to the cache root: also outside lexically
    CHECK (r.cache.createSymbolicLink (r.top.getChildFile ("cachelink"), false));
    CacheReferenceSources s;
    s.openKits.push_back (kitOf ({ { { r.c (A + "/f/x.wav") }, { r.p ("via/x.wav") }, { r.p ("cachelink/" + C + "/x.wav") } } }));
    const auto before = snapshot (r.top);
    const auto res = collectCacheReferences (r.cache, s);
    CHECK_KEEP (res, r, A);
    CHECK (snapshot (r.top) == before);
    // a cache root reached through a link: candidates under the real path are outside it lexically
    CacheReferenceSources s2; s2.openKits.push_back (kitOf ({ { { r.c (D + "/x.wav") }, { r.p ("cachelink/" + E + "/x.wav") } } }));
    const auto res2 = collectCacheReferences (r.top.getChildFile ("cachelink"), s2);
    CHECK (res2.keep.size() == 1 && res2.keep[0] == r.top.getChildFile ("cachelink").getChildFile (E));
}

TEST (cache_refs, k1_names_are_case_sensitive_on_linux)
{
    Root r ("k1case");
    CacheReferenceSources s;
    s.openKits.push_back (kitOf ({ { { r.c (A.toUpperCase() + "/x.wav") }, { r.p ("CACHE/" + B + "/x.wav") } } }));
    CHECK_KEEP (collectCacheReferences (r.cache, s), r, A.toUpperCase());
}
#else
TEST (cache_refs, k1_names_are_case_insensitive_on_windows)
{
    Root r ("k1case");
    CacheReferenceSources s;
    s.openKits.push_back (kitOf ({ {
        { r.c (A.toUpperCase() + "\\x.wav") },
        { r.c (A + "/y.wav") },                                                  // same folder, other case and separator
        { r.top.getFullPathName().toUpperCase() + "\\CACHE\\" + B + "\\x.wav" } } }));   // root in another case
    const auto res = collectCacheReferences (r.cache, s);
    CHECK_MSG (res.keep.size() == 2, names (res, r.cache).joinIntoString (","));
    CHECK (res.keep.size() == 2 && res.keep[0] == r.cache.getChildFile (A) && res.keep[1] == r.cache.getChildFile (B));
    CHECK (ordered (res));
}
#endif

TEST (cache_refs, k6_keep_entries_are_lexical_children_no_tilde_expansion)
{
    // E1: a folder named "~root" (or "~") stays under the cache; getChildFile would expand it to a home folder
    Root r ("k6tilde");
    CacheReferenceSources s;
    s.openKits.push_back (kitOf ({ { { r.raw ("cache/~root/x.wav") }, { r.raw ("cache/~/y.wav") }, { r.c (A + "/z.wav") } } }));
    const auto res = collectCacheReferences (r.cache, s);
    CHECK_MSG (res.keep.size() == 3, names (res, r.cache).joinIntoString (","));
    for (auto& f : res.keep) CHECK_MSG (f.getParentDirectory() == r.cache, f.getFullPathName());
    CHECK_KEEP (res, r, A, "~", "~root");
    CHECK (ordered (res));
}

#if JUCE_WINDOWS
TEST (cache_refs, k1_rootless_path_takes_the_cache_roots_drive)
{
    // E2: "\x" or "/x" (one leading separator) is read on cacheRoot's drive or share, not the process working drive.
    // Meaningful only with the working directory on ANOTHER drive; without one the test reports SKIP (never a pass).
    Root r ("k1rootless");
    const auto full = r.cache.getFullPathName();
    if (full[1] != ':')
    {
        sdt::log ("SKIP cache_refs.k1_rootless_path_takes_the_cache_roots_drive: the temp folder has no drive letter (" + full + ")");
        sdt::note ("cache_refs_k1_rootless", "SKIP: temp folder has no drive letter");
        return;
    }
    File other;
    juce::Array<File> roots; File::findFileSystemRoots (roots);
    for (auto& d : roots)
        if (d.isDirectory() && d.getFullPathName()[1] == ':' && ! d.getFullPathName().substring (0, 2).equalsIgnoreCase (full.substring (0, 2))) { other = d; break; }
    if (other == File())
    {
        sdt::log ("SKIP cache_refs.k1_rootless_path_takes_the_cache_roots_drive: no second drive to use as the working directory");
        sdt::note ("cache_refs_k1_rootless", "SKIP: no second drive");
        return;
    }
    const auto rootless = full.substring (2);   // "\…\cache"
    const auto oldCwd = File::getCurrentWorkingDirectory();
    CHECK (other.setAsCurrentWorkingDirectory());
    const auto cwd = File::getCurrentWorkingDirectory().getFullPathName();
    CHECK_MSG (! cwd.substring (0, 2).equalsIgnoreCase (full.substring (0, 2)), cwd);
    CacheReferenceSources s;
    s.openKits.push_back (kitOf ({ { { rootless + "\\" + A + "\\x.wav" }, { rootless.replaceCharacter ('\\', '/') + "/" + B + "/y.wav" } } }));
    const auto res = collectCacheReferences (r.cache, s);
    CHECK (oldCwd.setAsCurrentWorkingDirectory());
    CHECK_KEEP (res, r, A, B);
    sdt::note ("cache_refs_k1_rootless", "ran with working drive " + cwd.substring (0, 2));
}

TEST (cache_refs, k1_rootless_path_on_a_unc_cache_root_takes_its_share)
{
    // E2 on a share (lexical only, nothing on disk is touched): "\cache\<id>\x.wav" is read on \\server\share
    const File cache ("\\\\server\\share\\cache");
    CacheReferenceSources s;
    s.openKits.push_back (kitOf ({ { { "\\cache\\" + A + "\\x.wav" }, { "/cache/" + B + "/y.wav" }, { "\\other\\" + C + "\\z.wav" } } }));
    const auto res = collectCacheReferences (cache, s);
    CHECK_MSG (keepIs (res, cache, { A, B }), names (res, cache).joinIntoString (","));
    CHECK (res.keep.size() == 2 && res.keep[0].getFullPathName() == "\\\\server\\share\\cache\\" + A);
}

TEST (cache_refs, k7_other_case_reference_keeps_the_folder_on_windows)
{
    // the kit names the folder in upper case, the disk has it in lower case: cleanup must still keep it
    Root r ("k7case");
    for (auto& n : { A, B })
    {
        CHECK (r.cache.getChildFile (n).createDirectory().wasOk());
        CHECK (r.cache.getChildFile (n + "/s.wav").replaceWithText ("x"));
    }
    CacheReferenceSources s;
    s.openKits.push_back (kitOf ({ { { r.cache.getFullPathName() + "\\" + A.toUpperCase() + "\\s.wav" } } }));
    const auto refs = collectCacheReferences (r.cache, s);
    CHECK_MSG (refs.keep.size() == 1 && refs.keep[0].getFileName() == A.toUpperCase(), names (refs, r.cache).joinIntoString (","));
    CacheCleanupOptions o; o.now = juce::Time::getCurrentTime() + juce::RelativeTime::hours (1); o.minAge = juce::RelativeTime(); o.keep = refs.keep;
    const auto cr = cleanMonolithCache (r.cache, o);
    CHECK (r.cache.getChildFile (A).isDirectory() && r.cache.getChildFile (A + "/s.wav").existsAsFile());
    CHECK_MSG (! r.cache.getChildFile (B).exists(), cr.problems.joinIntoString (" | "));   // the control was removed
    CHECK (cr.removed == 1);
}
#endif

// ------------------------------------------------------------------------------------------------ K2
TEST (cache_refs, k2_existence_is_irrelevant)
{
    Root r ("k2");
    CHECK (r.cache.getChildFile (A).createDirectory().wasOk());   // referenced, exists
    CHECK (r.cache.getChildFile (C).createDirectory().wasOk());   // exists, unreferenced: never added
    CHECK (r.cache.getChildFile (D + ".part-000000000000").createDirectory().wasOk());
    CacheReferenceSources s;
    s.openKits.push_back (kitOf ({ { { r.c (A + "/gone.wav") }, { r.c (B + "/missing.wav") } } }));   // B does not exist
    const auto res = collectCacheReferences (r.cache, s);
    CHECK_KEEP (res, r, A, B);
    CHECK (! r.cache.getChildFile (B).exists());   // not created
    // a cache root that does not exist at all still gets the referenced names
    const auto none = r.top.getChildFile ("nocache");
    CacheReferenceSources s2; s2.openKits.push_back (kitOf ({ { { none.getChildFile (E + "/x.wav").getFullPathName() } } }));
    const auto res2 = collectCacheReferences (none, s2);
    CHECK (res2.keep.size() == 1 && res2.keep[0] == none.getChildFile (E));
    CHECK (! none.exists());
}

// ------------------------------------------------------------------------------------------------ K3
TEST (cache_refs, k3_every_pad_layer_and_mode_counts)
{
    Root r ("k3");
    auto k = kitOf ({ { { r.c (A + "/1.wav") } } });
    k.pads[1].used = true;                                       // an empty pad
    k.pads[kMaxPads - 1].used = true; k.pads[kMaxPads - 1].layers.push_back ({}); k.pads[kMaxPads - 1].layers.back().sample.absPath = r.c (B + "/2.wav");
    StringArray want;
    for (int m = 0; m <= (int) LayerMode::Probability; ++m)      // one pad per layer mode, several layers each
    {
        auto& p = k.pads[(size_t) (10 + m)];
        p.used = true; p.layerMode = (LayerMode) m;
        for (int j = 0; j < 3; ++j)   // a distinct folder per layer: a skipped layer or mode fails
        {
            Layer l; l.sample.absPath = r.c (hexN (m * 10 + j) + "/" + String (j) + ".wav"); p.layers.push_back (l);
            want.add (hexN (m * 10 + j));
        }
    }
    want.addArray ({ A, B });
    for (auto src = 0; src < 3; ++src)   // the same kit through each of the three sources
    {
        CacheReferenceSources s;
        if (src == 0) s.openKits.push_back (k);
        if (src == 1) s.kitFiles.add (writeKit (r.top.getChildFile ("k3.dudukit"), k));
        if (src == 2) s.stateJson.add (kitToJson (k, File()));
        const auto res = collectCacheReferences (r.cache, s);
        CHECK_MSG (keepIs (res, r.cache, want),
                   String (src) + ": " + names (res, r.cache).joinIntoString (","));
        CHECK (res.problems.isEmpty());
    }
}

TEST (cache_refs, k3_unused_pads_of_open_kits_count)
{
    // a loaded kit may hold layers on a pad marked unused (files and states never do: the serialiser writes used pads only)
    Root r ("k3unused");
    auto k = kitOf ({ { { r.c (A + "/1.wav") } } }, false);
    k.pads[kMaxPads - 1].layers.push_back ({}); k.pads[kMaxPads - 1].layers.back().sample.absPath = r.c (B + "/2.wav");
    CacheReferenceSources s; s.openKits.push_back (k);
    CHECK_KEEP (collectCacheReferences (r.cache, s), r, A, B);
}

// Kit JSON that loads with recoverable errors only: a kept layer, a layer without a path (skipped, layer level), a layer
// with end <= start (kept, reset, layer level) and a rejected pad entry (bad index) whose layer must not count.
String recoverableJson (const Root& r, int kept, int reset, int rejected)
{
    auto v = kitToVar (kitOf ({ { { r.c (hexN (kept) + "/x.wav") } } }), File());
    auto obj = [] (std::initializer_list<std::pair<const char*, juce::var>> props)
    {
        auto* o = new juce::DynamicObject();
        for (auto& p : props) o->setProperty (p.first, p.second);
        return juce::var (o);
    };
    auto* layers = v["pads"][0]["layers"].getArray();
    CHECK (layers != nullptr && layers->size() == 1);
    if (layers != nullptr)
    {
        layers->add (obj ({ { "sample", obj ({}) } }));                                                      // no path
        layers->add (obj ({ { "sample", obj ({ { "path", r.c (hexN (reset) + "/y.wav") } }) }, { "start", 10 }, { "end", 5 } }));
    }
    juce::Array<juce::var> badLayers; badLayers.add (obj ({ { "sample", obj ({ { "path", r.c (hexN (rejected) + "/z.wav") } }) } }));
    v["pads"].getArray()->add (obj ({ { "index", -5 }, { "layers", badLayers } }));
    const auto json = juce::JSON::toString (v);
    LoadReport check; kitFromJson (json, check);
    CHECK (check.ok);
    CHECK_MSG (check.padErrors.size() == 3, check.padErrors.joinIntoString (" | "));   // pad entry + two layer errors
    int layerErrors = 0; for (auto& e : check.padErrors) layerErrors += e.contains (" layer ") ? 1 : 0;
    CHECK_MSG (layerErrors == 2, check.padErrors.joinIntoString (" | "));
    return json;
}

TEST (cache_refs, k3_recoverable_errors_keep_the_layers_the_loader_kept)
{
    Root r ("k3partial");
    CacheReferenceSources s;
    s.kitFiles.add (r.top.getChildFile ("p.dudukit"));
    CHECK (s.kitFiles[0].replaceWithText (recoverableJson (r, 101, 102, 109)));   // distinct folders per source
    s.stateJson.add (recoverableJson (r, 201, 202, 209));
    const auto res = collectCacheReferences (r.cache, s);
    CHECK_KEEP (res, r, hexN (101), hexN (102), hexN (201), hexN (202));
    CHECK (wellFormed (res));
    CHECK (entriesFor (res, idOf (s.kitFiles[0])) <= 1 && entriesFor (res, "state 0") <= 1);
}

TEST (cache_refs, k3_all_three_sources_together)
{
    Root r ("k3all");
    CacheReferenceSources s;
    s.openKits.push_back (kitOf ({ { { r.c (C + "/x.wav") } } }));
    s.kitFiles.add (writeKit (r.top.getChildFile ("k.dudukit"), kitOf ({ { { r.c (B + "/x.wav") } } })));
    s.stateJson.add (kitToJson (kitOf ({ { { r.c (A + "/x.wav") } } }), File()));
    s.openKits.push_back (kitOf ({ { { r.c (D + "/x.wav") } } }, false));
    CHECK_KEEP (collectCacheReferences (r.cache, s), r, A, B, C, D);
}

// ------------------------------------------------------------------------------------------------ K4
TEST (cache_refs, k4_unusable_sources_one_line_each_others_still_count)
{
    Root r ("k4");
    const auto missing = r.top.getChildFile ("kits/missing.dudukit");
    const auto broken = r.top.getChildFile ("kits/broken.dudukit"); CHECK (broken.getParentDirectory().createDirectory().wasOk()); CHECK (broken.replaceWithText ("{ not json"));
    const auto notObj = r.top.getChildFile ("kits/array.dudukit"); CHECK (notObj.replaceWithText ("[1, 2, 3]"));
    const auto folder = r.top.getChildFile ("kits/folder.dudukit"); CHECK (folder.createDirectory().wasOk());
    const auto good = writeKit (r.top.getChildFile ("kits/good.dudukit"), kitOf ({ { { r.c (A + "/x.wav") } } }));
    CacheReferenceSources s;
    s.kitFiles.addArray ({ missing, broken, good, notObj, folder });
    s.stateJson.add ("not json at all");
    s.stateJson.add (kitToJson (kitOf ({ { { r.c (B + "/x.wav") } } }), File()));
    s.stateJson.add ("\"a string\"");
    s.stateJson.add ({});
    const auto res = collectCacheReferences (r.cache, s);
    CHECK_KEEP (res, r, A, B);
    CHECK_MSG (res.problems.size() == 7, res.problems.joinIntoString (" | "));
    for (auto& f : { missing, broken, notObj, folder })
        CHECK_MSG (entriesFor (res, idOf (f)) == 1, idOf (f));
    CHECK (entriesFor (res, idOf (good)) == 0);
    CHECK (entriesFor (res, "state 0") == 1 && entriesFor (res, "state 1") == 0);
    CHECK (entriesFor (res, "state 2") == 1 && entriesFor (res, "state 3") == 1);
    CHECK (wellFormed (res));
}

TEST (cache_refs, k4_same_missing_kit_file_twice_is_one_source)
{
    Root r ("k4dup");
    const auto missing = r.top.getChildFile ("gone.dudukit");
    const auto good = writeKit (r.top.getChildFile ("ok.dudukit"), kitOf ({ { { r.c (A + "/x.wav") } } }));
    CacheReferenceSources s;
    s.kitFiles.addArray ({ missing, good, missing, good });
    const auto res = collectCacheReferences (r.cache, s);
    CHECK_KEEP (res, r, A);
    CHECK_MSG (res.problems.size() == 1 && entriesFor (res, idOf (missing)) == 1, res.problems.joinIntoString (" | "));
}

TEST (cache_refs, k4_identifier_encoding)
{
    Root r ("k4enc");
    const auto f = r.top.getChildFile ("100% sure: yes.dudukit");   // "%" and ": " are encoded
    CacheReferenceSources s; s.kitFiles.add (f);
    const auto res = collectCacheReferences (r.cache, s);
    CHECK_MSG (res.problems.size() == 1, res.problems.joinIntoString (" | "));
    const auto id = idOf (f);
    CHECK_MSG (entriesFor (res, id) == 1, res.problems[0]);
    CHECK (res.problems[0].contains ("100%25 sure%3A yes.dudukit: "));
    CHECK (wellFormed (res));
}

#if ! JUCE_WINDOWS
TEST (cache_refs, k4_missing_kit_file_with_line_feed_in_its_name)
{
    Root r ("k4lf");
    const auto f = r.top.getChildFile ("two\nlines\r.dudukit");
    const auto f2 = r.top.getChildFile ("two");   // a prefix of the first identifier, also missing
    CacheReferenceSources s; s.kitFiles.addArray ({ f, f2 });
    const auto res = collectCacheReferences (r.cache, s);
    CHECK_MSG (res.problems.size() == 2, res.problems.joinIntoString (" | "));
    CHECK (wellFormed (res));
    const auto id = idOf (r.top) + "/two%0Alines%0D.dudukit";
    CHECK (id == idOf (f));
    CHECK_MSG (entriesFor (res, id) == 1, res.problems.joinIntoString (" | "));
    CHECK (entriesFor (res, idOf (f2)) == 1);
}

TEST (cache_refs, k4_unreadable_kit_file_is_a_problem_not_an_exception)
{
    if (geteuid() == 0)   // root reads everything: the file cannot be made unreadable
    {
        sdt::log ("SKIP cache_refs.k4_unreadable_kit_file_is_a_problem_not_an_exception: running as UID 0, file permissions do not apply");
        sdt::note ("cache_refs_k4_unreadable", "SKIP: running as UID 0");
        return;
    }
    Root r ("k4perm");
    const auto f = writeKit (r.top.getChildFile ("locked.dudukit"), kitOf ({ { { r.c (A + "/x.wav") } } }));
    CHECK (f.setReadOnly (true));
    CHECK (chmod (f.getFullPathName().toRawUTF8(), 0) == 0);
    CacheReferenceSources s; s.kitFiles.add (f);
    const auto res = collectCacheReferences (r.cache, s);
    CHECK (chmod (f.getFullPathName().toRawUTF8(), 0644) == 0);
    CHECK (res.keep.empty() && res.problems.size() == 1 && wellFormed (res));
}
#endif

TEST (cache_refs, k4_state_identifiers_are_zero_based)
{
    Root r ("k4st");
    CacheReferenceSources s;
    for (int i = 0; i < 12; ++i) s.stateJson.add (i == 1 || i == 11 ? String ("{") : kitToJson (kitOf ({}), File()));
    const auto res = collectCacheReferences (r.cache, s);
    CHECK_MSG (res.problems.size() == 2, res.problems.joinIntoString (" | "));
    CHECK (res.problems.size() == 2 && res.problems[0].startsWith ("state 1: ") && res.problems[1].startsWith ("state 11: "));
    CHECK (wellFormed (res));
}

// ------------------------------------------------------------------------------------------------ K5
TEST (cache_refs, k5_nothing_on_disk_changes)
{
    Root r ("k5");
    CHECK (r.cache.getChildFile (A).createDirectory().wasOk());
    CHECK (r.cache.getChildFile (A + "/x.wav").replaceWithText ("x"));
    CHECK (r.cache.getChildFile (A + "/complete").replaceWithText (""));
    const auto kf = writeKit (r.top.getChildFile ("kits/k.dudukit"), kitOf ({ { { r.c (A + "/x.wav"), "../cache/" + B + "/y.wav" } } }));
    CHECK (r.top.getChildFile ("kits/bad.dudukit").replaceWithText ("{"));
    // put every time in the past so that a write or touch would show
    for (auto& f : r.top.findChildFiles (File::findFilesAndDirectories, true))
        CHECK_MSG (setTimeNoFollow (f, juce::Time (1700000000000LL)), f.getFullPathName());
    CHECK (setTimeNoFollow (r.cache, juce::Time (1700000000000LL)));
    CHECK (setTimeNoFollow (r.top, juce::Time (1700000000000LL)));
    const auto before = snapshot (r.top);
    CacheReferenceSources s;
    s.kitFiles.addArray ({ kf, r.top.getChildFile ("kits/bad.dudukit"), r.top.getChildFile ("kits/none.dudukit") });
    s.openKits.push_back (kitOf ({ { { r.c (C + "/z.wav") } } }));
    s.stateJson.add ("{");
    const auto res = collectCacheReferences (r.cache, s);
    CHECK_KEEP (res, r, A, B, C);
    CHECK (snapshot (r.top) == before);
    CHECK (! r.cache.getChildFile (B).exists() && ! r.cache.getChildFile (C).exists());
    CHECK (! r.top.getChildFile ("kits/none.dudukit").exists());
}

// ------------------------------------------------------------------------------------------------ K6
TEST (cache_refs, k6_each_folder_once_in_file_order)
{
    Root r ("k6");
    CacheReferenceSources s;
    // many references, out of order and repeated, across sources
    s.openKits.push_back (kitOf ({ { { r.c (E + "/1.wav") }, { r.c (A + "/1.wav") }, { r.c (E + "/2.wav") } }, { { r.c ("z") }, { r.c ("Z") }, { r.c ("0") } } }));
    s.stateJson.add (kitToJson (kitOf ({ { { r.c (A + "/3.wav") }, { r.c (C) }, { r.c (C + "/") } } }), File()));
    s.kitFiles.add (writeKit (r.top.getChildFile ("k.dudukit"), kitOf ({ { { r.c (B + "/1.wav"), "cache/" + E + "/9.wav" } } })));
    const auto res = collectCacheReferences (r.cache, s);
    CHECK (ordered (res));
    std::vector<File> want { r.cache.getChildFile ("0"), r.cache.getChildFile (A), r.cache.getChildFile (B), r.cache.getChildFile (C),
                             r.cache.getChildFile (E), r.cache.getChildFile ("z") };
    if (File::areFileNamesCaseSensitive()) want.push_back (r.cache.getChildFile ("Z"));
    std::sort (want.begin(), want.end());
    CHECK_MSG (res.keep == want, names (res, r.cache).joinIntoString (","));
    for (auto& f : res.keep) CHECK (f.getFullPathName() == r.cache.getChildFile (f.getFileName()).getFullPathName());
}

// ------------------------------------------------------------------------------------------------ K7
TEST (cache_refs, k7_cleanup_with_the_keep_set_removes_no_referenced_folder)
{
    Root r ("k7");
    for (auto& n : { A, B, C, D + ".part-0123456789ab", E + "-partial-0123456789ab", hex32 ('f') + ".old-0123456789ab" })
    {
        CHECK (r.cache.getChildFile (n).createDirectory().wasOk());
        CHECK (r.cache.getChildFile (n + "/s.wav").replaceWithText ("x"));
    }
    CHECK (r.cache.getChildFile (A + "/complete").replaceWithText (""));
    CacheReferenceSources s;
    s.openKits.push_back (kitOf ({ { { r.c (A + "/s.wav") } } }));
    s.kitFiles.add (writeKit (r.top.getChildFile ("k.dudukit"), kitOf ({ { { {}, "cache/" + D + ".part-0123456789ab/s.wav" } } })));
    s.stateJson.add (kitToJson (kitOf ({ { { r.c (hex32 ('9') + "/missing.wav") } } }), File()));   // referenced, missing
    const auto refs = collectCacheReferences (r.cache, s);
    CHECK_KEEP (refs, r, hex32 ('9'), A, D + ".part-0123456789ab");
    CacheCleanupOptions o; o.now = juce::Time::getCurrentTime() + juce::RelativeTime::hours (1); o.minAge = juce::RelativeTime(); o.keep = refs.keep;
    const auto cr = cleanMonolithCache (r.cache, o);
    CHECK (r.cache.getChildFile (A).isDirectory() && r.cache.getChildFile (D + ".part-0123456789ab").isDirectory());
    for (auto& n : { B, C, E + "-partial-0123456789ab", hex32 ('f') + ".old-0123456789ab" })   // controls: all removed
        CHECK_MSG (! r.cache.getChildFile (n).exists(), n);
    CHECK_MSG (cr.removed == 4, cr.problems.joinIntoString (" | "));
}

// ------------------------------------------------------------------------------------------------ K8
TEST (cache_refs, k8_two_hundred_kit_files_of_fifty_layers)
{
    Root r ("k8");
    auto folder = [] (int i, int j) { return hexN (i * 50 + j); };   // distinct: every file's 50 layers must contribute
    CacheReferenceSources s;
    std::set<String> want;
    for (int i = 0; i < 200; ++i)
    {
        Kit k;
        for (int j = 0; j < 50; ++j)
        {
            auto& p = k.pads[(size_t) (j % kMaxPads)]; p.used = true;
            Layer l; l.sample.absPath = r.c (folder (i, j) + "/" + String (j) + ".wav"); p.layers.push_back (l);
            want.insert (folder (i, j));
        }
        s.kitFiles.add (writeKit (r.top.getChildFile ("scale/k" + String (i) + ".dudukit"), k));
    }
    StringArray w; for (auto& n : want) w.add (n);
    std::vector<double> secs;
    for (int rep = 0; rep < 3; ++rep)
    {
        const auto t0 = std::chrono::steady_clock::now();
        const auto res = collectCacheReferences (r.cache, s);
        secs.push_back (std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
        CHECK_MSG (keepIs (res, r.cache, w), "call " + String (rep + 1));
        CHECK (res.problems.isEmpty() && ordered (res));
    }
    std::sort (secs.begin(), secs.end());
    sdt::note ("cache_refs_k8_median_s", secs[1]);
    sdt::log ("cache_refs k8 median " + String (secs[1], 3) + " s");
    // K8's bound applies only to an optimised build (NDEBUG, no sanitizer) on an acceptance runner; anywhere else the time
    // is only printed (acceptance timing itself comes from the observer's Release-defined driver)
    const auto runner = juce::SystemStats::getEnvironmentVariable ("OBS_RUNNER", {});
    const bool acceptanceRunner = runner == "observer-linux" || runner == "genesis-verify-windows";
   #if defined (NDEBUG) && ! defined (__SANITIZE_ADDRESS__) && ! defined (__SANITIZE_THREAD__)
    const bool releaseBuild = true;
   #else
    const bool releaseBuild = false;
   #endif
    if (releaseBuild && acceptanceRunner) CHECK_MSG (secs[1] < 2.0, String (secs[1]) + " s");
    else sdt::log ("cache_refs k8 bound not applied (release=" + String ((int) releaseBuild) + ", OBS_RUNNER=" + runner + ")");
}
