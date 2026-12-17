#pragma once
// The game's confirmation box (movie ui_core/genericpopup: Quit, Restart from checkpoint, the shop's and the sacrifice
// screen's questions) sized to its text (menu/native.cpp). Pure, unit tested (tests/test_popup.cpp). Stage units.
//
// The movie has one fixed layout for the longest texts; a short question left a big empty gap above Yes / No.
#include <algorithm>
#include <cmath>

namespace popuplogic {
// Where the movie has its title and question, as `_y` reads. A text field's `_y` is its top edge, and the fields' bounds
// start 2 above their place in the SWF's tags (177 / 249), so it reads 175 / 247 (game, 2026-12-17). Until then the
// tags' numbers were expected, no box was ever recognised and every one kept the gap.
constexpr double kTitleY = 175, kMessageY = 247;
constexpr double kYesY = 387, kNoY = 423, kButtonStep = 36;  // the movie's own rows
constexpr double kGutter = 4;                                // a text field's 2 px above and below its text
constexpr double kTextGap = 26;                              // from the end of the question to Yes
constexpr double kFrameBottom = 501, kRowHeight = 37.25;     // the movie's frame, a row's field
constexpr double kBottomMargin = 30;                         // below the last row, as in the pause menu

inline bool IsPopup(double titleY, double messageY) {
    return std::fabs(titleY - kTitleY) < 1 && std::fabs(messageY - kMessageY) < 1;
}

// Rows the dialog shows, from the movie's g_SelectionMode: 0 Accept / Cancel, 1 Yes / No, 2 Accept, else none.
inline int Rows(double mode) { return mode == 0 || mode == 1 ? 2 : mode == 2 ? 1 : 0; }

struct Fitted {
    double textEnd = 0, yes = 0, no = 0, lastRowEnd = 0, bottom = 0;
};
// The rows a normal gap under the question (`textHeight`: the field's), the frame ending the pause menu's gap below the
// last one. Never lower than the movie's own places (a question that fills its field).
inline Fitted Fit(double textHeight, int rows) {
    Fitted f;
    f.textEnd = kMessageY + textHeight + kGutter;
    f.yes = std::round(std::min(kYesY, f.textEnd + kTextGap));
    f.no = f.yes + kButtonStep;
    f.lastRowEnd = (rows >= 2 ? f.no : f.yes) + kRowHeight;
    f.bottom = std::round(std::min(kFrameBottom, f.lastRowEnd + kBottomMargin));
    return f;
}
}  // namespace popuplogic
