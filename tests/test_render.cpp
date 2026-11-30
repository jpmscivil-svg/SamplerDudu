// WS-F: render pad to a new file (T-REN-01..05).
#include "TestUtil.h"
#include "sd/Render.h"
#include "sd/Presets.h"

using namespace sd;

namespace
{
using Samples = std::vector<std::vector<std::shared_ptr<const SampleData>>>;
Slot slotOf (const char* type, std::initializer_list<std::pair<const char*, double>> ps)
{
    Slot s; s.type = type; for (auto& p : ps) s.params.set (p.first, p.second); return s;
}
}

TEST (render, pad_render_equals_live_playback_of_the_pad_alone)   // T-REN-01
{
    auto k = sdt::kitWithPads (2);
    auto& p = k.pads[0];
    p.levelDb = -4.5; p.pan = 0.3; p.tuneSemis = 3; p.filter.type = FilterType::LowPass; p.filter.cutoffHz = 3000; p.pitchEnv = { 5.0, 1.0, 40.0 };
    p.fx.push_back (slotOf ("eq3", { { "midGain", 4.0 } })); p.fx.push_back (slotOf ("sat", {}));
    k.buses[0].used = true; k.buses[0].output = 3; k.buses[0].fx.push_back (slotOf ("comp", { { "threshDb", -40.0 } })); p.bus = 0;   // bus processing is NOT part of a pad render
    k.masterFx.push_back (slotOf ("limiter", {})); k.masterDb = -6;
    Samples s (2);
    s[0].push_back (sdt::makeData (sdt::noiseBurst (30000, 7), sdt::noiseBurst (30000, 8), 44100));
    s[1].push_back (sdt::makeData (sdt::noiseBurst (30000, 9), {}, 48000));

    std::vector<float> l, r;
    RenderPadOptions o; o.velocity = 90;
    auto res = renderPad (k, 0, s, o, l, r);
    CHECK (res.ok); CHECK (! res.hitLengthLimit); CHECK (res.frames > 25000 && res.frames < 48000 * 3);   // 30,000 frames at 44.1 kHz, +3 st: ~27,500 at 48 kHz + ring-out

    // reference: the same pad routed straight to main, alone, live (64-sample blocks, note-triggered)
    Kit ref = k; ref.pads[1].used = false; ref.pads[0].bus = -1; ref.masterFx.clear(); ref.masterDb = 0;
    sdt::Harness h (48000, 64);
    h.params.pad[0].level = -4.5f; h.params.pad[0].pan = 0.3f; h.params.pad[0].tune = 3.0f; h.params.pad[0].cutoff = 3000.0f;
    h.engine.setOffline (true);
    CHECK (h.engine.publish (sdt::snap (ref, s)));
    h.noteOn (36, 90); h.run ((int) res.frames);
    CHECK (sdt::diffDb (h.outL, l) < -120.0);
    CHECK (sdt::diffDb (h.outR, r) < -120.0);
}

TEST (render, writes_a_new_wav_and_never_overwrites)   // T-REN-02, T-REN-03
{
    auto dir = sdt::tempDir().getChildFile ("render"); dir.deleteRecursively(); dir.createDirectory();
    auto src = sdt::writeWav ("render_src.wav", { sdt::noiseBurst (20000, 3) }, 48000, 24);
    const auto srcHash = fileSha256 (src);
    auto dec = decodeSample (src);
    auto k = sdt::kitWithPads (1); k.pads[0].layers[0].sample.absPath = src.getFullPathName();
    Samples s (1); s[0].push_back (dec.data);

    auto target = dir.getChildFile ("T0 render.wav");
    RenderPadOptions o; o.sampleRate = 96000; o.bitsPerSample = 24;
    auto res = renderPadToNewFile (k, 0, s, target, o);
    CHECK (res.ok); CHECK (target.existsAsFile());
    auto back = decodeSample (target);
    CHECK (back.data != nullptr && back.data->channels == 2 && back.data->frames == res.frames && back.data->rate == 96000.0);
    CHECK (dir.findChildFiles (juce::File::findFiles, false).size() == 1);           // no temporary file left behind

    // existing file: refused, untouched
    const auto before = fileSha256 (target);
    auto again = renderPadToNewFile (k, 0, s, target, o);
    CHECK (! again.ok && again.error.contains ("never overwrites"));
    CHECK (fileSha256 (target) == before);
    // the source sample can never be the target either
    auto onSource = renderPadToNewFile (k, 0, s, src, o);
    CHECK (! onSource.ok); CHECK (fileSha256 (src) == srcHash);
}

TEST (render, gate_pads_release_after_the_longest_layer_and_one_shots_ring_out)   // T-REN-04
{
    auto k = sdt::kitWithPads (1);
    Samples s (1); s[0].push_back (sdt::makeData (sdt::sine (48000, 220, 48000, 0.5f), {}, 48000));   // 1 s steady tone
    k.pads[0].env.releaseMs = 50;
    std::vector<float> l, r;
    k.pads[0].playMode = PlayMode::Gate;
    auto g = renderPad (k, 0, s, {}, l, r);
    CHECK (g.ok); CHECK (g.frames >= 48000 && g.frames < 48000 + 48000 / 4);   // released at 1 s, 50 ms release + tail window
    k.pads[0].playMode = PlayMode::OneShot;
    auto os = renderPad (k, 0, s, {}, l, r);
    CHECK (os.ok); CHECK (os.frames >= 48000 && os.frames < 48000 + 48000 / 4);
    RenderPadOptions shortMax; shortMax.maxSeconds = 0.25;
    auto lim = renderPad (k, 0, s, shortMax, l, r);
    CHECK (lim.ok && lim.hitLengthLimit && lim.frames <= 12000);
}

TEST (render, refuses_pads_without_playable_audio)   // T-REN-05
{
    auto k = sdt::kitWithPads (2);
    Samples s (2); s[0].push_back (nullptr);
    std::vector<float> l, r;
    CHECK (! renderPad (k, 0, s, {}, l, r).ok);            // missing / changed sample (no audio loaded)
    CHECK (! renderPad (k, 5, s, {}, l, r).ok);            // unused pad
    CHECK (! renderPad (k, 200, s, {}, l, r).ok);          // out of range
    s[1].push_back (sdt::makeData (sdt::noiseBurst (4800, 1), {}, 48000));
    k.pads[1].layers[0].velHi = 50;                         // velocity 100 has no layer
    auto silent = renderPad (k, 1, s, {}, l, r);
    CHECK (! silent.ok && silent.error.contains ("silent"));
}
