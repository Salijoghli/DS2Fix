#pragma once
// Camera turn speed ([Camera] TurnSpeed, 1 = the game's): how fast the walking and the climbing camera turn with the controller and
// the mouse. Aiming keeps the game's own Aim Sensitivity option. See turnspeed.cpp.
namespace fixes::turnspeed {
void Install();
void Reload();
}  // namespace fixes::turnspeed
