# Finding a moved or renamed portable kit (C6, register #18)

`sd::locateOriginArchive` (core/include/sd/Presets.h) finds the portable kit (`.dudukitz`) a sample came from when the
kit is no longer where it was saved. It is core only: nothing in the plugin calls it yet. Wiring it into the restore
path is a later order.

## Why
A sample extracted from a portable kit remembers the archive (`SampleRef::originArchive`, an absolute path) and the
entry inside it (`originEntry`). When the cached copy is gone, the plugin extracts the entry again from that archive.
If the user moved or renamed the archive, the sample used to be reported missing.

Searching by name alone is dangerous: another kit with the same file name, or the same sample name inside it, would
play the wrong audio without anyone noticing. Other samplers and editors have this problem (Ableton asks the user when
there are several candidates; Pro Tools' automatic mode and Premiere users report wrong relinks on similar names). So
every candidate here is checked against the sample's recorded SHA-256 (`SampleRef::fileHash`), which `writeMonolith`
records for every sample it packs.

## What it does
```cpp
sd::ArchiveSearchOptions options;          // maxCandidates = 64, limits = MonolithLimits()
auto where = sd::locateOriginArchive (ref, { userFolder1, userFolder2 }, options);
if (where.archive != juce::File())  { /* where.moved: found somewhere else - tell the user */ }
else                                { /* where.problems[0]: one line saying why */ }
```

1. **Needs all three fields.** If the archive path, the entry name or the file hash is empty, nothing is searched and
   one problem is returned. Without a hash there is no safe way to tell the right kit from a namesake.
2. **Order of candidates.**
   1. the recorded archive itself, if the recorded path is absolute and is a regular file (a relative path is never
      resolved, not against the working directory either). Absolute means `/...` on Linux and macOS; on Windows only
      a drive path `X:\...` or `X:/...`, or a network path `\\server\share\...` with a server and a share name.
      On Windows `\Kit.dudukitz`, `C:Kit.dudukitz` and `///Kit.dudukitz` are relative to a drive or folder and are not used;
   2. in each search folder, in the order given: every file at any depth with the same file name as the recorded
      archive (exact case on Linux; any case on Windows and macOS), in `juce::File` order;
   3. then, in each search folder in order: every other `.dudukitz` file (extension in any case), in `juce::File` order.
      This is how a renamed kit is found: by its content, not its name.

   Only regular files are candidates: a pipe (FIFO), device or folder with a fitting name is never opened (its type
   is checked first, without opening it). A file is examined at most once, even if search folders overlap. A search
   folder that does not exist (or cannot be listed) is skipped. The folders are walked with `std::filesystem`, one
   folder at a time: every folder name is entered, also names made only of dots; a folder that cannot be opened or
   read is skipped and the walk goes on with its siblings. Links to folders are not followed (no link cycles). On
   Windows a search folder given as a drive root (`D:`, which is how `juce::File` writes `D:\`) means the root of
   that drive, and a network share root (`\\server\share`) is listed directly.
3. **Verification.** A candidate is accepted only if `validateMonolith` accepts it with the given `MonolithLimits`, it
   holds a file entry named exactly `originEntry`, and that entry yields exactly its declared size, its recorded
   CRC-32 and the SHA-256 `fileHash` (compared in any case). Stored and deflated entries both work. The bytes are hashed
   as they stream and then discarded; output past the declared size is a rejection. The deflate end marker is not
   required: exact length, CRC-32 and SHA-256 already fix every byte.
4. **Result.** The first accepted candidate is returned and nothing after it is opened. `tried` lists every examined
   candidate (absolute paths, in order) up to and including the found one. `moved` is true when the found archive is
   not the recorded one. `problems` is empty on success.
5. **Not found.** One single-line problem that names the recorded archive's file name (line breaks in it are written
   as `\r` and `\n`). At most `maxCandidates` search-folder candidates are examined (a negative value counts as 0;
   the recorded archive is not counted). If the cap left a candidate unexamined, the line says the search stopped at
   the candidate **limit**.
6. **Read only.** Archives are opened for reading only. Nothing is extracted, cached, created, renamed or deleted.
7. **Speed.** 64 candidate kits of 20 x 64 KB samples, the last one matching, take well under the 3 s bound
   (about 0.03 s on a Linux runner). What is read from each examined candidate: `validateMonolith` reads the
   archive's final up to 65,557 bytes (the end record plus the largest possible comment), the whole central directory
   and every entry's local header. In a small kit that tail can include other entries' data, which is read but not
   used. Only the wanted entry is decompressed and hashed. The unit test asserts the bound only on an acceptance
   runner (`OBS_RUNNER` = `observer-linux` or `genesis-verify-windows`) in an optimised build, and otherwise prints
   the time; the observer's driver applies the exact A7 conditions.
8. **The file hashed is the file validated.** Before validation the candidate's identity is recorded: on Linux and
   macOS its device, inode, size, modification time and change time (seconds and nanoseconds compared as they are;
   the change time cannot be set back by a user); on Windows its volume, file index, size and last-write time. The
   locator then reads the entry through its own handle. On Linux and macOS that handle is opened without blocking
   and checked with `fstat`, and the path is checked again after hashing. On Windows it is opened with read sharing
   only, so nobody can write, replace or delete the file while it is open, and the identity is checked on that handle
   before and after hashing. Any change rejects the candidate, so a file swapped for another file or a pipe during
   the check is never accepted and never stalls the search. On Windows a candidate that another program holds open
   for writing cannot be opened this way and is rejected.

## Limits
- A sample imported from an older manifest may have no hash: it is never searched for (rule 1).
- Only the recorded entry name is looked for. A kit that was repacked with the sample under another name is not found.
- The search walks every file under the search folders. Very large folders make it slower, though only candidates
  whose name or extension fits are opened, and at most `maxCandidates` of them.
- Known limits accepted by the review:
  - `validateMonolith` opens the candidate by its path (shared code); a hostile swap timed inside that open is not
    covered by the identity check above. The later extraction validates the archive again.
  - A deflate stream that is damaged after the declared number of bytes looks the same as its end to JUCE's decoder.
    Every caller reads exactly the declared size through the same decoder, so the bytes it gets are the verified ones
    (exact length, CRC-32 and SHA-256).
  - The whole candidate list of every search folder is gathered before the first candidate is checked; very slow
    search roots make the search slower even when an early candidate matches.
  - The read-only test compares the fixture tree (membership, contents, modification times); that no temporary or
    extracted file is made anywhere else is checked by code review (there are no write, temporary-file or extraction
    calls).
- The caller decides what to do with a moved kit. The later plugin wiring should tell the user when a kit was found
  somewhere else and must not rewrite the saved path silently.

Tests: `sd_tests --filter archive_locate` (tests/test_archive_locate.cpp). Mutants `M-C6-*` in tools/mutants.json.
