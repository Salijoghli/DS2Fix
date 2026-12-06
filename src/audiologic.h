#pragma once
// Pure logic of the sound fixes (src/fixes/audio.cpp) and the roll sound probe (src/soundtest.cpp), unit-tested.
#include <cstdint>
#include <cstring>

namespace audiologic {
// Wwise memory pools DS2Fix gives the sound engine at least (the game asks for 8 MB each, half of Wwise's own 16 MB
// defaults). Different sizes, so the pool list in DS2Fix.log can tell them apart.
inline constexpr uint32_t kDefaultPoolBytes = 32u << 20;  // events, playing instances, game objects, ...
inline constexpr uint32_t kLowerPoolBytes = 48u << 20;    // voices: decoders, mixing and stream buffers

// Never shrink what the game asks for.
constexpr uint32_t RaisedPool(uint32_t game, uint32_t want) { return game < want ? want : game; }

// Voice limit: the Wwise project's limit is raised to at least kVoiceLimit voices (never lowered). 0 = the limit stays
// as it is.
inline constexpr int kVoiceLimit = 256;
constexpr uint16_t VoiceLimitFor(int want, uint16_t project) {
    return want > 0 && project < want ? static_cast<uint16_t>(want) : project;
}

// A pool counts as nearly full from this share of its size on.
constexpr bool PoolNearlyFull(uint32_t used, uint32_t reserved) {
    return reserved > 0 && static_cast<uint64_t>(used) * 100 >= static_cast<uint64_t>(reserved) * 95;
}

// Roll probe: which sound events (by name) were posted in which roll, so the summary can say "event X in 9 of 10
// rolls". Rolls are numbered 0..63 per phase.
struct Tally {
    static constexpr int kMaxNames = 48;
    struct Entry {
        char name[64];
        uint64_t rolls;  // bit r = posted at least once in roll r
        int posts;
    };
    Entry e[kMaxNames] = {};
    int n = 0;
    int dropped = 0;  // posts of names past kMaxNames

    void Add(const char* name, int roll) {
        if (!name || roll < 0 || roll >= 64) return;
        for (int i = 0; i < n; ++i)
            if (std::strncmp(e[i].name, name, sizeof e[i].name - 1) == 0) {
                e[i].rolls |= 1ull << roll;
                ++e[i].posts;
                return;
            }
        if (n == kMaxNames) {
            ++dropped;
            return;
        }
        Entry& x = e[n++];
        std::strncpy(x.name, name, sizeof x.name - 1);
        x.name[sizeof x.name - 1] = 0;
        x.rolls = 1ull << roll;
        x.posts = 1;
    }
    static int Bits(uint64_t v) {
        int c = 0;
        for (; v; v &= v - 1) ++c;
        return c;
    }
    int RollsWith(int i) const { return Bits(e[i].rolls); }
    void Clear() { *this = Tally{}; }
};

// The roll probe's verdict for one event seen in a phase: it belongs to the roll when it came in most rolls (a sound
// that comes with every roll); missing in some of those rolls = a dropped roll sound.
constexpr bool RollEvent(int rollsWith, int rolls) { return rolls > 0 && rollsWith * 2 > rolls; }

// ---- Speaker setup (#63) and output buffering

// Wwise's AkChannelConfig as one u32: channel count (bits 0-7), config type (bits 8-11, 1 = standard), channel mask
// (bits 12-31). 0 = "use the device's" (what the game asks for).
constexpr uint32_t AkChannelConfig(uint32_t mask) {
    uint32_t n = 0;
    for (uint32_t m = mask; m; m &= m - 1) ++n;
    return mask ? (n | (1u << 8) | (mask << 12)) : 0;
}
inline constexpr uint32_t kStereoMask = 0x3;  // SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT

// Windows endpoint form factors (EndpointFormFactor) that are always two ears.
inline constexpr uint32_t kFormHeadphones = 3, kFormHeadset = 5;

// The default playback device as Windows describes it. 0 = not known.
struct Endpoint {
    uint32_t channels = 0;   // the shared-mode mix format's channel count (what Wwise mixes for)
    uint32_t rate = 0;       // its sample rate (Hz)
    uint32_t physical = 0;   // "Configure speakers" full-range / physical speaker mask (KSAUDIO_SPEAKER_*)
    uint32_t formFactor = ~0u;
};

// Wwise (XAudio2 sink) mixes for 7.1 when the device has 7 or more channels and for 5.1 from 4. That is right for a
// surround set, but headphones or two speakers behind a device left at 5.1 / 7.1 (driver default, a USB headset's
// virtual surround, a jack-detection switch) lose the centre channel (most dialogue) and the surround effects.
// Stereo when the device mixes for more than 2 channels while Windows says only two speakers / ears are there.
constexpr bool ForceStereo(const Endpoint& e) {
    if (e.channels <= 2) return false;
    if (e.formFactor == kFormHeadphones || e.formFactor == kFormHeadset) return true;
    uint32_t n = 0;
    for (uint32_t m = e.physical; m; m &= m - 1) ++n;
    return e.physical != 0 && n <= 2;
}

// Wwise output buffering: refill buffers of 1024 samples queued to the device (Wwise's default 4 = 85 ms at 48 kHz).
// Wwise always mixes at 48 kHz; a device at another rate has Windows / XAudio2 convert it on the way, and a device at
// a high rate (176.4 / 192 / 384 kHz) does that on many more samples per buffer. Short queues then run dry under load:
// clicks and crackling. Two more buffers (+43 ms) when the device isn't at 48 kHz; at 48 kHz nothing changes.
inline constexpr uint16_t kWwiseRefills = 4, kWwiseRefillsConverted = 6;
inline constexpr uint32_t kWwiseRate = 48000;
constexpr uint16_t RefillsFor(uint32_t deviceRate, uint16_t game) {
    uint16_t want = deviceRate && deviceRate != kWwiseRate ? kWwiseRefillsConverted : game;
    return want > game ? want : game;
}

// ---- Mono audio (accessibility, [Audio] Mono)
// Wwise's XAudio2 sink plays its whole mix through one source voice into the mastering voice. Mono = an output matrix
// on that voice (XAudio2 SetOutputMatrix; layout m[out * inChannels + in]) where every output speaker gets the same
// sum of all input channels. The LFE (subwoofer) channel stays on its own: it is not in the sum and only feeds the
// output's LFE. Weights: front left / right 0.5 each (a sound panned to one side is heard on both at half level, one
// in the middle at full level, no clipping), centre 0.707 (-3 dB, where Wwise puts most dialogue in 5.1 / 7.1), the
// rest (surround, back) 0.354. A single input channel goes through at 1.
inline constexpr uint32_t kSpeakerFrontLeft = 0x1, kSpeakerFrontRight = 0x2, kSpeakerFrontCenter = 0x4,
                          kSpeakerLfe = 0x8;

// The usual channel mask for a channel count (when the device's own mask isn't known): mono, stereo, 2.1, quad, 5.1,
// 6.1 / 7.1 as Windows lays them out.
constexpr uint32_t DefaultChannelMask(unsigned channels) {
    switch (channels) {
        case 1: return kSpeakerFrontCenter;
        case 2: return 0x3;
        case 3: return 0xB;
        case 4: return 0x33;
        case 5: return 0x37;
        case 6: return 0x3F;
        case 7: return 0x13F;
        case 8: return 0x63F;
        default: return 0;
    }
}

// The speaker bit of channel i under `mask` (channels follow the mask's bits from the lowest up); 0 = not in the mask.
constexpr uint32_t SpeakerOf(uint32_t mask, unsigned i) {
    for (uint32_t m = mask; m; m &= m - 1)
        if (i-- == 0) return m & (~m + 1);
    return 0;
}

constexpr float MonoWeight(uint32_t speaker) {
    if (speaker == kSpeakerLfe) return 0.0f;
    if (speaker == kSpeakerFrontLeft || speaker == kSpeakerFrontRight) return 0.5f;
    if (speaker == kSpeakerFrontCenter) return 0.7071f;
    return 0.3536f;
}

// Fills m (outCh * inCh floats). False (m untouched) for channel counts XAudio2 can't have (0 or above 8).
constexpr bool MonoMatrix(uint32_t inMask, unsigned inCh, uint32_t outMask, unsigned outCh, float* m) {
    if (inCh == 0 || outCh == 0 || inCh > 8 || outCh > 8) return false;
    if (!inMask) inMask = DefaultChannelMask(inCh);
    if (!outMask) outMask = DefaultChannelMask(outCh);
    unsigned sumChannels = 0;
    for (unsigned i = 0; i < inCh; ++i) sumChannels += SpeakerOf(inMask, i) != kSpeakerLfe;
    for (unsigned o = 0; o < outCh; ++o) {
        bool outLfe = SpeakerOf(outMask, o) == kSpeakerLfe;
        for (unsigned i = 0; i < inCh; ++i) {
            uint32_t sp = SpeakerOf(inMask, i);
            float w = 0.0f;
            if (sp == kSpeakerLfe) w = outLfe ? 1.0f : 0.0f;
            else if (!outLfe) w = sumChannels == 1 ? 1.0f : MonoWeight(sp ? sp : 0x200 /* unknown: surround weight */);
            m[o * inCh + i] = w;
        }
    }
    return true;
}
}  // namespace audiologic
