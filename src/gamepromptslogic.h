#pragma once
// Which prompts the game itself shows: key caps or controller buttons. Pure, unit tested (tests/test_shopkeys.cpp).
//
// The game decides it in PlatformHelper::UpdateButtonPlatform (0x14026DD20) and keeps it in the PlatformHelper
// singleton's +0x38 (what the movies' ExternalInterface "Platform.getButtonPlatform" answers, and what the button
// pictures and the bottom bar follow): on PC 1 = keyboard prompts, 4 = a controller (Xbox buttons), 5 = a PlayStation
// controller; 2 / 3 are the consoles' values. It also sets the byte the movies' "isPC" buttons read (platform == 1).
// The exe calls it only while starting (its only callers are the singleton's creation), so the prompts follow
// whether a controller was there at startup, not the device used last: a pad plugged in at start (a virtual one in
// a test session, Steam Input's) keeps controller prompts even while the player uses the keyboard.
// Things drawn next to the game's prompts follow this, not DS2Fix's own last-device tracking (input::PadUsedLast).

namespace gamepromptslogic {

enum class Prompts { Unknown, Keyboard, Pad };

constexpr Prompts FromPlatform(int platform) {
    if (platform == 1) return Prompts::Keyboard;
    if (platform >= 2 && platform <= 5) return Prompts::Pad;
    return Prompts::Unknown;  // not read (no singleton yet, pattern not found) or a value never seen
}

// Controller prompts? Unknown falls back to the device used last.
constexpr bool PadPrompts(int platform, bool padUsedLast) {
    Prompts p = FromPlatform(platform);
    return p == Prompts::Unknown ? padUsedLast : p == Prompts::Pad;
}

constexpr const char* Name(int platform) {
    switch (platform) {
        case 1: return "keyboard";
        case 2: return "Xbox 360";
        case 3: return "PS3";
        case 4: return "controller";
        case 5: return "PlayStation controller";
        default: return "unknown";
    }
}

}  // namespace gamepromptslogic
