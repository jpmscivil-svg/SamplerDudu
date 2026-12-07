// C6 (SamplerDudu register #18): find a moved or renamed portable kit, sd::locateOriginArchive. One or more tests per
// rule A1-A7 of the C6 spec (docs/archive-relocation.md). Archives are written byte by byte here so that every field
// (method, CRC, sizes) can be set; one test uses the real writeMonolith/openMonolith path end to end.
#include "TestUtil.h"
#include "sd/Presets.h"
#include "sd/Sha256.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <thread>
#include <map>
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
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
juce::MemoryBlock bytes (int seed, int size)
{
    juce::MemoryBlock m ((size_t) size);
    juce::uint32 x = (juce::uint32) seed * 2654435761u + 777u;
    for (int i = 0; i < size; ++i) { x = x * 1664525u + 1013904223u; static_cast<char*> (m.getData())[i] = (char) (x >> 24); }
    return m;
}
String sha (const juce::MemoryBlock& m) { Sha256 h; h.update (m.getData(), m.getSize()); return h.finishHex(); }
juce::uint32 crc32 (const juce::MemoryBlock& m)
{
    juce::uint32 c = 0xFFFFFFFFu; auto* p = static_cast<const juce::uint8*> (m.getData());
    for (size_t i = 0; i < m.getSize(); ++i) { c ^= p[i]; for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1; }
    return c ^ 0xFFFFFFFFu;
}
void le16 (juce::MemoryOutputStream& o, int v) { o.writeByte ((char) (v & 0xFF)); o.writeByte ((char) ((v >> 8) & 0xFF)); }
void le32 (juce::MemoryOutputStream& o, juce::uint32 v) { for (int i = 0; i < 4; ++i) o.writeByte ((char) ((v >> (8 * i)) & 0xFF)); }

struct Ent
{
    String name; juce::MemoryBlock data;
    bool deflate = false;
    juce::uint32 crcXor = 0;   // applied to the recorded CRC-32
    int truncate = 0;          // bytes dropped from the end of the stored/compressed body (recorded compressed size follows)
    int sizeAdd = 0;           // added to the recorded uncompressed size
    bool crcOfDeclared = false; // the recorded CRC-32 covers only the declared-length prefix of the data
};
Ent text (const String& name, const String& t) { Ent e; e.name = name; e.data.append (t.toRawUTF8(), t.getNumBytesAsUTF8()); return e; }
Ent sample (const String& name, int seed, int size, bool deflate = false) { Ent e; e.name = name; e.data = bytes (seed, size); e.deflate = deflate; return e; }

juce::MemoryBlock zip (const std::vector<Ent>& es)
{
    juce::MemoryOutputStream o; struct Cd { std::string name; juce::uint32 crc, csize, size, off; int method; };
    std::vector<Cd> cd;
    for (auto& e : es)
    {
        juce::MemoryBlock body = e.data;
        if (e.deflate)
        {
            juce::MemoryOutputStream c;
            { juce::GZIPCompressorOutputStream z (c, 6, -15); z.write (e.data.getData(), e.data.getSize()); z.flush(); }
            body = c.getMemoryBlock();
        }
        if (e.truncate > 0) body.setSize ((size_t) std::max (0, (int) body.getSize() - e.truncate));
        const auto declared = (size_t) ((juce::int64) e.data.getSize() + e.sizeAdd);
        const auto crcData = e.crcOfDeclared ? juce::MemoryBlock (e.data.getData(), std::min (declared, e.data.getSize())) : e.data;
        Cd r { e.name.toStdString(), crc32 (crcData) ^ e.crcXor, (juce::uint32) body.getSize(),
               (juce::uint32) ((juce::int64) e.data.getSize() + e.sizeAdd), (juce::uint32) o.getPosition(), e.deflate ? 8 : 0 };
        le32 (o, 0x04034b50); le16 (o, 20); le16 (o, 0); le16 (o, r.method); le16 (o, 0); le16 (o, 0x21);
        le32 (o, r.crc); le32 (o, r.csize); le32 (o, r.size); le16 (o, (int) r.name.size()); le16 (o, 0);
        o.write (r.name.data(), r.name.size()); o.write (body.getData(), body.getSize());
        cd.push_back (r);
    }
    const auto cdOff = (juce::uint32) o.getPosition();
    for (auto& r : cd)
    {
        le32 (o, 0x02014b50); le16 (o, 20); le16 (o, 20); le16 (o, 0); le16 (o, r.method); le16 (o, 0); le16 (o, 0x21);
        le32 (o, r.crc); le32 (o, r.csize); le32 (o, r.size); le16 (o, (int) r.name.size()); le16 (o, 0); le16 (o, 0);
        le16 (o, 0); le16 (o, 0); le32 (o, 0); le32 (o, r.off); o.write (r.name.data(), r.name.size());
    }
    const auto cdSize = (juce::uint32) o.getPosition() - cdOff;
    le32 (o, 0x06054b50); le16 (o, 0); le16 (o, 0); le16 (o, (int) cd.size()); le16 (o, (int) cd.size()); le32 (o, cdSize); le32 (o, cdOff); le16 (o, 0);
    return o.getMemoryBlock();
}

struct Tree
{
    explicit Tree (const String& name)
    {
        root = sdt::tempDir().getChildFile ("al_" + name);
        root.deleteRecursively(); root.createDirectory();
    }
    File root;
    File f (const String& rel) const { return root.getChildFile (rel); }
    File put (const String& rel, const juce::MemoryBlock& m) const
    {
        auto file = f (rel);
        file.getParentDirectory().createDirectory();
        CHECK_MSG (file.replaceWithData (m.getData(), m.getSize()), rel);
        return file;
    }
    File kit (const String& rel, const std::vector<Ent>& es) const { return put (rel, zip (es)); }
};

// the kick every "good" archive holds
const String kEntry = "samples/kick.wav";
Ent kick (bool deflate = false) { return sample (kEntry, 1, 3000, deflate); }
Ent otherKick() { return sample (kEntry, 2, 3000); }   // same name, different bytes
const String kHash = sha (bytes (1, 3000));

SampleRef refTo (const File& archive, const String& entry = kEntry, const String& hash = kHash)
{
    SampleRef r; r.originArchive = archive.getFullPathName(); r.originEntry = entry; r.fileHash = hash; return r;
}
StringArray paths (std::initializer_list<File> fs) { StringArray s; for (auto& f : fs) s.add (f.getFullPathName()); return s; }
String show (const ArchiveLocation& r)
{
    return "archive=" + r.archive.getFullPathName() + " moved=" + String ((int) r.moved) + " tried=[" + r.tried.joinIntoString (", ")
         + "] problems=[" + r.problems.joinIntoString (" | ") + "]";
}

// a complete token: not preceded or followed by a letter, digit, '.', '_' or '-' (A5)
bool hasToken (const String& lineIn, const String& tokIn, bool ignoreCase)
{
    const String line = ignoreCase ? lineIn.toLowerCase() : lineIn, tok = ignoreCase ? tokIn.toLowerCase() : tokIn;
    auto idc = [] (juce::juce_wchar c) { return juce::CharacterFunctions::isLetterOrDigit (c) || c == '.' || c == '_' || c == '-'; };
    for (int at = line.indexOf (tok); at >= 0; at = line.indexOf (at + 1, tok))
        if ((at == 0 || ! idc (line[at - 1])) && (at + tok.length() >= line.length() || ! idc (line[at + tok.length()]))) return true;
    return false;
}
void checkNotFound (const ArchiveLocation& r, const String& basename, bool limit)
{
    CHECK_MSG (r.archive == File() && ! r.moved && r.problems.size() == 1, show (r));
    if (r.problems.size() != 1) return;
    const auto p = r.problems[0];
    CHECK_MSG (p.isNotEmpty() && ! p.containsAnyOf ("\r\n"), p);
    CHECK_MSG (hasToken (p, basename, false), p);
    if (limit) CHECK_MSG (hasToken (p, "limit", true), p);   // otherwise the wording is free (A5)
}

// gives `to` exactly the access and modification (last-write) times of `from`, at full precision
bool copyTimes (const File& from, const File& to)
{
   #if JUCE_WINDOWS
    FILETIME c {}, a {}, w {};
    auto hf = CreateFileW (from.getFullPathName().toWideCharPointer(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return false;
    const bool got = GetFileTime (hf, &c, &a, &w) != 0;
    CloseHandle (hf);
    auto ht = CreateFileW (to.getFullPathName().toWideCharPointer(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (ht == INVALID_HANDLE_VALUE) return false;
    const bool set = got && SetFileTime (ht, nullptr, &a, &w) != 0;
    CloseHandle (ht);
    return set;
   #else
    struct stat st {};
    if (::stat (from.getFullPathName().toRawUTF8(), &st) != 0) return false;
   #if defined (__APPLE__)
    const struct timespec ts[2] = { st.st_atimespec, st.st_mtimespec };
   #else
    const struct timespec ts[2] = { st.st_atim, st.st_mtim };
   #endif
    return utimensat (AT_FDCWD, to.getFullPathName().toRawUTF8(), ts, 0) == 0;
   #endif
}

struct Snap { juce::int64 size, mtime; String hash; };
std::map<String, Snap> snapshot (const File& root)
{
    std::map<String, Snap> m;
    for (const auto& e : juce::RangedDirectoryIterator (root, true, "*", File::findFilesAndDirectories))
    {
        const auto f = e.getFile();
        if (f.isDirectory()) m[f.getRelativePathFrom (root) + "/"] = { 0, 0, {} };
        else m[f.getRelativePathFrom (root)] = { f.getSize(), f.getLastModificationTime().toMilliseconds(), fileSha256 (f) };
    }
    return m;
}
bool operator== (const Snap& a, const Snap& b) { return a.size == b.size && a.mtime == b.mtime && a.hash == b.hash; }

struct Cwd
{
    explicit Cwd (const File& d) : old (File::getCurrentWorkingDirectory()) { CHECK (d.setAsCurrentWorkingDirectory()); }
    ~Cwd() { old.setAsCurrentWorkingDirectory(); }
    File old;
};
} // namespace

// ------------------------------------------------------------------------------------------------ A1 preconditions
TEST (archive_locate, a1_each_empty_field_examines_nothing)
{
    Tree t ("a1");
    const auto rec = t.kit ("old/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
    t.kit ("lib/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
    for (int which = 0; which < 3; ++which)
    {
        auto ref = refTo (rec);
        if (which == 0) ref.originArchive = {};
        if (which == 1) ref.originEntry = {};
        if (which == 2) ref.fileHash = {};
        const auto r = locateOriginArchive (ref, { t.f ("lib") });
        CHECK_MSG (r.archive == File() && ! r.moved && r.tried.isEmpty() && r.problems.size() == 1, String (which) + ": " + show (r));
    }
}

TEST (archive_locate, a1_bad_input_never_throws)
{
    Tree t ("a1b");
    t.put ("lib/Kit.dudukitz", bytes (9, 100));                  // not a ZIP
    t.kit ("lib/sub/Kit.dudukitz", { text ("kit.json", "{}"), kick (true) });
    t.f ("lib/dir.dudukitz").createDirectory();                  // a folder named like a kit is not a candidate
    SampleRef ref; ref.originArchive = String ("/nowhere/") + String::charToString (0x00e9) + "/Kit.dudukitz"; ref.originEntry = kEntry; ref.fileHash = kHash;
    const auto r = locateOriginArchive (ref, { t.f ("lib"), File(), t.f ("missing"), t.f ("lib/Kit.dudukitz") });
    CHECK_MSG (r.archive == t.f ("lib/sub/Kit.dudukitz") && r.moved && r.problems.isEmpty(), show (r));
    CHECK_MSG (r.tried == paths ({ t.f ("lib/Kit.dudukitz"), t.f ("lib/sub/Kit.dudukitz") }), show (r));
}

TEST (archive_locate, a1_empty_and_garbage_kits_are_rejected_on_the_rename_pass)
{
    Tree t ("a1c");
    const auto empty = t.f ("lib/Empty.dudukitz");
    empty.getParentDirectory().createDirectory();
    CHECK (empty.create().wasOk());                              // a real zero-byte file
    CHECK (empty.existsAsFile() && empty.getSize() == 0);
    t.put ("lib/Garbage.dudukitz", bytes (9, 100));
    t.kit ("lib/zz.dudukitz", { text ("kit.json", "{}"), kick() });
    const auto r = locateOriginArchive (refTo (t.f ("gone/Kit.dudukitz")), { t.f ("lib") });
    CHECK_MSG (r.archive == t.f ("lib/zz.dudukitz") && r.moved && r.problems.isEmpty(), show (r));
    CHECK_MSG (r.tried == paths ({ empty, t.f ("lib/Garbage.dudukitz"), t.f ("lib/zz.dudukitz") }), show (r));
}

// ------------------------------------------------------------------------------------------------ A2 candidates and order
TEST (archive_locate, a2_recorded_archive_first_and_not_moved)
{
    Tree t ("a2rec");
    const auto rec = t.kit ("old/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
    t.kit ("lib/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
    const auto r = locateOriginArchive (refTo (rec), { t.f ("lib") });
    CHECK_MSG (r.archive == rec && ! r.moved && r.problems.isEmpty() && r.tried == paths ({ rec }), show (r));
}

TEST (archive_locate, a2_same_name_in_every_folder_before_renamed_kits)
{
    Tree t ("a2order");
    const auto rec = t.f ("gone/Kit.dudukitz");
    // folder A: a renamed copy (step 3) and a namesake with other bytes (step 2); folder B: the right namesake deep down
    t.kit ("A/Renamed.dudukitz", { text ("kit.json", "{}"), kick() });
    t.kit ("A/x/Kit.dudukitz", { text ("kit.json", "{}"), otherKick() });
    t.kit ("B/deep/er/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
    const auto r = locateOriginArchive (refTo (rec), { t.f ("A"), t.f ("B") });
    CHECK_MSG (r.archive == t.f ("B/deep/er/Kit.dudukitz") && r.moved && r.problems.isEmpty(), show (r));
    CHECK_MSG (r.tried == paths ({ t.f ("A/x/Kit.dudukitz"), t.f ("B/deep/er/Kit.dudukitz") }), show (r));
}

TEST (archive_locate, a2_order_within_a_folder_and_renamed_pass)
{
    Tree t ("a2within");
    const auto rec = t.f ("gone/Kit.dudukitz");
    t.kit ("L/b/Kit.dudukitz", { text ("kit.json", "{}"), otherKick() });
    t.kit ("L/a/Kit.dudukitz", { text ("kit.json", "{}"), otherKick() });
    t.kit ("L/zz.dudukitz", { text ("kit.json", "{}"), kick() });
    t.kit ("L/m.DuduKitZ", { text ("kit.json", "{}"), otherKick() });   // extension in any case
    t.kit ("L/c.zip", { text ("kit.json", "{}"), kick() });              // other extensions are not candidates
    t.put ("L/notes.txt", bytes (3, 10));
    const auto r = locateOriginArchive (refTo (rec), { t.f ("L") });
    CHECK_MSG (r.archive == t.f ("L/zz.dudukitz") && r.moved, show (r));
    CHECK_MSG (r.tried == paths ({ t.f ("L/a/Kit.dudukitz"), t.f ("L/b/Kit.dudukitz"), t.f ("L/m.DuduKitZ"), t.f ("L/zz.dudukitz") }), show (r));
}

TEST (archive_locate, a2_same_name_with_another_extension_is_a_candidate)
{
    Tree t ("a2zip");
    const auto rec = t.f ("gone/Kit.zip");
    t.kit ("L/Kit.zip", { text ("kit.json", "{}"), kick() });
    const auto r = locateOriginArchive (refTo (rec), { t.f ("L") });
    CHECK_MSG (r.archive == t.f ("L/Kit.zip") && r.tried.size() == 1, show (r));
}

TEST (archive_locate, a2_name_case_follows_the_platform)
{
    Tree t ("a2case");
    const auto rec = t.f ("gone/Kit.zip");
    t.kit ("L/KIT.ZIP", { text ("kit.json", "{}"), kick() });
    const auto r = locateOriginArchive (refTo (rec), { t.f ("L") });
    if (File::areFileNamesCaseSensitive())
        checkNotFound (r, "Kit.zip", false);
    else
        CHECK_MSG (r.archive == t.f ("L/KIT.ZIP") && r.moved, show (r));
}

TEST (archive_locate, a2_each_file_examined_once)
{
    Tree t ("a2once");
    const auto rec = t.kit ("lib/Kit.dudukitz", { text ("kit.json", "{}"), otherKick() });   // recorded, inside the search folder
    t.kit ("lib/sub/Other.dudukitz", { text ("kit.json", "{}"), otherKick() });
    // overlapping folders, listed twice: still one examination per file
    const auto r = locateOriginArchive (refTo (rec), { t.f ("lib"), t.f ("lib/sub"), t.f ("lib") });
    CHECK_MSG (r.tried == paths ({ rec, t.f ("lib/sub/Other.dudukitz") }), show (r));
    checkNotFound (r, "Kit.dudukitz", false);
}

TEST (archive_locate, a2_relative_recorded_path_is_never_resolved)
{
    Tree t ("a2rel");
    t.kit ("Kit.dudukitz", { text ("kit.json", "{}"), kick() });          // would match if resolved against the cwd
    t.kit ("lib/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
    SampleRef ref; ref.originArchive = "Kit.dudukitz"; ref.originEntry = kEntry; ref.fileHash = kHash;
    Cwd cwd (t.root);
    const auto r = locateOriginArchive (ref, { t.f ("lib") });
    CHECK_MSG (r.archive == t.f ("lib/Kit.dudukitz") && r.moved && r.tried == paths ({ t.f ("lib/Kit.dudukitz") }), show (r));
    const auto none = locateOriginArchive (ref, {});
    CHECK_MSG (none.tried.isEmpty(), show (none));
    checkNotFound (none, "Kit.dudukitz", false);
    for (auto& p : r.tried) CHECK_MSG (File::isAbsolutePath (p), p);
}

TEST (archive_locate, a2_drive_or_folder_relative_paths_are_never_resolved)
{
    Tree t ("a2winrel");
    t.kit ("Kit.dudukitz", { text ("kit.json", "{}"), kick() });
    Cwd cwd (t.root);
    for (auto p : { "Kit.dudukitz", "./Kit.dudukitz", "\\Kit.dudukitz", "///Kit.dudukitz", "\\\\\\Kit.dudukitz", "C:Kit.dudukitz",
                    "\\\\server", "\\\\\\server\\share\\Kit.dudukitz", "//server//Kit.dudukitz" })
    {
        SampleRef ref; ref.originArchive = p; ref.originEntry = kEntry; ref.fileHash = kHash;
        const auto r = locateOriginArchive (ref, {});
        CHECK_MSG (r.tried.isEmpty() && r.archive == File() && r.problems.size() == 1, String (p) + ": " + show (r));
    }
}

TEST (archive_locate, a2_windows_drive_relative_paths_have_a_decoy_and_are_not_used)
{
   #if JUCE_WINDOWS
    Tree t ("a2windecoy");
    const auto decoy = t.kit ("Kit.dudukitz", { text ("kit.json", "{}"), kick() });   // where a wrong resolution would land
    const String full = decoy.getFullPathName();                                     // X:\...\Kit.dudukitz
    CHECK (full.length() > 3 && full[1] == ':');
    const String driveRelative = full.substring (2);                                 // \...\Kit.dudukitz (cwd on the same drive)
    const String folderRelative = full.substring (0, 2) + "Kit.dudukitz";            // X:Kit.dudukitz (cwd = the fixture folder)
    Cwd cwd (t.root);
    CHECK (File::getCurrentWorkingDirectory() == t.root);
    CHECK (File (t.root.getFullPathName().substring (0, 2) + driveRelative) == decoy);   // a wrong resolution would find the decoy
    for (auto& p : { driveRelative, folderRelative, "/" + driveRelative.substring (1) })
    {
        SampleRef ref; ref.originArchive = p; ref.originEntry = kEntry; ref.fileHash = kHash;
        const auto r = locateOriginArchive (ref, {});
        CHECK_MSG (r.tried.isEmpty() && r.archive == File() && r.problems.size() == 1, p + ": " + show (r));
    }
   #endif
}

// ------------------------------------------------------------------------------------------------ A3 the file hashed is the file validated
TEST (archive_locate, a3_candidate_swapped_during_the_check_is_rejected)
{
    // stage 0: after validation; stage 1: while the hashing handle is open. On Windows that handle shares read access
    // only, so the swap during hashing must fail there (and the original file is then the verified result). The file
    // swapped in has the same bytes, size and timestamps as the original: only its identity (inode/file index, and on
    // POSIX the change time) differs, so a broken identity compare fails this test.
    for (int stage : { 0, 1 })
    {
        Tree t ("a3swap" + String (stage));
        const auto a = t.kit ("lib/a/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
        const auto b = t.kit ("lib/b/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
        const auto spare = t.put ("spare.bin", zip ({ text ("kit.json", "{}"), kick() }));   // same bytes, another file
        const auto original = fileSha256 (a);
        int tries = 0; bool swapped = false;
        archiveLocateStageHookForTests = [&] (const File& f, int s)
        {
            if (s != stage || f != a || tries++ > 0) return;
            CHECK (copyTimes (a, spare));                             // same timestamps (and same size and bytes)
            swapped = spare.moveFileTo (a);                           // the path now names another file (new inode/index)
        };
        const auto r = locateOriginArchive (refTo (t.f ("gone/Kit.dudukitz")), { t.f ("lib") });
        archiveLocateStageHookForTests = nullptr;
        CHECK (tries == 1);
        if (stage == 0) CHECK_MSG (swapped, "the swap after validation did not happen, so this case proves nothing");
       #if JUCE_WINDOWS
        if (stage == 1) CHECK_MSG (! swapped, "the file was replaced while the locator's read-only handle was open");
       #else
        CHECK (swapped);
       #endif
        if (swapped) CHECK_MSG (r.archive == b && r.tried == paths ({ a, b }), String (stage) + " " + show (r));   // detected
        else         CHECK_MSG (r.archive == a && r.tried == paths ({ a }) && fileSha256 (a) == original, String (stage) + " " + show (r));
    }
    {   // swapped after validation and swapped back before the path is checked again: the read itself must be refused
        Tree t ("a3swapback");
        const auto a = t.kit ("lib/a/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
        const auto b = t.kit ("lib/b/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
        const auto parked = t.f ("parked.bin");
        const auto spare = t.put ("spare.bin", zip ({ text ("kit.json", "{}"), kick() }));
        bool swapped = false;
        archiveLocateStageHookForTests = [&] (const File& f, int s)
        {
            if (f != a) return;
            if (s == 0) { CHECK (a.moveFileTo (parked)); CHECK (spare.moveFileTo (a)); swapped = true; }
            if (s == 1 && swapped) { CHECK (parked.moveFileTo (a)); swapped = false; }   // the original file (same inode) is back
        };
        const auto r = locateOriginArchive (refTo (t.f ("gone/Kit.dudukitz")), { t.f ("lib") });
        archiveLocateStageHookForTests = nullptr;
        CHECK_MSG (r.archive == b && r.tried == paths ({ a, b }), show (r));
    }
   #if ! JUCE_WINDOWS
    {   // rewritten in place with the same size and its modification time put back: the change time still differs
        Tree t ("a3ctime");
        const auto a = t.kit ("lib/a/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
        const auto b = t.kit ("lib/b/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
        const auto same = zip ({ text ("kit.json", "[]"), kick() });   // same size, other bytes, still holds the kick
        CHECK ((juce::int64) same.getSize() == a.getSize());
        bool rewritten = false;
        archiveLocateStageHookForTests = [&] (const File& f, int s)
        {
            if (s != 0 || f != a || rewritten) return;
            struct stat st {};
            CHECK (::stat (a.getFullPathName().toRawUTF8(), &st) == 0);
            if (auto* fp = std::fopen (a.getFullPathName().toRawUTF8(), "r+b"))   // same inode
            {
                CHECK (std::fwrite (same.getData(), 1, same.getSize(), fp) == same.getSize());
                std::fclose (fp);
            }
           #if defined (__APPLE__)
            const struct timespec ts[2] = { st.st_atimespec, st.st_mtimespec };
           #else
            const struct timespec ts[2] = { st.st_atim, st.st_mtim };
           #endif
            CHECK (utimensat (AT_FDCWD, a.getFullPathName().toRawUTF8(), ts, 0) == 0);
            rewritten = true;
        };
        const auto r = locateOriginArchive (refTo (t.f ("gone/Kit.dudukitz")), { t.f ("lib") });
        archiveLocateStageHookForTests = nullptr;
        CHECK (rewritten);
        CHECK_MSG (r.archive == b && r.tried == paths ({ a, b }), show (r));
    }
    {   // a FIFO swapped in after validation: the non-blocking open sees it and rejects it, without waiting for a writer.
        // Run on a worker with a 10 s watchdog, so a regression fails the test instead of hanging the suite.
        Tree t ("a3swapfifo");
        const auto a = t.kit ("lib/a/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
        const auto b = t.kit ("lib/b/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
        // the worker owns copies of everything it uses, so it can be detached if it never returns
        archiveLocateStageHookForTests = [a] (const File& f, int s)
        {
            if (s != 0 || f != a) return;
            CHECK (a.deleteFile());
            CHECK (mkfifo (a.getFullPathName().toRawUTF8(), 0600) == 0);
        };
        auto done = std::make_shared<std::promise<ArchiveLocation>>();
        auto result = done->get_future();
        const File gone = t.f ("gone/Kit.dudukitz"), lib = t.f ("lib");
        std::thread worker ([done, gone, lib]
        {
            try { done->set_value (locateOriginArchive (refTo (gone), { lib })); }
            catch (...) { try { done->set_exception (std::current_exception()); } catch (...) {} }
        });
        if (result.wait_for (std::chrono::seconds (10)) != std::future_status::ready)
        {
            // never block here: give a stuck reader a writer, a byte and an end of file, then wait a little more
            const int w = open (a.getFullPathName().toRawUTF8(), O_WRONLY | O_NONBLOCK);
            if (w >= 0) { [[maybe_unused]] const auto n = write (w, "x", 1); close (w); }
            if (result.wait_for (std::chrono::seconds (5)) == std::future_status::ready) worker.join();
            else worker.detach();
            CHECK_MSG (false, "the locator blocked on a FIFO for 10 s");
        }
        else
        {
            worker.join();
            const auto r = result.get();
            CHECK_MSG (r.archive == b && r.tried == paths ({ a, b }), show (r));
        }
        archiveLocateStageHookForTests = nullptr;
    }
    {   // folders whose names are only dots are searched too (std::filesystem enumeration)
        Tree t ("a2dots");
        std::filesystem::create_directories (std::filesystem::path (t.root.getFullPathName().toStdString()) / "lib" / "..." / "x");
        const File renamed (t.root.getFullPathName() + "/lib/.../x/Renamed.dudukitz");
        const auto z = zip ({ text ("kit.json", "{}"), kick() });
        if (auto* fp = std::fopen (renamed.getFullPathName().toRawUTF8(), "wb")) { std::fwrite (z.getData(), 1, z.getSize(), fp); std::fclose (fp); }
        CHECK_MSG (renamed.existsAsFile(), renamed.getFullPathName());
        const auto r = locateOriginArchive (refTo (t.f ("gone/Kit.dudukitz")), { t.f ("lib") });
        CHECK_MSG (r.archive == renamed && r.moved && r.tried == paths ({ renamed }), show (r));
    }
   #endif
    {   // unchanged files pass through both stages
        Tree t ("a3swapnone");
        const auto a = t.kit ("lib/a/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
        int calls = 0;
        archiveLocateStageHookForTests = [&] (const File&, int) { ++calls; };
        const auto r = locateOriginArchive (refTo (t.f ("gone/Kit.dudukitz")), { t.f ("lib") });
        archiveLocateStageHookForTests = nullptr;
        CHECK_MSG (r.archive == a && calls == 2, show (r));
    }
}

TEST (archive_locate, a2_only_regular_files_are_candidates)
{
   #if ! JUCE_WINDOWS
    Tree t ("a2fifo");
    const auto fifo = t.f ("lib/a/Kit.dudukitz");
    fifo.getParentDirectory().createDirectory();
    CHECK (mkfifo (fifo.getFullPathName().toRawUTF8(), 0600) == 0);
    // keep a writer open with some bytes in it, so a locator that wrongly opened the FIFO fails the test instead of hanging
    const int fd = open (fifo.getFullPathName().toRawUTF8(), O_RDWR | O_NONBLOCK);
    CHECK (fd >= 0);
    if (fd >= 0) CHECK (write (fd, "PK\x03\x04 not an archive", 19) == 19);
    const auto real = t.kit ("lib/b/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
    t.f ("lib/c.dudukitz").createDirectory();                      // a folder named like a kit
    const auto r = locateOriginArchive (refTo (t.f ("gone/Kit.dudukitz")), { t.f ("lib") });
    CHECK_MSG (r.archive == real && r.tried == paths ({ real }), show (r));
    // the recorded archive itself is a FIFO: not examined, the search goes on
    const auto r2 = locateOriginArchive (refTo (fifo), { t.f ("lib") });
    CHECK_MSG (r2.archive == real && r2.moved && r2.tried == paths ({ real }), show (r2));
    if (fd >= 0) close (fd);
   #endif
}

TEST (archive_locate, a2_unreadable_folder_is_skipped_and_its_siblings_searched)
{
   #if ! JUCE_WINDOWS
    Tree t ("a2locked");
    const auto hidden = t.kit ("lib/a/inner/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
    const auto b = t.kit ("lib/b/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
    const auto c = t.kit ("lib/c/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
    CHECK (chmod (t.f ("lib/a").getFullPathName().toRawUTF8(), 0) == 0);
    const bool enforced = ! t.f ("lib/a").getChildFile ("inner").isDirectory() || geteuid() != 0;   // root reads anyway
    const auto r = locateOriginArchive (refTo (t.f ("gone/Kit.dudukitz")), { t.f ("lib") });
    const auto lockedRoot = locateOriginArchive (refTo (t.f ("gone/Kit.dudukitz")), { t.f ("lib/a"), t.f ("lib/c") });
    CHECK (chmod (t.f ("lib/a").getFullPathName().toRawUTF8(), 0755) == 0);
    if (enforced)
    {
        CHECK_MSG (r.archive == b && r.tried == paths ({ b }), show (r));                    // lib/a skipped, siblings searched
        CHECK_MSG (lockedRoot.archive == c && lockedRoot.tried == paths ({ c }), show (lockedRoot));
    }
    else
    {
        sdt::log ("archive_locate a2_unreadable_folder: running as root, folder permissions are not enforced");
        CHECK_MSG (r.archive == hidden, show (r));
    }
   #endif
}

TEST (archive_locate, a2_windows_drive_root_search_folder)
{
   #if JUCE_WINDOWS
    // a search folder "Q:" (how juce::File writes a drive root) means the root of that drive, not its current folder
    Tree t ("a2driveroot");
    const auto kit = t.kit ("lib/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
    String letter;
    for (auto c = 'Z'; c >= 'M' && letter.isEmpty(); --c)
        if (! File (String::charToString ((juce::juce_wchar) c) + ":\\").exists()) letter = String::charToString ((juce::juce_wchar) c);
    const String subst = "subst " + letter + ": \"" + t.root.getFullPathName() + "\"";
    if (letter.isEmpty() || std::system (subst.toRawUTF8()) != 0) { sdt::log ("archive_locate a2_windows_drive_root: SKIP (no free drive letter or subst failed)"); return; }
    const File drive (letter + ":");
    CHECK_MSG (drive.getFullPathName() == letter + ":", drive.getFullPathName());
    const auto r = locateOriginArchive (refTo (t.f ("gone/Kit.dudukitz")), { drive });
    std::system (("subst " + letter + ": /D").toRawUTF8());
    const File expected (letter + ":\\lib\\Kit.dudukitz");
    CHECK_MSG (r.archive == expected && r.tried == paths ({ expected }), show (r));
   #endif
}

TEST (archive_locate, a2_missing_search_folder_is_skipped)
{
    Tree t ("a2missing");
    t.kit ("lib/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
    const auto r = locateOriginArchive (refTo (t.f ("gone/Kit.dudukitz")), { t.f ("nope"), t.f ("lib") });
    CHECK_MSG (r.archive == t.f ("lib/Kit.dudukitz") && r.problems.isEmpty(), show (r));
}

// ------------------------------------------------------------------------------------------------ A3 verification
TEST (archive_locate, a3_namesake_with_other_bytes_is_rejected)
{
    Tree t ("a3namesake");
    const auto rec = t.f ("gone/Kit.dudukitz");
    t.kit ("lib/Kit.dudukitz", { text ("kit.json", "{}"), otherKick() });
    const auto r = locateOriginArchive (refTo (rec), { t.f ("lib") });
    CHECK_MSG (r.tried.size() == 1, show (r));
    checkNotFound (r, "Kit.dudukitz", false);
}

TEST (archive_locate, a3_deflated_entry_is_supported)
{
    Tree t ("a3deflate");
    t.kit ("lib/Kit.dudukitz", { text ("kit.json", "{}"), kick (true) });
    const auto r = locateOriginArchive (refTo (t.f ("gone/Kit.dudukitz")), { t.f ("lib") });
    CHECK_MSG (r.archive == t.f ("lib/Kit.dudukitz") && r.moved && r.problems.isEmpty(), show (r));
    // a large deflated entry (several read chunks)
    auto big = sample (kEntry, 5, 300000, true);
    t.kit ("big/Kit.dudukitz", { text ("kit.json", "{}"), big });
    const auto rb = locateOriginArchive (refTo (t.f ("gone/Kit.dudukitz"), kEntry, sha (big.data)), { t.f ("big") });
    CHECK_MSG (rb.archive == t.f ("big/Kit.dudukitz"), show (rb));
}

TEST (archive_locate, a3_crc_must_match)
{
    for (bool deflate : { false, true })
    {
        Tree t (deflate ? "a3crcd" : "a3crcs");
        auto e = kick (deflate); e.crcXor = 1;
        t.kit ("lib/Kit.dudukitz", { text ("kit.json", "{}"), e });
        checkNotFound (locateOriginArchive (refTo (t.f ("gone/Kit.dudukitz")), { t.f ("lib") }), "Kit.dudukitz", false);
    }
}

TEST (archive_locate, a3_exact_length_is_required)
{
    // deflated: declared one byte longer or shorter than the content; truncated compressed body; overlong after a matching prefix
    for (int c = 0; c < 4; ++c)
    {
        Tree t ("a3len" + String (c));
        auto e = kick (true);
        if (c == 0) e.sizeAdd = 1;
        if (c == 1) e.sizeAdd = -1;
        if (c == 2) e.truncate = 50;
        if (c == 3) { e.data.append ("x", 1); e.sizeAdd = -1; e.crcOfDeclared = true; }   // CRC and SHA-256 match the declared
                                                                                       // 3000-byte prefix, the entry yields 3001
        t.kit ("lib/Kit.dudukitz", { text ("kit.json", "{}"), e });
        const auto r = locateOriginArchive (refTo (t.f ("gone/Kit.dudukitz")), { t.f ("lib") });
        CHECK_MSG (r.tried.size() == 1, String (c) + " " + show (r));
        checkNotFound (r, "Kit.dudukitz", false);
    }
}

TEST (archive_locate, a3_hash_compared_in_any_case)
{
    Tree t ("a3hash");
    const auto rec = t.kit ("old/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
    const auto r = locateOriginArchive (refTo (rec, kEntry, kHash.toUpperCase()), {});
    CHECK_MSG (r.archive == rec && ! r.moved, show (r));
    const auto wrong = locateOriginArchive (refTo (rec, kEntry, sha (bytes (2, 3000))), {});
    checkNotFound (wrong, "Kit.dudukitz", false);
}

TEST (archive_locate, a3_entry_name_must_match_exactly)
{
    Tree t ("a3name");
    const auto rec = t.kit ("old/Kit.dudukitz", { text ("kit.json", "{}"), sample ("samples/Kick.wav", 1, 3000) });
    checkNotFound (locateOriginArchive (refTo (rec), {}), "Kit.dudukitz", false);
    const auto ok = locateOriginArchive (refTo (rec, "samples/Kick.wav"), {});
    CHECK_MSG (ok.archive == rec, show (ok));
}

TEST (archive_locate, a3_invalid_archive_is_rejected_even_with_the_right_bytes)
{
    Tree t ("a3invalid");
    // no kit.json: validateMonolith rejects it, although the entry itself is intact
    const auto rec = t.kit ("old/Kit.dudukitz", { kick() });
    checkNotFound (locateOriginArchive (refTo (rec), {}), "Kit.dudukitz", false);
}

TEST (archive_locate, a3_supplied_limits_govern_validation)
{
    Tree t ("a3limits");
    const auto rec = t.kit ("old/Kit.dudukitz", { text ("kit.json", "{}"), kick(), sample ("samples/snare.wav", 3, 100) });
    ArchiveSearchOptions o; o.limits.maxEntries = 2;
    checkNotFound (locateOriginArchive (refTo (rec), {}, o), "Kit.dudukitz", false);
    o.limits.maxEntries = 3;
    CHECK (locateOriginArchive (refTo (rec), {}, o).archive == rec);
    o = {}; o.limits.maxEntryBytes = 2999;
    checkNotFound (locateOriginArchive (refTo (rec), {}, o), "Kit.dudukitz", false);
}

// ------------------------------------------------------------------------------------------------ A4 result
TEST (archive_locate, a4_first_accepted_wins_and_nothing_after_it_is_examined)
{
    Tree t ("a4");
    const auto rec = t.f ("gone/Kit.dudukitz");
    t.kit ("lib/a/Kit.dudukitz", { text ("kit.json", "{}"), otherKick() });
    t.kit ("lib/b/Kit.dudukitz", { text ("kit.json", "{}"), kick (true) });
    t.kit ("lib/c/Kit.dudukitz", { text ("kit.json", "{}"), kick() });
    t.kit ("lib/d.dudukitz", { text ("kit.json", "{}"), kick() });
    const auto r = locateOriginArchive (refTo (rec), { t.f ("lib") });
    CHECK_MSG (r.archive == t.f ("lib/b/Kit.dudukitz") && r.moved && r.problems.isEmpty(), show (r));
    CHECK_MSG (r.tried == paths ({ t.f ("lib/a/Kit.dudukitz"), t.f ("lib/b/Kit.dudukitz") }), show (r));
}

TEST (archive_locate, a4_end_to_end_with_a_real_portable_kit)
{
    Tree t ("a4e2e");
    const auto wav = sdt::writeWav ("al_e2e_kick.wav", { sdt::noiseBurst (12000, 11, 0.5f, 1.0) }, 48000, 24);
    Kit k = Kit::makeDefault(); k.name = "Moved";
    { Layer l; l.sample.absPath = wav.getFullPathName(); l.sample.fileHash = fileSha256 (wav); k.pads[0].layers = { l }; }
    const auto archive = t.f ("Kits/Moved.dudukitz");
    archive.getParentDirectory().createDirectory();
    String e;
    CHECK_MSG (writeMonolith (k, archive, e), e);
    Kit opened; LoadReport lr;
    CHECK_MSG (openMonolith (archive, t.f ("cache"), opened, lr), lr.fatal);
    const SampleRef ref = opened.pads[0].layers.empty() ? SampleRef() : opened.pads[0].layers[0].sample;
    CHECK_MSG (ref.originArchive.isNotEmpty() && ref.originEntry.isNotEmpty() && ref.fileHash.isNotEmpty(), ref.originEntry);
    // the user moves and renames the kit
    const auto moved = t.f ("Elsewhere/old kits/Moved (copy).dudukitz");
    moved.getParentDirectory().createDirectory();
    CHECK (archive.moveFileTo (moved));
    const auto r = locateOriginArchive (ref, { t.f ("Elsewhere") });
    CHECK_MSG (r.archive == moved && r.moved && r.problems.isEmpty() && r.tried == paths ({ moved }), show (r));
}

// ------------------------------------------------------------------------------------------------ A5 not found
TEST (archive_locate, a5_one_line_naming_the_archive)
{
    Tree t ("a5");
    const auto r = locateOriginArchive (refTo (t.f ("gone/Drums_v2.dudukitz")), { t.f ("lib") });
    CHECK (r.tried.isEmpty());
    checkNotFound (r, "Drums_v2.dudukitz", false);
}

TEST (archive_locate, a5_limit_named_only_when_the_cap_left_a_candidate)
{
    Tree t ("a5cap");
    const auto rec = t.f ("gone/Kit.dudukitz");
    for (int i = 0; i < 3; ++i) t.kit ("lib/k" + String (i) + ".dudukitz", { text ("kit.json", "{}"), otherKick() });
    for (int cap : { -5, 0, 1, 2, 3, 4 })
    {
        ArchiveSearchOptions o; o.maxCandidates = cap;
        const auto r = locateOriginArchive (refTo (rec), { t.f ("lib") }, o);
        const int examined = std::min (3, std::max (0, cap));
        CHECK_MSG (r.tried.size() == examined, String (cap) + " " + show (r));
        checkNotFound (r, "Kit.dudukitz", examined < 3);
    }
    // the recorded archive is not counted against the cap
    const auto recHere = t.kit ("old/Kit.dudukitz", { text ("kit.json", "{}"), otherKick() });
    ArchiveSearchOptions o; o.maxCandidates = 3;
    const auto r = locateOriginArchive (refTo (recHere), { t.f ("lib") }, o);
    CHECK_MSG (r.tried.size() == 4, show (r));
    checkNotFound (r, "Kit.dudukitz", false);
    // a match beyond the cap is not reached
    t.kit ("lib/z.dudukitz", { text ("kit.json", "{}"), kick() });
    o.maxCandidates = 3;
    checkNotFound (locateOriginArchive (refTo (rec), { t.f ("lib") }, o), "Kit.dudukitz", true);
    o.maxCandidates = 4;
    CHECK (locateOriginArchive (refTo (rec), { t.f ("lib") }, o).archive == t.f ("lib/z.dudukitz"));
}

TEST (archive_locate, a5_line_breaks_in_the_name_are_rendered)
{
   #if ! JUCE_WINDOWS
    Tree t ("a5lf");
    SampleRef ref; ref.originArchive = t.root.getFullPathName() + "/gone/Bad\nName\r.dudukitz"; ref.originEntry = kEntry; ref.fileHash = kHash;
    const auto r = locateOriginArchive (ref, { t.f ("lib") });
    checkNotFound (r, "Bad\\nName\\r.dudukitz", false);
   #endif
    SampleRef noName; noName.originArchive = "/"; noName.originEntry = kEntry; noName.fileHash = kHash;
    const auto r2 = locateOriginArchive (noName, {});
    CHECK_MSG (r2.archive == File() && r2.problems.size() == 1 && ! r2.problems[0].containsAnyOf ("\r\n"), show (r2));
}

// ------------------------------------------------------------------------------------------------ A6 read only
TEST (archive_locate, a6_nothing_is_written)
{
    Tree t ("a6");
    const auto rec = t.f ("gone/Kit.dudukitz");
    t.kit ("lib/a/Kit.dudukitz", { text ("kit.json", "{}"), otherKick() });
    t.kit ("lib/b/Renamed.dudukitz", { text ("kit.json", "{}"), kick (true) });
    t.put ("lib/junk.dudukitz", bytes (4, 500));
    const auto before = snapshot (t.root);
    const auto r = locateOriginArchive (refTo (rec), { t.f ("lib") });
    CHECK_MSG (r.archive == t.f ("lib/b/Renamed.dudukitz"), show (r));
    CHECK_MSG (snapshot (t.root) == before, "the search changed the tree");
    const auto miss = locateOriginArchive (refTo (rec, "samples/none.wav"), { t.f ("lib") });
    CHECK (miss.archive == File());
    CHECK_MSG (snapshot (t.root) == before, "the search changed the tree");
}

// ------------------------------------------------------------------------------------------------ A7 scale
TEST (archive_locate, a7_sixty_four_archives_under_three_seconds)
{
    Tree t ("a7");
    const auto rec = t.f ("gone/Kit.dudukitz");
    StringArray want;
    for (int i = 0; i < 64; ++i)
    {
        std::vector<Ent> es { text ("kit.json", "{}") };
        for (int j = 0; j < 20; ++j)
            es.push_back (sample ("samples/s" + String (j).paddedLeft ('0', 2) + ".wav", j == 0 ? (i == 63 ? 1 : 1000 + i) : 100 * i + j, 65536));
        want.add (t.kit ("lib/s" + String (i).paddedLeft ('0', 2) + "/Kit.dudukitz", es).getFullPathName());
    }
    const auto hash = sha (bytes (1, 65536));
    snapshot (t.root);   // warm the cache like the observer's protocol
    std::vector<double> secs;
    for (int call = 0; call < 3; ++call)
    {
        const auto t0 = std::chrono::steady_clock::now();
        const auto r = locateOriginArchive (refTo (rec, "samples/s00.wav", hash), { t.f ("lib") });
        secs.push_back (std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
        CHECK_MSG (r.archive == File (want[63]) && r.moved && r.problems.isEmpty() && r.tried == want, show (r));
    }
    std::sort (secs.begin(), secs.end());
    sdt::note ("archive_locate_a7_median_s", secs[1]);
    // the bound is asserted only on an acceptance runner (OBS_RUNNER observer-linux or genesis-verify-windows) in an
    // optimised build (NDEBUG; the core CMake file may change only in its source lists, so no Release-only marker)
    const auto* runner = std::getenv ("OBS_RUNNER");
   #if defined (NDEBUG)
    const bool timed = runner != nullptr && (String (runner) == "observer-linux" || String (runner) == "genesis-verify-windows");
   #else
    const bool timed = false;
   #endif
    if (timed) CHECK_MSG (secs[1] < 3.0, String (secs[1]));
    else sdt::log ("archive_locate a7 median " + String (secs[1], 3) + " s (not asserted: needs an optimised build with OBS_RUNNER observer-linux or genesis-verify-windows)");
}
