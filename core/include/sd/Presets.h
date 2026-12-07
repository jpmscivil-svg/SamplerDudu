#pragma once
#include <map>
// WS-B presets (13 §5.2, §5.4, §5.6). Everything here runs on the UI or loader thread, never on the audio thread.
// All formats reuse the kit serialiser (kitToVar / kitFromVar) so migrations, validation and unknown-field
// preservation are the same for every preset type.
#include "Kit.h"
#include <functional>

namespace sd
{
juce::String fileSha256 (const juce::File& f);   // container bytes, same as SampleRef::fileHash ("" if unreadable)

// ------------------------------------------------------------------------------------------------ pad presets
// .dudupad = a reusable instrument: layers + samples + processing + selection modes; routing (output, bus, choke group)
// only when saved with it. The target pad always keeps its note map, mute and solo.
struct PadPreset
{
    Pad pad;
    bool hasRouting = false;
};
juce::String padPresetToJson (const Pad& pad, const juce::File& presetDir, bool includeRouting);
bool padPresetFromJson (const juce::String& json, const juce::File& presetDir, PadPreset& out, LoadReport& report);
bool savePadPreset (const Pad& pad, const juce::File& file, bool includeRouting, juce::String& error);
bool loadPadPreset (const juce::File& file, PadPreset& out, LoadReport& report);
void applyPadPreset (Kit& kit, int padIndex, const PadPreset& preset, bool applyRouting);

// Copy/paste between instances: the same pad JSON (absolute paths, routing included) through the OS clipboard text.
juce::String padToClipboardText (const Pad& pad);
bool padFromClipboardText (const juce::String& text, PadPreset& out, LoadReport& report);   // false: not Sampler Dudu pad JSON

// ------------------------------------------------------------------------------------------------ processing presets
// .dudufx = processing only: the chain and the voice filter. Never touches samples, notes or routing.
struct FxPreset
{
    std::vector<Slot> fx;
    bool hasFilter = false;
    VoiceFilter filter;
};
FxPreset fxPresetFromPad (const Pad& pad);
juce::String fxPresetToJson (const FxPreset& p);
bool fxPresetFromJson (const juce::String& json, FxPreset& out, LoadReport& report);
void applyFxPreset (Pad& pad, const FxPreset& p);                 // chain + filter (if the preset has one)
void applyFxPresetToChain (std::vector<Slot>& chain, const FxPreset& p);   // a bus or the master: chain only

// ------------------------------------------------------------------------------------------------ MIDI maps
// .dudumap = which notes trigger which pads. Never touches sounds.
struct MidiMap
{
    juce::String name;
    std::array<bool, kMaxPads> has {};                 // pads the map defines; others are left alone
    std::array<std::vector<NoteMap>, kMaxPads> notes;
};
MidiMap midiMapFromKit (const Kit& kit, const juce::String& name);
void applyMidiMap (Kit& kit, const MidiMap& map);
juce::String midiMapToJson (const MidiMap& m);
bool midiMapFromJson (const juce::String& json, MidiMap& out, LoadReport& report);

// Built-in maps (GM, Superior Drummer 3, GetGood …) are defined per kit-piece role, generated from Midi Mapper Dudu's
// verified library tables (tools/gen_midimaps.py). Assignment: ByPadOrder = pad i plays role i (the default kit layout);
// ByPadName = a pad whose name names a role (e.g. "Snare", "Floor Tom 1") gets that role's note.
enum class MapAssign { ByPadOrder, ByPadName };
juce::StringArray builtinMidiMapIds();
juce::String builtinMidiMapName (const juce::String& id);
juce::StringArray midiMapRoles();
// unassigned: roles/pads that got no note (library has no such piece, or no pad matched) – reported, never guessed
bool builtinMidiMap (const juce::String& id, const Kit& kit, MapAssign assign, MidiMap& out, juce::StringArray& unassigned);

// ------------------------------------------------------------------------------------------------ collected folder
struct CollectReport
{
    int copied = 0, shared = 0;          // files copied; references that shared an already-copied file
    juce::StringArray missing, changed, errors, unverified;
    juce::File kitFile;
    bool saved = false;                  // v0.2.1 (GPT-BETA-07): the kit file was written by THIS operation
    bool complete() const { return saved && missing.isEmpty() && changed.isEmpty() && errors.isEmpty(); }
};
// Writes <folder>/<kit name>.dudukit + <folder>/Samples/… (copies, verified by SHA-256; originals untouched). A sample
// that is missing or whose bytes no longer match its stored file hash is NOT copied and keeps its original reference.
bool collectKit (const Kit& kit, const juce::File& folder, CollectReport& report, Kit* collectedKit = nullptr);

// ------------------------------------------------------------------------------------------------ monolith (.dudukitz)
#define SD_PRESETS_V021 1   // v0.2.1 API (tests compiled against the beta candidate check for it)
struct MonolithLimits
{
    int maxEntries = 4096;
    juce::int64 maxEntryBytes = (juce::int64) 1 << 30;   // 1 GB
    juce::int64 maxTotalBytes = (juce::int64) 4 << 30;   // 4 GB
    double maxRatio = 200.0;
    juce::int64 maxCentralDirBytes = (juce::int64) 8 << 20;   // v0.2.1 (GPT-BETA-09): metadata bounded before allocation
    juce::int64 maxKitJsonBytes = (juce::int64) 16 << 20;
};
struct MonolithEntry
{
    juce::String name;
    juce::uint64 localOffset = 0, compressedSize = 0, size = 0;
    juce::uint32 crc = 0;
    int method = 0;
    bool directory = false;
};
// Stored (uncompressed) ZIP: kit.json + samples/…; written atomically.
bool writeMonolith (const Kit& kit, const juce::File& file, juce::String& error, CollectReport* report = nullptr, const MonolithLimits& lim = {});
// Validation per 13 §5.6 (X-06). Every rule violation is listed; any violation rejects the whole archive.
bool validateMonolith (const juce::File& file, std::vector<MonolithEntry>& entries, juce::StringArray& problems, const MonolithLimits& lim = {});
// Validates, extracts (streamed, byte-capped, CRC-checked) to cacheRoot/<generated>/<n>.<ext> and returns the kit with
// its layers pointing at the extracted files. Nothing is ever written to a path taken from the archive.
// v0.2.1 (GPT-BETA-08): a cache folder is reused only if every extracted file still has the size and CRC the archive
// declares; extraction goes to a private folder that is published with a no-replace rename, so several instances can
// open the same archive at the same time.
bool openMonolith (const juce::File& file, const juce::File& cacheRoot, Kit& kit, LoadReport& report, const MonolithLimits& lim = {}, juce::File* cacheDir = nullptr);
// Keeps the monolith cache under `maxBytes`: removes whole cache folders, least recently used first, never `keep`, and
// any leftover private/old folders older than an hour. Returns the number of folders removed.
int pruneMonolithCache (const juce::File& cacheRoot, juce::int64 maxBytes, const juce::File& keep);   // v0.2.2: NOT called
                                       // automatically any more (GPT-V021-03) – kept for an explicit, owner-run cleanup
// C3 (register #17): owner-run, reference-safe cleanup of the monolith cache (docs/cache-cleanup/README.md). Removes only
// direct child folders of `cacheRoot` named <32 hex>, <32 hex>.part-<12 hex>, <32 hex>.old-<12 hex> or
// <32 hex>-partial-<12 hex>; never follows or removes through links/junctions, never touches anything outside
// `cacheRoot`. Removed samples are re-extracted on demand from their archive (restoreArchiveEntries). Not called
// automatically.
struct CacheCleanupOptions
{
    juce::Time now = juce::Time::getCurrentTime();                   // the only clock the cleanup uses
    juce::RelativeTime minAge = juce::RelativeTime::hours (24);    // a folder is eligible if lastUse <= now - minAge
    juce::int64 maxBytes = -1;                                      // -1 = no budget (remove every eligible folder)
    std::vector<juce::File> keep;                                   // folders never removed (File::operator==)
    bool dryRun = false;                                            // report only, change nothing on disk
};
struct CacheCleanupReport
{
    int removed = 0;                      // folders removed (or, with dryRun, that would be removed)
    juce::int64 bytesRemoved = 0;         // their bytes
    int kept = 0;                         // cache-named folders left in place
    juce::int64 bytesKept = 0;
    juce::StringArray removedNames;       // folder names (not paths) of `removed`, in removal order
    juce::StringArray problems;           // one line per thing that could not be done or was skipped for safety
};
CacheCleanupReport cleanMonolithCache (const juce::File& cacheRoot, const CacheCleanupOptions& options);
// tests: entries for which this returns true cannot be removed (like a file held open without delete sharing on Windows)
extern std::function<bool (const juce::File&)> cacheCleanupRemoveFailsForTests;
// C3b (register #17, part 2): the keep set for cleanMonolithCache – the cache folders still referenced by loaded kits,
// kit files and saved plugin states (docs/cache-cleanup/README.md, "Keep set"). Pure and read-only: nothing is created,
// written, moved, extracted or deleted, links are never resolved, and an unusable source is reported, never thrown.
// Pad presets, portable archives and host-state envelopes are converted to kits or inner kit JSON by the caller first.
struct CacheReferenceSources
{
    std::vector<Kit> openKits;            // kits currently loaded (caller supplies)
    juce::Array<juce::File> kitFiles;     // kit JSON documents, read with loadKitFile
    juce::StringArray stateJson;          // inner kit JSON taken by the caller from saved state, parsed with kitFromJson
};
struct CacheReferences
{
    std::vector<juce::File> keep;         // each referenced folder once, in File order, as the lexical direct child of
                                          // cacheRoot (its full path + separator + <name>; no "~" expansion, E1)
    juce::StringArray problems;           // one line per unusable source: "<identifier>: <reason>"
};
CacheReferences collectCacheReferences (const juce::File& cacheRoot, const CacheReferenceSources& sources);
// GPT-V021-03: re-extract a portable kit into the cache and return entry name -> extracted file (error: why some or all
// could not be restored). Used when a sample that came from a .dudukitz is missing (e.g. the cache was cleared).
std::map<juce::String, juce::File> restoreArchiveEntries (const juce::String& archive, const juce::File& cacheRoot, juce::String& error,
                                                       juce::StringArray* damagedEntries = nullptr);   // entries damaged inside the archive
// v0.2.2 (GPT-V021-03): a sample whose cached copy is gone is extracted again from the archive it came from (opens and
// verifies the archive into the cache). Returns the extracted file, or {} with `error` (archive missing, entry damaged…).
juce::File restoreFromArchive (const juce::String& archive, const juce::String& entry, const juce::File& cacheRoot, juce::String& error);
// Moves `from` to `to` only if `to` does not exist – atomically (no window in which an existing file is replaced).
bool moveFileNoReplace (const juce::File& from, const juce::File& to);

// C6 (register #18): find a portable kit that was moved or renamed (docs/archive-relocation.md). Looks for the archive a
// sample came from: first the recorded `originArchive`, then, in each search folder in order, files with the same name
// at any depth, then any other .dudukitz file. A candidate is accepted only if it validates and its `originEntry` has
// exactly the declared size, the recorded CRC-32 and the SHA-256 `fileHash`; the first accepted one is returned. Read
// only: nothing is extracted, cached or written. Not wired into the plugin (a later order).
struct ArchiveSearchOptions
{
    int maxCandidates = 64;          // candidates examined in the search folders (the recorded path is not counted)
    MonolithLimits limits;           // passed to validateMonolith
};
struct ArchiveLocation
{
    juce::File archive;              // the verified archive, or juce::File() if none was found
    bool moved = false;              // true when `archive` is not the recorded originArchive (juce::File equality)
    juce::StringArray tried;         // full paths of the candidates examined, in the order examined
    juce::StringArray problems;      // one line when nothing was found (names the archive; says "limit" if the cap stopped it)
};
ArchiveLocation locateOriginArchive (const SampleRef& ref, const juce::Array<juce::File>& searchFolders,
                                     const ArchiveSearchOptions& options = {});
// tests: called for each candidate after validation (stage 0) and after hashing (stage 1), to swap the file mid-check
extern std::function<void (const juce::File&, int)> archiveLocateStageHookForTests;

// ------------------------------------------------------------------------------------------------ backups and recovery
// Atomic save + .bak (saveKitFile) + rolling `keep` versions in <dir>/.dudu-backups/<stem>/. Also removes orphaned
// temporary files left next to the kit by an interrupted save (older than 10 minutes, our naming pattern only).
// v0.2.2 (GPT-V021-07): a rolling backup that cannot be written is reported in `warnings` (existing backups are never
// damaged); the save itself still needs a verified ".bak" of the previous version.
bool saveKitWithBackups (const Kit& kit, const juce::File& file, juce::String& error, int keep = 10, juce::StringArray* warnings = nullptr);
extern std::function<juce::Time()> backupClockForTests;   // tests: fixed clock (several saves in one millisecond)
juce::Array<juce::File> listBackups (const juce::File& kitFile);   // newest first (.bak excluded)
int removeOrphanTempFiles (const juce::File& kitFile, juce::RelativeTime minAge = juce::RelativeTime::minutes (10));
// Loads the kit; if the file itself is unusable (not JSON, not a kit), tries .bak and then the backups, newest first.
// Never silent: `recoveredFrom` names the file used and the report says why.
bool loadKitWithRecovery (const juce::File& file, Kit& kit, LoadReport& report, juce::File& recoveredFrom);

// ------------------------------------------------------------------------------------------------ preset index
// Small local index in the user folder (favourites, recent, tags). Not a library database: search scans only the preset
// folders it is given, by file name and tags.
class PresetIndex
{
public:
    explicit PresetIndex (juce::File indexFile) : file (std::move (indexFile)) {}
    bool load();                       // false if the file was unreadable/corrupt (kept as .corrupt, index starts empty)
    bool save() const;                 // atomic; false (and lastError) if it cannot be written – or if a damaged index
                                       // could not be preserved as .corrupt (then it is never overwritten: GPT-V021-07)
    juce::String lastError() const { return error; }
    void setFavourite (const juce::File& preset, bool on);
    bool isFavourite (const juce::File& preset) const;
    void noteUsed (const juce::File& preset);              // most recent first, at most kMaxRecent
    juce::Array<juce::File> recent() const;
    void setTags (const juce::File& preset, const juce::StringArray& tags);
    juce::StringArray tags (const juce::File& preset) const;
    int forgetMissing();               // drops entries whose file no longer exists

    struct Hit { juce::File file; juce::String kind; bool favourite = false; juce::StringArray tags; };
    // words must all match (file name or tags, case-insensitive); "#tag" must be a tag; "fav:" = favourites only
    std::vector<Hit> search (const juce::Array<juce::File>& roots, const juce::String& query, int maxResults = 500) const;

    static constexpr int kMaxRecent = 30;
    static juce::StringArray presetExtensions();   // .dudukit .dudukitz .dudupad .dudufx .dudumap

private:
    struct Item { bool fav = false; juce::StringArray tags; juce::int64 usedMs = 0; };
    juce::File file;
    std::map<juce::String, Item> items;   // key: full path
    bool saveBlocked = false; mutable juce::String error;
};
} // namespace sd
