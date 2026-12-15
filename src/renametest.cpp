// Weapon renaming probe (see renametest.h).

#include "renametest.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>

#include "fixes/appearancemenu.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/itemhelp.h"
#include "fixes/keybinds.h"
#include "fixes/navbar.h"
#include "fixes/rename.h"
#include "fixes/sacrifice.h"
#include "gfx.h"
#include "input.h"
#include "itemhelplogic.h"
#include "log.h"
#include "memory.h"
#include "navprompts.h"
#include "patches.h"
#include "probelogic.h"
#include "timing.h"

namespace renametest {
namespace {
namespace rn = fixes::rename;
namespace am = fixes::appearancemenu;
namespace sac = fixes::sacrifice;

using GetPlayer_t = void*(__fastcall*)(void*);
using GetInventory_t = void**(__fastcall*)(void*, void**);
GetPlayer_t g_getPlayer = nullptr;
GetInventory_t g_getInventory = nullptr;
constexpr int kInvContainers = 0x18;  // Inventory: Container** (count +0x20)
constexpr int kContItems = 0x30;      // Container: Item** (count +0x38)
constexpr const char* kHeaderText = "_root.m_PageMC.m_ItemSelection.m_ItemHeader.text";
constexpr const char* kTyped = "rename probe";
constexpr const char* kNamed = "rename prob";

enum class Step {
    WaitGameplay, OpenMenu, WaitMenu, InvTab, Settle, Category, Popup, PopupClick, EditorOpen, EditorType, Typed,
    TypedEnter, Accepted, AcceptedNext, OncePopup, OncePick, OnceClosed, EscPopup, EscEditor, EscDone, LongPopup, LongEditor, LongTyped, LongCommitted,
    LongNext, ClearPopup, ClearEditor, ClearClick, ClearDone, ClearNext, Close, ClickPrompt, FeedClick, FeedOpen,
    FeedCount, FeedPick, FeedPopup, FeedAfter, FeedLevelUp, FeedChoose, FeedCommit, FeedClosing, FeedEditor,
    FeedEditorEsc, FeedDone, Done
};
// `feed=1`: the sacrifice-screen level-up path instead of the rename checks: the weapon is set one level below its
// cap, unnamed, the probe opens its sacrifice screen (popup Upgrade) and feeds it with real key presses (Space on the
// highlighted item, Space on Sacrifice, Space on a confirmation, Space twice on the level-up) until the level-up maxes
// it; the screen closes (Esc if it stays) and the name editor must open by itself on that weapon.
bool g_feed = false;
bool g_feedAfter = false;  // `feed=2`: the rename checks first, then the feed path in the same menu (the regression)
int g_feedTries = 0;
bool g_feedConfirmed = false;
constexpr const char* kFeedPopup = "_root.m_FeedableInventory.m_SelectionPopup._visible";
constexpr const char* kFeedCount = "_root.m_FeedableInventory.inventoryDataProvider.length";
constexpr const char* kLevelUp = "_root.m_LevelUp.m_isLevelUpActive";
constexpr const char* kLevelUpPane = "_root.m_LevelUp.m_isSelectionPaneActive";
// The session's watcher grabs the screen 0.7-1 s after a SHOT line: the state stays this long after it.
constexpr double kShotHold = 1.2;
double g_holdUntil = 0;
Step g_step = Step::WaitGameplay;
double g_t = 0, g_delay = 3, g_firstPlay = -1;
timing::Sustain g_steady;
bool g_finished = false;

void* g_item = nullptr;
std::string g_container, g_original, g_own;
int g_index = -1, g_grid = -1, g_level0 = 0, g_cap0 = 0, g_closeTries = 0;
int g_firstRows = 0;  // the unnamed weapon's popup rows (Change Name in place of the greyed Upgrade)
bool g_levelChanged = false, g_prepared = false;
int g_fails = 0;
std::string g_failText;

// ---- the bottom bar: the editor's prompts while it is open, the game's back after it
std::string g_barBefore;  // the game's prompts when the editor took the bar
void Check(bool ok, const std::string& what);

void CheckEditorBar() {
    std::string shown = fixes::navbar::PromptsShown();
    g_barBefore = fixes::navbar::PromptsBefore();
    logger::Info("RenameTest: bar while editing: {} (the game's before: {})", shown, g_barBefore);
    Check(fixes::navbar::ShowingPrompts(), "the editor's prompts are on");
    Check(shown.find("(accept: Enter)") != std::string::npos && shown.find("(cancel: Esc)") != std::string::npos,
          "the bar shows Accept (Enter) and Cancel (Esc)");
    Check(shown.find("context1") == std::string::npos && shown.find("context2") == std::string::npos,
          "the game's other prompts are hidden");
    Check(!g_barBefore.empty() && g_barBefore != shown, "the game's prompts were saved");
}

void CheckBarBack(const char* after) {
    std::string shown = fixes::navbar::PromptsShown();
    Check(!fixes::navbar::ShowingPrompts() && shown == g_barBefore,
          std::string("the game's prompts are back after ") + after + " (" + shown + ")");
}

// ---- clicks on a bar prompt: real mouse input (raw moves steered onto the prompt, left down / up), as a player's
std::string g_clickSlot;
Step g_afterClick = Step::Done;
int g_clickMoves = 0, g_clickPhase = 0, g_clickWait = 0;
double g_clickAt = 0, g_gainX = 1, g_gainY = 1, g_lastX = 0, g_lastY = 0, g_sentX = 0, g_sentY = 0;
bool g_moved = false;

void SendMouse(DWORD flags, long dx = 0, long dy = 0) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.dwFlags = flags;
    input::Send(in);
}

void Go(Step s);
void ClickPrompt(const char* slot, Step after) {
    g_clickSlot = slot;
    g_afterClick = after;
    g_clickMoves = g_clickPhase = g_clickWait = 0;
    g_moved = false;
    Go(Step::ClickPrompt);
}

// One frame of the click; returns false while it is still going. `ok`: the click went out.
bool TickClick(double now, double t, bool& ok) {
    ok = false;
    navprompts::Rect r;
    double px = 0, py = 0;
    if (g_clickPhase == 1) {
        if (now - g_clickAt < 0.08) return false;
        SendMouse(MOUSEEVENTF_LEFTUP);
        ok = true;
        return true;
    }
    if (!fixes::navbar::PromptGeometry(g_clickSlot.c_str(), r, px, py)) return t > 5;
    if (r.Contains(px, py, 0) && px > r.xMin + 2 && px < r.xMax - 2 && fixes::navbar::PointerOnPrompt()) {
        logger::Info("RenameTest: pointer on the bar's {} prompt after {} moves; clicking", g_clickSlot, g_clickMoves);
        SendMouse(MOUSEEVENTF_LEFTDOWN);
        g_clickPhase = 1;
        g_clickAt = now;
        return false;
    }
    if (++g_clickWait < 4) return false;  // a few frames for the pointer to follow
    g_clickWait = 0;
    if (g_clickMoves >= 80) return true;
    if (g_moved) {
        double ox = px - g_lastX, oy = py - g_lastY;
        if (std::abs(ox) > 1 && std::abs(g_sentX) > 2) g_gainX = std::clamp(g_sentX / ox, 0.1, 20.0);
        if (std::abs(oy) > 1 && std::abs(g_sentY) > 2) g_gainY = std::clamp(g_sentY / oy, 0.1, 20.0);
    }
    double dx = std::clamp((r.CenterX() - px) * g_gainX, -300.0, 300.0);
    double dy = std::clamp((r.CenterY() - py) * g_gainY, -300.0, 300.0);
    g_lastX = px;
    g_lastY = py;
    g_sentX = dx;
    g_sentY = dy;
    g_moved = true;
    ++g_clickMoves;
    SendMouse(MOUSEEVENTF_MOVE, static_cast<long>(dx), static_cast<long>(dy));
    return false;
}

// ---- key presses: each held over a few frames (the game reads the keyboard once per frame)
std::deque<int> g_keys;
int g_holdVk = 0, g_holdFrames = 0, g_gapFrames = 0;
double g_holdUpAt = 0;

void SendVk(int vk, bool up) {
    INPUT in{};
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

void Type(const char* text) {
    for (const char* p = text; *p; ++p) {
        char c = *p;
        if (c >= 'a' && c <= 'z') g_keys.push_back(c - 'a' + 'A');
        else if (c >= '0' && c <= '9') g_keys.push_back(c);
        else if (c == ' ') g_keys.push_back(VK_SPACE);
    }
}
void Key(int vk, int times = 1) {
    for (int i = 0; i < times; ++i) g_keys.push_back(vk);
}
bool KeysDone() { return g_keys.empty() && !g_holdVk && g_gapFrames == 0; }

void TickKeys(double now) {
    if (g_holdVk) {
        if (++g_holdFrames < 3 || now < g_holdUpAt) return;
        SendVk(g_holdVk, true);
        g_holdVk = 0;
        g_gapFrames = 2;
        return;
    }
    if (g_gapFrames > 0) {
        --g_gapFrames;
        return;
    }
    if (g_keys.empty()) return;
    g_holdVk = g_keys.front();
    g_keys.pop_front();
    g_holdFrames = 0;
    g_holdUpAt = now + 0.06;
    SendVk(g_holdVk, false);
}

void Go(Step s) {
    g_step = s;
    g_t = timing::Seconds();
}

void Shot(const char* name) {
    logger::Info("RenameTest: SHOT {}", name);
    g_holdUntil = timing::Seconds() + kShotHold;
}

void Check(bool ok, const std::string& what) {
    logger::Info("RenameTest:   {} {}", ok ? "ok  " : "FAIL", what);
    if (!ok) {
        ++g_fails;
        if (g_failText.size() < 600) g_failText += (g_failText.empty() ? "" : "; ") + what;
    }
}

bool CharacterMenuInFront() {
    const char* w = fixes::gamestate::ActiveWindowName();
    return w && _strnicmp(w, "ui_inventory/charactermenu", 26) == 0;
}

bool FeedNum(const char* path, double& v) {
    void* root = fixes::itemhelp::InventoryRoot();
    return root && gfx::GetNumber(root, path, v);
}
bool FeedFlag(const char* path) {
    double v = 0;
    return FeedNum(path, v) && v != 0;
}

std::string Header() {
    std::string s;
    if (void* root = fixes::itemhelp::InventoryRoot()) gfx::GetString(root, kHeaderText, s);
    return s;
}

// The name as the item screens show it: itself, or with Accessibility > Text's tags on ([ItemPanel] RarityName /
// LevelMarker) followed by " (Possessed[, level too high])".
bool ShownWithTags(const std::string& shown, const std::string& name) {
    if (shown == name) return true;
    return !name.empty() && shown.size() > name.size() + 3 && shown.compare(0, name.size(), name) == 0 &&
           shown.compare(name.size(), 2, " (") == 0 && shown.back() == ')';
}
// The game's own name may also have lost its "Possessed" in front (itemhelplogic::DropRarityPrefix).
bool ShownAs(const std::string& shown, const std::string& name) {
    return ShownWithTags(shown, name) || ShownWithTags(shown, itemhelplogic::DropRarityPrefix(name, 5));
}

// The header field's inner width (its box minus the gutters), 0 if unreadable.
double HeaderFieldRoom() {
    double w = 0, xs = 100;
    void* root = fixes::itemhelp::InventoryRoot();
    if (!root || !gfx::GetNumber(root, "_root.m_PageMC.m_ItemSelection.m_ItemHeader.textField._width", w)) return 0;
    gfx::GetNumber(root, "_root.m_PageMC.m_ItemSelection.m_ItemHeader.textField._xscale", xs);
    return (xs > 1 ? w * 100 / xs : w) - 4;
}

// The weapon's grid entry now (the refresh after a rename may order the grid differently).
int FindGrid() {
    int idx[256];
    int n = am::GridContainerIndices(idx, 256);
    for (int i = 0; i < n; ++i)
        if (idx[i] == g_index) return i;
    return -1;
}

void Pick() {
    g_grid = FindGrid();
    if (g_grid >= 0) am::PickEntry(g_grid);
}

void Restore() {
    if (!g_prepared) return;
    g_prepared = false;
    if (g_levelChanged) sac::SetPossessedLevel(g_item, g_level0, g_cap0);
    bool named = rn::SetName(g_item, g_original);
    int l = -1, c = -1, x = -1;
    sac::PossessedLevel(g_item, l, c, x);
    Check(named && rn::CustomName(g_item) == g_original && l == g_level0 && c == g_cap0,
          "weapon put back (name \"" + rn::CustomName(g_item) + "\", level " + std::to_string(l) + " of " +
              std::to_string(c) + ")");
}

void Finish(const char* verdict, const std::string& why) {
    Restore();
    std::string v = verdict;
    if (v == "PASS" && g_fails) v = "FAIL";
    logger::Info("RenameTest: RESULT {} {}{}", v, why, g_failText.empty() ? "" : " (" + g_failText + ")");
    g_finished = true;
    Go(Step::Done);
}

// Every item in the player's containers (borrowed pointers).
int CollectRaw(void** out, int max) {
    int n = 0;
    __try {
        void* player = g_getPlayer(nullptr);
        if (!player) return -1;
        void* inv = nullptr;
        g_getInventory(player, &inv);
        if (!inv) return -2;
        auto* b = static_cast<char*>(inv);
        int nc = *reinterpret_cast<int*>(b + kInvContainers + 8);
        void** cs = *reinterpret_cast<void***>(b + kInvContainers);
        for (int i = 0; i < nc && i < 64 && cs; ++i) {
            auto* c = static_cast<char*>(cs[i]);
            if (!c) continue;
            int ni = *reinterpret_cast<int*>(c + kContItems + 8);
            void** items = *reinterpret_cast<void***>(c + kContItems);
            for (int k = 0; k < ni && k < 1024 && items && n < max; ++k)
                if (items[k]) out[n++] = items[k];
        }
        if (_InterlockedDecrement(reinterpret_cast<volatile long*>(b + 8)) == 0) {
            *reinterpret_cast<uint32_t*>(b + 8) = 0xDEADDEAD;
            (*reinterpret_cast<void(__fastcall***)(void*, int)>(inv))[0](inv, 1);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -3;
    }
    return n;
}

bool Prepare() {
    static void* items[2048];
    int n = CollectRaw(items, 2048);
    if (n < 0) {
        Finish("FAIL", "inventory not readable");
        return false;
    }
    void* first = nullptr;
    for (int i = 0; i < n && !g_item; ++i) {
        int level = 0, cap = 0, xp = 0;
        if (!sac::PossessedLevel(items[i], level, cap, xp)) continue;
        std::string c;
        int idx = -1;
        if (!rn::ItemPlace(items[i], c, idx)) continue;
        logger::Info("RenameTest: possessed weapon {} {}: level {} of {}, name \"{}\"", c, idx, level, cap,
                     rn::CustomName(items[i]));
        if (!first) first = items[i];
        if (level >= cap) g_item = items[i];
    }
    if (!g_item) g_item = first;
    if (!g_item) {
        Finish("SKIP", "no possessed weapon in the inventory");
        return false;
    }
    rn::ItemPlace(g_item, g_container, g_index);
    int xp = 0;
    sac::PossessedLevel(g_item, g_level0, g_cap0, xp);
    g_original = rn::CustomName(g_item);
    g_prepared = true;
    if (g_feed) {
        g_levelChanged = g_cap0 >= 2 && sac::SetPossessedLevel(g_item, g_cap0 - 1, g_cap0);
        logger::Info("RenameTest: feed: {} {} set to level {} of {} for the sacrifice screen's last level-up ({}, xp {})",
                     g_container, g_index, g_cap0 - 1, g_cap0, g_levelChanged ? "ok" : "FAILED", xp);
    } else if (g_level0 < g_cap0) {
        g_levelChanged = sac::SetPossessedLevel(g_item, g_cap0, g_cap0);
        logger::Info("RenameTest: no maxed possessed weapon: {} {} set to its cap for the check ({})", g_container,
                     g_index, g_levelChanged ? "ok" : "FAILED");
    }
    if (!g_original.empty()) Check(rn::SetName(g_item, ""), "existing name \"" + g_original + "\" cleared for the check");
    g_own = rn::DisplayName(g_item);
    logger::Info("RenameTest: checking {} {} (\"{}\")", g_container, g_index, g_own);
    return true;
}

void Run(double now) {
    TickKeys(now);
    if (now < g_holdUntil) {  // a screenshot is being taken of this state
        g_t = now;
        return;
    }
    double t = now - g_t;
    void* root = fixes::itemhelp::InventoryRoot();
    switch (g_step) {
        case Step::WaitGameplay:
            return;
        case Step::OpenMenu: {
            if (!Prepare()) return;
            int bound = fixes::keybinds::GameplayInput(navprompts::kCmdChronicleMenu);
            int vk = probelogic::MenuKey(bound, bound && navprompts::IsMouseVk(bound));
            logger::Info("RenameTest: opening the Character Menu (key {:#x})", vk);
            Key(vk);
            return Go(Step::WaitMenu);
        }
        case Step::WaitMenu:
            if (CharacterMenuInFront()) return Go(Step::InvTab);
            if (t > 8) return Finish("FAIL", "the Character Menu did not open");
            return;
        case Step::InvTab: {
            if (root) return Go(Step::Settle);
            static const char* const kInv[] = {"inventory"};
            char tabs[256];
            int index = -1;
            int r = am::ClickMenuTab(kInv, 1, tabs, sizeof tabs, &index);
            if (r < 0 || t > 15) return Finish("FAIL", std::string("no Inventory tab (tabs: ") + tabs + ")");
            return;
        }
        case Step::Settle:
            if (!root) return t > 15 ? Finish("FAIL", "the inventory did not open") : void();
            if (!am::PageSettled()) return t > 10 ? Finish("FAIL", "the inventory page did not settle") : void();
            am::ShowCategory(g_container.c_str());
            return Go(Step::Category);
        case Step::Category: {
            if (t < 1.0) return;
            int idx[256];
            int n = am::GridContainerIndices(idx, 256);
            g_grid = FindGrid();
            logger::Info("RenameTest: category '{}' (last request '{}'): {} entries, the weapon at {}", g_container,
                         am::LastCategoryRequest(), n, g_grid);
            if (g_grid < 0) return Finish("FAIL", "the weapon is not in its category's grid");
            Check(ShownAs(rn::Translate(rn::GridEntryName(g_grid)), g_own),
                  "grid entry shows the weapon's own name (\"" + rn::Translate(rn::GridEntryName(g_grid)) + "\")");
            am::PickEntry(g_grid);
            return Go(Step::Popup);
        }
        case Step::Popup: {
            if (t < 0.6) return;
            std::string ids = rn::PopupRowIds();
            if (g_feed) {
                logger::Info("RenameTest: feed: popup rows {}", ids);
                Shot("feed-popup");
                return Go(Step::FeedClick);
            }
            int rows = ids.empty() ? 0 : 1 + static_cast<int>(std::count(ids.begin(), ids.end(), ','));
            Check(ids.find("changename") != std::string::npos, "popup has Change Name (rows: " + ids + ")");
            Check(ids.find("upgradefail") == std::string::npos, "popup has no greyed Upgrade");
            Check(rows <= 5, "popup has at most 5 rows (" + std::to_string(rows) + ")");
            g_firstRows = rows;
            Shot("popup");
            return Go(Step::PopupClick);
        }
        case Step::PopupClick:
        case Step::EscPopup:
        case Step::LongPopup:
        case Step::ClearPopup: {
            if (g_step != Step::PopupClick && t < 0.6) return;
            bool clicked = rn::ClickPopupRow("changename");
            Check(clicked, "Change Name clicked");
            if (!clicked) return Finish("FAIL", "no Change Name row to click");
            return Go(g_step == Step::PopupClick ? Step::EditorOpen
                      : g_step == Step::EscPopup ? Step::EscEditor
                      : g_step == Step::LongPopup ? Step::LongEditor
                                                  : Step::ClearEditor);
        }
        case Step::EditorOpen:
            if (t < 0.4) return;
            Check(rn::Editing() && rn::EditedItem() == g_item, "the editor is open on the weapon");
            Check(rn::EditText().empty(), "it starts empty (\"" + rn::EditText() + "\")");
            if (!rn::Editing()) return Finish("FAIL", "the editor did not open");
            CheckEditorBar();
            Shot("editor");
            return Go(Step::EditorType);
        case Step::EditorType:
            Type(kTyped);
            Key(VK_BACK);
            return Go(Step::Typed);
        case Step::Typed:
            if (!KeysDone() || t < 0.3) return;
            Check(rn::EditText() == kNamed, "typed \"" + rn::EditText() + "\" (want \"" + kNamed + "\")");
            Check(CharacterMenuInFront() && root, "the menu stayed open while typing (the 'o' is the menu key)");
            Shot("typed");
            return Go(Step::TypedEnter);
        case Step::TypedEnter:
            Key(VK_RETURN);
            return Go(Step::Accepted);
        case Step::Accepted:
            if (!KeysDone() || t < 0.6) return;
            g_grid = FindGrid();
            Check(!rn::Editing(), "Enter closed the editor");
            Check(rn::CustomName(g_item) == kNamed, "UserCustomName \"" + rn::CustomName(g_item) + "\"");
            Check(rn::DisplayName(g_item) == kNamed, "getName \"" + rn::DisplayName(g_item) + "\"");
            Check(ShownAs(rn::GridEntryName(g_grid), kNamed), "grid entry \"" + rn::GridEntryName(g_grid) + "\"");
            Check(ShownAs(Header(), kNamed), "item header \"" + Header() + "\"");
            Check(CharacterMenuInFront() && root, "the inventory is still open");
            CheckBarBack("Enter");
            Shot("renamed");
            return Go(Step::AcceptedNext);
        case Step::AcceptedNext:
            Pick();
            return Go(Step::OncePopup);
        case Step::OncePopup: {  // named once: no Change Name, and the greyed Upgrade is gone (one row less)
            if (t < 0.6) return;
            std::string ids = rn::PopupRowIds();
            int rows = ids.empty() ? 0 : 1 + static_cast<int>(std::count(ids.begin(), ids.end(), ','));
            Check(ids.find("changename") == std::string::npos, "named: no Change Name (rows: " + ids + ")");
            Check(ids.find("upgradefail") == std::string::npos, "named: no greyed Upgrade");
            Check(rows == g_firstRows - 1, "named: one row less (" + std::to_string(rows) + " of " +
                                                std::to_string(g_firstRows) + ")");
            Check(ids.size() >= 6 && ids.compare(ids.size() - 6, 6, "cancel") == 0, "named: Cancel is still last");
            Shot("named-popup");  // held before the click (a click in this tick would close it before the grab)
            return Go(Step::OncePick);
        }
        case Step::OncePick:
            rn::ClickPopupRow("cancel");
            return Go(Step::OnceClosed);
        case Step::OnceClosed:
            if (t < 0.6) return;
            Check(!rn::Editing(), "Cancel on the named weapon's popup opens no editor");
            Check(rn::SetName(g_item, ""), "name cleared by the probe for the next steps");
            Pick();
            return Go(Step::EscPopup);
        case Step::EscEditor:
            if (t < 0.4) return;
            Check(rn::Editing() && rn::EditText().empty(), "editor open again, empty (\"" + rn::EditText() + "\")");
            Type("x");
            return ClickPrompt("cancel", Step::EscDone);  // a click on the bar's Cancel = Esc
        case Step::EscDone:
            if (!KeysDone() || t < 0.6) return;
            Check(!rn::Editing(), "a click on the bar's Cancel closed the editor");
            Check(rn::CustomName(g_item).empty(), "Esc wrote no name (\"" + rn::CustomName(g_item) + "\")");
            Check(CharacterMenuInFront() && root, "Cancel did not close the inventory");
            CheckBarBack("Cancel");
            Pick();
            return Go(Step::LongPopup);
        case Step::LongEditor:
            if (t < 0.4) return;
            Check(rn::Editing(), "editor open a third time");
            for (int i = 0; i < 40; ++i) Type("w");
            return Go(Step::LongTyped);
        case Step::LongTyped: {
            if (!KeysDone() || t < 0.3) return;
            std::string s = rn::EditText();
            logger::Info("RenameTest: 40 'w' typed: {} kept", s.size());
            Check(!s.empty() && s.size() <= 32 && s.find_first_not_of('w') == std::string::npos,
                  "long name cut to " + std::to_string(s.size()) + " characters (at most 32)");
            Key(VK_RETURN);
            return Go(Step::LongCommitted);
        }
        case Step::LongCommitted: {  // the longest name that fits, committed and shown in the header
            if (!KeysDone() || t < 0.8) return;
            std::string s = rn::CustomName(g_item);
            double limit = rn::HeaderLimit(), width = rn::HeaderTextWidth();
            logger::Info("RenameTest: long name committed: {} characters, header textWidth {:.1f}, room {:.1f}",
                         s.size(), width, limit);
            Check(!s.empty() && s.find_first_not_of('w') == std::string::npos && ShownAs(Header(), s),
                  "the long name is the weapon's name and shown in the header (" + std::to_string(s.size()) + " w)");
            Check(limit > 0 && width > 0, "the header was measured (room " + std::to_string(limit) + ", text " +
                                              std::to_string(width) + ")");
            // With the tags the header holds more than the name: it must fit the field (itemhelp makes it smaller).
            double room = Header() == s ? limit : HeaderFieldRoom();
            Check(width <= room + 0.5, "the long name fits the header's room (" + std::to_string(width) + " in " +
                                           std::to_string(room) + ")");
            Shot("long");
            return Go(Step::LongNext);
        }
        case Step::LongNext:
            Check(rn::SetName(g_item, ""), "name cleared by the probe for the next step");
            Pick();
            return Go(Step::ClearPopup);
        case Step::ClearEditor:
            if (t < 0.4) return;
            Check(rn::Editing(), "editor open a fourth time");
            Type("abc");
            Key(VK_BACK, 40);
            return Go(Step::ClearClick);
        case Step::ClearClick:
            if (!KeysDone() || t < 0.3) return;
            return ClickPrompt("accept", Step::ClearDone);  // a click on the bar's Accept = Enter
        case Step::ClearDone:
            if (!KeysDone() || t < 0.6) return;
            g_grid = FindGrid();
            Check(!rn::Editing(), "a click on the bar's Accept (empty name) closed the editor");
            Check(rn::CustomName(g_item).empty(), "empty name cleared UserCustomName");
            Check(rn::DisplayName(g_item) == g_own, "the weapon shows its own name again (\"" + rn::DisplayName(g_item) + "\")");
            Check(ShownAs(rn::Translate(rn::GridEntryName(g_grid)), g_own),
                  "grid entry back to the own name (\"" + rn::Translate(rn::GridEntryName(g_grid)) + "\")");
            Check(CharacterMenuInFront() && root, "the inventory is still open");
            CheckBarBack("Accept");
            Shot("cleared");
            return Go(Step::ClearNext);
        case Step::ClearNext:
            Restore();
            g_closeTries = 0;
            if (g_feedAfter && !g_feed) {  // feed=2: the sacrifice-screen path next, in the same menu
                g_feed = g_prepared = true;
                if (!g_original.empty()) Check(rn::SetName(g_item, ""), "name cleared again for the feed");
                g_levelChanged = g_cap0 >= 2 && sac::SetPossessedLevel(g_item, g_cap0 - 1, g_cap0);
                logger::Info("RenameTest: feed: {} {} set to level {} of {} for the sacrifice screen's last level-up ({})",
                             g_container, g_index, g_cap0 - 1, g_cap0, g_levelChanged ? "ok" : "FAILED");
                am::ShowCategory(g_container.c_str());  // the grid's entries carry the level the popup's rows read
                return Go(Step::Category);
            }
            Key(VK_ESCAPE);
            return Go(Step::Close);
        case Step::ClickPrompt: {
            if (g_clickPhase == 0 && g_clickMoves == 0 && !KeysDone()) {  // typing first
                g_t = now;
                return;
            }
            bool ok = false;
            if (!TickClick(now, t, ok)) return;
            Check(ok, "clicked the bar's " + g_clickSlot + " prompt (" + std::to_string(g_clickMoves) + " moves)");
            if (!ok) {
                Key(g_clickSlot == "cancel" ? VK_ESCAPE : VK_RETURN);  // the editor still has to close
            }
            return Go(g_afterClick);
        }
        case Step::FeedClick: {
            std::string ids = rn::PopupRowIds();
            // the Upgrade row: "upgrade..." but not the greyed "upgradefail"
            std::string id;
            for (size_t a = 0; a <= ids.size();) {
                size_t b = ids.find(',', a);
                if (b == std::string::npos) b = ids.size();
                std::string one = ids.substr(a, b - a);
                while (!one.empty() && one.front() == ' ') one.erase(0, 1);
                if (one.rfind("upgrade", 0) == 0 && one != "upgradefail" && id.empty()) id = one;
                a = b + 1;
            }
            if (id.empty() || !rn::ClickPopupRow(id.c_str())) return Finish("FAIL", "feed: no Upgrade row to click (rows: " + ids + ")");
            logger::Info("RenameTest: feed: clicked popup row {}", id);
            return Go(Step::FeedOpen);
        }
        case Step::FeedOpen:
            if (!fixes::itemhelp::FeedListOpen()) return t > 6 ? Finish("FAIL", "feed: the sacrifice screen did not open") : void();
            if (t < 1.0) return;
            Shot("feed-screen");
            return Go(Step::FeedCount);
        case Step::FeedCount: {
            double count = -1;
            FeedNum(kFeedCount, count);
            logger::Info("RenameTest: feed: the sacrifice screen is open on {} {} (level {} of {}), {} item(s) to sacrifice",
                         g_container, g_index, g_cap0 - 1, g_cap0, count);
            if (!g_levelChanged) return Finish("FAIL", "feed: the weapon could not be set one level below its cap");
            if (count < 1) {
                if (!g_feedAfter) return Finish("SKIP", "feed: nothing in the sacrifice list (give the session a weapon or armour)");
                logger::Info("RenameTest: feed: SKIPPED (nothing in the sacrifice list); the rename checks stand");
                Key(VK_ESCAPE);
                return Go(Step::Close);
            }
            return Go(Step::FeedPick);
        }
        case Step::FeedPick:
            if (!KeysDone() || t < 0.5) return;
            if (++g_feedTries > 12) return Finish("FAIL", "feed: no level-up after 12 sacrifices");
            g_feedConfirmed = false;
            logger::Info("RenameTest: feed: sacrifice #{}: Space on the highlighted item", g_feedTries);
            Key(VK_SPACE);
            return Go(Step::FeedPopup);
        case Step::FeedPopup:
            if (!KeysDone()) return;
            if (FeedFlag(kFeedPopup)) {
                if (t < 0.6) return;
                logger::Info("RenameTest: feed: Sacrifice / Cancel popup up; Space on Sacrifice");
                Key(VK_SPACE);
                return Go(Step::FeedAfter);
            }
            return t > 3 ? Finish("FAIL", "feed: the Sacrifice / Cancel popup did not open") : void();
        case Step::FeedAfter: {
            if (!KeysDone() || t < 0.8) return;
            if (FeedFlag(kLevelUp)) {
                logger::Info("RenameTest: feed: level-up screen up");
                Shot("feed-levelup");
                return Go(Step::FeedLevelUp);
            }
            void* overlay = fixes::gamestate::OverlayWindowNow();
            if (overlay && !g_feedConfirmed) {
                const char* name = fixes::gamestate::WindowName(overlay);
                logger::Info("RenameTest: feed: confirmation ({}); Space on Yes", name ? name : "?");
                g_feedConfirmed = true;
                Key(VK_SPACE);
                g_t = now;
                return;
            }
            if (t < 3) return;
            int l = -1, c = -1, x = -1;
            sac::PossessedLevel(g_item, l, c, x);
            logger::Info("RenameTest: feed: no level-up from that sacrifice (level {} of {}, xp {}); the next one", l, c, x);
            return Go(Step::FeedPick);
        }
        case Step::FeedLevelUp:  // the passives first; Space goes on to the choice
            Key(VK_SPACE);
            return Go(Step::FeedChoose);
        case Step::FeedChoose:
            if (!KeysDone() || t < 0.8) return;
            if (!FeedFlag(kLevelUpPane)) return t > 4 ? Finish("FAIL", "feed: the level-up choice did not show") : void();
            Shot("feed-choice");
            return Go(Step::FeedCommit);
        case Step::FeedCommit:
            logger::Info("RenameTest: feed: Space on the first level-up choice");
            Key(VK_SPACE);
            return Go(Step::FeedClosing);
        case Step::FeedClosing: {
            if (!KeysDone() || t < 1.0) return;
            if (fixes::itemhelp::FeedListOpen()) {
                if (t < 4 || g_closeTries) return t > 8 ? Finish("FAIL", "feed: the sacrifice screen did not close") : void();
                logger::Info("RenameTest: feed: the sacrifice screen stays open; Esc");
                ++g_closeTries;
                Key(VK_ESCAPE);
                return;
            }
            g_closeTries = 0;
            int l = -1, c = -1, x = -1;
            sac::PossessedLevel(g_item, l, c, x);
            Check(l == g_cap0 && c == g_cap0, "the sacrifice screen's level-up maxed the weapon (level " +
                                                  std::to_string(l) + " of " + std::to_string(c) + ")");
            return Go(Step::FeedEditor);
        }
        case Step::FeedEditor:
            if (rn::Editing()) {
                Check(rn::EditedItem() == g_item, "the name editor opened by itself on the maxed weapon");
                Shot("feed-editor");
                return Go(Step::FeedEditorEsc);
            }
            if (t < 8) return;
            Check(false, "the name editor opened by itself after the sacrifice screen closed");
            return Go(Step::Close);
        case Step::FeedEditorEsc:
            Key(VK_ESCAPE);
            return Go(Step::FeedDone);
        case Step::FeedDone:
            if (!KeysDone() || t < 1.0) return;
            Check(!rn::Editing() && rn::CustomName(g_item).empty(), "Esc closed the editor without a name");
            return Go(Step::Close);
        case Step::Close:
            if (!KeysDone() || t < 1.0) return;
            if (fixes::gamestate::InGameplay()) return Finish("PASS", g_container + " " + std::to_string(g_index));
            if (++g_closeTries > 4) return Finish("PASS", "(menus left open) " + g_container + " " + std::to_string(g_index));
            Key(VK_ESCAPE);
            g_t = now;
            return;
        default:
            return;
    }
}

void OnTick() {
    if (g_finished) return;
    double now = timing::Seconds();
    if (g_step == Step::WaitGameplay) {
        // delay counts from the first gameplay frame (other probes' menus and pauses in between don't restart it),
        // then a second of steady gameplay
        bool play = fixes::gamestate::InGameplay();
        if (play && g_firstPlay < 0) g_firstPlay = now;
        if (g_firstPlay < 0 || now - g_firstPlay < g_delay) return;
        if (!g_steady.Update(play, now, 30, 1.0)) return;
        if (!rn::Ready()) return Finish("FAIL", "renaming not installed (see the Rename: install line)");
        Go(Step::OpenMenu);
    }
    if (g_step != Step::Done && g_step != Step::WaitGameplay && now - g_t > 60)
        return Finish("FAIL", "a step took over a minute");
    Run(now);
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_renametest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[128]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "delay=")) {
        int n = std::atoi(s + 6);
        if (n >= 0 && n <= 3600) g_delay = n;
    }
    if (const char* s = std::strstr(buf, "feed=")) {
        int v = std::atoi(s + 5);
        g_feed = v == 1;
        g_feedAfter = v == 2;
    }
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (uintptr_t site = memory::Resolve(patches::kInventoryFind))
        if (*reinterpret_cast<const uint8_t*>(site + 7) == 0xE8)
            g_getInventory = reinterpret_cast<GetInventory_t>(memory::RelTarget(site + 7, 1, 5));
    if (!g_getPlayer || !g_getInventory) {
        logger::Write("RenameTest: player / inventory lookup not found; probe off");
        return;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("RenameTest: probe on (after {:.0f} s in gameplay; renaming {}){}", g_delay,
                 rn::Ready() ? "ready" : "NOT ready", g_feed ? "; feed: the sacrifice screen's level-up path" : g_feedAfter ? "; then the sacrifice screen's level-up path" : "");
}
}  // namespace renametest
