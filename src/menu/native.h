#pragma once
// "Mod Settings" and "Restart from checkpoint" entries in the game's own pause menu, "Mod Settings" in the title menu
// (see docs/development.md, The game's menus behind the Mod Settings page).

#include <cstdint>
#include <string>
#include <vector>

namespace menu::native {
void Install(const std::wstring& gameDir);  // gameDir: test flag file DS2Fix_pausetest
// Test probe: fn(root, rows) runs on the game thread each time the pause menu list is set up with
// DS2Fix's rows and drawn (Callback_ShowDialog done), before the movie's next draw. One listener.
void SetPauseShownListener(void (*fn)(void* root, int rows));
// Test probes (loadtest): the next pause menu preselects "Restart from checkpoint", and Yes in its confirmation. Any
// thread.
void ArmTestRestart();
// The last pause menu shown offered the "Photo mode" row (phototest).
bool PhotoRowShown();
// Test probe (phototest): the shown pause menu's "Photo mode" row is chosen at its next draw (as a click). Any thread.
void TestChoosePhotoRow();
// Test probe (camedtest): the shown pause menu's "Mod Settings" row is chosen at its next draw (as a click). Any thread.
void TestChooseModRow();
// Test probe (camedtest): draws of genericselection lists (the pause menu) since startup, and how many of them had the
// list visible (its root not hidden by the camera editor's closing). Counted just before each draw. Any thread.
struct SelectionDraws {
    uint32_t drawn = 0, shown = 0;
};
SelectionDraws GetSelectionDraws();

// Test probe (pausetest): the next pause menu leaves out Photo mode (drop 1) or Restart and Photo mode (2), as when
// photo mode isn't available or in a state without Restart. Any thread.
void SetTestDrop(int drop);
// The next genericpopup text the game sends as `key` (its raw "$..." localization key) is shown as `text` (HTML)
// instead, and the popup is fitted to it as usual. One shot; an empty text clears it. Game thread. For
// fixes/sacrifice's warning before a legendary is sacrificed (the game's possessed weapon popup, its own title and
// buttons).
void SetPopupText(const char* key, const std::string& text);
// The game's own Yes / No box over the inventory (the one it asks with before a sacrifice), with this title and text (plain).
// Only from inside a call the inventory movie is making (an ExternalInterface filter). yes() runs on the game thread when Yes
// is chosen; the game itself is told No, so nothing of its own happens. False if it could not be asked.
bool AskInInventory(const std::string& title, const std::string& text, void (*yes)());
// The same over a merchant's window (his "Sell?" box), from inside a call the merchant movie is making.
bool AskInShop(const std::string& title, const std::string& text, void (*yes)());
// getActiveSaveSlot (int(void*), `this` unused: the active save slot), taken from Save.loadContinueGame before
// Restart from checkpoint hooks it; 0 if not found. For fixes/title, which must not resolve that hooked pattern again.
uintptr_t ActiveSaveSlotFunction();
// menu/bosslist.cpp: the next pause menu drawn (or the one that is up) becomes the list of bosses to fight again. Any thread.
void WantBossList(bool on);
bool BossListUp();  // it did, since WantBossList(true)
// Reloads the active save slot as "Restart from checkpoint" does, through `movie` (a movie of the game that is up, e.g.
// the HUD's in its update). Game thread. False if the game refused.
bool ReloadLastSave(void* movie);
// Loads of a save the game has taken since startup (a death, Restart from checkpoint, the save list). Any thread.
unsigned SaveLoads();
void NoteSaveLoad();  // fixes/title: a save picked in the save list
// The pause list as DS2Fix last set it up (game thread, while it is shown): per movie row its label (the game's text
// key or DS2Fix's label), what choosing it does ("game", "restart", "photo", "modsettings", "f2menu") and the game's
// index it is handed with that index's text; the frame's bottom edge, the row step and the frame seam (stage px).
struct PauseRow {
    std::string label, action, gameText;
    int game = -1;
};
struct PauseInfo {
    std::vector<PauseRow> rows;
    int gameRows = 0;
    double frameBottom = 0, rowStep = 0, seam = 0;
    // The rows were added at a later draw (SelectionDraw's fallback), not at the game's ShowDialog: the game's calls
    // into the movie didn't reach DS2Fix.
    bool late = false;
};
PauseInfo GetPauseInfo();
}
