#pragma once
#include <string>

namespace fixes::menuscroll {
// Mouse wheel scrolls lists and scroll bars in the game's menus. gameDir: for the test flag file.
void Install(const std::wstring& gameDir);

// For the item text probe (itemtexttest.cpp), game thread: scroll the shown Character / Skills page description by
// `notches` wheel notches (+ = towards the start) the way Page Up / Page Down do, and drag its scroll bar to
// `fraction` (0 = start, 1 = end) through the scroll bar drag code. Applied on the page's next draw.
void TestScrollDescription(int notches);
void TestDragDescription(double fraction);
}
