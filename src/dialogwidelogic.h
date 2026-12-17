#pragma once
// The game's dialogs (the pause menu and other lists, the Yes / No popups) on screens wider than 16:9
// (fixes/dialogwide.cpp). Pure maths, unit tested (tests/test_dialogwide.cpp).
//
// Both movies have a 1280 x 720 stage, shown whole and centred in the viewport their control gets. The list's window
// (script class ui_core/genericselection) has a fixed Size of 1280 x 720, scaled by the screen's height and placed at
// 0,0, so on a wider screen its viewport is a 16:9 box at the left edge: 1920x1080 of 2560x1080, 2560x1440 of 3440x1440.
// The popup's window has the screen's size (AnchorRelSize), as every other menu's. The list's viewport becomes the
// whole screen too.
//
// The big item popup (InfoDialog: "Reaper Form", issue #6) has the same fault: its window has the screen's size, but the
// movie's control in it a fixed 1280 x 720. A scan of every window in scripts.obsp for that Size gave the others
// (Panel below). Anything else that gets the 16:9 box is only logged (fixes/dialogwide.cpp).
#include <cctype>
#include <string>

namespace dialogwide {
enum class Kind { Other, List, Popup, Panel };

// What a movie is, from its file name (_root._url). Panel: only centred, no shade drawn by DS2Fix.
inline Kind KindOf(std::string url) {
    for (auto& c : url) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    auto has = [&](const char* s) { return url.find(s) != std::string::npos; };
    if (has("genericselection")) return Kind::List;
    if (has("genericpopup")) return Kind::Popup;
    for (const char* s : {"infodialog", "imagedialog", "sharddialog", "3paneldialog", "weaponupgradedialog", "ingamedialog",
                          "genericitempopup", "merchantquestreward", "deathmenu"})
        if (has(s)) return Kind::Panel;
    return Kind::Other;
}

constexpr double kStageW = 1280.0, kStageH = 720.0;

struct Box {
    int l = 0, t = 0, w = 0, h = 0;
};

// Wider than 16:9 by at least 2 pixels (1366x768 is "16:9"). Nothing is changed on any other screen.
inline bool Wide(int bufferW, int bufferH) {
    return bufferW > 0 && bufferH > 0 && bufferW - bufferH * kStageW / kStageH >= 2.0;
}

// A dialog's viewport: true (and the whole screen in `out`) when the game gave the 16:9 box at the left edge.
inline bool Fix(const Box& b, int bufferW, int bufferH, Box& out) {
    if (!Wide(bufferW, bufferH) || b.l != 0 || b.t != 0 || b.w <= 0 || b.w >= bufferW) return false;
    const double want = bufferH * kStageW / kStageH;
    if (b.h < bufferH - 1 || b.h > bufferH || b.w < want - 2 || b.w > want + 2) return false;
    out = {0, 0, bufferW, bufferH};
    return true;
}

// Room beside the stage on each side, in stage units (0 at 16:9 and narrower): what the shade has to cover.
inline double SideRoom(int bufferW, int bufferH) {
    return Wide(bufferW, bufferH) ? (bufferW * kStageH / bufferH - kStageW) / 2 : 0;
}
}  // namespace dialogwide
