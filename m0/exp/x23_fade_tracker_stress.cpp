// X-23 (GPT-M0-06): fade-tracker worst-case stress, with a bounded budget and safe degradation.
// Throwaway cloud experiment; CPU numbers are indicative only (shared VM). Production re-test required.
//
// Design under test
//   - Voices render with 8-tap windowed sinc at a per-voice rate (pitch), stereo sources.
//   - A stolen/choked voice becomes a FADE TRACKER: same render code, gain ramps 1 -> 0 over 5 ms, follows pitch.
//   - Capacity 512 trackers per instance (preallocated).
//   - BUDGET: at most B tracker-samples of work per callback (B = kBudgetVoices * blockSize, i.e. the cost of
//     kBudgetVoices extra voices). When the work would exceed B, the oldest trackers are DEGRADED: their remaining
//     ramp is compressed to finish inside the current block (a shorter fade, never a jump to zero).
//   - If capacity is exhausted: the new steal gets a 1-block compressed fade immediately (still a ramp).
//   - Hard cut only if a block has zero samples (never happens with n >= 1).
// Reference: identical engine with unlimited capacity and no budget (ideal 5 ms fades).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <random>
#include <vector>
#include <cstdlib>

static FILE* G = nullptr;
static void P (const char* f, ...) { va_list a; va_start (a, f); vprintf (f, a); va_end (a); va_start (a, f); if (G) vfprintf (G, f, a); va_end (a); fflush (stdout); }

static constexpr int TAPS = 8, PH = 512;
static float sincTab[PH + 1][TAPS];
static void buildSinc() { for (int p = 0; p <= PH; ++p) for (int t = 0; t < TAPS; ++t) { double x = (t - 3) - (double) p / PH; double s = std::fabs (x) < 1e-9 ? 1 : std::sin (M_PI * x) / (M_PI * x); sincTab[p][t] = (float) (s * 0.5 * (1 + std::cos (M_PI * x / 4))); } }

struct Src { std::vector<float> l, r; int len; };
static Src mk (int sr, unsigned seed)
{
    Src s; s.len = sr; s.l.resize (s.len + TAPS); s.r.resize (s.len + TAPS); std::mt19937 g (seed); std::normal_distribution<float> nd (0, 1);
    for (int i = 0; i < s.len; ++i) { double t = (double) i / sr, e = std::exp (-t / 0.3); s.l[i] = (float) (e * (0.5 * nd (g) + 0.5 * std::sin (2 * M_PI * 60 * t))); s.r[i] = (float) (e * (0.5 * nd (g) + 0.5 * std::sin (2 * M_PI * 61 * t))); }
    return s;
}

struct V { const Src* s = nullptr; double pos = 0, rate = 1; int pad = 0; bool on = false; float g = 1, dg = 0; int left = 0; long long age = 0; };

static inline void render (V& v, float* L, float* R, int n, double bend)
{
    const Src& s = *v.s; double pos = v.pos, inc = v.rate * bend; float g = v.g;
    for (int i = 0; i < n; ++i)
    {
        int ip = (int) pos; if (ip >= s.len - 1) { v.on = false; break; }
        const float* k = sincTab[(int) ((pos - ip) * PH)]; float a = 0, b = 0; int base = ip - 3;
        for (int t = 0; t < TAPS; ++t) { int j = base + t; if (j < 0) continue; a += s.l[j] * k[t]; b += s.r[j] * k[t]; }
        L[i] += a * g; R[i] += b * g; g += v.dg; pos += inc;
    }
    v.pos = pos; v.g = g;
}

struct Engine
{
    int sr, nVoices, cap, budgetVoices; bool ideal; double fadeSamples;
    std::vector<V> voices, trk, ovf; std::vector<float> L, R; long long ageC = 0;
    long long steals = 0, degraded = 0, capHits = 0, maxActiveTrk = 0;
    Engine (int sr_, int maxBlock, int nv, int cap_, int budget, bool ideal_) : sr (sr_), nVoices (nv), cap (cap_), budgetVoices (budget), ideal (ideal_)
    { fadeSamples = 0.005 * sr; voices.resize (nv); trk.resize (ideal ? 1 << 16 : cap); ovf.resize (1024); L.assign (maxBlock, 0); R.assign (maxBlock, 0); }

    void steal (V& v, int blockN)
    {
        ++steals; int slot = -1;
        for (int k = 0; k < (int) trk.size(); ++k) if (! trk[k].on) { slot = k; break; }
        V t = v; t.left = (int) fadeSamples; t.dg = -t.g / (float) fadeSamples; t.age = ++ageC;
        if (slot < 0)
        {   // capacity exhausted: this fade gets a short ramp (D samples) in an overflow list rendered this block – still a ramp, never a jump
            ++capHits; const int D = std::max (8, (int) (0.0005 * sr)); t.left = D; t.dg = -t.g / (float) D; t.on = true;
            for (auto& o : ovf) if (! o.on) { o = t; v.on = false; return; }
            v.on = false; return;   // overflow list full too: hard cut (counted via capHits; never reached in these tests)
        }
        trk[slot] = t; trk[slot].on = true; v.on = false;
    }
    void noteOn (int pad, const Src* s, double rate, int blockN)
    {
        for (auto& v : voices) if (v.on && v.pad == pad) steal (v, blockN);         // per-pad limit 1: worst case
        for (auto& v : voices) if (! v.on) { v = V { s, 0, rate, pad, true, 1, 0, 0, 0 }; return; }
        // pool full: steal oldest voice
        V* o = &voices[0]; for (auto& v : voices) if (v.age < o->age) o = &v; steal (*o, blockN); *o = V { s, 0, rate, pad, true, 1, 0, 0, 0 };
    }
    void process (int n, double bend)
    {
        std::fill_n (L.data(), n, 0.f); std::fill_n (R.data(), n, 0.f);
        for (auto& v : voices) if (v.on) render (v, L.data(), R.data(), n, bend);
        // budget: total tracker work this block
        long long act = 0, work = 0; for (auto& t : trk) if (t.on) { ++act; work += std::min (n, t.left); }
        maxActiveTrk = std::max (maxActiveTrk, act);
        const long long B = (long long) budgetVoices * n;
        if (! ideal && work > B)
        {   // degrade oldest first: compress their remaining ramp into this block
            // compress the oldest fades to a short ramp of D samples (0.5 ms, at least 8) so this block's work drops
            const int D = std::min (n, std::max (8, (int) (0.0005 * sr)));
            std::vector<V*> ord; for (auto& t : trk) if (t.on && t.left > D) ord.push_back (&t);
            std::sort (ord.begin(), ord.end(), [] (V* a, V* b) { return a->age < b->age; });
            for (V* t : ord) { if (work <= B) break; work -= std::min (n, t->left) - D; t->left = D; t->dg = -t->g / (float) D; ++degraded; }
        }
        for (auto& t : ovf) if (t.on) { const int k = std::min (n, t.left); render (t, L.data(), R.data(), k, bend); t.left -= k; if (t.left <= 0) t.on = false; }
        for (auto& t : trk)
        {
            if (! t.on) continue;
            const int k = std::min (n, t.left); render (t, L.data(), R.data(), k, bend); t.left -= k; if (t.left <= 0) t.on = false;
        }
    }
};

struct Result { double p50, p999, maxUs, period; long long miss, steals, degraded, capHits, maxTrk; double errDb, maxStep; };

static Result run (int sr, int block, int stealsPerBurst, int burstEveryBlocks, int instances, double bendDepth, bool ideal, int cap, int budget,
                   std::vector<float>* outCapture, const std::vector<Src>& srcs)
{
    std::vector<Engine> eng; for (int i = 0; i < instances; ++i) eng.emplace_back (sr, block, 128, cap, budget, ideal);
    const int blocks = std::max (400, (int) (2.0 * sr / block)); std::vector<double> t; t.reserve (blocks);
    long long miss = 0; const double period = 1e6 * block / sr;
    for (int i = 0; i < instances; ++i) for (int p = 0; p < 128; ++p) eng[i].noteOn (p, &srcs[p % srcs.size()], 0.8 + 0.01 * (p % 40), block);
    double prev = 0, maxStep = 0;
    for (int b = 0; b < blocks; ++b)
    {
        const double bend = 1.0 + bendDepth * std::sin (2 * M_PI * 40.0 * b * block / sr);
        auto t0 = std::chrono::steady_clock::now();
        for (auto& e : eng)
        {
            if (b >= 10 && (b - 10) % burstEveryBlocks == 0) for (int k = 0; k < stealsPerBurst; ++k) e.noteOn (k % 128, &srcs[(k + b) % srcs.size()], 0.8 + 0.01 * (k % 40), block);
            e.process (block, bend);
        }
        double us = std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t0).count(); t.push_back (us); if (us > period) ++miss;
        if (outCapture) for (int i = 0; i < block; ++i) { float x = eng[0].L[i]; outCapture->push_back (x); maxStep = std::max (maxStep, (double) std::fabs (x - prev)); prev = x; }
    }
    std::sort (t.begin(), t.end());
    Result r {}; r.p50 = t[t.size() / 2]; r.p999 = t[std::min (t.size() - 1, (size_t) (0.999 * t.size()))]; r.maxUs = t.back(); r.period = period; r.miss = miss;
    r.steals = eng[0].steals; r.degraded = eng[0].degraded; r.capHits = eng[0].capHits; r.maxTrk = eng[0].maxActiveTrk; r.maxStep = maxStep;
    return r;
}

int main()
{
    buildSinc(); G = fopen (getenv ("X23_QONLY") ? "x23_quality.log" : "x23_fade_tracker_stress.log", "w");
    P ("X-23 fade-tracker stress (cloud VM, single thread, -O2; indicative). 128-voice pool, per-pad limit 1, 5 ms fades, Sinc8, stereo, pitched.\n");
    P ("Budget = tracker work allowed per callback, in 'voice equivalents' (budget x block samples). Degradation = compress oldest fades into the current block.\n\n");
    const int BUDGET = 64, CAP = 512;
    if (! getenv ("X23_QONLY")) for (int sr : { 44100, 48000, 96000 })
    {
        std::vector<Src> srcs; for (int k = 0; k < 16; ++k) srcs.push_back (mk (sr, 7 + k));
        for (int block : { 32, 64, 128, 512 })
        {
            struct S { const char* name; int steals, every, inst; double bend; } sc[] = {
                { "single burst 32", 32, 1 << 30, 1, 0.0 }, { "single burst 64", 64, 1 << 30, 1, 0.0 }, { "single burst 128", 128, 1 << 30, 1, 0.0 },
                { "32 steals EVERY block (sustained)", 32, 1, 1, 0.0 }, { "128 steals every block (exhaustion)", 128, 1, 1, 0.0 },
                { "32 every block + pitch-bend +/-12%", 32, 1, 1, 0.12 }, { "4 instances x 32 every block", 32, 1, 4, 0.0 },
            };
            for (auto& s : sc)
            {
                if (s.inst == 4 && sr != 48000) continue;
                auto rb = run (sr, block, s.steals, s.every, s.inst, s.bend, false, CAP, BUDGET, nullptr, srcs);
                P ("sr=%5d blk=%3d %-38s p50=%7.1fus p99.9=%7.1fus max=%7.1fus (%5.1f%% of %6.0fus) miss=%lld | steals=%lld maxTrk=%lld degraded=%lld capHits=%lld\n",
                   sr, block, s.name, rb.p50, rb.p999, rb.maxUs, 100 * rb.maxUs / rb.period, rb.period, rb.miss, rb.steals, rb.maxTrk, rb.degraded, rb.capHits);
            }
        }
    }
    // Quality: budgeted vs ideal on the worst sustained case, 48 kHz / 64
    if (! getenv ("X23_QONLY")) {
        std::vector<Src> srcs; for (int k = 0; k < 16; ++k) srcs.push_back (mk (48000, 7 + k));
        for (int budget : { 16, 32, 64, 128 })
        {
            std::vector<float> a, b;
            run (48000, 64, 128, 1, 1, 0.0, true, CAP, budget, &a, srcs);
            auto r = run (48000, 64, 128, 1, 1, 0.0, false, CAP, budget, &b, srcs);
            double e = 0, ref = 0; for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) { e += (a[i] - b[i]) * (a[i] - b[i]); ref += a[i] * a[i]; }
            P ("QUALITY 48k/64 128 steals every block, budget=%3d: deviation from ideal fades %.1f dB, degraded=%lld, max sample step budgeted=%.3f\n",
               budget, 10 * std::log10 ((e + 1e-30) / (ref + 1e-30)), r.degraded, r.maxStep);
        }
    }
    // Quality for realistic bursts (one burst of N simultaneous steals), budget 64, vs ideal unlimited fades
    {
        std::vector<Src> srcs; for (int k = 0; k < 16; ++k) srcs.push_back (mk (48000, 7 + k));
        for (int block : { 32, 64, 512 }) for (int n : { 32, 64, 128 })
        {
            std::vector<float> a, b;
            run (48000, block, n, 1 << 30, 1, 0.0, true, CAP, 64, &a, srcs);
            auto r = run (48000, block, n, 1 << 30, 1, 0.0, false, CAP, 64, &b, srcs);
            double e = 0, ref = 0; for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) { e += (a[i] - b[i]) * (a[i] - b[i]); ref += a[i] * a[i]; }
            P ("QUALITY-BURST 48k blk=%3d burst=%3d budget=64: deviation from ideal %.1f dB, fades shortened to 0.5 ms: %lld of %lld\n",
               block, n, 10 * std::log10 ((e + 1e-30) / (ref + 1e-30)), r.degraded, r.steals);
        }
    }
    fclose (G);
}
