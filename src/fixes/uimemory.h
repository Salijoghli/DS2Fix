#pragma once
// Scaleform UI memory: extends the game's fixed UI memory arenas (the HUD crashes when its arena runs out) and logs
// the HUD movie's memory use. Install after damagenumbers (reads its developer test switch), before the game
// creates its UI.
namespace fixes::uimemory {
void Install();
}
