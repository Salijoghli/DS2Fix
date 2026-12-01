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

TEST_CASE("voice limit choices") {
    CHECK(VoiceChoiceValue(0) == 0);
    CHECK(VoiceChoiceValue(1) == 256);
    CHECK(VoiceChoiceValue(2) == 512);
    CHECK(VoiceLimitFor(0, 64) == 64);     // Game: the project's limit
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
