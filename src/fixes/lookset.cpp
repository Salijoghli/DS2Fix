// Look sets ([LookSets] in DS2Fix.ini).
//
// - A set holds a look for each of the six slots (shoulders, chest, gloves, boots, primary, secondary), by its name. Saving takes what Death
//   shows: the look set for a slot or, without one, the equipped item's own. No item is remembered, so selling one changes no set.
// - The looks page of the inventory (All looks, appearancemenu.cpp) has them in the bar at the bottom, in place of the game's prompts there:
//   Save look (K, right stick click) while no set has what Death wears, else Delete Set 1 with the game's Yes / No question; and once
//   something is saved Default, Set 1, ... (keys 0 to 5, D-pad left / right, or a click), the one he wears bright and the others fainter.
// - Choosing a set writes its looks to [Appearance], as picking them one by one does (fixes/appearance.cpp puts them on). Equipped items,
//   their stats and the save stay as they are. A weapon look of another kind than the held weapon isn't used, as always.
// - The key ([LookSets] NextKey) or the Wrath button + D-pad up / down ([LookSets] Controller) goes on to the next one while playing: the
//   items' own looks and the saved sets. Looks picked by hand stay only when they are saved.
#include "fixes/lookset.h"

#include <windows.h>
#include <xinput.h>

#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "config.h"
#include "fixes/appearance.h"
#include "fixes/appearancemenu.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/itemhelp.h"
#include "fixes/navbar.h"
#include "fixes/padbinds.h"
#include "gearcombologic.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "looksetlogic.h"
#include "menu/menu.h"
#include "menu/native.h"
#include "settings.h"

namespace fixes::lookset {
namespace {
namespace ls = ::lookset;
namespace al = appearancelist;
namespace pr = ::accessinput::padremap;
constexpr const wchar_t* kSection = L"LookSets";

// A press on the looks page: a choice (0 to 5), or one of these.
constexpr int kNone = -1, kSaveOrDelete = 100, kNextSet = 101, kPreviousSet = 102;

std::recursive_mutex g_mutex;
ls::State g_state;  // under g_mutex
std::atomic<int> g_key{0}, g_padButton{-1}, g_next{0};
gearcombo::State g_combo;  // XInput thread
std::atomic<bool> g_page{false};  // the looks page is in front, no question over it
std::atomic<int> g_press{kNone};
// Game thread.
std::atomic<DWORD> g_gameThread{0};
bool g_barOn = false, g_asking = false, g_failed = false;
int g_ask = 0, g_delete = 0;  // the set the question is about; to delete now

ls::Looks Want() {
    ls::Looks l;
    for (int s = 0; s < al::kSlotCount; ++s) l[s] = appearance::Wanted(s);
    return l;
}
ls::Looks Own() {
    ls::Looks l;
    for (int s = 0; s < al::kSlotCount; ++s) l[s] = appearance::EquippedLook(s);
    return l;
}
std::wstring SetKey(int choice) { return L"Set" + std::to_wstring(choice); }

void PutOn(const ls::Looks& l) {
    for (int s = 0; s < al::kSlotCount; ++s)
        config::SetString(L"Appearance", al::kSlots[s].key, l[s] >= 0 ? al::kLooks[l[s]].label : al::kDefault);
    appearance::Reload();
}
void Store() {  // the sets as they are now
    for (int c = 1; c <= ls::kSets; ++c) {
        const auto set = g_state.Of(c);
        const std::wstring text = set ? ls::Text(*set) : L"";
        if (config::GetString(kSection, SetKey(c).c_str()) != text) config::SetString(kSection, SetKey(c).c_str(), text);
    }
}
bool Choose(int choice) {
    std::lock_guard lock(g_mutex);
    const auto looks = g_state.Choose(choice);
    if (!looks) return false;
    PutOn(*looks);
    logger::Info("LookSet: {}", ls::Name(choice));
    return true;
}

// ---- the bar of the looks page (game thread)

void Sound(void* root, const char* name) {
    const gfx::Value a[3] = {gfx::Value::Bool(true), gfx::Value::String(name), gfx::Value::String("")};
    gfx::Invoke(root, "_root.PlaySound", a, 3);
}

void SaveLook(void* root) {
    std::lock_guard lock(g_mutex);
    const ls::Looks shown = ls::Shown(Want(), Own());
    const int saved = g_state.Save(shown);
    if (!saved) {
        Sound(root, "UI_error");
        ::menu::Notify("All five sets are used. Put one on and delete it first.", 5);
        return;
    }
    Store();
    PutOn(shown);
    logger::Info("LookSet: saved as {}: {}", ls::Name(saved), settings::Narrow(ls::Text(shown)));
    Sound(root, "UI_inventory_item_activation");
    ::menu::Notify("Saved as " + ls::Name(saved) + "." +
                       (g_key.load() || g_padButton.load() >= 0 ? "" : " To change sets while playing, choose a key or button in Mod Settings: Look sets."),
                   5);
    appearancemenu::Refresh();
}

void Press(void* root, int press) {
    std::lock_guard lock(g_mutex);
    const int worn = g_state.Matching(Want());
    if (press == kSaveOrDelete) {
        if (!ls::State::IsSet(worn)) return SaveLook(root);
        // ForwardInvoke: the game sets up the box inside this call, and its texts must reach the Invoke filters.
        const gfx::Value a[3] = {gfx::Value::Bool(true), gfx::Value::String("UI_info_window_opens"), gfx::Value::String("")};
        g_ask = worn;
        g_asking = true;
        gfx::ForwardInvoke(root, "_root.PlaySound", a, 3);
        g_asking = false;
        return;
    }
    if (press <= ls::kSets && !g_state.Any()) return;  // the bar has no sets yet
    const int to = press <= ls::kSets ? press : g_state.Step(Want(), press == kNextSet ? 1 : -1);
    if (to < 0 || to == worn || !Choose(to)) return;
    Sound(root, "UI_inventory_item_activation");
    appearancemenu::Refresh();
}

// The bar's prompt places, left to right, after Accept and Back.
constexpr const char* kSavePlace = "start";
constexpr const char* kPlaces[ls::kChoices] = {"select", "special1", "special2", "leftstick", "context1", "context2"};
constexpr const char* kKeys[ls::kChoices] = {"0", "1", "2", "3", "4", "5"};

void ShowBar() {
    std::lock_guard lock(g_mutex);
    const int worn = g_state.Matching(Want());
    const bool pad = input::GamePromptsPad();
    std::vector<navbar::Prompt> bar{{"accept", "$UI.Nav.Accept", nullptr, VK_SPACE}, {"cancel", "$UI.Nav.Back", nullptr, VK_ESCAPE}};
    bar.push_back({kSavePlace, ls::State::IsSet(worn) ? "Delete " + ls::Name(worn) : "Save look", nullptr, 'K', "K", "ui_Button_R3"});
    if (g_state.Any())
        for (int c = 0; c < ls::kChoices; ++c)
            if (g_state.Of(c)) {  // a controller: the D-pad once, in front of them, the others without a picture
                const bool first = c == ls::kDefaultLook;
                bar.push_back({kPlaces[c], ls::Name(c), pad && !first ? "" : nullptr, '0' + c, pad ? "" : kKeys[c], first ? "ui_Button_DPAD" : "", c != worn});
            }
    navbar::SetPrompts(bar);
    g_barOn = true;
}
void HideBar() {
    if (std::exchange(g_barOn, false)) navbar::ClearPrompts();
    g_page = false;
    g_press = kNone;
}

void Draw(void* root) {
    if (root != itemhelp::InventoryRoot()) return;
    int slot = 0;
    if (!appearancemenu::CatalogShown(slot)) return HideBar();
    const bool front = !gamestate::OverlayWindowNow();
    g_page = front;
    const int press = g_press.exchange(kNone);
    if (front && g_delete) {  // Yes: once the box is gone
        std::lock_guard lock(g_mutex);
        const int set = std::exchange(g_delete, 0);
        if (g_state.Delete(set)) {
            Store();
            logger::Info("LookSet: {} deleted", ls::Name(set));
        }
    } else if (front && press != kNone) {
        Press(root, press);
    }
    ShowBar();
}

bool SafeDraw(void* root) {
    __try {
        Draw(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnDraw(void* root) {
    if (g_failed || GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed) || SafeDraw(root)) return;
    g_failed = true;
    logger::Write("LookSet: exception in the looks page; its bar stays off");
    HideBar();
}

bool OnExternal(void* root, const char*, gfx::Value*, unsigned) {
    if (!g_asking || root != itemhelp::InventoryRoot()) return false;
    g_asking = false;
    if (!::menu::native::AskInInventory("Look sets", "Delete " + ls::Name(g_ask) + "? Death keeps wearing it until you change.", [] { g_delete = g_ask; }))
        logger::Write("LookSet: the question before deleting could not be asked; nothing deleted");
    return false;
}

bool Listening() { return g_page.load(std::memory_order_relaxed) && input::IsGameActive() && !input::TextEntry(); }

void OnKey(RAWKEYBOARD& k) {  // window thread
    static USHORT held = 0;
    if (k.VKey != 'K' && (k.VKey < '0' || k.VKey > '0' + ls::kSets)) return;
    if (k.Flags & RI_KEY_BREAK) {
        if (held == k.VKey) held = 0;
        return;
    }
    if (held == k.VKey) return;
    held = k.VKey;
    if (Listening() && !input::KeyDown(VK_MENU) && !input::KeyDown(VK_CONTROL)) g_press = k.VKey == 'K' ? kSaveOrDelete : k.VKey - '0';
}

void Tick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    if (g_barOn && !itemhelp::InventoryOpen()) HideBar();
    if (const int vk = g_key.load(std::memory_order_relaxed)) {
        static bool was = false;
        const bool down = input::KeyDown(vk);
        if (down && !was && input::HotkeysAllowed() && !input::Blocked()) ++g_next;
        was = down;
    }
    if (!g_next.exchange(0) || !gamestate::InGameplay()) return;
    std::lock_guard lock(g_mutex);
    const int next = g_state.Step(Want(), 1);
    if (next < 0) {
        ::menu::Notify("No look set yet. In the inventory: Accept on an armor piece, All looks, Save look.", 5);
        return;
    }
    Choose(next);
    ::menu::Notify("Look: " + ls::Name(next), 2.5);
}

// XInput thread: the Wrath button held + D-pad up / down, as gearscroll's gear buttons (gearcombologic.h): the press never reaches the game.
void OnPad(DWORD user, XINPUT_GAMEPAD& pad) {
    if (user == 0) {
        constexpr WORD kSides = XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT;
        static WORD last = 0;
        const WORD fresh = pad.wButtons & ~std::exchange(last, pad.wButtons);
        if (Listening()) {
            if (fresh & XINPUT_GAMEPAD_RIGHT_THUMB) g_press = kSaveOrDelete;
            else if (fresh & kSides) g_press = fresh & XINPUT_GAMEPAD_DPAD_RIGHT ? kNextSet : kPreviousSet;
            pad.wButtons &= ~kSides;
        }
    }
    const int button = g_padButton.load(std::memory_order_relaxed);
    if (user != 0 || button < 0) return;
    const int hold = padbinds::ButtonOf(::padbinds::Wrath);
    auto down = [&](int b) { return ::padbinds::Down(pad.wButtons, pad.bLeftTrigger, pad.bRightTrigger, b); };
    const auto o = gearcombo::Step(g_combo, down(hold), down(button), false, gamestate::InGameplay());
    if (o.step) ++g_next;
    if (!o.hideNext) return;
    uint16_t buttons = pad.wButtons;
    ::padbinds::Clear(buttons, pad.bLeftTrigger, pad.bRightTrigger, button);
    pad.wButtons = buttons;
}

}  // namespace

void Reload() {
    std::lock_guard lock(g_mutex);
    for (int c = 1; c <= ls::kSets; ++c) {
        const std::wstring text = config::GetString(kSection, SetKey(c).c_str());
        auto& set = g_state.set[static_cast<size_t>(c - 1)];
        set = ls::Parse(text);
        if (!text.empty() && !set) logger::Info("LookSet: [LookSets] Set{} is not six looks with | between them; counted as empty", c);
    }
    g_key = config::GetKey(kSection, L"NextKey", 0);
    const std::wstring pad = config::GetString(kSection, L"Controller");
    g_padButton = _wcsicmp(pad.c_str(), L"WrathUp") == 0 ? pr::DUp : _wcsicmp(pad.c_str(), L"WrathDown") == 0 ? pr::DDown : -1;
}

const char* PadText(const wchar_t* choice) {
    static std::string text[2];
    const bool up = _wcsicmp(choice, L"WrathUp") == 0;
    if (!up && _wcsicmp(choice, L"WrathDown") != 0) return "Off";
    const int hold = padbinds::ButtonOf(::padbinds::Wrath);
    auto& t = text[up];
    t = std::string(pr::Label(hold >= 0 ? hold : static_cast<int>(pr::LB))) + (up ? "+D-pad up" : "+D-pad down");
    return t.c_str();
}

void Install() {
    Reload();
    framelimiter::AddTickListener(&Tick);
    input::AddPadStateFilter(&OnPad);
    input::AddKeyFilter(&OnKey);
    if (!gfx::Install()) return;
    hud::AddDrawListener(&OnDraw);
    gfx::AddExternalFilter(&OnExternal);
}
}  // namespace fixes::lookset
