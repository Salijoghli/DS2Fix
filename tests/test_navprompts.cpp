#include <doctest/doctest.h>

#include "navprompts.h"

using namespace navprompts;

TEST_CASE("navprompts: clip names follow NavigationBar.SetNavigationButton") {
    CHECK(ClipName("accept") == "m_AcceptButton");
    CHECK(ClipName("context2") == "m_Context2Button");
    CHECK(ClipName("dpad13") == "m_Dpad13Button");
    CHECK(ClipName("leftstick") == "m_LeftstickButton");
    CHECK(ClipName("Cancel") == "m_CancelButton");
    CHECK(ClipName("L3") == "m_L3Button");
}

TEST_CASE("navprompts: keys of the prompts") {
    CHECK(PromptKey("accept", 0) == VK_SPACE);
    CHECK(PromptKey("cancel", 0) == VK_ESCAPE);
    CHECK(PromptKey("context1", 0) == VK_RETURN);
    CHECK(PromptKey("context2", 0) == VK_TAB);
    CHECK(PromptKey("start", 'J') == 'J');       // bound key of the Chronicle menu command
    CHECK(PromptKey("select", VK_ESCAPE) == VK_ESCAPE);
    CHECK(PromptKey("start", 0) == 0);           // input map not readable
    CHECK(PromptKey("select", VK_MBUTTON) == 0); // bound to a mouse button: no key to send
    CHECK(PromptKey("special1", 'A') == 0);      // no key on PC
    CHECK(PromptKey("dpad13", 0) == 0);
    CHECK(PromptCommand("start") == kCmdChronicleMenu);
    CHECK(PromptCommand("select") == kCmdCharacterMenu);
    CHECK(PromptCommand("l3") == kCmdWatcher);
    CHECK(PromptCommand("accept") == 0);
}

TEST_CASE("navprompts: names are found case-insensitively") {
    CHECK(IndexOf("accept") == 0);
    CHECK(IndexOf("Context2") == 8);
    CHECK(IndexOf("r3") == kCount - 1);
    CHECK(IndexOf("l1") == -1);
    CHECK(IndexOf("") == -1);
}

TEST_CASE("navprompts: hit test picks the prompt under the pointer") {
    // Space Accept | Esc Back | Tab More Info, side by side on the bar (y 626..658).
    Rect r[3] = {{96, 626, 200, 658}, {200, 626, 290, 658}, {290, 626, 420, 658}};
    bool vis[3] = {true, true, true};
    CHECK(HitPrompt(r, vis, 3, 150, 640, 4) == 0);
    CHECK(HitPrompt(r, vis, 3, 250, 640, 4) == 1);
    CHECK(HitPrompt(r, vis, 3, 419, 657, 4) == 2);
    CHECK(HitPrompt(r, vis, 3, 422, 640, 4) == 2);   // in the margin
    CHECK(HitPrompt(r, vis, 3, 430, 640, 4) == -1);  // past it
    CHECK(HitPrompt(r, vis, 3, 150, 600, 4) == -1);  // above the bar
    vis[1] = false;
    CHECK(HitPrompt(r, vis, 3, 250, 640, 4) == -1);  // hidden prompt
    Rect bad[1] = {{0, 0, 0, 0}};
    bool one[1] = {true};
    CHECK(HitPrompt(bad, one, 1, 0, 0, 4) == -1);    // no bounds
}
