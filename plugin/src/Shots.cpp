// Renders the real Sampler Dudu editor to PNG at the methodology snapshot widths (840 / 1120 / 1680) plus the 16- and
// 64-pad layouts. Demo samples are synthesised; one pad references a missing file and one a changed file on purpose.
#include "Editor.h"
#include "sd/Kit.h"

using namespace sd;

static juce::File writeWav (const juce::File& f, int frames, double rate, std::function<float (int, int)> gen, int ch = 1)
{
    juce::WavAudioFormat wav;
    auto os = std::unique_ptr<juce::OutputStream> (f.createOutputStream().release());
    auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (ch).withBitsPerSample (24));
    juce::AudioBuffer<float> b (ch, frames);
    for (int c = 0; c < ch; ++c) for (int i = 0; i < frames; ++i) b.setSample (c, i, gen (i, c));
    w->writeFromAudioSampleBuffer (b, 0, frames);
    return f;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const auto out = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File::getCurrentWorkingDirectory().getChildFile ("shots");
    out.createDirectory();
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("SamplerDuduShots");
    dir.deleteRecursively(); dir.createDirectory();
    juce::Random r (7);
    const double sr = 48000;
    auto kick = [&] (int i, int) { const double t = i / sr; return (float) (0.9 * std::exp (-t * 9) * std::sin (2 * juce::MathConstants<double>::pi * (45 + 120 * std::exp (-t * 30)) * t)); };
    auto snare = [&] (int i, int) { const double t = i / sr; return (float) (std::exp (-t * 18) * (0.5 * (r.nextFloat() * 2 - 1) + 0.4 * std::sin (2 * juce::MathConstants<double>::pi * 190 * t))); };
    auto hat = [&] (int i, int) { const double t = i / sr; return (float) (0.5 * std::exp (-t * 60) * (r.nextFloat() * 2 - 1)); };
    auto tom = [&] (int i, int) { const double t = i / sr; return (float) (0.8 * std::exp (-t * 7) * std::sin (2 * juce::MathConstants<double>::pi * (110 + 40 * std::exp (-t * 20)) * t)); };
    const char* names[] = { "Kick In", "Kick Out", "Snare Top", "Snare Bottom", "Hat Closed", "Hat Open", "Tom 1", "Tom 2", "Floor Tom", "Ride", "Crash L", "Crash R", "China", "Splash", "Clap", "Rim" };
    Kit k = Kit::makeDefault();
    k.name = "Studio Kit (demo)";
    for (int p = 0; p < 16; ++p)
    {
        auto f = dir.getChildFile (juce::String (names[p]).replaceCharacter (' ', '_') + ".wav");
        const int len = (int) (sr * (p >= 9 ? 1.5 : 0.6));
        writeWav (f, len, p == 2 ? 44100 : sr, p < 2 ? std::function<float (int, int)> (kick) : p < 4 ? std::function<float (int, int)> (snare) : p < 6 || p >= 9 ? std::function<float (int, int)> (hat) : std::function<float (int, int)> (tom), p == 2 ? 2 : 1);
        auto& pd = k.pads[(size_t) p];
        pd.name = names[p]; pd.layers.clear();
        Layer l; l.sample.absPath = f.getFullPathName(); pd.layers.push_back (l);
        static const juce::uint32 cols[] = { 0xffe4572e, 0xffe4572e, 0xfff2b134, 0xfff2b134, 0xff3fd0c9, 0xff3fd0c9, 0xff9bc53d, 0xff9bc53d, 0xff9bc53d, 0xff29a3d1, 0xff29a3d1, 0xff29a3d1, 0xffb07cc6, 0xffb07cc6, 0xffff7aa2, 0xffff7aa2 };
        pd.colour = cols[p];
    }
    k.pads[2].layers.push_back (k.pads[2].layers[0]); k.pads[2].layers[0].velHi = 80; k.pads[2].layers[1].velLo = 81; k.pads[2].layers[1].gainDb = 2;
    k.pads[2].layers[0].end = 20000; k.pads[2].layers[0].fadeOutMs = 40; k.pads[2].output = 1;
    k.pads[4].chokeGroup = 1; k.pads[5].chokeGroup = 1; k.pads[5].playMode = PlayMode::Gate;
    k.pads[0].output = 1; k.pads[1].output = 1; k.pads[6].output = 3; k.pads[7].output = 3;
    k.pads[13].layers[0].sample.absPath = dir.getChildFile ("Splash_moved_away.wav").getFullPathName();   // missing on purpose
    k.pads[12].layers[0].sample.pcmDigest = juce::String::repeatedString ("0", 64);                      // "changed on disk" on purpose
    // beta routing/processing: two buses, a pad chain, a master limiter, one pad on an output the host has switched off
    auto slot = [] (const char* t, std::initializer_list<std::pair<const char*, double>> ps) { Slot sl; sl.type = t; for (auto& x : ps) sl.params.set (x.first, x.second); return sl; };
    k.buses[0].used = true; k.buses[0].name = "Drums"; k.buses[0].colour = 0xffe4572e; k.buses[0].output = 0; k.buses[0].fx = { slot ("comp", { { "threshDb", -18.0 }, { "ratio", 4.0 } }) };
    k.buses[1].used = true; k.buses[1].name = "Cymbals"; k.buses[1].colour = 0xff29a3d1; k.buses[1].output = 4; k.buses[1].levelDb = -3; k.buses[1].fx = { slot ("limiter", { { "ceilingDb", -1.0 } }) };
    for (int p : { 0, 1, 2, 3 }) k.pads[(size_t) p].bus = 0;
    for (int p : { 9, 10, 11, 12, 13 }) k.pads[(size_t) p].bus = 1;
    k.pads[2].fx = { slot ("eq3", { { "lowGain", 2.0 }, { "highGain", 3.0 } }), slot ("comp", { { "threshDb", -20.0 } }), slot ("transient", { { "attack", 40.0 } }) };
    k.pads[2].filter = { FilterType::HighPass, 90.0, 0.0 };
    k.masterFx = { slot ("limiter", { { "ceilingDb", -0.3 } }) };
    k.pads[15].output = 5;
    auto kitFile = dir.getChildFile ("Studio Kit.dudukit");
    juce::String err; saveKitFile (k, kitFile, err);

    sdp::Processor proc;
    sdp::Processor::userDataDirForTests = dir.getChildFile ("userdata");
    { auto lay = proc.getBusesLayout(); lay.outputBuses.getReference (5) = juce::AudioChannelSet::disabled(); proc.setBusesLayout (lay); }   // "OFF (silent)" demo
    proc.setRateAndBufferSizeDetails (48000, 512);
    proc.prepareToPlay (48000, 512);
    proc.loadKit (kitFile, err);
    proc.waitForLoads (20000);
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    auto* e = dynamic_cast<sdp::Editor*> (ed.get());
    e->refreshForShots();
    auto shoot = [&] (int w, const juce::String& name)
    {
        ed->setSize (w, w * 720 / 1120);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        auto f = out.getChildFile (name);
        f.deleteFile();
        juce::FileOutputStream os (f); juce::PNGImageFormat png; png.writeImageToStream (img, os);
        std::printf ("%s %dx%d\n", f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
    };
    e->selectPad (2);
    shoot (840, "SamplerDudu-v" SD_VERSION_STRING "-32pads-840.png");
    shoot (1120, "SamplerDudu-v" SD_VERSION_STRING "-32pads-1120.png");
    shoot (1680, "SamplerDudu-v" SD_VERSION_STRING "-32pads-1680.png");
    e->selectPad (13);
    shoot (1120, "SamplerDudu-v" SD_VERSION_STRING "-missing-sample-1120.png");
    // beta views
    e->selectPad (2);
    e->showView (1); e->refreshForShots();
    shoot (1120, "SamplerDudu-v" SD_VERSION_STRING "-routing-1120.png");
    e->routingView().matrix = true; e->routingView().selection = { 0, 1 }; e->routingView().resized(); e->routingView().repaint();
    shoot (1120, "SamplerDudu-v" SD_VERSION_STRING "-matrix-1120.png");
    e->routingView().matrix = false; e->routingView().selection.clear();
    e->showView (2); e->refreshForShots();
    shoot (1120, "SamplerDudu-v" SD_VERSION_STRING "-mixer-1120.png");
    shoot (840, "SamplerDudu-v" SD_VERSION_STRING "-mixer-840.png");
    {   // a few presets so the browser has something to show
        auto pre = dir.getChildFile ("userdata/Presets"); pre.createDirectory();
        juce::String e2;
        proc.savePadPreset (2, pre.getChildFile ("Snare Top Fat.dudupad"), false, e2);
        proc.saveFxPreset (2, pre.getChildFile ("Snare Crush.dudufx"), e2);
        proc.saveMidiMap (pre.getChildFile ("My SD3 map.dudumap"), e2);
        saveKitFile (k, pre.getChildFile ("Metal Kit.dudukit"), e2);
    }
    e->showView (3); e->presetView().index->setFavourite (dir.getChildFile ("userdata/Presets/Snare Top Fat.dudupad"), true);
    e->presetView().index->setTags (dir.getChildFile ("userdata/Presets/Metal Kit.dudukit"), { "metal", "tight" }); e->refreshForShots();
    shoot (1120, "SamplerDudu-v" SD_VERSION_STRING "-presets-1120.png");
    e->showView (0); e->refreshForShots();
    proc.editKit ([] (Kit& kk) { kk.layout = 16; }); proc.waitForLoads (5000); e->refreshForShots(); e->selectPad (5);
    shoot (1120, "SamplerDudu-v" SD_VERSION_STRING "-16pads-1120.png");
    proc.editKit ([] (Kit& kk) { kk.layout = 64; }); proc.waitForLoads (5000); e->refreshForShots(); e->selectPad (0);
    shoot (1120, "SamplerDudu-v" SD_VERSION_STRING "-64pads-1120.png");
    ed.reset();
    sdp::Processor::userDataDirForTests = juce::File();
    dir.deleteRecursively();
    return 0;
}
