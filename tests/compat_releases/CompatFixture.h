// C2 release-compatibility fixtures: the ONE definition of what each release's fixture kit contains.
//
// Included by two programs:
//  - tools/compat_releases/generate.cpp, compiled against the core of a released version (v0.1.1 ... v0.2.3), which
//    writes the fixtures with that release's own public API;
//  - tests/test_compat_releases.cpp, compiled against the current core, which loads the committed fixtures and checks
//    the in-memory values against the same definition.
//
// It only uses API and struct fields that exist in the release it is compiled against: CR_LEVEL (the compile-time
// release level, see kReleases) guards fields that older releases do not have; `level` (run time) selects the content.
// The test is compiled with CR_LEVEL = 5 and builds the expectation of every release from its run-time level.
// Everything here is deterministic: no time, randomness, locale or machine paths.
#pragma once
#include "sd/Kit.h"
#include <cstdint>
#include <functional>
#include <vector>

#ifndef CR_LEVEL
 #error "define CR_LEVEL (0 = v0.1.1 ... 5 = v0.2.3)"
#endif

namespace crfix
{
struct Release { const char* name; const char* commit; int level; };
inline const Release kReleases[] = {
    { "v0.1.1", "05dfa4507ff7c9de25922f0b523b8afe065cfa60", 0 },
    { "v0.1.2", "33a732531ae744ae11eb7ee91380002ce811e7d9", 1 },
    { "v0.2.0", "4101f668064f0e9adb675f9dd088620d063e5e0b", 2 },
    { "v0.2.1", "e78b88cdedb50194ceac4fbc9b6d439cce50a2b0", 3 },
    { "v0.2.2", "c5b73472bcfc16f0be97b9a3474f39f616efc35f", 4 },
    { "v0.2.3", "e9c86a32fe0b9ef4edaa6174dea13d482ae868ac", 5 },
};
constexpr int kNumReleases = 6;

// What each release serialises (from its own Kit.cpp / Presets.cpp):
inline bool hasIdentityPending (int level) { return level >= 1; }   // v0.1.2: "identity": "pending"
inline bool hasSchema2 (int level) { return level >= 2; }           // v0.2.0: schema 2 (buses, slots, macros, filter …)
inline bool hasPresets (int level) { return level >= 2; }           // v0.2.0: .dudupad .dudufx .dudumap .dudukitz
inline bool hasOrigin (int level) { return level >= 4; }            // v0.2.2: sample "origin" (archive provenance)

// Fixed, deliberately non-existent absolute location written as each sample's "path": the fixtures must not contain
// the generating machine's paths, and a loader has to fall back to the relative path ("rel"), as for a moved kit.
inline juce::String fakeAbsDir() { return "/compat-fixture/missing/"; }
inline juce::String originArchivePath() { return "/compat-fixture/portable/Old kit.dudukitz"; }
inline juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }

// ------------------------------------------------------------------------------------------------ synthetic samples
struct SampleSpec { const char* file; int rate, channels, bits, frames; std::uint32_t seed; };   // bits 32 = IEEE float
inline const SampleSpec kSamples[] = {
    { "kick.wav", 44100, 1, 16, 96, 11u },
    { "snare.wav", 48000, 2, 24, 80, 23u },
    { "hat.wav", 96000, 1, 32, 64, 37u },
    { "tom.wav", 44100, 2, 16, 72, 41u },
};
constexpr int kNumSamples = 4;

// Small deterministic WAV (integer synthesis only; float samples are exact multiples of 1/4096).
inline juce::MemoryBlock makeWav (const SampleSpec& s)
{
    juce::MemoryBlock mb;
    juce::MemoryOutputStream o (mb, false);
    const int bytesPerSample = s.bits / 8, blockAlign = bytesPerSample * s.channels;
    const auto dataBytes = (std::uint32_t) (blockAlign * s.frames);
    o.write ("RIFF", 4); o.writeInt ((int) (4 + 8 + 16 + 8 + dataBytes)); o.write ("WAVE", 4);
    o.write ("fmt ", 4); o.writeInt (16); o.writeShort ((short) (s.bits == 32 ? 3 : 1)); o.writeShort ((short) s.channels);
    o.writeInt (s.rate); o.writeInt (s.rate * blockAlign); o.writeShort ((short) blockAlign); o.writeShort ((short) s.bits);
    o.write ("data", 4); o.writeInt ((int) dataBytes);
    std::uint32_t x = s.seed;
    for (int i = 0; i < s.frames; ++i)
        for (int c = 0; c < s.channels; ++c)
        {
            x = x * 1664525u + 1013904223u;                                     // LCG
            const int env = 4096 - (i * 4096) / s.frames;                       // linear decay, never 0 at the start
            const int v = (int) ((x >> 20) & 0xfff) - 2048;                     // -2048 .. 2047
            const int a = (v * env) / 4096 + (c == 0 ? 0 : 1);                  // channels differ
            if (s.bits == 16) o.writeShort ((short) (a * 8));
            else if (s.bits == 24) { const int w = a * 2048; o.writeByte ((char) (w & 0xff)); o.writeByte ((char) ((w >> 8) & 0xff)); o.writeByte ((char) ((w >> 16) & 0xff)); }
            else o.writeFloat ((float) a / 4096.0f);
        }
    o.flush();
    return mb;
}

// Identity values of a sample file, computed by the core that writes or reads the fixture.
struct SampleInfo { juce::String fileHash, pcm; juce::int64 frames = 0; double rate = 0; int channels = 0; };
using SampleInfoFn = std::function<SampleInfo (const juce::String& fileName)>;

// ------------------------------------------------------------------------------------------------ fixture content
inline juce::String instanceId (int level) { return u8 ("compat-instance-") + kReleases[level].name + u8 ("-\xc3\xa9t\xc3\xa9"); }

inline juce::var extraState (int level)
{
    return juce::JSON::parse (juce::String (R"({"editor":{"width":1180,"height":740,"tab":"mixer"},"selectedPad":127,)")
                              + R"("recent":["kick.wav","snare.wav"],"x_futurePlugin":{"nested":[1,2.5,true,null],"text":")"
                              + u8 ("\xc3\xbcn\xc3\xaf" "c\xc3\xb6" "d\xc3\xa9 \xe2\x9c\x93") + R"("},"release":")" + kReleases[level].name + R"("})");
}

inline juce::var unknownObject (const char* key, const juce::var& value)
{
    auto* o = new juce::DynamicObject(); o->setProperty (key, value); return juce::var (o);
}

inline juce::String kitName (int level) { return u8 ("Compat kit \xc3\x91" "and\xc3\xba \xe3\x83\x89\xe3\x83\xa9\xe3\x83\xa0 ") + kReleases[level].name; }
inline juce::String mapName (int level) { return u8 ("Compat map \xc3\x9c ") + kReleases[level].name; }

// Pads used by the fixture; 127 is the highest pad index of every release (kMaxPads = 128).
constexpr int kPadIndices[] = { 0, 5, 64, 127 };
constexpr int kPresetPad = 0;   // the pad written to pad.dudupad / chain.dudufx

inline sd::Layer layer (int level, const SampleInfoFn& info, const char* file, juce::int64 start, juce::int64 end, double fadeIn, double fadeOut,
                        bool reverse, double gainDb, double tune, int velLo, int velHi, int velFadeLo, int velFadeHi, double probability)
{
    juce::ignoreUnused (level, velFadeLo, velFadeHi, probability);
    sd::Layer l;
    const auto si = info (file);
    l.sample.absPath = fakeAbsDir() + file;
    l.sample.relPath = juce::String ("samples/") + file;
    l.sample.fileHash = si.fileHash; l.sample.pcmDigest = si.pcm;
    l.sample.frames = si.frames; l.sample.rate = si.rate; l.sample.channels = si.channels;
    l.start = start; l.end = end; l.fadeInMs = fadeIn; l.fadeOutMs = fadeOut; l.reverse = reverse;
    l.gainDb = gainDb; l.tuneSemis = tune; l.velLo = velLo; l.velHi = velHi;
#if CR_LEVEL >= 2
    if (hasSchema2 (level)) { l.velFadeLo = velFadeLo; l.velFadeHi = velFadeHi; l.probability = probability; }
#endif
    return l;
}

#if CR_LEVEL >= 2
inline sd::Slot slot (const char* type, bool enabled, std::initializer_list<std::pair<const char*, double>> params, const juce::var& extra = {})
{
    sd::Slot s; s.type = type; s.enabled = enabled;
    for (auto& p : params) s.params.set (p.first, p.second);
    s.extra = extra;
    return s;
}
#endif

inline sd::Kit buildKit (int level, const SampleInfoFn& info)
{
    sd::Kit k;   // starts from the release's defaults: every value below differs from them
    k.name = kitName (level);
    k.layout = 64; k.masterDb = -2.5; k.maxVoices = 96; k.quality = sd::Quality::Draft; k.rrResetNote = 12;
    k.library = juce::JSON::parse (u8 (R"({"collection":"compat-c2","ids":[3,1,2],"note":"Bibliothèque ü","tags":{"genre":"test"}})"));
    {
        auto* u = new juce::DynamicObject();
        u->setProperty ("x_futureRoot", juce::JSON::parse (R"({"nested":[1,"two",true,{"deep":-0.5}]})"));
        u->setProperty ("x_futureRootNumber", 7);
        u->setProperty ("x_futureRootText", u8 ("\xe2\x88\x82 future \xc3\xa6"));
        k.unknown = juce::var (u);
    }

    // ---- pad 0: three layers (two share a file), gate, round robin, every pad field set
    {
        auto& p = k.pads[0];
        p.used = true; p.name = u8 ("Kick \xe2\x80\x94 \xc3\x84rger"); p.colour = 0xffaa5500;
        p.playMode = sd::PlayMode::Gate; p.layerMode = sd::LayerMode::RoundRobin; p.randomMode = sd::RandomMode::ReproducibleNoRepeat;
        p.levelDb = -3.0; p.pan = -0.25; p.tuneSemis = 2.0; p.tuneCents = -12.5; p.velSens = 0.75;
        p.env.attackMs = 1.5; p.env.holdMs = 2.0; p.env.decayMs = 150.0; p.env.sustain = 0.5; p.env.releaseMs = 250.0;
        p.chokeGroup = 3; p.polyLimit = 8; p.output = 2; p.mute = true;
        p.notes = { { 36, 0 }, { 35, 10 } };
        p.layers.push_back (layer (level, info, "kick.wav", 8, 64, 0.5, 1.25, true, -6.0, -1.5, 10, 100, 4, 6, 0.25));
        auto second = layer (level, info, "kick.wav", 0, -1, 0.0, 0.0, false, 0.0, 0.0, 101, 127, 0, 0, 1.0);
        second.extra = unknownObject ("x_futureLayer", 42);
        p.layers.push_back (second);
        p.layers.push_back (layer (level, info, "snare.wav", 4, 40, 0.25, 0.0, false, 3.0, 12.0, 1, 127, 0, 0, 1.0));
        p.extra = juce::JSON::parse (R"({"x_futurePad":{"k":"v","n":[1,2]},"x_futurePadFlag":true})");
#if CR_LEVEL >= 2
        if (hasSchema2 (level))
        {
            p.bus = 0;
            p.filter.type = sd::FilterType::LowPass; p.filter.cutoffHz = 8000.0; p.filter.resonance = 0.25;
            p.pitchEnv.amountSemis = -12.0; p.pitchEnv.attackMs = 1.0; p.pitchEnv.decayMs = 80.0;
            p.fx.push_back (slot ("eq3", true, { { "lowGain", 3.0 }, { "midFreq", 1500.0 }, { "highGain", -2.5 } }, unknownObject ("x_futureSlot", "eq")));
            p.fx.push_back (slot ("transient", false, { { "attack", 25.0 }, { "sustain", -10.0 } }));
        }
#endif
    }
    // ---- pad 5: random selection, free random mode, solo
    {
        auto& p = k.pads[5];
        p.used = true; p.name = "Snare"; p.colour = 0xff3366cc;
        p.layerMode = sd::LayerMode::Random; p.randomMode = sd::RandomMode::Free;
        p.solo = true; p.levelDb = 1.5; p.pan = 0.5; p.output = 16; p.chokeGroup = 16; p.polyLimit = 1; p.velSens = 0.0;
        p.notes = { { 38, 1 }, { 40, 16 } };
        auto l = layer (level, info, "snare.wav", 0, -1, 0.0, 2.0, false, -1.0, 0.0, 1, 127, 0, 0, 1.0);
#if CR_LEVEL >= 1
        if (hasIdentityPending (level)) { l.sample.pcmDigest = {}; l.sample.identityPending = true; }   // saved before identity was known
#endif
        p.layers.push_back (l);
#if CR_LEVEL >= 2
        if (hasSchema2 (level))
        {
            p.bus = 7; p.filter.type = sd::FilterType::HighPass; p.filter.cutoffHz = 120.0;
            p.fx.push_back (slot ("comp", true, { { "threshDb", -24.0 }, { "ratio", 3.0 }, { "mix", 0.5 } }));
        }
#endif
    }
    // ---- pad 64: the first pad beyond the v1 automation range; stack mode from v0.2.0
    {
        auto& p = k.pads[64];
        p.used = true; p.name = u8 ("Hat \xc3\xb8 \xce\xb1\xce\xb2"); p.colour = 0xff00ff7f;
        p.notes = { { 42, 0 } };
        p.env.sustain = 0.0; p.env.decayMs = 30.0;
        p.layers.push_back (layer (level, info, "hat.wav", 0, 32, 0.0, 0.0, false, 0.0, 7.0, 1, 63, 0, 0, 1.0));
        p.layers.push_back (layer (level, info, "hat.wav", 32, -1, 0.0, 0.0, true, -2.0, 7.0, 64, 127, 0, 0, 1.0));
#if CR_LEVEL >= 2
        if (hasSchema2 (level)) { p.layerMode = sd::LayerMode::Stack; p.pitchEnv.amountSemis = 5.0; }
#endif
    }
    // ---- pad 127: the highest pad index; probability mode from v0.2.0; sample provenance from v0.2.2
    {
        auto& p = k.pads[127];
        p.used = true; p.name = u8 ("\xe3\x82\xbf\xe3\x83\xa0 \xe9\xab\x98"); p.colour = 0xff102030;
        p.notes = { { 127, 0 }, { 0, 2 } };
        p.tuneSemis = -48.0; p.tuneCents = 100.0; p.levelDb = 12.0; p.pan = 1.0;
        p.layers.push_back (layer (level, info, "tom.wav", 2, 70, 0.0, 0.0, false, 24.0, 48.0, 1, 90, 3, 0, 0.25));
        p.layers.push_back (layer (level, info, "tom.wav", 0, -1, 0.0, 0.0, false, -96.0, -48.0, 80, 127, 0, 5, 0.75));
#if CR_LEVEL >= 4
        if (hasOrigin (level)) { p.layers[0].sample.originArchive = originArchivePath(); p.layers[0].sample.originEntry = "samples/tom.wav"; }
#endif
#if CR_LEVEL >= 2
        if (hasSchema2 (level)) { p.layerMode = sd::LayerMode::Probability; p.bus = 0; }
#endif
    }

#if CR_LEVEL >= 2
    if (hasSchema2 (level))
    {
        k.highQualityRender = true;
        auto& b0 = k.buses[0];
        b0.used = true; b0.name = u8 ("Drums \xc3\xa4"); b0.colour = 0xff112233; b0.output = 3; b0.levelDb = -4.5; b0.pan = 0.25; b0.mute = true;
        b0.fx.push_back (slot ("sat", true, { { "driveDb", 9.0 }, { "outDb", -1.5 } }));
        b0.extra = unknownObject ("x_futureBus", "b");
        auto& b7 = k.buses[7];   // highest bus index
        b7.used = true; b7.name = "Bus 8"; b7.solo = true; b7.output = 16;
        k.masterFx.push_back (slot ("limiter", true, { { "ceilingDb", -1.0 }, { "releaseMs", 100.0 } }));
        k.masterFx.push_back (slot ("x_futureBlock", false, { { "amount", 0.5 } }, unknownObject ("x_futureSlotField", juce::JSON::parse ("[1,2,3]"))));
        auto& m0 = k.macros[0];
        m0.name = u8 ("Macro \xc3\xbc"); m0.value = 0.75;
        m0.targets = { { "pad.127.level", -12.0, 6.0 }, { "bus.0.pan", -0.5, 0.5 }, { "master.fx.0.ceilingDb", -6.0, -1.0 },
                       { "pad.0.fx.1.attack", -50.0, 50.0 }, { "x_future.target.path", -3.0, 3.0 } };
        auto& m7 = k.macros[7];   // highest macro index
        m7.value = 0.5; m7.targets = { { "pad.0.cutoff", 200.0, 16000.0 } };
    }
#endif
    return k;
}

// The pad written to pad.dudupad (routing included) and the processing preset of the same pad.
inline const sd::Pad& presetPad (const sd::Kit& k) { return k.pads[(size_t) kPresetPad]; }
} // namespace crfix
