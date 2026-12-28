#pragma once
#include <cstdint>

// Sound captions ([Captions], off by default): short on-screen captions for important sounds (attack warnings, roars,
// puzzle sounds, pickups, low health, quest updates), with the side they come from when the sound has a place in the
// world. The table of sound events is captionlogic::kRules. See captions.cpp.

namespace fixes::captions {
// Being redesigned (combat events instead of sound names, one fixed place): disabled until then, like the enemy
// randomizer; [Captions] in DS2Fix.ini is ignored and the Mod Settings rows are greyed out.
constexpr bool kAvailable = true;
inline bool Available() { return kAvailable; }

void Install();  // after fixes::audio::Install (its sound event hook)
void Reload();   // re-read [Captions] (menus)

// For the HUD that shows only in fights: `player` = Death while an enemy that notices or attacks him is to be noted,
// nullptr = off. LastThreat: when that last happened (timing::Seconds; far in the past if never). With or without
// [Captions] on. Any thread.
void WatchThreats(void* player);
double LastThreat();

// The area the lines take on screen (pixels, on a bufferWidth x bufferHeight screen) as last placed, and when
// (timing::Ms). False before the first line. Game thread (fixes/hud.cpp keeps the button prompts off it).
bool LinesOnScreen(double& l, double& t, double& r, double& b, int& bufferWidth, int& bufferHeight, uint64_t& ms);

// The overlay (menu.cpp, render thread): there are lines to draw, and draws them (inside an ImGui frame).
bool Active();
void Draw();

// F2 > Dev > Testing: every sound event name, once each, in DS2Fix.log (to find names for new captions).
bool LogEvents();
void SetLogEvents(bool on);
}  // namespace fixes::captions
