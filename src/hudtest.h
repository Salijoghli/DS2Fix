#pragma once
// Probe for the HUD layout presets (hudpresetlogic.h, fixes/hud.cpp; one section of a combined test session).
// Inactive unless the flag file DS2Fix_hudtest is in the game folder at launch: then it deletes the flag file and,
// once Death has been in gameplay with the HUD up for 2 s (plus "delay=<s>"), cycles the presets Original, Compact,
// Centered, Large live (through in-memory setting overrides and the HUD's normal reload: DS2Fix.ini is not written),
// holding each for "hold=<s>" seconds (default 2), and logs "HudTest:" lines:
//   - the screen size and, per preset, the [HUDLayout] values it works out for this screen;
//   - per part (Health, Potions, Gear, BossHealth, ButtonPrompts, Souls), for the parts that follow the gear icon
//     (Ammo pips, Splitter prompt text) or the health bars (combo counter), the minimap and the two Souls counters on
//     their own: its visible content on screen in pixels as drawn, whether it is inside the screen
//     (2 px tolerance) and, for the six movable parts, where the preset logic said it would be.
// Then every part at Scale 50, 100 and 150 (X / Y 0): each part's anchor (its content's corner / edge nearest the
// screen edge, hudpresets::ScaleAnchor) must stay within 2 px of where the game puts it (unless the part no longer
// fits there: then where the clamp puts it), and the part inside the screen; the potion slots instead within 4 px of
// their place docked under the health bars (hudpresets::PlaceDocked, at the bars' Scale).
// Original is the reference: a rect that is outside the screen in the game's own layout (a clip the game parks off
// screen) is not judged in the other steps. PASS needs every other measured rect inside the screen, every movable
// part where the logic put it (3 px + 2% of its size), the potion slots within 4 px of their place under the health
// bar (the game's offset, scaled with the bar) in every preset, the gem / Boatman coin counter within 4 px of its
// place beside the gilt counter (the game's offset between their bottom-left corners, scaled with Souls) in every
// preset and Scale step (not judged while one of them was never drawn), the anchors kept, and Health and Gear measured.
// "HudTest: RESULT PASS|FAIL|SKIP";
// All of it twice: with [HUDLayout] HealthSide ("HUD corner") = Top left, then Top right (health bars top right, potions
// under them, gear icon top left: the mirror image). Health, Potions and Gear are then judged mirrored back (the logic
// places them as the exact mirror image). Then the presets (no Scale steps) with Bottom left and Bottom right, judged
// as drawn against hudpresets::PlaceCorner (Original there is judged too: it is not the game's layout).
// Overlaps: in every preset in every corner, no two visible parts (the six movable ones, ammo pips, the Splitter prompt's
// text, the combo counter, the minimap) cover each other more than in the game's layout (Original, health bars left;
// that overlap allowed, grown with the parts' scale above 100%, never shrunk; 4 px tolerance).
// "showall=1": every HUD part is forced on screen meanwhile (fixes::hud::SetShowAll: health bars, potions, gilt and gem
// counters, a boss health bar, ammo pips and overheat meter, Splitter prompt, combo count, button prompts) and after
// each preset a "HudTest: SHOT Corner_<TopLeft|TopRight|BottomLeft|BottomRight>_<Preset>" line is logged and the layout held "shot=<s>" seconds (default 2)
// for a screenshot; switched back off at the end.
// SKIP when gameplay with the HUD never came within "timeout=<s>" (default 600). Afterwards the overrides are dropped
// and the HUD is back to the ini's layout. Only the current resolution is checked (the unit tests cover others).
// Needs the HUD visible (not hidden with the toggle key or [HUD] HideAll) and Death standing in gameplay.
// HudStartTest (same flag file, from launch): the first 150 frames after every world entry (Continue, a load, a travel)
// and every screen size change: each draw of the HUD's movies (fixes::hud::SetDrawTrace) and the hudcanvas clips the
// layout moves, per frame. A frame drawn on screen (not held off screen, hudstartlogic.h) with a movie or a visible clip
// elsewhere than at the end of the window (the finished layout) is a frame in a wrong layout; so is the Soul Splitter
// prompt on screen while it is to be hidden (hudstart::JudgeClip: its art faded out or the clip parked off screen shows
// nothing). One "HudStartTest:
// episode" line each (frames held, first frame shown, frames wrong); "HudStartTest: RESULT PASS|FAIL|SKIP"
// "startcheck=<s>" seconds after the first world entry (default 420), FAIL if any judged episode had a wrong frame.
// Judged: world entries, loads / travels (a loading screen since the last episode), resolution changes and windows that
// start when a menu opens or closes ("menu window": the pause menu draws the hudcanvas movie once at another size, same
// screen, no load; judged since the gear icon's after-menu 2 px move was fixed, 2026-12-14). HUD corner
// changes start no episode (the presets' own phase cycles them); test_hudstart covers their pending preset.
// Flag file content (optional, space or line separated): "delay=<0-3600>", "hold=<1-30>", "timeout=<30-3600>",
// "showall=<0|1>", "shot=<1-30>", "startcheck=<10-3600>".
#include <string>

namespace hudtest {
// After fixes::hud. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace hudtest
