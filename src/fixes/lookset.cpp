// Look sets ([LookSets] in DS2Fix.ini).
//
// - A set holds a look for each of the six slots (shoulders, chest, gloves, boots, primary, secondary), by its name. Saving takes what Death
//   shows: the look set for a slot or, without one, the equipped item's own. No item is remembered, so selling one changes no set.
// - They are tiles at the start of every page of the inventory's looks (appearancemenu.cpp): "Default look, everything", Set 1 to 5,
//   Unsaved look, Save look. The text under a tile's name says what Accept does (itemhelp.cpp).
//   The bar at the bottom deletes the highlighted one (junk.cpp has its key and question).
// - Choosing a set writes its looks to [Appearance], as picking them one by one does (fixes/appearance.cpp puts them on). Equipped items,
//   their stats and the save stay as they are. A weapon look of another kind than the held weapon isn't used, as always.
// - The key ([LookSets] NextKey) or the Wrath button + D-pad up / down ([LookSets] Controller) goes on to the next one while playing: the
//   items' own looks, the saved sets, and looks picked by hand that no set has (kept in Unsaved, so switching never loses them).
#include "fixes/lookset.h"

#include <windows.h>
#include <xinput.h>

#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>

#include "config.h"
#include "fixes/appearance.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/padbinds.h"
#include "gearcombologic.h"
#include "input.h"
#include "log.h"
#include "looksetlogic.h"
#include "menu/menu.h"
#include "settings.h"

namespace fixes::lookset {
namespace {
namespace ls = ::lookset;
namespace al = appearancelist;
namespace pr = ::accessinput::padremap;
constexpr const wchar_t* kSection = L"LookSets";

std::recursive_mutex g_mutex;
ls::State g_state;  // under g_mutex
std::atomic<int> g_key{0}, g_padButton{-1}, g_next{0};
gearcombo::State g_combo;  // XInput thread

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
    config::SetString(kSection, L"Unsaved", g_state.unsaved ? ls::Text(*g_state.unsaved) : L"");
}
// How to go to the next look while playing, for the "Save look" tile.
std::string HowToSwitch() {
    const int vk = g_key.load(std::memory_order_relaxed), button = g_padButton.load(std::memory_order_relaxed);
    std::string how = vk ? settings::Narrow(config::KeyLabel(vk)) : "";
    if (button >= 0) how += std::string(how.empty() ? "" : " or ") + PadText(button == pr::DUp ? L"WrathUp" : L"WrathDown");
    return how.empty() ? "To change looks while playing, choose a key or button in Mod Settings: Look sets." : "Next look while playing: " + how + ".";
}

bool Choose(int choice) {
    std::lock_guard lock(g_mutex);
    const auto looks = g_state.Choose(choice, Want());
    if (!looks) return false;
    Store();
    PutOn(*looks);
    logger::Info("LookSet: {}", ls::Name(choice));
    return true;
}

void Tick() {
    if (const int vk = g_key.load(std::memory_order_relaxed)) {
        static bool was = false;
        const bool down = input::KeyDown(vk);
        if (down && !was && input::HotkeysAllowed() && !input::Blocked()) ++g_next;
        was = down;
    }
    if (!g_next.exchange(0) || !gamestate::InGameplay()) return;
    std::lock_guard lock(g_mutex);
    const int next = g_state.Next(Want());
    if (next < 0) {
        ::menu::Notify("No look set yet. In the inventory: Accept on an armor piece, All looks, Save look.", 5);
        return;
    }
    Choose(next);
    ::menu::Notify("Look: " + ls::Name(next), 2.5);
}

// XInput thread: the Wrath button held + D-pad up / down, as gearscroll's gear buttons (gearcombologic.h): the press never reaches the game.
void OnPad(DWORD user, XINPUT_GAMEPAD& pad) {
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
    g_state.unsaved = ls::Parse(config::GetString(kSection, L"Unsaved"));
    g_key = config::GetKey(kSection, L"NextKey", 0);
    const std::wstring pad = config::GetString(kSection, L"Controller");
    g_padButton = _wcsicmp(pad.c_str(), L"WrathUp") == 0 ? pr::DUp : _wcsicmp(pad.c_str(), L"WrathDown") == 0 ? pr::DDown : -1;
}

int Tiles(int slot, Tile* out) {
    std::lock_guard lock(g_mutex);
    const ls::Looks want = Want(), shown = ls::Shown(want, Own());
    const int on = g_state.Matching(want);
    int n = 0;
    auto add = [&](int choice, const std::string& name, const std::string& mark, int look, bool current, const std::string& desc) {
        Tile& t = out[n++];
        t = Tile{};
        t.choice = choice, t.look = look, t.current = current;
        std::snprintf(t.name, sizeof t.name, "%s", name.c_str());
        std::snprintf(t.mark, sizeof t.mark, "%s", mark.c_str());
        std::snprintf(t.desc, sizeof t.desc, "%s", desc.c_str());
    };
    for (int c = 0; c < ls::kChoices; ++c) {
        const auto looks = g_state.Of(c);
        if (!looks || (c == ls::kDefaultLook && !g_state.Any() && want == ls::kOwn)) continue;
        std::string desc = "Every armor piece and both weapons show the items you wear.";
        if (c != ls::kDefaultLook) {
            desc = c == ls::kUnsaved ? "The look you chose last without saving it. " : "";
            for (int s = 0; s < al::kSlotCount; ++s)
                desc += std::string(s ? ", " : "") + al::kSlots[s].label + ": " + ((*looks)[s] >= 0 ? settings::Narrow(al::kLooks[(*looks)[s]].label) : "own look");
            desc += ". Your items keep their stats.";
        }
        const std::string mark = ls::State::IsSet(c) ? std::to_string(c) + (c == on ? " E" : "") : "";
        add(c, c == ls::kDefaultLook ? "Default look, everything" : ls::Name(c), mark, (*looks)[slot], c == on, desc);
    }
    for (int c = 1; c <= ls::kSets; ++c)
        if (g_state.Of(c) == shown) return n;  // nothing to save: this look is a set
    const int free = g_state.Free();
    add(kSaveTile, "Save look", "+", shown[slot], false,
        free ? "Saves everything Death wears now, armor and weapons, as " + ls::Name(free) + ". " + HowToSwitch()
             : "All five sets are used. Go to one and delete it first.");
    return n;
}

bool Pick(int choice) {
    if (choice != kSaveTile) return Choose(choice);
    std::lock_guard lock(g_mutex);
    const ls::Looks shown = ls::Shown(Want(), Own());
    const int saved = g_state.Save(shown);
    if (!saved) return false;
    Store();
    PutOn(shown);
    logger::Info("LookSet: saved as {}: {}", ls::Name(saved), settings::Narrow(ls::Text(shown)));
    return true;
}

bool CanDelete(int choice) {
    std::lock_guard lock(g_mutex);
    return choice > ls::kDefaultLook && g_state.Of(choice).has_value();
}
std::string NameOf(int choice) { return ls::Name(choice); }
std::string DeleteQuestion(int choice) {
    std::lock_guard lock(g_mutex);
    return "Delete " + ls::Name(choice) + "?" + (g_state.Matching(Want()) == choice ? " Death keeps wearing it until you change." : "");
}
void Delete(int choice) {
    std::lock_guard lock(g_mutex);
    if (!g_state.Delete(choice)) return;
    Store();
    logger::Info("LookSet: {} deleted", ls::Name(choice));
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
}
}  // namespace fixes::lookset
