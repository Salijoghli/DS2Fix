#pragma once
// The pause menu, the game's other lists and its Yes / No popups on screens wider than 16:9: centred, with their dark
// shade over the whole screen (dialogwidelogic.h). Always on; 16:9 and narrower screens are left alone.
#include <cstdint>

#include "dialogwidelogic.h"

namespace fixes::dialogwide {
// Called by the SetViewport hook (hud.cpp) for every movie that isn't one of the HUD's, before it is drawn (game
// thread). `box` is the viewport the game gives it. True when `out` is to be used instead.
bool OnViewport(void* movie, void* root, const ::dialogwide::Box& box, int bufferW, int bufferH, ::dialogwide::Box& out);

// The game destroys this movie (hud.cpp's destructor hook): the next one at its address is another one (the wipe as a menu
// closes comes a frame after the menu's movies are gone).
void Forget(void* movie);

// For the dialogwidetest probe: the dialog last drawn (also on 16:9 screens). Game thread.
struct Seen {
    void* movie = nullptr;
    uint64_t frame = 0;
    bool popup = false;
    bool shaded = false;         // the shade's sides are drawn
    ::dialogwide::Box first;     // the game's viewport at this movie's first draw at this screen size
    ::dialogwide::Box game, used;  // at the last draw
    int bufferW = 0, bufferH = 0;
};
const Seen& Last();
}  // namespace fixes::dialogwide
