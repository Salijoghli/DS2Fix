#pragma once
// Probe for [HUD] AlwaysShowHealth / AlwaysShowPotions / AlwaysShowGilt (fixes/hud.cpp; one section of a combined test
// session). Inactive unless the flag file DS2Fix_hudalwaystest is in the game folder at launch: then it deletes the
// flag file and, once Death has been in gameplay with the HUD up for 2 s (plus "delay=<s>"), runs four idle phases
// with in-memory setting overrides (DS2Fix.ini is not written; [HUD] HideAll and HideSouls are held off meanwhile):
//   off           all three off, 10 s (the game's own fade: reference)
//   all on        all three on, 10 s
//   potions only  only AlwaysShowPotions, 10 s (the potion slots without the health bars holding them up)
//   off again     all off, 12 s (the parts fade out again once the options are off)
// Every 0.5 s it logs each part's clip _alpha / _visible and state ("HudAlwaysTest:" lines): health bars
// (HudHealth HealthControl_mc, bar state 0 off .. 3 fading off), potion slots (hudcanvas _root.gearmenu,
// gearStayAlive, forceGearHide), gilt counter (HudSouls _root, currentState, forceShow).
// PASS: in "all on" every part, and in "potions only" the potion slots, are shown (visible, _alpha >= 95) in every
// sample from 3 s on, and no part that faded in "off" is still shown at the end of "off again". Samples taken outside
// gameplay or with the HUD hidden are not judged (too few: FAIL); potion slots the game itself hides (forceGearHide,
// e.g. none owned) are not judged. "HudAlwaysTest: RESULT PASS|FAIL|SKIP"; SKIP when gameplay with the HUD never came
// within "timeout=<s>" (default 600). Don't touch the controls while it runs (input shows the parts too).
// Flag file content (optional, space or line separated): "delay=<0-600>", "timeout=<30-3600>".
#include <string>

namespace hudalwaystest {
// After fixes::hud. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace hudalwaystest
