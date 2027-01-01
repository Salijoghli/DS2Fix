#pragma once
// PlayStation button pictures in the game's own menus, prompts and tutorials ([Controller] ButtonPrompts). See
// buttonart.cpp and buttonartlogic.h.
namespace fixes::buttonart {
void Install();  // before padbinds: reads code that its hook goes into
void Reload();   // the setting, live
}  // namespace fixes::buttonart
