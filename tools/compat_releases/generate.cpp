// C2 fixture generator. Compiled by regenerate.sh against the core of ONE released version (CR_LEVEL, CR_RELEASE)
// and run once: writes that release's fixtures with that release's own public API.
//
//   compat_generate <out_dir>
//
// Every file is written by the release's code: saveKitFile, encodeState and, from v0.2.0, savePadPreset,
// fxPresetToJson, midiMapToJson and writeMonolith. The only bytes this program writes itself are the synthetic WAV
// samples (they are inputs, not release output) and expect.json (values the tests need that are not in the kit).
#include "sd/Kit.h"
#include "sd/Audio.h"
#if CR_LEVEL >= 2
 #include "sd/Presets.h"
#endif
#include "../../tests/compat_releases/CompatFixture.h"
#include <cstdio>
#include <map>

#ifndef CR_RELEASE
 #error "define CR_RELEASE"
#endif

namespace
{
int fail (const juce::String& what) { std::fprintf (stderr, "compat_generate: %s\n", what.toRawUTF8()); return 1; }

bool writeBytes (const juce::File& f, const void* data, size_t n)
{
    f.deleteFile();
    juce::FileOutputStream os (f);
    if (! os.openedOk()) return false;
    os.write (data, n); os.flush();
    return os.getStatus().wasOk();
}
} // namespace

int main (int argc, char** argv)
{
    if (argc != 2) return fail ("usage: compat_generate <out_dir>");
    const int level = CR_LEVEL;
    if (juce::String (crfix::kReleases[level].name) != CR_RELEASE) return fail ("release table mismatch");
    const juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[1])));
    if (! out.isDirectory()) return fail ("output directory does not exist: " + out.getFullPathName());
    if (out.getNumberOfChildFiles (juce::File::findFilesAndDirectories | juce::File::ignoreHiddenFiles) != 0
        || out.getNumberOfChildFiles (juce::File::findFilesAndDirectories) != 0) return fail ("output directory is not empty");

    // 1. synthetic samples (inputs), identity computed by THIS release's decoder
    const auto samplesDir = out.getChildFile ("samples");
    if (! samplesDir.createDirectory()) return fail ("cannot create samples/");
    std::map<juce::String, crfix::SampleInfo> infos;
    for (auto& s : crfix::kSamples)
    {
        const auto mb = crfix::makeWav (s);
        const auto f = samplesDir.getChildFile (s.file);
        if (! writeBytes (f, mb.getData(), mb.getSize())) return fail ("cannot write " + f.getFullPathName());
        const auto d = sd::decodeSample (f, false);
        if (d.status != sd::SampleStatus::Ok) return fail (juce::String ("release decoder rejected ") + s.file + ": " + d.message);
        crfix::SampleInfo si;
        si.fileHash = d.fileHash; si.pcm = d.fp.digest; si.frames = d.frames; si.rate = d.rate; si.channels = d.fileChannels;
        if (si.frames != s.frames || si.rate != s.rate || si.channels != s.channels) return fail (juce::String ("unexpected decode of ") + s.file);
        infos[s.file] = si;
    }
    const crfix::SampleInfoFn info = [&] (const juce::String& n) { return infos.at (n); };
    const sd::Kit kit = crfix::buildKit (level, info);

    // 2. kit file
    juce::String err;
    if (! sd::saveKitFile (kit, out.getChildFile ("kit.dudukit"), err)) return fail ("saveKitFile: " + err);

    // 3. host state
    {
        const auto st = sd::encodeState (kit, crfix::instanceId (level), crfix::extraState (level));
        if (! writeBytes (out.getChildFile ("state.bin"), st.getData(), st.getSize())) return fail ("cannot write state.bin");
    }

#if CR_LEVEL >= 2
    // 4. presets and the portable kit
    {
        const auto& pad = crfix::presetPad (kit);
        if (! sd::savePadPreset (pad, out.getChildFile ("pad.dudupad"), true, err)) return fail ("savePadPreset: " + err);
        const auto fx = sd::fxPresetToJson (sd::fxPresetFromPad (pad));
        if (! out.getChildFile ("chain.dudufx").replaceWithText (fx, false, false, "\n")) return fail ("cannot write chain.dudufx");
        const auto map = sd::midiMapToJson (sd::midiMapFromKit (kit, crfix::mapName (level)));
        if (! out.getChildFile ("map.dudumap").replaceWithText (map, false, false, "\n")) return fail ("cannot write map.dudumap");

        // the monolith packs the real sample files: point the layers at them (names inside the archive come from the
        // file names, so they match the kit's relative paths); provenance is a property of a loaded copy, not of an export
        sd::Kit mk = kit;
        for (auto& p : mk.pads)
            for (auto& l : p.layers)
            {
                l.sample.absPath = out.getChildFile (l.sample.relPath).getFullPathName();
               #if CR_LEVEL >= 4
                l.sample.originArchive = {}; l.sample.originEntry = {};
               #endif
            }
        sd::CollectReport rep;
        if (! sd::writeMonolith (mk, out.getChildFile ("kit.dudukitz"), err, &rep)) return fail ("writeMonolith: " + err);
        if (! rep.missing.isEmpty() || ! rep.changed.isEmpty() || ! rep.errors.isEmpty()) return fail ("writeMonolith reported problems");
    }
#endif

    // 5. expectations that are not inside the kit
    {
        auto* e = new juce::DynamicObject();
        e->setProperty ("format", "dudu.compat-releases.expect");
        e->setProperty ("release", crfix::kReleases[level].name);
        e->setProperty ("commit", crfix::kReleases[level].commit);
        e->setProperty ("instanceId", crfix::instanceId (level));
        e->setProperty ("extraState", crfix::extraState (level));
        juce::Array<juce::var> samples;
        for (auto& s : crfix::kSamples)
        {
            const auto& si = infos.at (s.file);
            auto* o = new juce::DynamicObject();
            o->setProperty ("file", juce::String ("samples/") + s.file); o->setProperty ("fileHash", si.fileHash); o->setProperty ("pcm", si.pcm);
            samples.add (juce::var (o));
        }
        e->setProperty ("samples", samples);
        if (! out.getChildFile ("expect.json").replaceWithText (juce::JSON::toString (juce::var (e), false) + "\n", false, false, "\n"))
            return fail ("cannot write expect.json");
    }

    // nothing but the fixture files may be left behind (temporary files of the atomic writers)
    for (auto& f : out.findChildFiles (juce::File::findFiles, true, "*", juce::File::FollowSymlinks::no))
    {
        const auto n = f.getFileName();
        if (n.endsWith (".bak") || n.contains (".tmp") || n.startsWithChar ('.') || n.contains ("_temp")) return fail ("left-over file " + n);
    }
    std::printf ("compat_generate %s: ok\n", CR_RELEASE);
    return 0;
}
