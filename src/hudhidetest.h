#pragma once
// Probe for "the HUD stays hidden" (hudhidelogic.h, fixes/hud.cpp; regression suite, docs/regression.md). Inactive
// unless the flag file DS2Fix_hudhidetest is in the game folder at launch: then it deletes the flag file and, once
// Death has been in gameplay with the HUD up for 2 s (plus "delay=<s>"), forces every HUD part on screen the way the
// game's own movie code does (hud::SetShowAll: the boss bar's fade-in, the ammo pips of a gear change, the overheat
// meter, the Soul Splitter prompt, the potion slots) and runs three phases through in-memory overrides
// (DS2Fix.ini is never written):
//   shown   [HUD] HideAll 0, no part Hidden: the boss bar and the ammo pips must be on screen (else the probe can't
//           judge: FAIL "show all did not show ...")
//   H       HideAll 1 (what the H key does): boss bar, potion slots, ammo pips, overheat meter and Splitter prompt must
//           stay hidden in every sample, and the hide-UI flag must be held (hud::HiddenNow)
//   rows    HideAll 0 with BossHealth, GearIcon, Potions, Gilt and Minimap = Hidden: the same clips hidden (the gear
//           icon takes the pips, the overheat meter and the prompt along), and the gilt counter, the Boatman coin
//           counter beside it (the Gilt row hides both) and the minimap. Those three are judged when the shown phase
//           had them visible; gilt and minimap must be (FAIL otherwise), the Boatman counter only exists with coins.
// Samples every 0.25 s from 1 s into each 4 s phase (hud::RequestMeasure / Measured: the clips' _visible as the HUD
// update left them, after DS2Fix's hide passes). Afterwards the overrides are dropped, show-all is switched off and the
// HUD reloads its settings. "HudHideTest: SHOT hudhide_<phase>" per phase, "HudHideTest: RESULT PASS|FAIL|SKIP".
// SKIP when gameplay with the HUD never came within "timeout=<s>" (default 600). Presses nothing; don't run it at the
// same time as hudtest or hudalwaystest (they override the same rows): stagger their delay= values.
// Flag file content (optional): "delay=<0-3600>", "timeout=<30-3600>".
#include <string>

namespace hudhidetest {
// After fixes::hud. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace hudhidetest
