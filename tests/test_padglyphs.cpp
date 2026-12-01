#include <doctest/doctest.h>

#include <string>

#include "padglyphs.h"

using namespace padglyphs;

TEST_CASE("PlayStation pads are told apart by Sony's vendor id and the game pad usage") {
    CHECK(IsPlayStationPad(0x054C, 0x01, 0x05));
    CHECK(IsPlayStationPad(0x054C, 0x01, 0x04));
    CHECK_FALSE(IsPlayStationPad(0x054C, 0x0C, 0x01));  // a Sony headset's consumer controls
    CHECK_FALSE(IsPlayStationPad(0x045E, 0x01, 0x05));  // Microsoft
    CHECK_FALSE(IsPlayStationPad(0x28DE, 0x01, 0x05));  // Steam's virtual pad
}

TEST_CASE("a resting pad is not in use, any input is") {
    XINPUT_GAMEPAD g{};
    CHECK_FALSE(PadActive(g));
    g.sThumbLX = 3000;  // drift
    g.bLeftTrigger = 10;
    CHECK_FALSE(PadActive(g));
    g.sThumbRY = -20000;
    CHECK(PadActive(g));
    g = {};
    g.wButtons = XINPUT_GAMEPAD_A;
    CHECK(PadActive(g));
    g = {};
    g.bRightTrigger = 200;
    CHECK(PadActive(g));
}

TEST_CASE("button names follow the pad") {
    CHECK(std::string(Name(Button::LB, Device::Xbox)) == "LB");
    CHECK(std::string(Name(Button::LB, Device::PlayStation)) == "L1");
    CHECK(std::string(Name(Button::RT, Device::PlayStation)) == "R2");
    CHECK(std::string(Name(Button::A, Device::PlayStation)) == "Cross");
    CHECK(std::string(Name(Button::Back, Device::PlayStation)) == "Share");
    CHECK(IsFace(Button::Y));
    CHECK_FALSE(IsFace(Button::LB));
    CHECK(IsDPad(Button::DPadUpDown));
    CHECK_FALSE(IsDPad(Button::Back));
}
