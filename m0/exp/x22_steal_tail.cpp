// X-22 (GPT follow-up to X-16/X-19): pre-rendered steal tail vs fade pool.
// 1) Worst-case callback CPU when many voices are stolen in the same block / every block.
// 2) Behaviour: tail == ideal continuing fade under level automation, routing change, stereo sources,
//    fixed pitch, pitch-bend during the fade, nonlinear pad FX, and many overlapping fades (accumulation,
//    no clipping/NaN/discontinuity). Throwaway; cloud CPU numbers are indicative only.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>
#include <algorithm>
#include <cstdlib>

static constexpr int TAPS = 8;                  // Sinc8 (same order of cost as the probe's default interpolator)
static constexpr int PHASES = 512;
static float sincTab[PHASES + 1][TAPS];
static void buildSinc() {
    for (int p = 0; p <= PHASES; ++p) {
        double frac = (double) p / PHASES;
        for (int t = 0; t < TAPS; ++t) {
            double x = (t - (TAPS / 2 - 1)) - frac;
            double s = std::fabs(x) < 1e-9 ? 1.0 : std::sin(M_PI * x) / (M_PI * x);
            double w = 0.5 * (1 + std::cos(M_PI * x / (TAPS / 2)));
            sincTab[p][t] = (float) (s * w);
        }
    }
}

struct Source { std::vector<float> l, r; int len; };
static Source makeSource(int sr, int kind, unsigned seed) {
    Source s; s.len = sr * 2; s.l.resize(s.len + TAPS); s.r.resize(s.len + TAPS);
    std::mt19937 g(seed); std::normal_distribution<float> nd(0, 1);
    for (int i = 0; i < s.len; ++i) {
        double t = (double) i / sr, e = std::exp(-t / (kind == 0 ? 0.6 : 0.1));
        double a = kind == 0 ? std::sin(2 * M_PI * (45 + 90 * std::exp(-t / 0.02)) * t) : 0.5 * nd(g) + 0.4 * std::sin(2 * M_PI * 190 * t);
        double b = kind == 0 ? std::sin(2 * M_PI * (45 + 90 * std::exp(-t / 0.02)) * t + 0.3) : 0.5 * nd(g) + 0.4 * std::sin(2 * M_PI * 210 * t);
        s.l[i] = (float) (0.9 * a * e); s.r[i] = (float) (0.9 * b * e);   // genuinely different L/R
    }
    return s;
}

#include <cstdarg>
static FILE* G_LOG = nullptr;
static void P(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); va_start(a, f); if (G_LOG) vfprintf(G_LOG, f, a); va_end(a); fflush(stdout); }
struct Voice { const Source* src = nullptr; double pos = 0, rate = 1; bool active = false; int fadeLeft = 0; int pad = 0; };

// Render n samples of voice v into (L,R) starting gain g0, per-sample step dg; rate may be modulated by bend.
static inline void renderVoice(Voice& v, float* L, float* R, int n, float g0, float dg, double rateMul) {
    const Source& s = *v.src; double pos = v.pos, inc = v.rate * rateMul; float g = g0;
    for (int i = 0; i < n; ++i) {
        int ip = (int) pos; if (ip >= s.len - 1) { v.active = false; break; }
        int ph = (int) ((pos - ip) * PHASES); const float* k = sincTab[ph];
        float al = 0, ar = 0; int base = ip - (TAPS / 2 - 1);
        for (int t = 0; t < TAPS; ++t) { int j = base + t; if (j < 0) continue; al += s.l[j] * k[t]; ar += s.r[j] * k[t]; }
        L[i] += al * g; R[i] += ar * g; g += dg; pos += inc;
    }
    v.pos = pos;
}

struct Engine {
    int sr, maxBlock, F, nPads, nVoices, pool; bool tailMode;
    std::vector<Voice> voices; std::vector<std::vector<float>> tailL, tailR; int tailLen; long long now = 0;
    std::vector<std::vector<float>> busL, busR; int poolExhausted = 0, steals = 0;
    Engine(int sr_, int mb, int pads, int nv, int pool_, bool tail) : sr(sr_), maxBlock(mb), F(sr_ * 5 / 1000), nPads(pads), nVoices(nv), pool(pool_), tailMode(tail) {
        voices.resize(nv + (tail ? 0 : pool_));
        tailLen = 1; while (tailLen < F + mb) tailLen <<= 1;
        tailL.assign(pads, std::vector<float>(tailLen, 0)); tailR = tailL;
        busL.assign(pads, std::vector<float>(mb, 0)); busR = busL;
    }
    // steal: voice in slot vi on pad p stops; returns slot to reuse
    void steal(int vi, double rateMul) {
        Voice& v = voices[vi]; ++steals;
        if (tailMode) {
            // render the whole 5 ms fade now into the pad's tail ring (pre pad-FX), accumulating
            static thread_local std::vector<float> tl, tr; tl.assign(F, 0); tr.assign(F, 0);
            renderVoice(v, tl.data(), tr.data(), F, 1.0f, -1.0f / F, rateMul);
            int m = tailLen - 1; long long w = now;   // starts at the stolen voice's current position (block start)
            auto& TL = tailL[v.pad]; auto& TR = tailR[v.pad];
            for (int i = 0; i < F; ++i) { TL[(w + i) & m] += tl[i]; TR[(w + i) & m] += tr[i]; }
            v.active = false;
        } else {
            int slot = -1;
            for (int k = nVoices; k < (int) voices.size(); ++k) if (!voices[k].active) { slot = k; break; }
            if (slot < 0) { ++poolExhausted; v.active = false; return; }       // pool exhausted -> hard cut
            voices[slot] = v; voices[slot].fadeLeft = F; v.active = false;
        }
    }
    void noteOn(int pad, const Source* s, double rate, double rateMul) {
        // per-pad limit 1 (worst case: every retrigger steals the previous voice on that pad)
        for (int k = 0; k < nVoices; ++k) if (voices[k].active && voices[k].pad == pad) steal(k, rateMul);
        for (int k = 0; k < nVoices; ++k) if (!voices[k].active) { voices[k] = Voice{ s, 0, rate, true, 0, pad }; return; }
        steal(0, rateMul); voices[0] = Voice{ s, 0, rate, true, 0, pad };
    }
    void process(int n, double rateMul) {
        for (int p = 0; p < nPads; ++p) { std::fill(busL[p].begin(), busL[p].begin() + n, 0.f); std::fill(busR[p].begin(), busR[p].begin() + n, 0.f); }
        for (auto& v : voices) {
            if (!v.active) continue;
            if (v.fadeLeft > 0) {
                int k = std::min(n, v.fadeLeft); float g0 = (float) v.fadeLeft / F;
                renderVoice(v, busL[v.pad].data(), busR[v.pad].data(), k, g0, -1.0f / F, rateMul);
                v.fadeLeft -= k; if (v.fadeLeft == 0) v.active = false;
            } else renderVoice(v, busL[v.pad].data(), busR[v.pad].data(), n, 1.0f, 0.0f, rateMul);
        }
        if (tailMode) {
            int m = tailLen - 1;
            for (int p = 0; p < nPads; ++p) for (int i = 0; i < n; ++i) {
                long long idx = (now + i) & m; busL[p][i] += tailL[p][idx]; busR[p][i] += tailR[p][idx]; tailL[p][idx] = 0; tailR[p][idx] = 0;
            }
        }
        now += n;
    }
};

// ---------- Part 1: CPU ----------
static void cpuScenario(FILE* log, int sr, int block, int pads, int stealsPerBlock, bool tail, int pool, const std::vector<Source>& srcs) {
    Engine e(sr, block, pads, 64, pool, tail);
    std::mt19937 g(1);
    int blocks = std::max(200, sr * 4 / block);
    for (int p = 0; p < pads; ++p) e.noteOn(p, &srcs[p % srcs.size()], 0.75 + 0.5 * (p % 7) / 6.0, 1.0);   // pitched voices
    std::vector<double> t; t.reserve(blocks);
    for (int b = 0; b < blocks; ++b) {
        auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < stealsPerBlock; ++k) { int p = (b * stealsPerBlock + k) % pads; e.noteOn(p, &srcs[p % srcs.size()], 0.75 + 0.5 * (p % 7) / 6.0, 1.0); }
        e.process(block, 1.0);
        t.push_back(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count());
    }
    std::sort(t.begin(), t.end()); double budget = 1e6 * block / sr;
    auto q = [&](double f) { return t[(size_t) std::min<double>(t.size() - 1, f * t.size())]; };
    P("CPU sr=%d block=%d pads=%d steals/block=%d mode=%s pool=%d  p50=%.1fus p99=%.1fus max=%.1fus  max%%budget=%.1f  poolExhausted=%d\n",
            sr, block, pads, stealsPerBlock, tail ? "TAIL" : "POOL", tail ? 0 : pool, q(.5), q(.99), t.back(), 100 * t.back() / budget, e.poolExhausted);
}

// ---------- Part 2: behaviour ----------
// Final output = pad FX(bus) * level(t) routed to out[route(p,t)]. Compare TAIL engine vs ideal (POOL with huge pool).
struct PadPost { double drive; };
static double compare(FILE* log, const char* name, int sr, int block, bool automation, bool routingChange, bool nonlinFX, double bendDepth,
                      int retriggerEverySamples, int pads, const std::vector<Source>& srcs) {
    Engine A(sr, block, pads, 64, 1 << 16, false), B(sr, block, pads, 64, 0, true);
    int total = sr / 2; std::vector<float> outA(total * 4, 0), outB(total * 4, 0);   // 2 stereo outputs
    double peakA = 0, peakB = 0, err = 0, ref = 0; bool nan = false; double maxJump = 0;
    long long nextHit = 0; int hitPad = 0;
    for (int pos = 0; pos < total; pos += block) {
        int n = std::min(block, total - pos);
        double bend = 1.0 + bendDepth * std::sin(2 * M_PI * 40.0 * pos / sr);    // fast pitch-bend sweep
        while (nextHit < pos + n) {                 // hits quantised to block start (both engines see identical events)
            for (int p = 0; p < pads; ++p) { A.noteOn(p, &srcs[(p + hitPad) % srcs.size()], 0.8 + 0.1 * p, bend); B.noteOn(p, &srcs[(p + hitPad) % srcs.size()], 0.8 + 0.1 * p, bend); }
            ++hitPad; nextHit += retriggerEverySamples;
        }
        A.process(n, bend); B.process(n, bend);
        for (int i = 0; i < n; ++i) {
            long long t = pos + i;
            double lvl = automation ? 0.5 + 0.5 * std::sin(2 * M_PI * 30.0 * t / sr) : 1.0;
            for (int p = 0; p < pads; ++p) {
                int route = routingChange ? ((t / (sr / 50)) + p) % 2 : p % 2;          // output switches every 20 ms
                auto fx = [&](float x) { return nonlinFX ? std::tanh(3.0 * x) : (double) x; };
                double aL = fx(A.busL[p][i]) * lvl, aR = fx(A.busR[p][i]) * lvl, bL = fx(B.busL[p][i]) * lvl, bR = fx(B.busR[p][i]) * lvl;
                outA[(t * 2 + route) * 2] += aL; outA[(t * 2 + route) * 2 + 1] += aR;
                outB[(t * 2 + route) * 2] += bL; outB[(t * 2 + route) * 2 + 1] += bR;
            }
        }
    }
    for (size_t i = 0; i < outA.size(); ++i) {
        double a = outA[i], b = outB[i]; if (!std::isfinite(b)) nan = true;
        err += (a - b) * (a - b); ref += a * a; peakA = std::max(peakA, std::fabs(a)); peakB = std::max(peakB, std::fabs(b));
        if (i >= 4) maxJump = std::max(maxJump, (double) (std::fabs(outB[i] - outB[i - 4]) - std::fabs(outA[i] - outA[i - 4])));
    }
    double db = 10 * std::log10((err + 1e-30) / (ref + 1e-30));
    if (A.poolExhausted) P("  (reference pool exhausted %d times – reference invalid)\n", A.poolExhausted);
    P("BEHAV %-44s sr=%d block=%d  err=%.1f dB  peakIdeal=%.3f peakTail=%.3f  extraSampleJump=%.2e  nan=%d  steals=%d\n",
            name, sr, block, db, peakA, peakB, maxJump, (int) nan, B.steals);
    return db;
}


// ---------- Part 3: isolated burst cost (median over many bursts; less sensitive to cloud preemption) ----------
static void burst(int sr, int block, int k, bool tail, int pool, const std::vector<Source>& srcs) {
    std::vector<double> burstT, quietT;
    for (int rep = 0; rep < 41; ++rep) {
        Engine e(sr, block, 32, 64, pool, tail);
        for (int p = 0; p < 32; ++p) e.noteOn(p, &srcs[p % srcs.size()], 0.75 + 0.5 * (p % 7) / 6.0, 1.0);
        for (int b = 0; b < 20; ++b) {
            auto t0 = std::chrono::steady_clock::now();
            if (b == 10) for (int j = 0; j < k; ++j) e.noteOn(j % 32, &srcs[j % srcs.size()], 0.75 + 0.5 * (j % 7) / 6.0, 1.0);
            e.process(block, 1.0);
            double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
            if (b == 10) burstT.push_back(us); else if (b == 9) quietT.push_back(us);
        }
    }
    std::sort(burstT.begin(), burstT.end()); std::sort(quietT.begin(), quietT.end());
    double budget = 1e6 * block / sr;
    P("BURST sr=%d block=%d steals=%d mode=%s pool=%d  quietBlock=%.1fus  burstBlock(median of 41)=%.1fus = %.1f%% of budget\n",
      sr, block, k, tail ? "TAIL" : "CURSOR", pool, quietT[20], burstT[20], 100 * burstT[20] / budget);
}
int main() {
    buildSinc(); FILE* log = fopen("x22_steal_tail.log", "w"); G_LOG = log;
    P("X-22 pre-rendered steal tail vs fade pool (cloud CPU, single thread, -O2; indicative only)\n");
    for (int sr : { 48000, 96000 }) {
        std::vector<Source> srcs; for (int k = 0; k < 8; ++k) srcs.push_back(makeSource(sr, k % 2, 10 + k));
        for (int block : { 32, 64, 128, 512 }) for (int k : { 8, 32 }) { burst(sr, block, k, true, 0, srcs); burst(sr, block, k, false, 512, srcs); }
    }
    if (getenv("X22_BURST_ONLY")) { fclose(log); return 0; }
    for (int sr : { 48000, 96000 }) {
        std::vector<Source> srcs; for (int k = 0; k < 8; ++k) srcs.push_back(makeSource(sr, k % 2, 10 + k));
        for (int block : { 32, 128, 512 }) for (int spb : { 0, 8, 32 }) for (int mode = 0; mode < 3; ++mode) {
            bool tail = mode == 2; int pool = mode == 0 ? 16 : 64;
            cpuScenario(log, sr, block, 32, spb, tail, pool, srcs);
        }
    }
    for (int sr : { 44100, 48000, 96000 }) {
        std::vector<Source> srcs; for (int k = 0; k < 8; ++k) srcs.push_back(makeSource(sr, k % 2, 10 + k));
        for (int block : { 32, 117, 512 }) {
            struct C { const char* n; bool au, rc, nl; double bend; int every; } cs[] = {
                { "stereo, fixed pitch", false, false, false, 0.0, sr / 20 },
                { "level automation 30 Hz", true, false, false, 0.0, sr / 20 },
                { "routing change every 20 ms", false, true, false, 0.0, sr / 20 },
                { "nonlinear pad FX (tanh x3)", false, false, true, 0.0, sr / 20 },
                { "all of the above", true, true, true, 0.0, sr / 20 },
                { "overlap: retrigger every 1 ms (5 fades)", true, true, true, 0.0, sr / 1000 },
                { "overlap: retrigger every sample (stress)", false, false, false, 0.0, 1 },
                { "pitch-bend 40 Hz +/-2% during fade", false, false, false, 0.02, sr / 20 },
                { "pitch-bend 40 Hz +/-12% during fade", false, false, false, 0.12, sr / 20 },
            };
            for (auto& c : cs) compare(log, c.n, sr, block, c.au, c.rc, c.nl, c.bend, c.every, 8, srcs);
        }
    }
    fclose(log);
}
