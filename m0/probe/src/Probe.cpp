// DuduProbe – THROWAWAY test plugin for Sampler Dudu M0 experiments. Not product code.
// Logs to %USERPROFILE%\Documents\SamplerDudu-M0\logs\<product>_<instance>.log
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include <array>
#include <cmath>

#ifndef PROBE_VARIANT
 #define PROBE_VARIANT 0
#endif

namespace {
constexpr int kPads = 32, kVoices = 64, kSrcLen = 88200, kLayers = 4;

struct Ev { int type; int64_t a, b, c, d, e; double f; double g = -1.0; };   // generic event for the log FIFO
enum { EV_NOTE = 1, EV_NOTEOFF, EV_CC, EV_JUMP, EV_BYPASS_BLOCK, EV_BLOCKSIZE, EV_OFFLINE, EV_PB, EV_AT, EV_STEAL_CUT, EV_PARAM };

// Whole-run timing statistics (GPT-M0-08): lock-free histograms written by the audio thread with relaxed atomics,
// read by the timer thread as snapshots. No records can be overwritten or lost; percentiles cover the whole run.
struct TimingStats
{
    static constexpr int kLin = 4096, kCoarse = 960, kBins = kLin + kCoarse;      // 1 us bins to 4096 us, then 64 us bins to ~65 ms
    std::array<std::atomic<uint32_t>, kBins + 1> bins {};
    std::atomic<uint64_t> calls { 0 }, misses { 0 }; std::atomic<uint32_t> maxUs10 { 0 };
    static int binOf (double us) { if (us < kLin) return (int) us; const int b = kLin + (int) ((us - kLin) / 64.0); return b < kBins ? b : kBins; }
    static double binTop (int b) { return b < kLin ? b + 1.0 : kLin + (b - kLin + 1) * 64.0; }
    void add (double us, double periodUs)
    {
        bins[(size_t) binOf (us)].fetch_add (1, std::memory_order_relaxed); calls.fetch_add (1, std::memory_order_relaxed);
        if (periodUs > 0 && us > periodUs) misses.fetch_add (1, std::memory_order_relaxed);
        const auto v = (uint32_t) (us * 10.0); auto m = maxUs10.load (std::memory_order_relaxed);
        while (v > m && ! maxUs10.compare_exchange_weak (m, v, std::memory_order_relaxed)) {}
    }
    // percentiles over a snapshot (or a difference of snapshots)
    static double pct (const std::vector<uint32_t>& h, uint64_t total, double f)
    {
        if (total == 0) return 0.0; const auto target = (uint64_t) std::ceil (f * (double) total); uint64_t acc = 0;
        for (size_t b = 0; b < h.size(); ++b) { acc += h[b]; if (acc >= target) return binTop ((int) b); }
        return binTop ((int) h.size() - 1);
    }
    std::vector<uint32_t> snapshot() const { std::vector<uint32_t> v (bins.size()); for (size_t i = 0; i < bins.size(); ++i) v[i] = bins[i].load (std::memory_order_relaxed); return v; }
};

uint64_t mix64 (uint64_t x) { x ^= x >> 33; x *= 0xff51afd7ed558ccdULL; x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ULL; x ^= x >> 33; return x; }

juce::File logDir() { return juce::File (juce::SystemStats::getEnvironmentVariable ("USERPROFILE", "C:\\Users\\Public")).getChildFile ("Documents").getChildFile ("SamplerDudu-M0").getChildFile ("logs"); }  // not userDocumentsDirectory: that follows OneDrive redirection
}

class Probe : public juce::AudioProcessor, private juce::Timer
{
public:
    Probe() : AudioProcessor (makeBuses())
    {
        instanceId = juce::Uuid().toString().substring (0, 8);
       #if PROBE_BENCH
        addParameter (pInterp  = new juce::AudioParameterChoice ({ "interp", 1 }, "Interp", juce::StringArray { "Linear", "Hermite", "Sinc8", "Sinc16" }, 2));
        addParameter (pPadFx   = new juce::AudioParameterChoice ({ "padfx", 1 }, "PadFX", juce::StringArray { "Off", "Naive", "Optimised" }, 0));
        addParameter (pMulti   = new juce::AudioParameterBool   ({ "multiout", 1 }, "MultiOut", false));
        addParameter (pUsedAux = new juce::AudioParameterInt    ({ "usedaux", 1 }, "UsedAux", 0, 16, 0));
        addParameter (pStateKB = new juce::AudioParameterInt    ({ "statekb", 1 }, "StateKB", 0, 4096, 0));
        addParameter (pRandom  = new juce::AudioParameterChoice ({ "random", 1 }, "RandomMode", juce::StringArray { "Reproducible", "Free" }, 0));
        addParameter (pLevel   = new juce::AudioParameterFloat  ({ "level", 1 }, "Level", 0.0f, 1.0f, 0.5f));
       #else
        auto addP = [this] (const juce::String& id) { auto* p = new juce::AudioParameterFloat ({ id, 1 }, id, 0.0f, 1.0f, 0.5f); addParameter (p); compat.add (p); };
        #if PROBE_VARIANT == 1
         for (int i = 1; i <= 10; ++i) addP ("p" + juce::String (i).paddedLeft ('0', 2));
        #elif PROBE_VARIANT == 2
         for (int i = 1; i <= 10; ++i) addP ("p" + juce::String (i).paddedLeft ('0', 2));
         for (int i = 1; i <= 20; ++i) addP ("q" + juce::String (i).paddedLeft ('0', 2));
        #else
         for (int i = 1; i <= 4; ++i) addP ("p" + juce::String (i).paddedLeft ('0', 2));
         for (int i = 1; i <= 20; ++i) addP ("q" + juce::String (i).paddedLeft ('0', 2));
         for (int i = 5; i <= 10; ++i) addP ("p" + juce::String (i).paddedLeft ('0', 2));
        #endif
       #endif
        logDir().createDirectory();
        logFile = logDir().getChildFile (juce::String (PROBE_NAME).removeCharacters (" ") + "_" + instanceId + ".log");
        log ("CREATE product=" + juce::String (PROBE_NAME) + " variant=" + juce::String (PROBE_VARIANT) + " params=" + juce::String (getParameters().size())
             + " outBuses=" + juce::String (getBusCount (false)) + " ccEmu=" + juce::String (JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS));
        for (auto* p : getParameters()) log ("  PARAM index=" + juce::String (p->getParameterIndex()) + " name=" + p->getName (64));
        startTimer (500);
    }
    ~Probe() override { stopTimer(); drain(); logTotals(); log ("DESTROY"); }

    static BusesProperties makeBuses()
    {
        BusesProperties b;
        b = b.withOutput ("Main", juce::AudioChannelSet::stereo(), true);
        for (int i = 1; i <= PROBE_AUX; ++i) b = b.withOutput ("Aux " + juce::String (i), juce::AudioChannelSet::stereo(), true);
        return b;
    }
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        for (auto& s : l.outputBuses) if (s != juce::AudioChannelSet::stereo() && ! s.isDisabled()) return false;
        return true;
    }

    const juce::String getName() const override { return PROBE_NAME; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    bool hasEditor() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }

    void prepareToPlay (double sr, int maxBlock) override
    {
        rate = sr; maxBlockSize = maxBlock;
        if (src.empty())
        {
            src.resize ((size_t) kPads);
            for (int p = 0; p < kPads; ++p)
            {
                auto& s = src[(size_t) p]; s.resize ((size_t) kSrcLen * 2);
                juce::Random r (p + 1);
                for (int n = 0; n < kSrcLen; ++n) { float env = std::exp (-n / 20000.0f); s[(size_t) (2 * n)] = (r.nextFloat() - 0.5f) * env; s[(size_t) (2 * n + 1)] = (r.nextFloat() - 0.5f) * env; }
            }
            makeSinc (sinc8, 8); makeSinc (sinc16, 16);
        }
        scratchL.assign ((size_t) juce::jmax (maxBlock, 8192), 0.0f); scratchR = scratchL;
        for (int p = 0; p < kPads; ++p) { padL[(size_t) p].assign ((size_t) juce::jmax (maxBlock, 8192), 0.0f); padR[(size_t) p] = padL[(size_t) p]; padUsed[(size_t) p] = true; }
        for (auto& v : voices) v = {};
        for (auto& pf : padFx) pf = {};
        log ("PREPARE sr=" + juce::String (sr) + " maxBlock=" + juce::String (maxBlock) + " outCh=" + juce::String (getTotalNumOutputChannels())
             + " nonRealtime=" + juce::String ((int) isNonRealtime()));
        juce::String bs; for (int i = 0; i < getBusCount (false); ++i) bs << (getBus (false, i)->isEnabled() ? "1" : "0");
        log ("OUTPUT_BUSES_ENABLED " + bs);
    }
    void releaseResources() override { log ("RELEASE"); }

    void processBlockBypassed (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi) override
    {
        bypassBlocks++;
        for (auto m : midi) if (m.getMessage().isNoteOn()) push ({ EV_BYPASS_BLOCK, m.samplePosition, m.getMessage().getNoteNumber(), 0, 0, 0, 0.0 });
        for (auto& v : voices) v.active = false;    // probe policy: bypass kills voices (fade omitted in probe)
        buf.clear();
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi) override
    {
        juce::ScopedNoDenormals nd;
        const auto t0 = juce::Time::getHighResolutionTicks();
        const int n = buf.getNumSamples();
        // GPT-M0-01 evidence: wall-clock gap between successive real-time calls, as a multiple of the previous block's period
        if (! isNonRealtime() && lastCallTicks != 0 && lastN > 0)
        {
            const double gap = juce::Time::highResolutionTicksToSeconds (t0 - lastCallTicks), ratio = gap / ((double) lastN / rate);
            gapBins[(size_t) juce::jlimit (0, (int) gapBins.size() - 1, (int) (ratio * 4.0))].fetch_add (1, std::memory_order_relaxed);
            if (ratio > 2.0 && lastWasPlaying) gapsOver2WhilePlaying.fetch_add (1, std::memory_order_relaxed);
        }
        lastCallTicks = t0; lastN = n;
        buf.clear();
        processBlocks++;
        if (n != lastBlockSize) { push ({ EV_BLOCKSIZE, n, lastBlockSize, 0, 0, 0, 0.0 }); lastBlockSize = n; }
        const bool offline = isNonRealtime();
        if (offline != lastOffline) { push ({ EV_OFFLINE, offline ? 1 : 0, 0, 0, 0, 0, 0.0 }); lastOffline = offline; }

        // transport
        int64_t pos = -1; bool playing = false; double ppqBlock = -1.0, bpm = 120.0;
        if (auto* ph = getPlayHead())
            if (auto p = ph->getPosition())
            {
                playing = p->getIsPlaying();
                if (auto ts = p->getTimeInSamples()) pos = *ts;
                if (auto pq = p->getPpqPosition()) ppqBlock = *pq;
                if (auto b = p->getBpm()) bpm = *b;
                if (playing && pos >= 0 && expectedPos >= 0 && pos != expectedPos) push ({ EV_JUMP, expectedPos, pos, p->getIsLooping() ? 1 : 0, 0, 0, 0.0 });
                if (playing && pos >= 0 && (expectedPos < 0 || pos != expectedPos)) { rrCounter.fill (0); prevPick.fill (-1); prevBase.fill (-1); } // reset history at start/seek/loop jump
            }
        expectedPos = (playing && pos >= 0) ? pos + n : -1;
        lastWasPlaying = playing;

       #if ! PROBE_BENCH
        for (int i = 0; i < compat.size(); ++i)                   // X-02: log any parameter whose value moves
            if (std::abs (compat[i]->get() - lastCompat[(size_t) i]) > 1.0e-4f) { lastCompat[(size_t) i] = compat[i]->get(); push ({ EV_PARAM, i, (int64_t) (lastCompat[(size_t) i] * 1000), pos, 0, 0, 0.0 }); }
        for (auto m : midi) logMidi (m, pos);
        recordTime (t0, n);
        return;
       #else
        const int interp = pInterp->getIndex(); const int fx = pPadFx->getIndex(); const bool multi = pMulti->get(); const float lvl = pLevel->get();
        if (std::abs (lvl - lastLevel) > 1.0e-3f) { lastLevel = lvl; push ({ EV_PARAM, 99, (int64_t) (lvl * 1000), pos, 0, 0, 0.0 }); }
        int lastSample = 0;
        const bool toPads = fx > 0;
        if (toPads) for (int p = 0; p < kPads; ++p) { if (padUsed[(size_t) p]) { const auto z = (size_t) juce::jmax (n, maxBlockSize); std::fill_n (padL[(size_t) p].data(), juce::jmin (z, padL[(size_t) p].size()), 0.0f); std::fill_n (padR[(size_t) p].data(), juce::jmin (z, padR[(size_t) p].size()), 0.0f); } padUsed[(size_t) p] = false; }
        auto renderTo = [&] (int end) { renderVoices (buf, lastSample, end - lastSample, interp, multi, lvl, toPads); lastSample = end; };
        int sameSampleOrdinal = 0; int prevNoteSample = -1;
        for (auto m : midi)
        {
            const auto& msg = m.getMessage(); const int at = m.samplePosition;
            if (at > lastSample) renderTo (at);
            logMidi (m, pos);
            if (msg.isNoteOn())
            {
                const int pad = msg.getNoteNumber() - 36;
                if (pad < 0 || pad >= kPads) continue;
                sameSampleOrdinal = (at == prevNoteSample) ? sameSampleOrdinal + 1 : 0; prevNoteSample = at;
                const int64_t notePos = pos >= 0 ? pos + at : -1;
                // strict reproducible: pure function of (position, pad, ordinal); history-based no-repeat logged separately
                const uint64_t h = mix64 ((uint64_t) notePos * 0x9E3779B97F4A7C15ULL ^ ((uint64_t) pad << 48) ^ (uint64_t) sameSampleOrdinal);
                const int strict = notePos >= 0 ? (int) (h % kLayers) : -1;
                int base = strict, onm = strict;
                if (onm >= 0 && onm == prevBase[(size_t) pad]) onm = (onm + 1 + (int) ((h >> 20) % (kLayers - 1))) % kLayers;
                prevBase[(size_t) pad] = base;
                const int rr = rrCounter[(size_t) pad]++ % kLayers;
                const int freePick = (int) (freeRng.nextInt (kLayers));
                const int layer = pRandom->getIndex() == 0 ? (onm >= 0 ? onm : freePick) : freePick;
                const double notePpq = ppqBlock >= 0 ? ppqBlock + (double) at / rate * bpm / 60.0 : -1.0;
                push ({ EV_NOTE, notePos, pad, strict, onm, rr, (double) msg.getVelocity() * 1000 + layer, notePpq });
                startVoice (pad, msg.getFloatVelocity(), layer);
            }
        }
        renderTo (n);
        if (fx > 0) runPadFx (buf, n, fx, multi);
        recordTime (t0, n);
       #endif
    }

    void getStateInformation (juce::MemoryBlock& dest) override
    {
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        juce::String manifest = "DUDU-ROUTING-V1{\"instance\":\"" + instanceId + "\",\"outs\":[";
       #if PROBE_BENCH
        const int used = pMulti->get() ? pUsedAux->get() : 0;
        static const char* cols[] = { "#e4572e", "#29a3d1", "#9bc53d", "#f2b134", "#b07cc6", "#5bc0be", "#ff7aa2", "#c0c0c0" };
        for (int k = 0; k < used; ++k) manifest << (k ? "," : "") << "{\"ch\":" << (3 + 2 * k) << ",\"name\":\"Probe Aux " << (k + 1) << "\",\"color\":\"" << cols[k % 8] << "\"}";
       #endif
        manifest << "]}DUDU-END";
        juce::MemoryOutputStream os (dest, false);
        os.writeString ("DUDUPROBE1");
        os.writeString (manifest);
        os.writeInt (getParameters().size());
        for (auto* p : getParameters()) { os.writeString (p->getName (64)); os.writeFloat (p->getValue()); }
       #if PROBE_BENCH
        const int kb = pStateKB->get(); juce::Random r (12345);
        os.writeInt (kb);
        for (int i = 0; i < kb * 1024; ++i) os.writeByte ((char) r.nextInt (256));   // incompressible padding
       #endif
        getCalls++; lastGetBytes = (int64_t) dest.getSize();
        logLine ("GETSTATE bytes=" + juce::String ((int64_t) dest.getSize()) + " ms=" + juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 3) + " call#" + juce::String (getCalls));
    }
    void setStateInformation (const void* data, int size) override
    {
        juce::MemoryInputStream is (data, (size_t) size, false);
        const auto tag = is.readString(); const auto manifest = is.readString(); const int np = is.readInt();
        juce::String names;
        for (int i = 0; i < np && ! is.isExhausted(); ++i)
        {
            const auto nm = is.readString(); const float v = is.readFloat(); names << nm << "=" << juce::String (v, 3) << " ";
            for (auto* p : getParameters()) if (p->getName (64) == nm) p->setValueNotifyingHost (v);
        }
        logLine ("SETSTATE bytes=" + juce::String (size) + " tag=" + tag + " savedParams=" + juce::String (np) + " values: " + names.substring (0, 400));
    }

private:
    struct Voice { bool active = false; int pad = 0; double pos = 0, inc = 1; float gain = 0, fade = 1, fadeStep = 0; uint64_t age = 0; };
    struct PadFx { float z1[3][2] {}, z2[3][2] {}, env = 0, gain = 1; int ctr = 0; int tail = 0; };

    void startVoice (int pad, float vel, int layer)
    {
        int count = 0; Voice* oldest = nullptr; Voice* freeV = nullptr;
        for (auto& v : voices)
        {
            if (v.active && v.pad == pad && v.fadeStep == 0) { ++count; if (! oldest || v.age < oldest->age) oldest = &v; }
            if (! v.active && ! freeV) freeV = &v;
        }
        if (count >= 4 && oldest) oldest->fadeStep = 1.0f / (float) (0.005 * rate);  // steal fade 5 ms (voice keeps its slot while fading)
        if (! freeV)
        {   // pool exhausted: cut the most-faded voice (logged)
            Voice* best = nullptr; for (auto& v : voices) if (! best || v.fade < best->fade) best = &v;
            push ({ EV_STEAL_CUT, (int64_t) (best->fade * 1000), best->pad, 0, 0, 0, 0.0 }); freeV = best;
        }
        *freeV = {}; freeV->active = true; freeV->pad = pad; freeV->pos = 16 + layer * 7; freeV->gain = vel;
        freeV->inc = 44100.0 / rate * std::pow (2.0, 0.3 / 12.0); freeV->age = ++ageCounter;
        padFx[(size_t) pad].tail = (int) (rate * 0.5);
    }

    void renderVoices (juce::AudioBuffer<float>& buf, int start, int len, int interp, bool multi, float lvl, bool toPads)
    {
        if (len <= 0) return;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            const int ch = multi ? 2 + 2 * (v.pad % 16) : 0;
            if (ch + 1 >= buf.getNumChannels()) continue;
            // v2 (GPT-M0-04): with pad FX on, every pad renders into its own buffer and gets its own chain (32 independent chains)
            float* L = toPads ? padL[(size_t) v.pad].data() + start : buf.getWritePointer (ch, start);
            float* R = toPads ? padR[(size_t) v.pad].data() + start : buf.getWritePointer (ch + 1, start);
            if (toPads) padUsed[(size_t) v.pad] = true;
            const float* s = src[(size_t) v.pad].data();
            for (int i = 0; i < len; ++i)
            {
                const int64_t k = (int64_t) v.pos; const float fr = (float) (v.pos - (double) k);
                if (k > kSrcLen - 20) { v.active = false; break; }
                float l, r;
                if (interp == 0) { l = s[2 * k] + fr * (s[2 * k + 2] - s[2 * k]); r = s[2 * k + 1] + fr * (s[2 * k + 3] - s[2 * k + 1]); }
                else if (interp == 1)
                {
                    auto h = [fr] (float y0, float y1, float y2, float y3) { float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2); return ((c3 * fr + c2) * fr + c1) * fr + y1; };
                    l = h (s[2 * (k - 1)], s[2 * k], s[2 * (k + 1)], s[2 * (k + 2)]); r = h (s[2 * (k - 1) + 1], s[2 * k + 1], s[2 * (k + 1) + 1], s[2 * (k + 2) + 1]);
                }
                else
                {
                    const auto& tb = interp == 2 ? sinc8 : sinc16; const int taps = interp == 2 ? 8 : 16;
                    const float* c = &tb[(size_t) juce::jmin ((int) (fr * 1024), 1023) * (size_t) taps]; const int64_t b = k - (taps / 2 - 1); l = r = 0;
                    for (int t = 0; t < taps; ++t) { l += c[t] * s[2 * (b + t)]; r += c[t] * s[2 * (b + t) + 1]; }
                }
                float g = v.gain * lvl * v.fade;
                if (v.fadeStep > 0) { v.fade -= v.fadeStep; if (v.fade <= 0) { v.active = false; break; } }
                L[i] += l * g; R[i] += r * g; v.pos += v.inc;
            }
        }
    }

    void runPadFx (juce::AudioBuffer<float>& buf, int n, int mode, bool multi)
    {
        // 32 independent pad chains (EQ x3 + compressor + saturation), each on its own pad buffer, then summed to the pad's output
        for (int p = 0; p < kPads; ++p)
        {
            auto& pf = padFx[(size_t) p];
            if (pf.tail <= 0 && ! padUsed[(size_t) p]) continue;
            pf.tail -= n;
            const int ch = multi ? 2 + 2 * (p % 16) : 0;
            if (ch + 1 >= buf.getNumChannels()) continue;
            for (int c = 0; c < 2; ++c)
            {
                float* x = (c == 0 ? padL : padR)[(size_t) p].data(); float* o = buf.getWritePointer (ch + c);
                for (int i = 0; i < n; ++i)
                {
                    float y = x[i];
                    for (int b = 0; b < 3; ++b) { const float b0 = 1.01f, b1 = -1.9f, b2 = 0.9f, a1 = -1.9f, a2 = 0.91f; float q = b0 * y + pf.z1[b][c]; pf.z1[b][c] = b1 * y - a1 * q + pf.z2[b][c]; pf.z2[b][c] = b2 * y - a2 * q; y = q; }
                    if (mode == 1)
                    {
                        float a = std::abs (y); pf.env += (a > pf.env ? 0.2f : 0.002f) * (a - pf.env);
                        float db = 20.f * std::log10 (pf.env + 1e-9f), over = db + 18.f; float g = std::pow (10.f, (over > 0 ? -over * 0.75f : 0.f) / 20.f);
                        y = std::tanh (1.5f * y * g);
                    }
                    else
                    {
                        float a = std::abs (y); pf.env += (a > pf.env ? 0.2f : 0.002f) * (a - pf.env);
                        if (++pf.ctr >= 16) { pf.ctr = 0; float db = 20.f * std::log10 (pf.env + 1e-9f), over = db + 18.f; pf.gain = std::pow (10.f, (over > 0 ? -over * 0.75f : 0.f) / 20.f); }
                        float z = 1.5f * y * pf.gain; z = juce::jlimit (-3.f, 3.f, z); y = z * (27.f + z * z) / (27.f + 9.f * z * z);
                    }
                    o[i] += y;
                }
            }
        }
    }

    static void makeSinc (std::vector<float>& t, int taps)
    {
        t.resize ((size_t) 1024 * (size_t) taps);
        for (int p = 0; p < 1024; ++p) for (int k = 0; k < taps; ++k)
        {
            double x = (k - (taps / 2 - 1)) - p / 1024.0;
            double s = std::abs (x) < 1e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x * 0.95) / (juce::MathConstants<double>::pi * x);
            double w = 0.42 + 0.5 * std::cos (juce::MathConstants<double>::pi * x / (taps / 2)) + 0.08 * std::cos (2 * juce::MathConstants<double>::pi * x / (taps / 2));
            t[(size_t) p * (size_t) taps + (size_t) k] = (float) (s * 0.95 * w);
        }
    }

    void logMidi (const juce::MidiMessageMetadata& m, int64_t pos)
    {
        const auto& msg = m.getMessage();
        if (msg.isController()) push ({ EV_CC, m.samplePosition, msg.getControllerNumber(), msg.getControllerValue(), msg.getChannel(), pos, 0.0 });
        else if (msg.isPitchWheel()) push ({ EV_PB, m.samplePosition, msg.getPitchWheelValue(), 0, msg.getChannel(), pos, 0.0 });
        else if (msg.isChannelPressure()) push ({ EV_AT, m.samplePosition, msg.getChannelPressureValue(), 0, msg.getChannel(), pos, 0.0 });
        else if (msg.isNoteOff()) push ({ EV_NOTEOFF, m.samplePosition, msg.getNoteNumber(), 0, msg.getChannel(), pos, 0.0 });
       #if ! PROBE_BENCH
        else if (msg.isNoteOn()) push ({ EV_NOTE, pos >= 0 ? pos + m.samplePosition : -1, msg.getNoteNumber(), msg.getVelocity(), msg.getChannel(), m.samplePosition, 0.0 });
       #endif
    }

    void recordTime (juce::int64 t0, int n)
    {
        const double us = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1e6;
        const bool off = isNonRealtime();
        (off ? statOff : statRt).add (us, off ? 0.0 : (double) n / rate * 1e6);   // deadline miss = longer than the block's real-time period
        lastBlockN.store (n, std::memory_order_relaxed);
    }

    void push (const Ev& e) { int s1, n1, s2, n2; fifo.prepareToWrite (1, s1, n1, s2, n2); if (n1 > 0) evs[(size_t) s1] = e; else if (n2 > 0) evs[(size_t) s2] = e; else droppedEvents.fetch_add (1, std::memory_order_relaxed); fifo.finishedWrite (n1 + n2); }

    void timerCallback() override { drain(); }
    void drain()
    {
        int s1, n1, s2, n2; fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
        juce::String out;
        auto fmt = [&out] (const Ev& e)
        {
            switch (e.type)
            {
                case EV_NOTE: out << "NOTE projSample=" << e.a << " padOrNote=" << e.b << " strict=" << e.c << " oneNoteMem=" << e.d << " rr=" << e.e << " velLayer=" << juce::String (e.f, 0) << " ppq=" << juce::String (e.g, 6) << "\n"; break;
                case EV_NOTEOFF: out << "NOTEOFF off=" << e.a << " note=" << e.b << " ch=" << e.d << " blockPos=" << e.e << "\n"; break;
                case EV_CC: out << "CC off=" << e.a << " cc=" << e.b << " val=" << e.c << " ch=" << e.d << " blockPos=" << e.e << "\n"; break;
                case EV_PB: out << "PITCHBEND off=" << e.a << " val=" << e.b << "\n"; break;
                case EV_AT: out << "AFTERTOUCH off=" << e.a << " val=" << e.b << "\n"; break;
                case EV_JUMP: out << "JUMP expected=" << e.a << " got=" << e.b << " looping=" << e.c << "\n"; break;
                case EV_BYPASS_BLOCK: out << "BYPASSED_NOTE off=" << e.a << " note=" << e.b << "\n"; break;
                case EV_BLOCKSIZE: out << "BLOCKSIZE " << e.a << " (was " << e.b << ")\n"; break;
                case EV_OFFLINE: out << "NONREALTIME " << e.a << "\n"; break;
                case EV_STEAL_CUT: out << "FADEPOOL_EXHAUSTED cutFade=" << e.a << " pad=" << e.b << "\n"; break;
                case EV_PARAM: out << "PARAMMOVE idx=" << e.a << " val=" << e.b << " blockPos=" << e.c << "\n"; break;
                default: break;
            }
        };
        for (int i = 0; i < n1; ++i) fmt (evs[(size_t) (s1 + i)]);
        for (int i = 0; i < n2; ++i) fmt (evs[(size_t) (s2 + i)]);
        fifo.finishedRead (n1 + n2);
        // timing since the last drain (difference of whole-run snapshots, so nothing is lost or overwritten)
        auto interval = [&] (const TimingStats& st, std::vector<uint32_t>& prev, uint64_t& prevCalls, const char* mode)
        {
            const auto now = st.snapshot(); const auto calls = st.calls.load(); const auto cnt = calls - prevCalls;
            if (cnt == 0) return;
            std::vector<uint32_t> d (now.size()); for (size_t i = 0; i < now.size(); ++i) d[i] = now[i] - (prev.empty() ? 0u : prev[i]);
            out << "TIMING mode=" << mode << " blocks=" << (int64_t) cnt << " block=" << lastBlockN.load() << " p50us=" << juce::String (TimingStats::pct (d, cnt, 0.5), 0)
                << " p95us=" << juce::String (TimingStats::pct (d, cnt, 0.95), 0) << " p99us=" << juce::String (TimingStats::pct (d, cnt, 0.99), 0)
                << " maxSoFarUs=" << juce::String (st.maxUs10.load() / 10.0, 1) << " deadlineMissesTotal=" << (int64_t) st.misses.load()
                << " procCalls=" << processBlocks.load() << " bypassCalls=" << bypassBlocks.load() << " activeVoices=" << activeVoiceCount()
                << " droppedEvents=" << (int64_t) droppedEvents.load() << "\n";
            prev = now; prevCalls = calls;
        };
        interval (statRt, prevRt, prevRtCalls, "rt"); interval (statOff, prevOff, prevOffCalls, "offline");
        if (out.isNotEmpty()) logFile.appendText (stamp() + out.replace ("\n", "\n" + stamp()).trimEnd() + "\n", false, false, "\n");
    }
    void logTotals()
    {
        auto tot = [this] (const TimingStats& st, const char* mode)
        {
            const auto h = st.snapshot(); const auto c = st.calls.load(); if (c == 0) return;
            log (juce::String ("TIMING_TOTAL mode=") + mode + " calls=" + juce::String ((int64_t) c) + " p50us=" + juce::String (TimingStats::pct (h, c, 0.5), 0)
                 + " p99us=" + juce::String (TimingStats::pct (h, c, 0.99), 0) + " p999us=" + juce::String (TimingStats::pct (h, c, 0.999), 0)
                 + " maxUs=" + juce::String (st.maxUs10.load() / 10.0, 1) + " deadlineMisses=" + juce::String ((int64_t) st.misses.load()));
        };
        tot (statRt, "rt"); tot (statOff, "offline");
        juce::String g; uint64_t total = 0; for (auto& b : gapBins) total += b.load();
        for (size_t i = 0; i < gapBins.size(); ++i) if (auto v = gapBins[i].load()) g << juce::String (i / 4.0, 2) << ":" << (int64_t) v << " ";
        log ("CALLBACK_GAP_RATIO total=" + juce::String ((int64_t) total) + " over2WhilePlaying=" + juce::String ((int64_t) gapsOver2WhilePlaying.load()) + " hist(ratio:count)=" + g);
        log ("EVENTS droppedTotal=" + juce::String ((int64_t) droppedEvents.load()));
    }
    int activeVoiceCount() const { int c = 0; for (auto& v : voices) c += v.active ? 1 : 0; return c; }
    juce::String stamp() const { return juce::Time::getCurrentTime().formatted ("%H:%M:%S.") + juce::String (juce::Time::getCurrentTime().getMilliseconds()).paddedLeft ('0', 3) + " "; }
    void log (const juce::String& s) { logFile.appendText (stamp() + s + "\n", false, false, "\n"); }
    void logLine (const juce::String& s) { log (s); }

    juce::String instanceId; juce::File logFile;
    double rate = 44100; int maxBlockSize = 512; int lastBlockSize = -1; bool lastOffline = false; int64_t expectedPos = -1;
    std::vector<std::vector<float>> src; std::vector<float> sinc8, sinc16, scratchL, scratchR;
    std::array<Voice, kVoices> voices; std::array<PadFx, kPads> padFx; uint64_t ageCounter = 0;
    std::array<int, kPads> rrCounter {}, prevPick {}, prevBase {};
    juce::Random freeRng;
    juce::AbstractFifo fifo { 4096 }; std::array<Ev, 4096> evs {};
    TimingStats statRt, statOff; std::vector<uint32_t> prevRt, prevOff; uint64_t prevRtCalls = 0, prevOffCalls = 0;
    std::atomic<int> lastBlockN { 0 }; std::atomic<uint64_t> droppedEvents { 0 }, gapsOver2WhilePlaying { 0 };
    std::array<std::atomic<uint32_t>, 81> gapBins {}; juce::int64 lastCallTicks = 0; int lastN = 0; bool lastWasPlaying = false;
    std::array<std::vector<float>, kPads> padL, padR; std::array<bool, kPads> padUsed {};
    std::atomic<int64_t> processBlocks { 0 }, bypassBlocks { 0 }; int getCalls = 0; int64_t lastGetBytes = 0;
    juce::Array<juce::AudioParameterFloat*> compat; std::array<float, 64> lastCompat {}; float lastLevel = -1.0f;
    juce::AudioParameterChoice* pInterp = nullptr; juce::AudioParameterChoice* pPadFx = nullptr; juce::AudioParameterBool* pMulti = nullptr;
    juce::AudioParameterInt* pUsedAux = nullptr; juce::AudioParameterInt* pStateKB = nullptr; juce::AudioParameterChoice* pRandom = nullptr; juce::AudioParameterFloat* pLevel = nullptr;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Probe)
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Probe(); }
