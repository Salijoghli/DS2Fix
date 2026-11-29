#pragma once
// Probe for the HUD layout presets (hudpresetlogic.h, fixes/hud.cpp; one section of a combined test session).
// Inactive unless the flag file DS2Fix_hudtest is in the game folder at launch: then it deletes the flag file and,
// once Death has been in gameplay with the HUD up for 2 s (plus "delay=<s>"), cycles the presets Original, Compact,
// Centered, Large live (through in-memory setting overrides and the HUD's normal reload: DS2Fix.ini is not written),
// holding each for "hold=<s>" seconds (default 2), and logs "HudTest:" lines:
//   - the screen size and, per preset, the [HUDLayout] values it works out for this screen;
//   - per part (Health, Potions, Gear, BossHealth, ButtonPrompts, Souls) and for the parts that follow the gear icon
//     (Ammo pips, Splitter prompt): its visible content on screen in pixels as drawn, whether it is inside the screen
//     (2 px tolerance) and, for the six movable parts, where the preset logic said it would be.
// Original is the reference: a rect that is outside the screen in the game's own layout (a clip the game parks off
// screen) is not judged in the other presets. PASS needs every other measured rect inside the screen, every movable
// part where the logic put it (3 px + 2% of its size), and Health and Gear measured. "HudTest: RESULT PASS|FAIL|SKIP";
// SKIP when gameplay with the HUD never came within "timeout=<s>" (default 600). Afterwards the overrides are dropped
// and the HUD is back to the ini's layout. Only the current resolution is checked (the unit tests cover others).
// Needs the HUD visible (not hidden with the toggle key or [HUD] HideAll) and Death standing in gameplay.
// Flag file content (optional, space or line separated): "delay=<0-600>", "hold=<1-30>", "timeout=<30-3600>".
#include <string>

namespace hudtest {
// After fixes::hud. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace hudtest
