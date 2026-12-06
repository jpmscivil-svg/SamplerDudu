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
