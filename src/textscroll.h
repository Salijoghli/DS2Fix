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

// Dragging the scroll bar: the pointer at `pointerY` in the bar's own units (0 = its top), the bar `barHeight` long with
// a thumb `thumbHeight` long (0 if unknown). The thumb's centre follows the pointer: 0 = text at its start, 1 = end.
inline double DragFraction(double pointerY, double barHeight, double thumbHeight) {
    double travel = barHeight - std::max(0.0, thumbHeight);
    if (barHeight <= 0 || travel <= 0) return 0;
    return std::clamp((pointerY - std::max(0.0, thumbHeight) / 2) / travel, 0.0, 1.0);
}

// m_Text._y for a drag fraction (0 start .. 1 end).
inline double DraggedY(double fraction, double textHeight, double boxHeight) {
    double range = Range(textHeight, boxHeight);
    return range > 0 ? -std::clamp(fraction, 0.0, 1.0) * range : 0;
}

// The last line of the text is inside the box (text at `y`, within 1 px).
inline bool EndVisible(double y, double textHeight, double boxHeight) { return y + textHeight <= boxHeight + 1; }

// Pointer (mx, my) inside the rectangle (left, top, width, height), grown by `margin` on every side.
inline bool Inside(double mx, double my, double left, double top, double width, double height, double margin) {
    return width > 0 && height > 0 && mx >= left - margin && mx <= left + width + margin && my >= top - margin &&
           my <= top + height + margin;
}

// A movie's _root._url for matching page names: lower case with %XX escapes decoded. The game's URLs are escaped
// ("ui%5finventory/charactermenu%5fskills"), so "charactermenu_skills" never matched the raw URL (run28).
inline std::string UrlKey(const std::string& url) {
    auto hex = [](char c) {
        return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    };
    std::string out;
    for (size_t i = 0; i < url.size(); ++i) {
        char c = url[i];
        if (c == '%' && i + 2 < url.size() && hex(url[i + 1]) >= 0 && hex(url[i + 2]) >= 0) {
            c = static_cast<char>(hex(url[i + 1]) * 16 + hex(url[i + 2]));
            i += 2;
        }
        out += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }
    return out;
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
