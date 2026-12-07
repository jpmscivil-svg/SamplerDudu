# Monolith cache cleanup (C3, register #17)

Portable kits (`.dudukitz`) are extracted into the monolith cache, `<user data>/Monolith cache/`. Automatic eviction has
been off since v0.2.2 (GPT-V021-03), so the cache only grows. `sd::cleanMonolithCache` is the owner-run cleanup: it
removes old cache folders and nothing else. Every sample it removes is extracted again on demand from the archive it came
from (provenance, `restoreArchiveEntries`), so no user data is lost. Nothing calls it automatically; a later order adds
the button.

## What it removes
Only **direct child folders** of the cache root whose name is exactly one of (lower-case hex):

| Name | What it is |
|---|---|
| `<32 hex>` | a complete extraction (has a `complete` marker) |
| `<32 hex>.part-<12 hex>` | a private extraction folder left by an interrupted open |
| `<32 hex>.old-<12 hex>` | a folder moved aside when a damaged extraction was replaced |
| `<32 hex>-partial-<12 hex>` | an incomplete side folder (v0.2.3) |

and only when it is **old enough**: last use `<= now - minAge` (default 24 hours). Last use = the time of the folder's
`complete` marker (touched on every use); without a marker, the newest file directly inside; for an empty folder, its own
time.

## What it never removes or touches
- Anything that is not such a folder: files, other names, upper-case hex, folders nested deeper, the cache root itself.
- A folder listed in `options.keep` (e.g. the kit open right now).
- A cache-named **symbolic link or junction** (any reparse point): never removed, never entered; reported in `problems`.
- Anything a link or junction inside a cache folder points to: only the link entry itself is removed with the folder.
  Nothing outside the cache root is removed, changed or counted.
- If the cache root does not exist (or is not a folder) the result is an empty report and nothing is created.
- If the cache root itself is a link or junction, nothing is removed and one line is reported in `problems`.

## Budget
- `maxBytes = -1` (default): every old enough cache folder is removed.
- `maxBytes >= 0`: first every old enough `.part-` / `.old-` / `-partial-` leftover is removed, then old enough complete
  folders, least recently used first (ties: name), until all remaining cache folders together are within `maxBytes`.
  If the budget cannot be met (young or kept folders), they stay and that is not a problem.
- Bytes = the regular files inside a folder, recursively, never through links.

## Safety
- The `complete` marker is removed first. If the marker itself cannot be removed, the folder is left untouched; if
  another file cannot be removed (on Windows, a file held open), the folder is left without its marker, so it is never
  trusted again and is simply extracted again when needed. Both are reported in `problems`, and such a folder is not in
  `removedNames`.
- Just before a folder is removed its last use is read again; a folder used since the scan (another instance opened the
  kit) is kept and reported.
- `dryRun = true` changes nothing on disk and reports what a real run would do when nothing fails.
- The only clock is `options.now`. The cleanup writes nothing except removals and does not change `openMonolith` or
  `pruneMonolithCache`.

## Calling it
```cpp
#include "sd/Presets.h"

sd::CacheCleanupOptions o;                 // now = current time, minAge = 24 h, no budget, no dry run
o.keep = { currentKitCacheFolder };        // folders in use (openMonolith's cacheDir output)
o.maxBytes = (juce::int64) 2 << 30;        // optional: keep the cache within 2 GB
o.dryRun = true;                           // optional: preview only

const auto r = sd::cleanMonolithCache (userDataDir().getChildFile ("Monolith cache"), o);
// r.removed / r.bytesRemoved, r.kept / r.bytesKept, r.removedNames (in removal order), r.problems (one line each)
```

Tests: `sd_tests --filter cache_cleanup` (tests/test_cache_cleanup.cpp, one or more per rule S1-S12); mutants M53-M66 in
`tools/mutants.json`.

## Keep set (C3b)
`sd::collectCacheReferences` works out which cache folders must stay: the folders still referenced by loaded kits,
kit files and saved plugin states. Its result goes straight into `CacheCleanupOptions::keep`. It is pure and read-only:
nothing is created, written, moved, extracted or deleted, and nothing calls it automatically.

```cpp
sd::CacheReferenceSources src;
src.openKits = { currentKit };                  // kits loaded right now
src.kitFiles = { kitFileA, kitFileB };          // kit documents, read with loadKitFile
src.stateJson = { innerKitJsonFromSavedState }; // inner kit JSON (decodeState / pad presets / archives: convert first)

const auto cache = userDataDir().getChildFile ("Monolith cache");
const auto refs = sd::collectCacheReferences (cache, src);
if (! refs.problems.isEmpty())
{
    // a kit file or state could not be read ("<identifier>: <reason>", one line each): its references are unknown,
    // so do not clean now – show the problems and let the owner fix or remove those sources first
    return;
}
sd::CacheCleanupOptions o;
o.keep = refs.keep;                             // every referenced folder survives the cleanup
const auto r = sd::cleanMonolithCache (cache, o);
```

What counts as a reference (rules K1-K6 of the C3b spec):
- Every layer of every pad counts: used, unused and empty pads, every layer mode, and all three sources. A kit file or
  state that loads with recoverable errors still contributes every layer the loader kept.
- A layer's absolute path (`juce::File::isAbsolutePath`) is a candidate. For kit files only, the relative path is also
  a candidate, resolved against the kit file's folder (as the sample resolver does).
- A candidate references the cache folder it lies in: the **direct child** of the cache root on its path. The
  comparison is lexical and uses juce::File semantics: `.` and `..` are collapsed, and names are case-insensitive on
  Windows. Links and junctions are never resolved, so a path through a link that points into the cache does not count,
  and a link inside the cache counts by its own name. The cache root itself, anything outside it and relative paths
  reference nothing. A file directly in the cache root names itself, which is harmless because cleanup only removes
  cache-named folders.
- Existence does not matter: a referenced folder is kept even if it is missing, and an unreferenced one is never added.
- `keep` holds each folder once, as the lexical direct child of the cache root (its path plus the name; a name such
  as `~root` is never expanded to a home folder), in juce::File order.
- On Windows a layer's absolute path with exactly one leading separator (`\x` or `/x`, no drive) is read on the cache
  root's drive or share, never the process working drive. This applies to absolute paths only: a relative path keeps the
  resolver's construction against the kit file's folder, so it takes the kit file's drive.

Problems never stop the collection and are never thrown. A kit file is unusable when `loadKitFile` fails (missing,
unreadable, not a kit); a state when `kitFromJson` reports `ok == false`. Each gives exactly one single-line entry:
`<full path>: <reason>` for a kit file, `state <i>: <reason>` (zero-based) for a state. In the path, `%`, carriage return,
line feed and a colon followed by a space are written `%25`, `%0D`, `%0A` and `%3A ` so every entry is one line and the
path can be recovered. A kit file given more than once is read once and reported once. Recoverable load errors are not
reported.

Tests: `sd_tests --filter cache_refs` (tests/test_cache_refs.cpp, one or more per rule K1-K8, including a 200 kit file
x 50 layer timing check); mutants M68-M87 in `tools/mutants.json`.
