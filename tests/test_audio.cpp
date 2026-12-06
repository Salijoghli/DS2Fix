#include <doctest/doctest.h>

#include <string>

#include "audiologic.h"

using namespace audiologic;

TEST_CASE("pool sizes are only ever raised") {
    CHECK(RaisedPool(8u << 20, kDefaultPoolBytes) == kDefaultPoolBytes);
    CHECK(RaisedPool(8u << 20, kLowerPoolBytes) == kLowerPoolBytes);
    CHECK(RaisedPool(64u << 20, kLowerPoolBytes) == 64u << 20);  // a bigger game value stays
    CHECK(kDefaultPoolBytes != kLowerPoolBytes);                  // told apart in the pool list
}

TEST_CASE("voice limit is raised to at least kVoiceLimit, never lowered") {
    CHECK(kVoiceLimit == 256);
    CHECK(VoiceLimitFor(0, 64) == 64);     // 0: the project's limit
    CHECK(VoiceLimitFor(256, 64) == 256);  // raised
    CHECK(VoiceLimitFor(256, 400) == 400); // never lowered
    CHECK(VoiceLimitFor(512, 256) == 512);
}

TEST_CASE("pool nearly full from 95%") {
    CHECK_FALSE(PoolNearlyFull(0, 0));
    CHECK_FALSE(PoolNearlyFull(94, 100));
    CHECK(PoolNearlyFull(95, 100));
    CHECK(PoolNearlyFull(48u << 20, 48u << 20));
}

TEST_CASE("roll tally counts rolls per event") {
    Tally t;
    t.Add("Play_Roll", 0);
    t.Add("Play_Roll", 0);
    t.Add("Play_Step", 0);
    t.Add("Play_Roll", 2);
    t.Add(nullptr, 1);
    t.Add("Play_Roll", 64);  // out of range: ignored
    REQUIRE(t.n == 2);
    CHECK(t.e[0].posts == 3);
    CHECK(t.RollsWith(0) == 2);
    CHECK(t.e[0].rolls == 0b101);
    CHECK(t.RollsWith(1) == 1);
    CHECK(RollEvent(2, 3));
    CHECK_FALSE(RollEvent(1, 3));
    CHECK_FALSE(RollEvent(0, 0));
    for (int i = 0; i < 60; ++i) t.Add(("e" + std::to_string(i)).c_str(), 1);
    CHECK(t.n == Tally::kMaxNames);
    CHECK(t.dropped == 60 - (Tally::kMaxNames - 2));
    t.Clear();
    CHECK(t.n == 0);
}

TEST_CASE("Wwise channel config encoding") {
    CHECK(AkChannelConfig(0) == 0);
    CHECK(AkChannelConfig(kStereoMask) == 0x3102);  // what Wwise's XAudio2 sink builds for stereo
    CHECK(AkChannelConfig(0x60F) == 0x60F106);      // 5.1
    CHECK(AkChannelConfig(0x63F) == 0x63F108);      // 7.1
}

TEST_CASE("stereo only where Windows says two speakers or ears") {
    Endpoint e;
    e.channels = 8;
    CHECK_FALSE(ForceStereo(e));  // nothing else known: Wwise follows the device
    e.physical = 0x63F;
    CHECK_FALSE(ForceStereo(e));  // a real 7.1 set
    e.physical = 0x3;
    CHECK(ForceStereo(e));        // two speakers, device at 7.1
    e.physical = 0;
    e.formFactor = kFormHeadphones;
    CHECK(ForceStereo(e));
    e.formFactor = kFormHeadset;
    CHECK(ForceStereo(e));
    e.formFactor = 1;  // speakers
    CHECK_FALSE(ForceStereo(e));
    e.channels = 2;
    e.formFactor = kFormHeadphones;
    CHECK_FALSE(ForceStereo(e));  // already stereo
}

TEST_CASE("more output buffers only when the device converts from 48 kHz") {
    CHECK(RefillsFor(48000, kWwiseRefills) == kWwiseRefills);
    CHECK(RefillsFor(0, kWwiseRefills) == kWwiseRefills);
    CHECK(RefillsFor(44100, kWwiseRefills) == kWwiseRefillsConverted);
    CHECK(RefillsFor(192000, kWwiseRefills) == kWwiseRefillsConverted);
    CHECK(RefillsFor(192000, 8) == 8);  // never fewer than the game's
}

TEST_CASE("mono: stereo in, stereo out mixes left and right into both at half level") {
    float m[4] = {};
    REQUIRE(MonoMatrix(0x3, 2, 0x3, 2, m));
    for (float v : m) CHECK(v == doctest::Approx(0.5f));
    // A sound on the left only (L = 1, R = 0) comes out at 0.5 on both sides; one in the middle at 1 on both.
    CHECK(m[0] * 1 + m[1] * 0 == doctest::Approx(m[2] * 1 + m[3] * 0));
    CHECK(m[0] + m[1] == doctest::Approx(1.0f));
}

TEST_CASE("mono: a single input channel goes to every speaker at full level") {
    float m[2] = {};
    REQUIRE(MonoMatrix(kSpeakerFrontCenter, 1, 0x3, 2, m));
    CHECK(m[0] == doctest::Approx(1.0f));
    CHECK(m[1] == doctest::Approx(1.0f));
}

TEST_CASE("mono: 5.1 keeps the subwoofer apart and sums the rest into every other speaker") {
    float m[36] = {};
    REQUIRE(MonoMatrix(0x3F, 6, 0x3F, 6, m));
    for (unsigned o = 0; o < 6; ++o)
        for (unsigned i = 0; i < 6; ++i) {
            CAPTURE(o);
            CAPTURE(i);
            float v = m[o * 6 + i];
            if (o == 3) CHECK(v == doctest::Approx(i == 3 ? 1.0f : 0.0f));  // LFE out: LFE in only
            else if (i == 3) CHECK(v == 0.0f);                              // LFE not in the sum
            else if (i == 2) CHECK(v == doctest::Approx(0.7071f));          // centre
            else if (i < 2) CHECK(v == doctest::Approx(0.5f));              // front left / right
            else CHECK(v == doctest::Approx(0.3536f));                      // back
        }
}

TEST_CASE("mono: stereo mix on a 7.1 device, unknown masks from the channel count") {
    float m[16] = {};
    REQUIRE(MonoMatrix(0, 2, 0, 8, m));
    for (unsigned o = 0; o < 8; ++o) {
        CAPTURE(o);
        float want = o == 3 ? 0.0f : 0.5f;  // 7.1: channel 3 is the LFE
        CHECK(m[o * 2] == doctest::Approx(want));
        CHECK(m[o * 2 + 1] == doctest::Approx(want));
    }
    CHECK_FALSE(MonoMatrix(0x3, 0, 0x3, 2, m));
    CHECK_FALSE(MonoMatrix(0x3, 2, 0x3, 9, m));
    CHECK(SpeakerOf(0x63F, 6) == 0x200);
    CHECK(SpeakerOf(0x3, 2) == 0);
}
