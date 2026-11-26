#pragma once
// Post-processing options: film grain (DS2Fix's own overlay; the game has none), depth of field strength, bloom
// strength, and on/off for colour grading, god rays and heat haze. Defaults leave the game's look unchanged.

namespace fixes::postfx {
void Install();  // code hooks (off the loader lock)
void Reload();   // re-read [PostFX] (menu changes apply live)
}  // namespace fixes::postfx
