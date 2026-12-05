// Release-review probe N24-1 (not part of the product test suite): Shift+drop two samples on an empty pad, switch the
// pad to Round robin, hit it 6 times at velocity 100 and see which sample plays (loud A = 0.5, quiet B = 0.05).
#include "Processor.h"
#include "TestUtil.h"

using namespace sd;

TEST (n24, shift_dropped_pair_then_round_robin_alternates)
{
    const auto d = sdt::tempDir().getChildFile ("n24rr"); d.deleteRecursively(); d.createDirectory();
    auto a = sdt::writeWav ("n24_loud.wav", { sdt::noiseBurst (4800, 11, 0.5f, 0.05) }, 48000, 24);
    auto b = sdt::writeWav ("n24_quiet.wav", { sdt::noiseBurst (4800, 12, 0.05f, 0.05) }, 48000, 24);
    auto p = std::make_unique<sdp::Processor>();
    p->setRateAndBufferSizeDetails (48000, 256);
    p->prepareToPlay (48000, 256);
    p->assignFiles ({ a.getFullPathName(), b.getFullPathName() }, 0, true);   // Shift+drop on an empty pad
    CHECK (p->waitForLoads (20000));
    p->editKit ([] (Kit& k) { k.pads[0].layerMode = LayerMode::RoundRobin; });   // the user then picks Round robin
    const auto k = p->getKit();
    juce::String ranges;
    for (auto& l : k.pads[0].layers) ranges << juce::File (l.sample.absPath).getFileName() << " " << l.velLo << "-" << l.velHi << "; ";
    sdt::note ("layers", ranges);
    juce::AudioBuffer<float> buf (p->getTotalNumOutputChannels(), 256);
    juce::StringArray peaks;
    int loud = 0, quiet = 0;
    for (int hit = 0; hit < 6; ++hit)
    {
        float peak = 0;
        for (int blk = 0; blk < 40; ++blk)
        {
            juce::MidiBuffer midi;
            if (blk == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 0);
            buf.clear();
            p->processBlock (buf, midi);
            if (blk < 4) peak = juce::jmax (peak, buf.getMagnitude (0, 0, 256));
        }
        peaks.add (juce::String (peak, 3));
        if (peak > 0.2f) ++loud; else if (peak > 0.0005f) ++quiet;
    }
    sdt::note ("peaks per hit", peaks.joinIntoString (" "));
    CHECK_MSG (loud >= 2 && quiet >= 2, "round robin alternates between the two samples");
}
