#pragma once
// Scrolling the game's com.darksiders.components.ScrollingTextBox from outside (mouse wheel), and testing whether the
// pointer is over one. Pure functions on numbers read from the movie, so they are unit tested
// (tests/test_textscroll.cpp) without a game.
//
// The component (decompiled from the menus' SWFs) scrolls by moving its text field m_Text._y between
// -(m_Text._height - m_BaseHeight) and 0, and sets m_Scrollbar.position = |_y / range| * m_Text._height. These
// helpers use the same numbers and formulas, so the component's own D-pad scrolling and scroll bar agree with ours.

#include <algorithm>
#include <cmath>
#include <string>

namespace textscroll {

// How far the text can move (0 or less: it fits, nothing to scroll).
inline double Range(double textHeight, double boxHeight) { return textHeight - boxHeight; }

// m_Text._y after `notches` wheel notches (+ = wheel up = towards the start of the text): a quarter of the box per
// notch (at least 12 px), clamped to the component's range.
inline double ScrolledY(double y, double textHeight, double boxHeight, double notches) {
    double range = Range(textHeight, boxHeight);
    if (range <= 0) return 0;
    double step = std::max(12.0, boxHeight / 4);
    return std::clamp(y + notches * step, -range, 0.0);
}

// m_Scrollbar.position for text at `y`, as the component computes it.
inline double ScrollbarPosition(double y, double textHeight, double boxHeight) {
    double range = Range(textHeight, boxHeight);
    return range > 0 ? std::fabs(y / range) * textHeight : 0;
}

// Pointer (mx, my) inside the rectangle (left, top, width, height), grown by `margin` on every side.
inline bool Inside(double mx, double my, double left, double top, double width, double height, double margin) {
    return width > 0 && height > 0 && mx >= left - margin && mx <= left + width + margin && my >= top - margin &&
           my <= top + height + margin;
}

// "/m_PageMC/m_Info/m_DescriptionText" (a clip's _target) -> "_root.m_PageMC.m_Info.m_DescriptionText".
// Empty for anything that isn't a _level0 slash path.
inline std::string TargetToPath(const std::string& target) {
    if (target.empty() || target[0] != '/') return {};
    std::string out = "_root";
    if (target == "/") return out;
    for (size_t i = 0; i < target.size(); ++i) {
        char c = target[i];
        if (c == '/') {
            if (i + 1 == target.size() || target[i + 1] == '/') return {};
            out += '.';
        } else if (c == '.' || c == ':') {
            return {};
        } else {
            out += c;
        }
    }
    return out;
}

}  // namespace textscroll
