#pragma once
#include "Test.h"
#include "sd/Engine.h"
#include "sd/TestFaults.h"
#include <cmath>
#include <memory>
#include <vector>

namespace sdt
{
juce::File tempDir();                       // fresh per run, removed at exit
// Writes a WAV with JUCE's writer. samples[c][i] in [-1, 1]. bits 16/24/32; isFloat for 32-bit float.
juce::File writeWav (const juce::String& name, const std::vector<std::vector<float>>& samples, double rate, int bits, bool isFloat = false);
std::shared_ptr<const sd::SampleData> makeData (std::vector<float> l, std::vector<float> r, double rate);   // r empty = mono
std::vector<float> sine (int frames, double freq, double rate, float amp = 0.5f, double phase = 0);
std::vector<float> noiseBurst (int frames, unsigned seed, float amp = 0.5f, double decaySec = 0.2, double rate = 48000);

// One-pad (or more) kit helpers
sd::Kit kitWithPads (int pads);
std::unique_ptr<sd::KitSnapshot> snap (const sd::Kit& k, const std::vector<std::vector<std::shared_ptr<const sd::SampleData>>>& s);

struct Harness
{
    explicit Harness (double rate = 48000, int block = 64, sd::EngineConfig cfg = {});
    sd::Engine engine;
    sd::OwnedParams params;
    double rate; int block;
    std::vector<std::vector<float>> bufL, bufR;     // 17 outputs
    std::array<bool, sd::kNumOutputs> enabled {};   // aux enabled flags (0 always)
    std::array<float*, sd::kNumOutputs> pl {}, pr {};
    std::vector<float> outL, outR;                  // accumulated main output
    std::vector<std::vector<float>> auxL;           // accumulated aux L outputs
    sd::Transport t;                                // advanced by run() when playing
    juce::MidiBuffer midi;                          // events for the next block
    void wire();
    void runBlock (int n = -1);
    void run (int samples);                         // several blocks
    void noteOn (int note, int vel = 100, int offset = 0, int ch = 1) { midi.addEvent (juce::MidiMessage::noteOn (ch, note, (juce::uint8) vel), offset); }
    void noteOff (int note, int offset = 0, int ch = 1) { midi.addEvent (juce::MidiMessage::noteOff (ch, note), offset); }
};

#ifdef SD_TEST_FAULTS   // sd_tests only (TestUtil is also compiled into the plugin's host-test tool, which has no gate)
// C1: "disk full" on every platform – while alive, core file writes fail once `bytes` bytes in total have been written
// (sd/TestFaults.h); the destructor lifts the limit again, also when a CHECK fails or the test throws.
struct DiskFullAfter
{
    explicit DiskFullAfter (juce::int64 bytes) { sd::testfaults::failWritesAfter (bytes); }
    ~DiskFullAfter() { sd::testfaults::clear(); }
    DiskFullAfter (const DiskFullAfter&) = delete; DiskFullAfter& operator= (const DiskFullAfter&) = delete;
};
#endif

double rms (const float* x, size_t n);
double peak (const float* x, size_t n);
double diffDb (const std::vector<float>& a, const std::vector<float>& b, size_t from = 0, size_t to = 0);   // RMS(a-b)/RMS(a) in dB
inline double toDb (double x) { return x <= 1e-30 ? -600.0 : 20.0 * std::log10 (x); }
} // namespace sdt
