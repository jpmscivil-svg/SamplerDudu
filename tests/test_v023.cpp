// v0.2.3-beta (GPT v0.2.2 review): core regressions. Only API present in the v0.2.2 candidate is used, so the same
// file runs against both (docs/results/v023/*_on_v022_baseline.txt).
#include "TestUtil.h"
#include "sd/Presets.h"

using namespace sd;

namespace
{
juce::File dir23 (const juce::String& n) { auto d = sdt::tempDir().getChildFile (n); d.deleteRecursively(); d.createDirectory(); return d; }
juce::File wav23 (const juce::File& dir, const juce::String& name, unsigned seed)
{
    auto f = sdt::writeWav (name + juce::String ((int) seed) + "_v023.wav", { sdt::noiseBurst (24000, seed, 0.5f, 1.0) }, 48000, 24);
    auto dst = dir.getChildFile (name); dst.deleteFile(); f.copyFileTo (dst); return dst;
}
juce::File monolith23 (const juce::File& dir, std::initializer_list<juce::File> samples, const juce::String& name)
{
    Kit k = Kit::makeDefault(); k.name = name; int p = 0;
    for (auto& s : samples) { Layer l; l.sample.absPath = s.getFullPathName(); l.sample.fileHash = fileSha256 (s); k.pads[(size_t) p++].layers = { l }; }
    auto f = dir.getChildFile (name + ".dudukitz"); f.deleteFile();
    juce::String err; CollectReport rep; writeMonolith (k, f, err, &rep);
    return f;
}
// flip bytes of the stored sample inside an archive (found by its content), size kept
bool damageStoredSample (const juce::File& archive, const juce::File& sample)
{
    juce::MemoryBlock a, s; archive.loadFileAsData (a); sample.loadFileAsData (s);
    const auto* A = (const char*) a.getData(); const auto* S = (const char*) s.getData();
    for (size_t i = 0; i + 64 < a.getSize(); ++i)
        if (std::memcmp (A + i, S + 20000, 64) == 0) { for (int k = 0; k < 32; ++k) ((char*) a.getData())[i + 16 + (size_t) k] ^= 0x5a; return archive.replaceWithData (a.getData(), a.getSize()); }
    return false;
}
bool folderVerifies (const juce::File& d, const std::vector<juce::String>& expectedHashes)
{
    if (! d.getChildFile ("complete").existsAsFile()) return false;
    juce::StringArray have;
    for (auto& f : d.findChildFiles (juce::File::findFiles, false)) if (f.getFileName() != "complete") have.add (fileSha256 (f));
    for (auto& h : expectedHashes) if (! have.contains (h)) return false;
    return true;
}
}

// GPT-V022-03: a damaged copy of the same archive at another path must never replace the healthy shared cache with an
// incomplete extraction (the cache folder is keyed by the archive's directory records, identical for both copies)
TEST (v023, v022_03_damaged_copy_never_replaces_the_healthy_shared_cache)
{
    const auto src = dir23 ("v023_cache_src"), cache = dir23 ("v023_cache");
    auto kick = wav23 (src, "kick.wav", 301), snare = wav23 (src, "snare.wav", 302);
    const auto a = monolith23 (src, { kick, snare }, "Healthy");
    Kit ka; LoadReport ra; juce::File dirA;
    CHECK (openMonolith (a, cache, ka, ra, {}, &dirA) && ra.padErrors.isEmpty());
    const std::vector<juce::String> want { fileSha256 (kick), fileSha256 (snare) };
    CHECK (folderVerifies (dirA, want));
    const juce::File kickCached (ka.pads[0].layers[0].sample.absPath);
    // the same archive copied elsewhere, then damaged there (directory records - and so the cache key - unchanged)
    const auto otherDir = dir23 ("v023_cache_other");
    const auto b = otherDir.getChildFile ("Healthy.dudukitz"); a.copyFileTo (b);
    CHECK (damageStoredSample (b, snare));
    Kit kb; LoadReport rb; juce::File dirB;
    const bool okB = openMonolith (b, cache, kb, rb, {}, &dirB);
    sdt::note ("same_cache_folder", dirA == dirB);
    sdt::note ("damaged_copy_report", rb.padErrors.joinIntoString (" | "));
    sdt::note ("healthy_cache_still_complete", folderVerifies (dirA, want));
    sdt::note ("kick_cached_file_still_there", kickCached.existsAsFile());
    CHECK (folderVerifies (dirA, want));                                         // the last verified copy survives
    CHECK (rb.padErrors.joinIntoString (" ").contains ("CRC"));                 // the damage is still reported
    CHECK (! okB || kb.pads[1].layers[0].sample.absPath.isEmpty() || fileSha256 (juce::File (kb.pads[1].layers[0].sample.absPath)) == fileSha256 (snare));
    // the healthy archive still opens cleanly from its cache
    Kit ka2; LoadReport ra2; CHECK (openMonolith (a, cache, ka2, ra2) && ra2.padErrors.isEmpty());
    CHECK (fileSha256 (juce::File (ka2.pads[1].layers[0].sample.absPath)) == fileSha256 (snare));
}

// GPT-V022-03 (second shape): the shared folder has one damaged file (so it no longer verifies) and the archive now
// opened is damaged in ANOTHER entry: its incomplete extraction must not replace the folder, or the folder's last intact
// copy of that other entry is destroyed
TEST (v023, v022_03_incomplete_extraction_never_replaces_an_existing_folder)
{
    const auto src = dir23 ("v023_cache2_src"), cache = dir23 ("v023_cache2");
    auto kick = wav23 (src, "kick.wav", 311), snare = wav23 (src, "snare.wav", 312);
    const auto a = monolith23 (src, { kick, snare }, "Pair");
    Kit ka; LoadReport ra; CHECK (openMonolith (a, cache, ka, ra));
    const juce::File kickCached (ka.pads[0].layers[0].sample.absPath), snareCached (ka.pads[1].layers[0].sample.absPath);
    { juce::MemoryBlock m; kickCached.loadFileAsData (m); ((char*) m.getData())[5000] ^= 0x33; kickCached.replaceWithData (m.getData(), m.getSize()); }
    const auto b = dir23 ("v023_cache2_other").getChildFile ("Pair.dudukitz"); a.copyFileTo (b);
    CHECK (damageStoredSample (b, snare));
    Kit kb; LoadReport rb; openMonolith (b, cache, kb, rb);
    const bool snareKept = snareCached.existsAsFile() && fileSha256 (snareCached) == fileSha256 (snare);
    sdt::note ("report", rb.padErrors.joinIntoString (" | "));
    sdt::note ("intact_snare_copy_still_there", snareKept);
    CHECK (snareKept);
    // the healthy archive repairs the folder
    Kit ka2; LoadReport ra2; CHECK (openMonolith (a, cache, ka2, ra2));
    CHECK (fileSha256 (juce::File (ka2.pads[0].layers[0].sample.absPath)) == fileSha256 (kick));
    CHECK (fileSha256 (juce::File (ka2.pads[1].layers[0].sample.absPath)) == fileSha256 (snare));
}

// run 4 asset check (skipped unless SD_RUN4_KITZ names a file): the portable kit made by make_assets_run4.py opens
// cleanly with every layer extracted
TEST (v023, run4_asset_portable_kit_opens)
{
    const auto path = juce::SystemStats::getEnvironmentVariable ("SD_RUN4_KITZ", {});
    if (path.isEmpty()) { sdt::note ("skipped", "SD_RUN4_KITZ not set"); return; }
    Kit k; LoadReport r;
    CHECK (openMonolith (juce::File (path), dir23 ("v023_run4_cache"), k, r));
    int layers = 0, ok = 0;
    for (auto& p : k.pads) for (auto& l : p.layers) { ++layers; ok += juce::File (l.sample.absPath).existsAsFile() ? 1 : 0; }
    sdt::note ("layers", layers); sdt::note ("extracted", ok); sdt::note ("notes", r.padErrors.joinIntoString (" | "));
    CHECK (layers == 8 && ok == 8 && r.padErrors.isEmpty());
}

// CLAUDE-V021-01 kept honest after GPT-V022-03: reopening the same archive reuses its verified folder WITHOUT extracting
// anything. C1: proven directly on every platform – the test fault gate counts every byte core writes to a file, and a
// reopen writes none (the folder-time version below is POSIX only: a folder's modification time is not portable).
TEST (v023, reopening_the_same_archive_extracts_nothing)
{
    const auto src = dir23 ("v023_reuse_src"), cache = dir23 ("v023_reuse_cache");
    auto kick = wav23 (src, "kick.wav", 321);
    const auto a = monolith23 (src, { kick }, "Reuse");
    sd::testfaults::clear();
    { Kit k; LoadReport r; CHECK (openMonolith (a, cache, k, r) && r.padErrors.isEmpty()); }
    const auto firstOpen = sd::testfaults::bytesWritten();
    sd::testfaults::clear();
    { Kit k; LoadReport r; CHECK (openMonolith (a, cache, k, r) && r.padErrors.isEmpty()); }
    const auto reopen = sd::testfaults::bytesWritten();
    sdt::note ("bytes_written_first_open", firstOpen); sdt::note ("bytes_written_reopen", reopen);
    CHECK (firstOpen > 0);       // the counter sees the extraction
    CHECK (reopen == 0);         // nothing extracted, nothing written
}

#if ! JUCE_WINDOWS
// CLAUDE-V021-01 kept honest after GPT-V022-03: reopening the same archive reuses its verified folder WITHOUT extracting
// anything (a folder that verifies is now also kept when the stamp differs, so the cache-file time alone no longer shows
// whether an extraction happened: the cache root's own time does - any temporary folder changes it)
TEST (v023, reopening_the_same_archive_extracts_nothing_mtime)   // original version (cache folder time)
{
    const auto src = dir23 ("v023_reuse_src_mt"), cache = dir23 ("v023_reuse_cache_mt");
    auto kick = wav23 (src, "kick.wav", 321);
    const auto a = monolith23 (src, { kick }, "Reuse");
    { Kit k; LoadReport r; CHECK (openMonolith (a, cache, k, r) && r.padErrors.isEmpty()); }
    const juce::Time old (2001, 0, 1, 0, 0);
    CHECK (cache.setLastModificationTime (old));
    { Kit k; LoadReport r; CHECK (openMonolith (a, cache, k, r) && r.padErrors.isEmpty()); }
    sdt::note ("cache_root_untouched", cache.getLastModificationTime() == old);
    CHECK (cache.getLastModificationTime() == old);
}
#endif
