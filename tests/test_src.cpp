// Sample-rate conversion quality (GPT M1 instruction: "do not assume an 8-tap sinc meets the targets").
// Measures, through the real engine path, passband amplitude error and the worst spurious component (aliases and
// images) that lands below 0.40 x the host rate, for many read ratios and tones. Gates apply to High quality;
// Draft (Hermite) and the M0 8-tap kernel are measured for the record.
#include "TestUtil.h"
#include <complex>

using namespace sd;

namespace
{
void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2 * juce::MathConstants<double>::pi / (double) len;
        const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1);
            for (size_t k = 0; k < len / 2; ++k) { auto u = a[i + k], v = a[i + k + len / 2] * w; a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl; }
        }
    }
}

struct Measure { double ampErrDb = 0, spurDbc = -300, totalOutDb = -300; };

// x: output, nuOut: expected output frequency (cycles/sample, may be > 0.5), A: input amplitude
Measure analyse (const std::vector<float>& x, size_t from, double nuOut, double A)
{
    constexpr size_t N = 16384;
    Measure m;
    // least-squares fit of the fundamental (only meaningful when it is in band)
    const double pi = juce::MathConstants<double>::pi;
    double nuF = nuOut; bool inBand = nuOut < 0.5;
    if (inBand)
    {
        double ss = 0, sc = 0, cc = 0, xs = 0, xc = 0;
        for (size_t i = 0; i < N; ++i)
        {
            const double s = std::sin (2 * pi * nuF * (double) i), c = std::cos (2 * pi * nuF * (double) i);
            ss += s * s; cc += c * c; sc += s * c; xs += x[from + i] * s; xc += x[from + i] * c;
        }
        const double det = ss * cc - sc * sc;
        const double a = (xs * cc - xc * sc) / det, b = (xc * ss - xs * sc) / det;
        m.ampErrDb = 20 * std::log10 (std::sqrt (a * a + b * b) / A);
    }
    // spectrum, 4-term Blackman-Harris
    std::vector<std::complex<double>> s (N);
    double wsum = 0;
    for (size_t i = 0; i < N; ++i)
    {
        const double t = 2 * pi * (double) i / (double) (N - 1);
        const double w = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t);
        s[i] = x[from + i] * w; wsum += w;
    }
    fft (s);
    const double norm = 2.0 / wsum;   // amplitude of a bin-centred sine
    const size_t fundBin = inBand ? (size_t) std::llround (nuF * N) : (size_t) -1;
    double total = 0;
    for (size_t k = 1; k < N / 2; ++k)
    {
        const double amp = std::abs (s[k]) * norm;
        total += amp * amp;
        const double nu = (double) k / N;
        if (nu > 0.40) continue;
        if (inBand && (k + 12 >= fundBin && k <= fundBin + 12)) continue;
        m.spurDbc = std::max (m.spurDbc, 20 * std::log10 (std::max (amp, 1e-15) / A));
    }
    m.totalOutDb = 10 * std::log10 (std::max (total, 1e-30) / (A * A));
    return m;
}

std::vector<float> renderTone (double ratio, double nuSrc, Quality q, float A)
{
    constexpr int skip = 512, N = 16384;
    const double host = 48000;
    const int frames = (int) ((N + skip + 64) * ratio) + 512;
    std::vector<float> src ((size_t) frames);
    for (int i = 0; i < frames; ++i) src[(size_t) i] = A * (float) std::sin (2 * juce::MathConstants<double>::pi * nuSrc * i);
    sdt::Harness h (host, 512);
    auto kit = sdt::kitWithPads (1); kit.quality = q;
    auto d = sdt::makeData (src, {}, host * ratio);
    h.engine.publish (sdt::snap (kit, { { d } }));
    h.noteOn (36, 127);
    h.run (N + skip);
    return h.outL;
}

// M0 X-22/X-23 reference kernel: 8 taps, raised-cosine window, cutoff at Nyquist, no anti-aliasing
std::vector<float> renderM0Sinc8 (double ratio, double nuSrc, float A)
{
    constexpr int skip = 512, N = 16384;
    const int frames = (int) ((N + skip + 64) * ratio) + 512;
    std::vector<float> src ((size_t) frames + 16, 0.0f);
    for (int i = 0; i < frames; ++i) src[(size_t) i + 8] = A * (float) std::sin (2 * juce::MathConstants<double>::pi * nuSrc * i);
    static float tab[513][8]; static bool init = false;
    if (! init) { for (int p = 0; p <= 512; ++p) for (int t = 0; t < 8; ++t) { double x = (t - 3) - (double) p / 512; double sn = std::fabs (x) < 1e-9 ? 1 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x); tab[p][t] = (float) (sn * 0.5 * (1 + std::cos (juce::MathConstants<double>::pi * x / 4))); } init = true; }
    std::vector<float> out ((size_t) (N + skip));
    double pos = 0;
    for (auto& o : out)
    {
        const int ip = (int) pos; const float* k = tab[(int) ((pos - ip) * 512)];
        float a = 0; for (int t = 0; t < 8; ++t) a += src[(size_t) (ip - 3 + t + 8)] * k[t];
        o = a; pos += ratio;
    }
    return out;
}
} // namespace

TEST (src, quality_sweep_and_gates)
{
    const double ratios[] = { 0.5, 0.75, 44100.0 / 48000.0, 1.000578, 48000.0 / 44100.0, 1.5, 2.0, 96000.0 / 44100.0, 3.0, 4.0, 6.0 };
    const double tones[] = { 0.01, 0.1, 0.2, 0.3, 0.35, 0.40, 0.45 };
    const float A = 0.5f;
    juce::String table = "ratio  nuSrc  nuOut | High: amp dB  spur dBc | Draft: amp  spur | M0-8tap: amp  spur\n";
    double worstPass = 0, worstSpur = -300, worstStop = -300;
    double draftWorstSpur = -300, m0WorstSpur = -300, m0WorstPass = 0;
    int gated = 0, failed = 0;
    for (double r : ratios)
        for (double nu : tones)
        {
            const double nuOut = nu * r;
            const auto hi = analyse (renderTone (r, nu, Quality::High, A), 512, nuOut, A);
            const auto dr = analyse (renderTone (r, nu, Quality::Draft, A), 512, nuOut, A);
            const auto m0 = analyse (renderM0Sinc8 (r, nu, A), 512, nuOut, A);
            table << juce::String (r, 4).paddedRight (' ', 7) << juce::String (nu, 2).paddedRight (' ', 6) << juce::String (nuOut, 3).paddedRight (' ', 6)
                  << "| " << juce::String (hi.ampErrDb, 3).paddedLeft (' ', 8) << juce::String (hi.spurDbc, 1).paddedLeft (' ', 9)
                  << " | " << juce::String (dr.ampErrDb, 2).paddedLeft (' ', 7) << juce::String (dr.spurDbc, 1).paddedLeft (' ', 7)
                  << " | " << juce::String (m0.ampErrDb, 2).paddedLeft (' ', 7) << juce::String (m0.spurDbc, 1).paddedLeft (' ', 7) << "\n";
            if (r > 4.0) continue;   // beyond the band table: reported, not gated (docs/SRC.md)
            // G1 passband flatness: source and output frequency both <= 0.40
            if (nu <= 0.40 && nuOut <= 0.40)
            {
                ++gated; worstPass = std::max (worstPass, std::abs (hi.ampErrDb));
                if (std::abs (hi.ampErrDb) > 0.2) { ++failed; sdt::log ("G1 fail r=" + juce::String (r) + " nu=" + juce::String (nu) + " amp " + juce::String (hi.ampErrDb)); }
                if (nu <= 0.35) { m0WorstPass = std::max (m0WorstPass, std::abs (m0.ampErrDb)); }
            }
            // G2 spurious below 0.40 x host rate, for tones up to 0.45 of the source rate
            if (nu <= 0.45 && (nuOut <= 0.5 || nuOut >= 0.6))
            {
                ++gated; worstSpur = std::max (worstSpur, hi.spurDbc);
                draftWorstSpur = std::max (draftWorstSpur, dr.spurDbc); m0WorstSpur = std::max (m0WorstSpur, m0.spurDbc);
                if (hi.spurDbc > -70.0) { ++failed; sdt::log ("G2 fail r=" + juce::String (r) + " nu=" + juce::String (nu) + " spur " + juce::String (hi.spurDbc)); }
            }
            // G3 stopband: a tone that would land above 0.60 x host rate must be removed (total output <= -70 dB)
            if (nu <= 0.45 && nuOut >= 0.6)
            {
                ++gated; worstStop = std::max (worstStop, hi.totalOutDb);
                if (hi.totalOutDb > -70.0) { ++failed; sdt::log ("G3 fail r=" + juce::String (r) + " nu=" + juce::String (nu) + " out " + juce::String (hi.totalOutDb)); }
            }
        }
    sdt::log ("\n" + table);
    juce::File (SD_TEST_DATA).getParentDirectory().getParentDirectory().getChildFile ("docs/results").createDirectory();
    juce::File (SD_TEST_DATA).getParentDirectory().getParentDirectory().getChildFile ("docs/results/src_sweep.txt").replaceWithText (table);
    sdt::note ("gatedChecks", gated); sdt::note ("failedChecks", failed);
    sdt::note ("high_worstPassbandErrDb", worstPass); sdt::note ("high_worstSpurDbc", worstSpur); sdt::note ("high_worstStopbandDb", worstStop);
    sdt::note ("draft_worstSpurDbc", draftWorstSpur); sdt::note ("m0sinc8_worstSpurDbc", m0WorstSpur); sdt::note ("m0sinc8_worstPassErrDb_to0.35", m0WorstPass);
    CHECK (failed == 0);
}

TEST (src, unity_ratio_is_bit_transparent)
{
    auto x = sdt::noiseBurst (6000, 3, 0.8f);
    sdt::Harness h (48000, 128);
    auto kit = sdt::kitWithPads (1);
    h.engine.publish (sdt::snap (kit, { { sdt::makeData (x, {}, 48000) } }));
    h.noteOn (36, 127);
    h.run (6000);
    double maxErr = 0; for (size_t i = 0; i < 6000; ++i) maxErr = std::max (maxErr, (double) std::abs (h.outL[i] - x[i]));
    sdt::note ("maxErr", maxErr);
    CHECK (maxErr <= 1e-6);   // pad gain sqrt2*cos(pi/4) is 1 within float rounding
}

TEST (src, kernel_table_report)
{
    const auto& b = SincBank::get();
    juce::String s;
    for (int i = 0; i < SincBank::kBands; ++i)
        s << "band " << i << ": r " << juce::String (b.band (i).rMin, 3) << ".." << juce::String (b.band (i).rMax, 3) << " taps " << b.band (i).taps
          << " pass " << juce::String (b.band (i).passEdge, 3) << " stop " << juce::String (b.band (i).stopEdge, 3) << "\n";
    sdt::log (s);
    CHECK (b.band (0).taps >= 32 && b.band (SincBank::kBands - 1).taps <= SincBank::kMaxTaps);
}
