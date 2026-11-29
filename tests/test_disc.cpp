// Discontinuity policy (spec 13 §4.8 table, GPT-M0-01, model-level T-DISC-1..7).
#include "TestUtil.h"

using namespace sd;

namespace
{
struct Rig
{
    sdt::Harness h;
    Rig (int block = 512) : h (48000, block)
    {
        auto k = sdt::kitWithPads (2);
        k.pads[1].playMode = PlayMode::Gate; k.pads[1].env.releaseMs = 5;
        h.engine.publish (sdt::snap (k, { { sdt::makeData (std::vector<float> (480000, 0.5f), {}, 48000) }, { sdt::makeData (std::vector<float> (480000, 0.5f), {}, 48000) } }));
        h.t.hasPosition = true;
    }
    const EngineStats& st() { return h.engine.stats(); }
};
} // namespace

TEST (disc, ordinary_playback_never_fades)   // incl. irregular callback timing (REAPER anticipative bursts)
{
    Rig r (512);
    r.h.t.playing = true;
    r.h.noteOn (36); r.h.runBlock();
    juce::Random rnd (2);
    for (int b = 0; b < 1400; ++b)
    {
        r.h.t.wallClockMs += rnd.nextInt (60);    // 0..60 ms between calls: bursts and gaps, position contiguous
        const int n = 32 + rnd.nextInt (481);      // variable block sizes
        r.h.runBlock (n);
        if (r.h.outL.size() > 100000) { r.h.outL.clear(); r.h.outR.clear(); }
    }
    CHECK (r.st().seeks.load() == 0 && r.st().staleFades.load() == 0 && r.st().trackersStarted.load() == 0);
    CHECK (r.h.engine.activeVoices() == 1);
}

TEST (disc, seek_fades_all_and_resets)
{
    Rig r; r.h.t.playing = true;
    r.h.noteOn (36); r.h.noteOn (37); r.h.run (2048);
    r.h.t.timeInSamples += 96000;              // user seek / resume after host bypass (forward jump)
    r.h.run (1024);
    CHECK (r.st().seeks.load() == 1 && r.st().trackersStarted.load() == 2 && r.h.engine.activeVoices() == 0);
    r.h.noteOn (36); r.h.runBlock();
    r.h.t.timeInSamples -= 50000; r.h.runBlock();   // backward jump without looping = seek
    CHECK (r.st().seeks.load() == 2);
}

TEST (disc, loop_wrap_keeps_voices_ringing)
{
    Rig r; r.h.t.playing = true; r.h.t.looping = true;
    r.h.t.hasPpq = true; r.h.t.hasLoop = true; r.h.t.bpm = 120; r.h.t.loopStartPpq = 0; r.h.t.loopEndPpq = 8;
    r.h.noteOn (36); r.h.run (4096);
    r.h.t.timeInSamples = 0; r.h.t.ppq = 0;     // host jumps back to the loop start
    r.h.run (1024);
    CHECK (r.st().loopWraps.load() == 1 && r.st().seeks.load() == 0 && r.h.engine.activeVoices() == 1);
    // backward jump while looping but not to the loop start = seek
    r.h.t.timeInSamples = 1000; r.h.t.ppq = 3.7; r.h.runBlock();
    CHECK (r.st().seeks.load() == 1);
}

TEST (disc, stop_start_keeps_one_shots_and_releases_gates)
{
    Rig r; r.h.t.playing = true;
    r.h.noteOn (36); r.h.noteOn (37); r.h.run (1024);
    r.h.t.playing = false; r.h.run (1024);       // stop: gate pad released (5 ms), one-shot keeps ringing
    CHECK (r.st().stops.load() == 1 && r.h.engine.activeVoices() == 1 && r.st().trackersStarted.load() == 0);
    r.h.t.playing = true; r.h.t.timeInSamples = 0; r.h.run (1024);
    CHECK (r.st().starts.load() == 1 && r.h.engine.activeVoices() == 1 && r.st().seeks.load() == 0);
}

TEST (disc, stopped_wall_clock_gap_over_250ms_fades_stale_voices)
{
    Rig r; r.h.t.playing = false;
    r.h.noteOn (36); r.h.run (1024);
    r.h.t.wallClockMs += 200; r.h.runBlock();     // 200 ms gap: below threshold
    CHECK (r.st().staleFades.load() == 0 && r.h.engine.activeVoices() == 1);
    r.h.t.wallClockMs += 1000; r.h.runBlock();    // host bypass while stopped (live playing), 1 s without calls
    CHECK (r.st().staleFades.load() == 1 && r.h.engine.activeVoices() == 0);
    // the same gap while PLAYING (contiguous position) does nothing: irregular callbacks are normal there
    Rig p; p.h.t.playing = true; p.h.noteOn (36); p.h.run (1024);
    p.h.t.wallClockMs += 1000; p.h.runBlock();
    CHECK (p.st().staleFades.load() == 0 && p.h.engine.activeVoices() == 1);
}

TEST (disc, lifecycle_and_bypass_clear)
{
    Rig r; r.h.t.playing = true;
    r.h.noteOn (36); r.h.run (1024);
    r.h.engine.processBypassed (r.h.pl.data(), r.h.pr.data(), 512);
    CHECK (r.h.engine.activeVoices() == 0 && r.st().bypassFades.load() == 1);
    CHECK (sdt::peak (r.h.bufL[0].data(), 512) == 0.0);
    r.h.noteOn (36); r.h.run (1024);
    r.h.engine.lifecycleReset();                  // reset() / offline render start/end
    CHECK (r.h.engine.activeVoices() == 0 && r.st().lifecycleClears.load() == 1);
    r.h.noteOn (36); r.h.run (512);
    r.h.engine.prepare (96000, 256);              // prepareToPlay with a new rate
    CHECK (r.h.engine.activeVoices() == 0);
    r.h.rate = 96000; r.h.noteOn (36); r.h.run (512);
    CHECK (r.h.engine.activeVoices() == 1);
}
