// Decoding, DUDU-PCM-2 golden vectors (Python reference tools/dudu_fp2_ref.py), malformed/truncated audio (GPT-M0-07/10),
// asset resolution and the shared sample store.
#include "TestUtil.h"

using namespace sd;

static juce::File fpDir() { return juce::File (SD_TEST_DATA).getChildFile ("fp"); }

TEST (audio, fingerprint_golden_vectors_match_python_reference)
{
    juce::var man; CHECK (juce::JSON::parse (fpDir().getChildFile ("manifest.json").loadFileAsString(), man).wasOk());
    int matched = 0, rejected = 0;
    for (auto& p : man.getDynamicObject()->getProperties())
    {
        const auto name = p.name.toString();
        const auto f = fpDir().getChildFile (name);
        const auto r = fingerprintFile (f);
        const auto expDigest = p.value.getProperty ("digest", "").toString();
        if (name == "f64.wav")
        {   // documented v0.1.0 limitation: 64-bit float files are not loadable (Python keeps an F64 identity)
            CHECK_MSG (r.status == SampleStatus::Unsupported || r.status == SampleStatus::Unreadable, statusText (r.status));
            continue;
        }
        if (expDigest.isNotEmpty())
        {
            CHECK_MSG (r.status == SampleStatus::Ok || r.status == SampleStatus::NonFinite, name + ": " + statusText (r.status) + " " + r.message);
            CHECK_MSG (juce::String (r.fp.digest) == expDigest, name + " C++ " + juce::String (r.fp.digest) + " vs Python " + expDigest);
            CHECK_MSG (juce::String (r.fp.domain) == p.value.getProperty ("domain", "").toString(), name + " domain " + juce::String (r.fp.domain));
            CHECK_MSG ((int) r.fp.layout == (int) p.value.getProperty ("layout", -1), name + " layout");
            CHECK_MSG ((int) r.fp.nonFinite == (int) p.value.getProperty ("nonfinite", -1), name + " nonfinite");
            ++matched;
        }
        else
        {
            CHECK_MSG (r.status != SampleStatus::Ok && r.status != SampleStatus::NonFinite, name + " should be rejected, got " + statusText (r.status));
            sdt::log (name + " -> " + statusText (r.status) + " (" + r.message + ")");
            ++rejected;
        }
    }
    sdt::note ("matched", matched); sdt::note ("rejected", rejected);
    CHECK (matched == 12 && rejected == 6);
}

TEST (audio, truncation_and_malformed_files_are_rejected_explicitly)
{
    auto st = [] (const char* n) { return decodeSample (fpDir().getChildFile (n)).status; };
    CHECK (st ("trunc.wav") == SampleStatus::Truncated);
    CHECK (st ("trunc.aiff") == SampleStatus::Truncated);
    CHECK (st ("trunc.flac") == SampleStatus::Damaged);
    CHECK (st ("empty.wav") == SampleStatus::Empty);
    CHECK (st ("garbage.wav") == SampleStatus::Unreadable);
    CHECK (st ("hdronly.wav") == SampleStatus::Unreadable || st ("hdronly.wav") == SampleStatus::Truncated || st ("hdronly.wav") == SampleStatus::Empty);
    CHECK (st ("nan1.wav") == SampleStatus::NonFinite);
    CHECK (decodeSample (sdt::tempDir().getChildFile ("nope.wav")).status == SampleStatus::Missing);
    // every truncation length of a 24-bit WAV is either rejected or (only when the cut falls after the data) identical
    const auto good = decodeSample (fpDir().getChildFile ("a24.wav"));
    CHECK (good.status == SampleStatus::Ok && good.data != nullptr);
    juce::MemoryBlock all; fpDir().getChildFile ("a24.wav").loadFileAsData (all);
    int rejectedCuts = 0, cuts = 0;
    for (size_t cut = 8; cut < all.getSize(); cut += 997)
    {
        auto f = sdt::tempDir().getChildFile ("cut.wav");
        f.replaceWithData (all.getData(), cut);
        const auto r = decodeSample (f);
        ++cuts;
        if (r.status != SampleStatus::Ok) ++rejectedCuts;
        else CHECK_MSG (r.fp.digest == good.fp.digest, "cut at " + juce::String ((int) cut) + " accepted with different audio");
    }
    sdt::note ("wavCuts", cuts); sdt::note ("wavCutsRejected", rejectedCuts);
    CHECK (rejectedCuts == cuts);
    // FLAC: every cut must be rejected (MD5) – never silently zero-filled
    juce::MemoryBlock fl; fpDir().getChildFile ("a16.flac").loadFileAsData (fl);
    int flacCuts = 0, flacRejected = 0;
    for (size_t cut = 50; cut < fl.getSize() - 1; cut += 1499)
    {
        auto f = sdt::tempDir().getChildFile ("cut.flac");
        f.replaceWithData (fl.getData(), cut);
        ++flacCuts; flacRejected += decodeSample (f).status != SampleStatus::Ok ? 1 : 0;
    }
    sdt::note ("flacCuts", flacCuts); sdt::note ("flacCutsRejected", flacRejected);
    CHECK (flacRejected == flacCuts);
}

TEST (audio, decoded_playback_copy_matches_file)
{
    auto x = sdt::sine (1000, 440, 48000, 0.7f);
    auto f = sdt::writeWav ("s24.wav", { x, x }, 48000, 24);
    const auto r = decodeSample (f);
    CHECK (r.status == SampleStatus::Ok && r.data->channels == 2 && r.data->frames == 1000);
    double maxErr = 0; for (int i = 0; i < 1000; ++i) maxErr = std::max (maxErr, (double) std::abs (r.data->data (0)[i] - x[(size_t) i]));
    CHECK (maxErr < 2.0 / 8388608.0);
    CHECK (r.data->data (0)[-1] == 0.0f && r.data->data (0)[1000 + 100] == 0.0f);   // padding
}

TEST (audio, changed_audio_with_same_size_and_mtime_is_not_substituted)
{
    auto a = sdt::sine (4800, 220, 48000, 0.5f), b = sdt::sine (4800, 330, 48000, 0.5f);
    auto f = sdt::writeWav ("kick.wav", { a }, 48000, 24);
    const auto orig = decodeSample (f);
    SampleRef ref; ref.absPath = f.getFullPathName(); ref.pcmDigest = orig.fp.digest; ref.fileHash = orig.fileHash;
    const auto mtime = f.getLastModificationTime();
    const auto size = f.getSize();
    // overwrite with different audio of exactly the same size and restore the modification time
    auto tmp = sdt::writeWav ("kick_b.wav", { b }, 48000, 24);
    CHECK (tmp.getSize() == size);
    tmp.copyFileTo (f); f.setLastModificationTime (mtime);
    CHECK (f.getSize() == size && f.getLastModificationTime() == mtime);
    const auto rr = resolveSample (ref, {}, {});
    CHECK_MSG (rr.status == SampleStatus::Changed, statusText (rr.status));
    CHECK (rr.decoded.data == nullptr);   // never handed to the engine
    // restoring the original audio makes it resolve again
    sdt::writeWav ("kick.wav", { a }, 48000, 24);
    CHECK (resolveSample (ref, {}, {}).status == SampleStatus::Ok);
}

TEST (audio, resolution_order_and_search_folders)
{
    auto x = sdt::noiseBurst (2000, 7);
    auto kitDir = sdt::tempDir().getChildFile ("resolve/kit"); kitDir.createDirectory();
    auto lib = sdt::tempDir().getChildFile ("resolve/library/sub"); lib.createDirectory();
    auto inKit = sdt::writeWav ("snare.wav", { x }, 48000, 16);
    kitDir.getChildFile ("samples").createDirectory();
    inKit.copyFileTo (kitDir.getChildFile ("samples/snare.wav"));
    inKit.copyFileTo (lib.getChildFile ("snare.wav"));
    const auto digest = decodeSample (inKit).fp.digest;
    SampleRef ref; ref.absPath = "/moved/away/snare.wav"; ref.relPath = "samples/snare.wav"; ref.pcmDigest = digest;
    auto r1 = resolveSample (ref, kitDir, {});
    CHECK (r1.status == SampleStatus::Ok && r1.file == kitDir.getChildFile ("samples/snare.wav"));
    ref.relPath = {};
    auto r2 = resolveSample (ref, kitDir, { sdt::tempDir().getChildFile ("resolve/library") });
    CHECK (r2.status == SampleStatus::Ok && r2.file == lib.getChildFile ("snare.wav"));
    auto r3 = resolveSample (ref, kitDir, {});
    CHECK (r3.status == SampleStatus::Missing && r3.tried.size() >= 1);
}

TEST (audio, sample_store_shares_identical_audio)
{
    auto x = sdt::noiseBurst (3000, 11);
    auto f1 = sdt::writeWav ("same1.wav", { x }, 48000, 24);
    auto f2 = sdt::writeWav ("same2.flac.wav", { x }, 48000, 16);   // different container bits, same 16-bit values? no: 24 vs 16
    juce::ignoreUnused (f2);
    auto f3 = sdt::tempDir().getChildFile ("same3.wav"); f1.copyFileTo (f3);
    auto a = decodeSample (f1), b = decodeSample (f3);
    CHECK (a.data != nullptr && a.data.get() == b.data.get());
    const auto live = SampleStore::get().liveCount();
    a = {}; b = {};
    CHECK (SampleStore::get().liveCount() <= live);
}

TEST (audio, metadata_only_change_keeps_identity)   // T-S05
{
    auto f = sdt::writeWav ("tagged.wav", { sdt::noiseBurst (4800, 21) }, 48000, 24);
    const auto before = decodeSample (f);
    // append a LIST/INFO chunk (as a tagging tool would) and fix the RIFF size
    juce::MemoryBlock mb; f.loadFileAsData (mb);
    const char info[] = "LIST\x12\0\0\0INFOINAM\x06\0\0\0Snare\0";
    mb.append (info, sizeof (info) - 1);
    const auto riff = (juce::uint32) (mb.getSize() - 8);
    std::memcpy ((char*) mb.getData() + 4, &riff, 4);
    f.replaceWithData (mb.getData(), mb.getSize());
    const auto after = decodeSample (f);
    CHECK (after.status == SampleStatus::Ok);
    CHECK (after.fp.digest == before.fp.digest && after.fileHash != before.fileHash);
}
