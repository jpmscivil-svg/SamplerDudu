// Beta WS-E: processing blocks – independent verification against analytic expectations (not against our own code).
#include "TestUtil.h"
#include "sd/Dsp.h"
using namespace sd;
using namespace sd::dsp;

namespace
{
std::vector<float> defaults (BlockType t) { std::vector<float> v; for (int i = 0; i < paramCount (t); ++i) v.push_back (paramInfo (t)[i].def); return v; }
// steady-state RMS level (dBFS) of a sine after a block, measured over the last half
double runSineDb (BlockType t, const std::vector<float>& p, double fs, double f, double ampDb, int seconds = 1)
{
    SlotState st; const int n = (int) fs * seconds;
    std::vector<float> L ((size_t) n), R ((size_t) n);
    const double a = std::pow (10.0, ampDb / 20.0);
    for (int i = 0; i < n; ++i) L[(size_t) i] = R[(size_t) i] = (float) (a * std::sin (2 * 3.14159265358979 * f * i / fs));
    for (int i = 0; i < n; i += 64) process (st, t, p.data(), fs, L.data() + i, R.data() + i, std::min (64, n - i));
    double e = 0; for (int i = n / 2; i < n; ++i) e += (double) L[(size_t) i] * L[(size_t) i];
    return 10 * std::log10 (e / (n - n / 2)) + 3.0103;   // sine RMS -> peak dB
}
} // namespace

TEST (dsp, eq3_matches_rbj_analytic_response_and_measured_sines)
{
    const double fs = 48000;
    auto p = defaults (BlockType::Eq3);
    p[1] = 6; p[3] = -9; p[4] = 2; p[6] = 4;   // low shelf +6, mid -9 @1k Q2, high shelf +4
    Biquad lo, mid, hi; lo.setLowShelf (fs, p[0], p[1]); mid.setPeak (fs, p[2], p[4], p[3]); hi.setHighShelf (fs, p[5], p[6]);
    // analytic RBJ expectations: shelf extremes reach the shelf gain, the peak reaches its gain at the centre
    CHECK (std::abs (lo.magnitudeDb (fs, 10) - 6) < 0.1);
    CHECK (std::abs (mid.magnitudeDb (fs, 1000) + 9) < 0.01);
    CHECK (std::abs (hi.magnitudeDb (fs, 20000) - 4) < 0.3);
    for (double f : { 50.0, 1000.0, 3000.0, 15000.0 })
    {
        const double expect = lo.magnitudeDb (fs, f) + mid.magnitudeDb (fs, f) + hi.magnitudeDb (fs, f) - 6.0;
        const double got = runSineDb (BlockType::Eq3, p, fs, f, -6.0);
        CHECK_MSG (std::abs (got - expect) < 0.05, "f=" + juce::String (f) + " got " + juce::String (got) + " expect " + juce::String (expect));
    }
    auto flat = defaults (BlockType::Eq3);
    CHECK (std::abs (runSineDb (BlockType::Eq3, flat, fs, 1234, -6.0) + 6.0) < 1e-4);   // all gains 0 = transparent
}

TEST (dsp, compressor_static_curve_hard_knee)
{
    auto p = defaults (BlockType::Comp);
    p[0] = -20; p[1] = 4; p[4] = 0; p[5] = 0; p[2] = 1; p[3] = 50;
    for (double in : { -30.0, -20.0, -10.0, 0.0 })
    {
        const double got = runSineDb (BlockType::Comp, p, 48000, 1000, in, 2);
        const double expect = in <= -20 ? in : -20 + (in + 20) / 4;
        CHECK_MSG (std::abs (got - expect) < 0.6, "in " + juce::String (in) + " got " + juce::String (got) + " expect " + juce::String (expect));   // peak detector on a sine: ripple
    }
}

TEST (dsp, limiter_never_exceeds_the_ceiling_and_is_transparent_below_it)
{
    auto p = defaults (BlockType::Limiter); p[0] = -3.0f; p[2] = 12;
    SlotState st; juce::Random r (3);
    const float c = std::pow (10.0f, -3.0f / 20.0f);
    float worst = 0;
    for (int b = 0; b < 2000; ++b)
    {
        float L[64], R[64];
        for (int i = 0; i < 64; ++i) { L[i] = (r.nextFloat() * 2 - 1) * (b % 7 == 0 ? 4.0f : 0.3f); R[i] = (r.nextFloat() * 2 - 1) * 0.5f; }
        process (st, BlockType::Limiter, p.data(), 48000, L, R, 64);
        for (int i = 0; i < 64; ++i) worst = std::max (worst, std::max (std::abs (L[i]), std::abs (R[i])));
    }
    sdt::note ("worstPeakOverCeiling", worst / c);
    CHECK (worst <= c);
    auto q = defaults (BlockType::Limiter);   // ceiling -0.3, input 0: a -20 dB sine passes unchanged
    CHECK (std::abs (runSineDb (BlockType::Limiter, q, 48000, 500, -20) + 20) < 1e-3);
}

TEST (dsp, clip_bounds_and_knee)
{
    for (float soft : { 0.0f, 0.5f, 1.0f })
    {
        auto p = defaults (BlockType::Clip); p[0] = -6; p[1] = soft; p[2] = 12;
        SlotState st; const float c = std::pow (10.0f, -6.0f / 20.0f);
        float L[256], R[256]; for (int i = 0; i < 256; ++i) L[i] = R[i] = 2.0f * std::sin ((float) i * 0.1f);
        process (st, BlockType::Clip, p.data(), 48000, L, R, 256);
        float m = 0; for (float x : L) m = std::max (m, std::abs (x));
        CHECK (m <= c + 1e-6f);
        // below the knee the signal is untouched (drive 0 dB, tiny signal)
        auto q = defaults (BlockType::Clip); q[0] = -6; q[1] = soft;
        float a[4] = { 0.01f, -0.02f, 0.04f, -0.04f }, b[4] = { 0.01f, -0.02f, 0.04f, -0.04f };   // below the knee: t = ceiling x (1 - 0.9 x softness) >= 0.05
        SlotState s2; process (s2, BlockType::Clip, q.data(), 48000, a, b, 4);
        CHECK (a[0] == 0.01f && a[3] == -0.04f);
    }
}

TEST (dsp, saturation_small_signal_gain_and_bound)
{
    CHECK (std::abs (softSat (0.001f) - 0.001f) < 1e-7f);
    float maxErr = 0; for (float x = -3; x <= 3; x += 0.001f) maxErr = std::max (maxErr, std::abs (softSat (x) - std::tanh (x)));
    sdt::note ("softSatMaxErrVsTanh", maxErr);
    CHECK (maxErr < 0.03f);
    auto p = defaults (BlockType::Sat); p[0] = 24; p[2] = 0;
    SlotState st; float L[512], R[512]; for (int i = 0; i < 512; ++i) L[i] = R[i] = 5 * std::sin ((float) i * 0.05f);
    process (st, BlockType::Sat, p.data(), 48000, L, R, 512);
    for (float x : L) CHECK (std::abs (x) <= 1.0f);
}

TEST (dsp, transient_shaper_boosts_attacks_and_cuts_sustain)
{
    auto make = [] (float atk, float sus)
    {
        auto p = defaults (BlockType::Transient); p[0] = atk; p[1] = sus;
        SlotState st; std::vector<float> L (48000), R;
        for (int i = 0; i < 48000; ++i) { const int t = i % 12000; L[(size_t) i] = (float) (0.5 * std::exp (-t / 2400.0) * std::sin (i * 0.3)); }
        R = L;
        for (int i = 0; i < 48000; i += 64) process (st, BlockType::Transient, p.data(), 48000, L.data() + i, R.data() + i, 64);
        double early = 0, late = 0; for (int i = 12000; i < 12000 + 480; ++i) early += L[(size_t) i] * L[(size_t) i];
        for (int i = 12000 + 4800; i < 12000 + 9600; ++i) late += L[(size_t) i] * L[(size_t) i];
        return std::make_pair (early, late);
    };
    const auto n = make (0, 0), a = make (100, 0), s = make (0, -100);
    CHECK (a.first > n.first * 1.3);    // attacks louder
    CHECK (s.second < n.second * 0.8);  // sustain quieter
    CHECK (std::abs (n.first - make (0, 0).first) < 1e-12);
}

TEST (dsp, blocks_sleep_on_silence_and_wake)
{
    for (int t = 1; t <= (int) BlockType::Limiter; ++t)
    {
        auto p = defaults ((BlockType) t); SlotState st;
        float L[64] = {}, R[64] = {};
        bool ran = true; for (int b = 0; b < 4; ++b) ran = process (st, (BlockType) t, p.data(), 48000, L, R, 64);
        CHECK_MSG (! ran && st.asleep, blockTypeName ((BlockType) t));
        L[3] = 0.5f; CHECK (process (st, (BlockType) t, p.data(), 48000, L, R, 64)); CHECK (! st.asleep);
    }
}

TEST (dsp, voice_filter_svf_cutoff_response)
{
    const double fs = 48000;
    for (bool hp : { false, true })
    {
        const auto c = svfCoeffs (fs, 1000, 0, hp);
        auto meas = [&] (double f)
        {
            float a = 0, b = 0; double e = 0; const int n = 48000;
            for (int i = 0; i < n; ++i) { const float y = svfTick (c, (float) std::sin (2 * 3.14159265358979 * f * i / fs), a, b); if (i >= n / 2) e += (double) y * y; }
            return 10 * std::log10 (e / (n / 2) * 2);
        };
        CHECK (std::abs (meas (1000) + 3.01) < 0.1);                 // Butterworth: -3 dB at the cutoff
        CHECK (hp ? meas (100) < -38 : meas (10000) < -38);           // 12 dB/oct: ~-40 dB a decade away
        CHECK (std::abs (hp ? meas (12000) : meas (50)) < 0.1);       // passband flat
    }
}
