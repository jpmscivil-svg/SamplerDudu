// C3 (SamplerDudu register #17): owner-run, reference-safe cleanup of the monolith cache. See
// docs/cache-cleanup/README.md and the rules S1-S12 of the C3 spec. Nothing here is called automatically.
#include "sd/Presets.h"
#include <algorithm>
#include <cstring>
#if JUCE_WINDOWS
extern "C" __declspec (dllimport) unsigned long __stdcall GetFileAttributesW (const wchar_t*);
#else
 #include <sys/stat.h>
#endif

namespace sd
{
std::function<bool (const juce::File&)> cacheCleanupRemoveFailsForTests;

namespace
{
enum Kind { notCache = 0, completeFolder, partFolder, oldFolder, partialFolder };

bool isLowerHex (const juce::String& s, int from, int count)
{
    if (s.length() < from + count) return false;
    for (int i = from; i < from + count; ++i)
    {
        const auto c = s[i];
        if (! ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

// S1: exactly one of ^[0-9a-f]{32}$, ^[0-9a-f]{32}\.part-[0-9a-f]{12}$, ^[0-9a-f]{32}\.old-[0-9a-f]{12}$,
// ^[0-9a-f]{32}-partial-[0-9a-f]{12}$ (lower-case hex only; the names openMonolith creates)
Kind kindOf (const juce::String& name)
{
    if (! isLowerHex (name, 0, 32)) return notCache;
    if (name.length() == 32) return completeFolder;
    const auto rest = name.substring (32);
    auto tail = [&] (const char* sep, Kind k)
    {
        const auto n = (int) std::strlen (sep);
        return rest.startsWith (sep) && rest.length() == n + 12 && isLowerHex (rest, n, 12) ? k : notCache;
    };
    if (auto k = tail (".part-", partFolder)) return k;
    if (auto k = tail (".old-", oldFolder)) return k;
    return tail ("-partial-", partialFolder);
}

// S2: a symbolic link, junction or any other reparse point, judged without following it. If the entry cannot be
// examined it is not treated as a plain file or folder either (see isRealDir / isRegularFile).
bool isLinkNoFollow (const juce::File& f)
{
   #if JUCE_WINDOWS
    const auto a = GetFileAttributesW (f.getFullPathName().toWideCharPointer());
    return a != 0xFFFFFFFFul && (a & 0x400ul) != 0;   // FILE_ATTRIBUTE_REPARSE_POINT
   #else
    struct stat st;
    return ::lstat (f.getFullPathName().toRawUTF8(), &st) == 0 && S_ISLNK (st.st_mode);
   #endif
}
bool isRealDir (const juce::File& f)
{
   #if JUCE_WINDOWS
    const auto a = GetFileAttributesW (f.getFullPathName().toWideCharPointer());
    return a != 0xFFFFFFFFul && (a & 0x10ul) != 0 && (a & 0x400ul) == 0;   // DIRECTORY, not REPARSE_POINT
   #else
    struct stat st;
    return ::lstat (f.getFullPathName().toRawUTF8(), &st) == 0 && S_ISDIR (st.st_mode);
   #endif
}
bool isRegularFile (const juce::File& f)
{
   #if JUCE_WINDOWS
    const auto a = GetFileAttributesW (f.getFullPathName().toWideCharPointer());
    return a != 0xFFFFFFFFul && (a & 0x10ul) == 0 && (a & 0x400ul) == 0;
   #else
    struct stat st;
    return ::lstat (f.getFullPathName().toRawUTF8(), &st) == 0 && S_ISREG (st.st_mode);
   #endif
}

// modification time to the millisecond, of the entry itself (JUCE's own getter keeps only whole seconds on Linux)
juce::Time modTime (const juce::File& f)
{
   #if JUCE_WINDOWS
    return f.getLastModificationTime();
   #else
    struct stat st;
    if (::lstat (f.getFullPathName().toRawUTF8(), &st) != 0) return f.getLastModificationTime();
    #if JUCE_MAC || JUCE_IOS
     const auto& ts = st.st_mtimespec;
    #else
     const auto& ts = st.st_mtim;
    #endif
    return juce::Time ((juce::int64) ts.tv_sec * 1000 + (juce::int64) ts.tv_nsec / 1000000);
   #endif
}

juce::Array<juce::File> entriesOf (const juce::File& dir)
{
    return dir.findChildFiles (juce::File::findFilesAndDirectories, false, "*", juce::File::FollowSymlinks::no);
}

// S7: regular files inside, recursively, never through links
juce::int64 bytesIn (const juce::File& dir)
{
    juce::int64 b = 0;
    for (auto& f : entriesOf (dir))
    {
        if (isLinkNoFollow (f)) continue;
        if (isRealDir (f)) b += bytesIn (f);
        else if (isRegularFile (f)) b += f.getSize();
    }
    return b;
}

// S5: the `complete` marker's time; else the newest regular file directly inside; else the folder's own time
juce::Time lastUseOf (const juce::File& dir)
{
    const auto c = dir.getChildFile ("complete");
    if (isRegularFile (c)) return modTime (c);
    bool any = false; juce::Time newest;
    for (auto& f : entriesOf (dir))
        if (isRegularFile (f))
        {
            const auto t = modTime (f);
            if (! any || t > newest) newest = t;
            any = true;
        }
    return any ? newest : modTime (dir);
}

// one entry (file, empty folder, link or junction); JUCE removes a link entry itself, never its target
bool removeEntry (const juce::File& f)
{
    if (cacheCleanupRemoveFailsForTests && cacheCleanupRemoveFailsForTests (f)) return false;
    return f.deleteFile();
}

// Removes everything below `dir` and then `dir`, never following a link (a link entry itself is removed, never what
// it points to). Keeps going after a failure so as little as possible is left; returns false if anything is left.
bool removeTree (const juce::File& dir)
{
    bool ok = true;
    for (auto& f : entriesOf (dir))
    {
        if (isRealDir (f)) ok = removeTree (f) && ok;
        else ok = removeEntry (f) && ok;   // file, link or junction: the entry, not its target
    }
    return removeEntry (dir) && ok;
}

struct Folder
{
    juce::File f;
    Kind kind;
    juce::int64 bytes;
    juce::Time used;
    bool eligible;
    bool gone = false;
};
} // namespace

CacheCleanupReport cleanMonolithCache (const juce::File& cacheRoot, const CacheCleanupOptions& o)
{
    CacheCleanupReport r;
    if (! cacheRoot.isDirectory()) return r;   // S3: nothing created, no problem
    if (isLinkNoFollow (cacheRoot))   // S2: the root itself is a link/junction - its target is not ours to clean
    {
        r.problems.add ("skipped the cache root: it is a link or junction (" + cacheRoot.getFullPathName() + ")");
        return r;
    }
    const auto cutoff = o.now - o.minAge;

    std::vector<Folder> folders;
    for (auto& d : entriesOf (cacheRoot))
    {
        const auto k = kindOf (d.getFileName());
        if (k == notCache) continue;                                                                  // S1
        if (isLinkNoFollow (d)) { r.problems.add ("skipped link " + d.getFileName() + " (links and junctions are never removed or entered)"); continue; }   // S2
        if (! isRealDir (d)) continue;                                                                // S1: folders only
        bool keep = false;
        for (auto& x : o.keep) keep = keep || x == d;                                                 // S4
        const auto used = lastUseOf (d);
        folders.push_back ({ d, k, bytesIn (d), used, ! keep && used <= cutoff });                   // S5 (inclusive)
    }

    juce::int64 total = 0;
    for (auto& f : folders) total += f.bytes;

    std::vector<Folder*> order;
    for (auto& f : folders) if (f.eligible) order.push_back (&f);
    std::sort (order.begin(), order.end(), [] (const Folder* a, const Folder* b)
               { return a->used != b->used ? a->used < b->used : a->f.getFileName() < b->f.getFileName(); });   // oldest first, ties by name

    auto removeOne = [&] (Folder& f)
    {
        if (! o.dryRun)
        {
            // another instance may have used the folder since the scan: then it is no longer ours to remove
            if (lastUseOf (f.f) > cutoff) { r.problems.add ("kept " + f.f.getFileName() + ": it was used during the cleanup"); return; }
            // S9: the marker goes first, so a folder that cannot be removed completely is never trusted again
            const auto c = f.f.getChildFile ("complete");
            if ((isRegularFile (c) || isLinkNoFollow (c)) && ! removeEntry (c))
            {
                r.problems.add ("cannot remove " + f.f.getFileName() + ": its marker is in use (left untouched)");
                return;
            }
            if (! removeTree (f.f))
            {
                r.problems.add ("cannot remove " + f.f.getFileName() + " completely (a file may be open); it will be extracted again when needed");
                const auto left = bytesIn (f.f);   // what is left still counts (budget and bytesKept)
                total -= f.bytes - left; f.bytes = left;
                return;
            }
        }
        f.gone = true;
        total -= f.bytes;
        ++r.removed; r.bytesRemoved += f.bytes;
        r.removedNames.add (f.f.getFileName());   // S10
    };

    for (auto* f : order) if (f->kind != completeFolder) removeOne (*f);                   // S6: leftovers always go
    for (auto* f : order)
        if (f->kind == completeFolder)
        {
            if (o.maxBytes >= 0 && total <= o.maxBytes) break;                              // S6: budget met
            removeOne (*f);
        }

    for (auto& f : folders) if (! f.gone) { ++r.kept; r.bytesKept += f.bytes; }
    return r;
}
} // namespace sd
