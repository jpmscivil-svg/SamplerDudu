#include "TestUtil.h"
#include <random>

namespace sdt { juce::File tempDir(); }
void sdtCleanup() { sdt::tempDir().deleteRecursively(); }
namespace sdt
{
juce::File tempDir()
{
    static juce::File d = []
    {
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("sd_tests_" + juce::String (juce::Time::currentTimeMillis()) + "_" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)));
        f.createDirectory();
        return f;
    }();
    return d;
}

juce::File writeWav (const juce::String& name, const std::vector<std::vector<float>>& s, double rate, int bits, bool isFloat)
{
    auto f = tempDir().getChildFile (name);
    f.deleteFile();
    juce::WavAudioFormat wav;
    const int nch = (int) s.size(); const int frames = (int) s[0].size();
    {
        auto os = f.createOutputStream();
        juce::AudioFormatWriterOptions opt = juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (nch).withBitsPerSample (bits)
                                                 .withSampleFormat (isFloat ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint : juce::AudioFormatWriterOptions::SampleFormat::integral);
        std::unique_ptr<juce::OutputStream> stream (os.release());
        auto w = wav.createWriterFor (stream, opt);
        juce::AudioBuffer<float> b (nch, frames);
        for (int c = 0; c < nch; ++c) for (int i = 0; i < frames; ++i) b.setSample (c, i, s[(size_t) c][(size_t) i]);
        w->writeFromAudioSampleBuffer (b, 0, frames);
    }
    return f;
}

std::shared_ptr<const sd::SampleData> makeData (std::vector<float> l, std::vector<float> r, double rate)
{
    auto d = std::make_shared<sd::SampleData>();
    d->channels = r.empty() ? 1 : 2; d->frames = (juce::int64) l.size(); d->rate = rate;
    for (int c = 0; c < d->channels; ++c)
    {
        auto& src = c == 0 ? l : r;
        d->chan[c].assign (src.size() + 2 * sd::SampleData::kPad, 0.0f);
        std::copy (src.begin(), src.end(), d->chan[c].begin() + sd::SampleData::kPad);
    }
    d->pcmDigest = "test-" + std::to_string ((uintptr_t) d.get());
    return d;
}

std::vector<float> sine (int frames, double f, double rate, float amp, double ph)
{
    std::vector<float> v ((size_t) frames);
    for (int i = 0; i < frames; ++i) v[(size_t) i] = amp * (float) std::sin (2 * juce::MathConstants<double>::pi * f * i / rate + ph);
    return v;
}

std::vector<float> noiseBurst (int frames, unsigned seed, float amp, double decay, double rate)
{
    // platform-independent generator (std::normal_distribution differs between libstdc++ and MSVC): xorshift64*,
    // sum of four uniforms (approximately Gaussian, bounded to [-1, 1])
    std::uint64_t x = 0x9E3779B97F4A7C15ull ^ ((std::uint64_t) seed * 0xD1B54A32D192ED03ull); if (x == 0) x = 1;
    auto u = [&x] { x ^= x >> 12; x ^= x << 25; x ^= x >> 27; return (double) ((x * 0x2545F4914F6CDD1Dull) >> 11) / 9007199254740992.0; };
    std::vector<float> v ((size_t) frames);
    double e = 1.0; const double k = std::exp (-1.0 / (rate * decay));   // decay by multiplication, no per-sample exp
    for (int i = 0; i < frames; ++i) { const double g = (u() + u() + u() + u()) * 0.5 - 1.0; v[(size_t) i] = (float) (amp * e * g); e *= k; }
    return v;
}

sd::Kit kitWithPads (int pads)
{
    sd::Kit k;
    for (int i = 0; i < pads; ++i)
    {
        auto& p = k.pads[(size_t) i];
        p.used = true; p.name = "T" + juce::String (i); p.notes.push_back ({ 36 + i, 0 });
        sd::Layer l; l.sample.absPath = "/test/" + juce::String (i) + ".wav"; p.layers.push_back (l);
    }
    return k;
}

std::unique_ptr<sd::KitSnapshot> snap (const sd::Kit& k, const std::vector<std::vector<std::shared_ptr<const sd::SampleData>>>& s) { return sd::buildSnapshot (k, s); }

Harness::Harness (double r, int b, sd::EngineConfig cfg) : engine (cfg), rate (r), block (b)
{
    bufL.assign (sd::kNumOutputs, std::vector<float> (8192)); bufR = bufL;
    enabled.fill (true);
    auxL.assign (sd::kNumOutputs, {});
    engine.setParams (params.ptrs());
    engine.prepare (rate, block);
    wire();
}

void Harness::wire()
{
    for (int o = 0; o < sd::kNumOutputs; ++o)
    {
#ifdef SD_ENGINE_V011
        const bool on = o == 0 || enabled[(size_t) o];   // disabled output = nullptr (discarded, GPT-M1-09)
        pl[(size_t) o] = on ? bufL[(size_t) o].data() : nullptr; pr[(size_t) o] = on ? bufR[(size_t) o].data() : nullptr;
#else
        const int src = (o == 0 || enabled[(size_t) o]) ? o : 0;
        pl[(size_t) o] = bufL[(size_t) src].data(); pr[(size_t) o] = bufR[(size_t) src].data();
#endif
    }
}

void Harness::runBlock (int n)
{
    if (n < 0) n = block;
    engine.process (pl.data(), pr.data(), n, midi, t);
    midi.clear();
    outL.insert (outL.end(), bufL[0].begin(), bufL[0].begin() + n);
    outR.insert (outR.end(), bufR[0].begin(), bufR[0].begin() + n);
    for (int o = 1; o < sd::kNumOutputs; ++o) if (enabled[(size_t) o]) auxL[(size_t) o].insert (auxL[(size_t) o].end(), bufL[(size_t) o].begin(), bufL[(size_t) o].begin() + n);
    if (t.playing) { t.timeInSamples += n; if (t.hasPpq) t.ppq += n / rate * t.bpm / 60.0; }
    t.wallClockMs += 1000.0 * n / rate;
}

void Harness::run (int samples) { while (samples > 0) { const int n = std::min (samples, block); runBlock (n); samples -= n; } }

double rms (const float* x, size_t n) { double s = 0; for (size_t i = 0; i < n; ++i) s += (double) x[i] * x[i]; return n ? std::sqrt (s / (double) n) : 0; }
double peak (const float* x, size_t n) { double p = 0; for (size_t i = 0; i < n; ++i) p = std::max (p, (double) std::abs (x[i])); return p; }
double diffDb (const std::vector<float>& a, const std::vector<float>& b, size_t from, size_t to)
{
    if (to == 0) to = std::min (a.size(), b.size());
    double e = 0, r = 0;
    for (size_t i = from; i < to; ++i) { const double d = (double) a[i] - (double) b[i]; e += d * d; r += (double) a[i] * a[i]; }
    if (e == 0) return -600.0;
    return 10.0 * std::log10 (e / std::max (r, 1e-30));
}
} // namespace sdt
