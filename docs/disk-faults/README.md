# Disk-full fault injection (C1)

Disk-full protection is Sampler Dudu's data-loss guard: a failed save must never replace a good file with a truncated
one. Until v0.2.4 it was tested only on Linux/macOS, through `RLIMIT_FSIZE`, and six tests were compiled out on Windows.
C1 adds a portable write-failure injection point – the **test fault gate** – that every core file write goes through,
so those tests now run on Windows, Linux and macOS.

## The gate

`core/include/sd/TestFaults.h`, implemented in `core/src/TestFaults.cpp`:

```cpp
namespace sd::testfaults {
    // Present only when SD_TEST_FAULTS is defined (test builds). Thread-safe.
    void failWritesAfter (juce::int64 bytes);   // from now on, file writes succeed until `bytes` bytes in total
                                                // have been written by core, then every further write fails
                                                // (the partial write of the crossing call keeps only the allowed bytes)
    void clear();                               // no limit (the default)
    juce::int64 bytesWritten();                 // bytes written by core since the last failWritesAfter/clear
}
```

- **Test builds only.** `SD_TEST_FAULTS=1` is defined for the `sd_tests` target only (`CMakeLists.txt`). `sd_core` is
  an INTERFACE library, so the gate is compiled into the test runner and nowhere else. Without the define the header
  declares nothing and `TestFaults.cpp` is an empty translation unit: the plugin (and the host-test and screenshot
  tools) contain no gate code, symbols or strings.
- **How writes reach it.** Core writes files only through `sd::CoreFileOutputStream` (`core/include/sd/Kit.h`). In
  production builds that name is an alias of `juce::FileOutputStream` – the same type, no extra code. In test builds
  it is a `juce::FileOutputStream` whose `write` / `writeRepeatedByte` first ask the gate how many bytes may be written.
  A refused write behaves like a full disk: only the allowed bytes reach the file, the call returns `false`, and
  `getStatus()` reports a failure.
- **What is counted.** Every byte core writes to a file, including rewrites of bytes already written (a ZIP local
  header patched with its CRC, the final WAV header). Reads, renames and deletes are not writes.
- **Global.** The limit applies to all threads. Tests run one at a time, so one limit at a time is enough.

## How to use it

```cpp
#include "TestUtil.h"   // sdt::DiskFullAfter: RAII, lifts the limit again even if a CHECK fails

{
    sdt::DiskFullAfter full (64 * 1024);          // the disk is "full" after 64 KB
    ok = saveKitFile (kit, file, error);
}                                                  // limit lifted
CHECK (! ok && file.loadFileAsString() == before);
```

To find the failure points of an operation, run it once without a limit and read the counter:

```cpp
sd::testfaults::clear();
op();
const auto total = sd::testfaults::bytesWritten();   // then fail at 0, total / 2 and total - 1
```

The counter also proves that something wrote nothing: `v023.reopening_the_same_archive_extracts_nothing` checks that
reopening an archive whose cache folder verifies writes zero bytes.

## Writers covered

| Writer | What goes through the gate | Built on it |
|---|---|---|
| `writeTextFileVerified` | the temporary file; the `.bak` copy (via `copyFileVerified`) | kit save (`saveKitFile`), presets, preset index, cache marker |
| `copyFileVerified` | the copy itself (core now copies through a stream; it used `File::copyFileTo`) | `.bak`, `.corrupt` copy of a damaged index |
| `copyFileVerifiedNoReplace` | the copy itself | rolling backups, collect |
| `writeMonolith` | every byte of the `.dudukitz`, including the patched local headers | portable kit save |
| `openMonolith` / `restoreFromArchive` | every extracted sample, and the `complete` marker | opening a portable kit, restoring a missing sample |
| `renderPadToNewFile` | the WAV data and both header writes (the final one is now checked too) | render pad to file |

`tests/test_disk_faults.cpp` (`disk_faults` suite) drives each writer with a failure at the first byte, in the middle and
one byte before the end, and checks that the previous file is byte-identical (or that there is no file, if there was
none), that an error is returned, and that no partial file is left under the final name. For extraction the "end" is
the end of the sample data; a failure in the final `complete` marker is checked separately (reported, the extracted
files are complete, the folder is never trusted without its marker). Mutants M45–M52 in `tools/mutants.json` (filter
`disk_faults`) remove one protection each and are all killed by the suite.

The six formerly POSIX-only tests now use the gate and run everywhere, with their original ids and assertions:
`v021.disk_full_during_a_kit_save_never_replaces_the_kit_with_a_truncated_file`,
`v021api.collect_reports_a_failed_save_and_leaves_the_existing_kit_alone`,
`v021api.render_on_a_full_disk_publishes_nothing`, `v022.v021_07_failed_rolling_backup_keeps_the_good_backups`,
`v022.v021_07_damaged_index_is_never_lost`, and `v023.reopening_the_same_archive_extracts_nothing` (which now proves
"nothing extracted" with the byte counter instead of the cache folder's modification time).

## What stays POSIX-only, and why

The original versions are kept as additional tests, compiled on Linux/macOS only (`#if ! JUCE_WINDOWS`):

- `..._rlimit` (five tests): the same scenarios with a real operating-system limit (`RLIMIT_FSIZE`). They check what the
  gate cannot: that the OS's own failure (`EFBIG`, with `SIGXFSZ` ignored) is detected by the writers. Windows has no
  per-process file-size limit, so they cannot run there.
- `v023.reopening_the_same_archive_extracts_nothing_mtime`: the original folder-time check. A folder's modification
  time is not updated the same way on every file system (and cannot be set on every OS), so it is not portable.

## Production behaviour

Unchanged in every successful case: the same bytes are written in the same order to the same temporary files and
renamed the same way. Two differences are visible only when a write fails or on Windows:

- `renderPadToNewFile` now also checks the stream after the WAV writer's final header write (before, a failure of that
  last write could go unreported). Found by `disk_faults.render_to_a_new_file` at "one byte before the end".
- `copyFileVerified*` copies through a stream instead of `File::copyFileTo`. On Windows `copyFileTo` is `CopyFile`, which
  also carried over the source's timestamps and attributes; the copy now gets its own (as on Linux and macOS). The bytes,
  and their verification (size + SHA-256), are unchanged. Backups are ordered by name, never by time.
