// Rename a fully upgraded possessed weapon (see rename.h; docs/development.md, How weapon renaming works).
//
// The console's naming is still in the PC game: EquippableItem has the script property UserCustomName (a Name at
// item+0x358, offset read from getName's code, patches::kItemGetName), getName (item vtable slot 0x4F0) returns it
// when set, and the item's save writer / loader keep it per item. Only the way to set it is switched off on PC: the
// inventory movie (CharacterMenu_Inventory) adds its "Change Name" popup row (id "changename") only when
// Platform.isPC is false, and the menu script's nameWeapon calls Game.showVirtualKeyboard, a stub on PC.
//
// What DS2Fix does, all in the inventory movie (game thread):
// - The popup: the movie builds the row array for the highlighted item, then calls fixPopupColors, whose first line
//   asks the game "Platform.isJapaneseBuild" (where appearancemenu adds its rows, too). For a possessed weapon at its
//   level cap the movie added a greyed "Upgrade" (id "upgradefail"); that row becomes "Change Name" (the game's own
//   key $UI.Character.Navigation.Popup.ChangeName when the language table has it, else English), id "changename".
//   A weapon is named once: with a name (UserCustomName set) the greyed Upgrade row is taken out of the array (it only
//   played the error sound), so the popup has one row less (renamelogic::UpgradeFailRow). The row count stays the same (five rows at most, shared with appearancemenu's look rows).
// - A click on it: the movie itself calls ExternalInterface parent.nameWeapon(container, containerIndex). DS2Fix takes
//   that call (the stub script never runs) and opens the editor for that item. The movie also calls nameWeapon after
//   every possessed level-up choice of an unnamed weapon (right after parent.selectPossessedOption for the same item);
//   then the editor opens only when that level-up made the weapon maxed (renamelogic::OpenEditor), else the call is
//   dropped as the PC game does today.
// - The editor: a window (OpenBox): a copy of the movie's own level-up box with the title Change Name, the item's name and
//   the typed name in the red of possessed items with a blinking caret; Accept and Cancel below it can be clicked. Should the copy fail, the name is typed over the item
//   header (m_ItemSelection.m_ItemHeader), as before the window. The header still gives the width a name may have. Characters come from WM_CHAR (menu::SetTextListener), Backspace, Enter accepts, Esc
//   cancels, pad A / B too. Every key press, mouse button, wheel and the pad are kept from the game while it is open
//   (raw input / XInput filters; a key or button held when it closes stays hidden until released), and DS2Fix's own
//   hotkeys are off (input::SetTextEntry). The pointer still moves. Characters the rules refuse (renamelogic: the menu
//   font's glyphs, no markup, 32 characters / 40 bytes) and ones past the header's width (textWidth measured in the
//   header itself) play the game's error sound. An empty name clears the field: the weapon shows its own name again.
// - The controls: the menu's own bottom button bar shows only "Accept" (Enter glyph; A on the pad), "Cancel" (Esc / B)
//   and a glyph-less "Empty: original name" while the editor is open (navbar::SetPrompts, renamelogic::BarPrompts);
//   the game's prompts come back as they were when it closes. A click on Accept / Cancel sends Enter / Esc (navbar's
//   clickable prompts; that left press is let through to it).
// - With the pad as the last device and Steam's gamepad text input available (Big Picture / Steam Deck: steam_api64's
//   ShowGamepadTextInput returns false otherwise), Steam's keyboard opens instead; its result (callback
//   GamepadTextInputDismissed_t, 714) is cleaned with renamelogic::Sanitize and applied the same way.
// - Writing: Name from the UTF-8 text (the game's Name constructor), assigned to item+0x358 (Name assign), after
//   checking the object is an EquippableItem (vtable slot 0x4F0 is getName) with a PossessedItemComponent, under SEH.
//   Then the movie's own refreshItemInventory / refreshInformation (what the console script does after its keyboard):
//   every list, header and the HUD read the new name through getName.

#include "fixes/rename.h"

#include <windows.h>
#include <xinput.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <format>
#include <mutex>
#include <string>
#include <vector>

#include "buildcheck.h"
#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "fixes/itemhelp.h"
#include "fixes/navbar.h"
#include "fixes/narration.h"
#include "fixes/sacrifice.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "menu/menu.h"
#include "patches.h"
#include "renamelogic.h"
#include "timing.h"

namespace fixes::rename {
namespace {
namespace rl = renamelogic;
using Value = gfx::Value;
using Name = uint64_t;  // the game's Name: a 64-bit hash of the string (the string lives in a global table)
using NameCtor_t = void*(__fastcall*)(Name*, const char*, bool);
using NameDtor_t = void(__fastcall*)(Name*);
using NameAssign_t = void(__fastcall*)(Name*, const Name*);
using GetName_t = Name*(__fastcall*)(void*, Name*);
using GetPlayer_t = void*(__fastcall*)(void*);
using HandleOut_t = void**(__fastcall*)(void*, void**);
using Localize_t = bool(__fastcall*)(const char*, void**);

constexpr int kGetNameSlot = 0x4F0;    // item vtable: getName
constexpr int kInvContainers = 0x18;   // Inventory: Container** (count +0x20)
constexpr int kContName = 0x10;        // Container: Name (the movie's `container`, e.g. "PrimaryWeapon")
constexpr int kContItems = 0x30;       // Container: Item** (count +0x38)
constexpr double kGrace = 0.15;        // input queued this soon after the editor opened is the press that opened it
constexpr double kPendingSeconds = 3;  // a requested editor waits this long for the item header to show

#define DS2_SEL "_root.m_PageMC.m_ItemSelection"
#define DS2_INV DS2_SEL ".m_Inventory"
constexpr const char* kSelVisible = DS2_SEL "._visible";
constexpr const char* kHeader = DS2_SEL ".m_ItemHeader";             // a CLIK Label: .text sets it at its next draw
constexpr const char* kHeaderField = DS2_SEL ".m_ItemHeader.textField";  // its TextField (measured)
constexpr const char* kFmtTmp = "_root.ds2RenameFmt";                    // the header field's TextFormat, read once
// The sacrifice screen's weapon name field (PossessedFeedInterface m_PossessedName, CharacterMenu_Inventory.swf
// DefineEditText: 332.9 wide, font size 24, no auto-size): a name must fit there too.
constexpr double kFeedNameWidth = 332.9, kFeedNameSize = 24;
// When the header can't be measured: a cap that fits in both fields for the widest glyph (W). In game (2026-12-08,
// 2560x1440) the header showed 21.5 W.
constexpr size_t kUnmeasuredChars = 18;
constexpr const char* kProvider = DS2_INV ".m_SelectionPopupDataProvider";
constexpr const char* kPopupVisible = DS2_INV ".m_SelectionPopup._visible";
constexpr const char* kPopupClick = DS2_INV ".onInventoryPopupItemClick";
constexpr const char* kGridProvider = DS2_INV ".m_InventoryListDataProvider";
constexpr const char* kGridIndex = DS2_INV ".m_InventoryList.selectedIndex";
constexpr const char* kRowKey = "$UI.Character.Navigation.Popup.ChangeName";
constexpr const char* kIdRename = "changename";  // the movie's own id: its click calls parent.nameWeapon
constexpr const char* kIdUpgradeFail = "upgradefail";

NameCtor_t g_ctor = nullptr;
NameDtor_t g_dtor = nullptr;
NameAssign_t g_assign = nullptr;
GetName_t g_getName = nullptr;
GetPlayer_t g_getPlayer = nullptr;
HandleOut_t g_getInventory = nullptr;
Localize_t g_localize = nullptr;
int g_field = 0;  // UserCustomName's offset in the item
bool g_ready = false;
std::atomic<DWORD> g_gameThread{0};
int g_accepted = 0, g_rowsShown = 0;
double g_lastLimit = 0;

// ---- Scaleform object access (GFx 4.1 ObjectInterface slots, as appearancemenu uses them)
template <class Fn>
Fn Slot(const Value& v, size_t off) {
    return reinterpret_cast<Fn>((*reinterpret_cast<void***>(v.objif))[off / 8]);
}
void* Data(const Value& v) { return *reinterpret_cast<void* const*>(&v.n); }
bool IsDObj(const Value& v) { return (v.type & 0x8F) == 10; }
bool IsArray(const Value& v) { return v.objif && (v.type & 0x8F) == 9; }
bool IsEntry(const Value& v) { return v.objif && (v.type & 0x8F) >= 8; }
void Release(Value& v) {
    if (v.objif && (v.type & 0x40)) Slot<void(__fastcall*)(void*, Value*, void*)>(v, 0x10)(v.objif, &v, Data(v));
    v = Value();
}
bool GetMember(const Value& obj, const char* name, Value& out) {
    return Slot<bool(__fastcall*)(void*, void*, const char*, Value*, bool)>(obj, 0x20)(obj.objif, Data(obj), name, &out,
                                                                                       IsDObj(obj));
}
bool SetMember(const Value& obj, const char* name, const Value& v) {
    return Slot<bool(__fastcall*)(void*, void*, const char*, const Value*, bool)>(obj, 0x28)(obj.objif, Data(obj), name,
                                                                                              &v, IsDObj(obj));
}
unsigned ArraySize(const Value& arr) { return Slot<unsigned(__fastcall*)(void*, void*)>(arr, 0x50)(arr.objif, Data(arr)); }
bool GetElement(const Value& arr, unsigned i, Value& out) {
    return Slot<bool(__fastcall*)(void*, void*, unsigned, Value*)>(arr, 0x60)(arr.objif, Data(arr), i, &out);
}
bool SetElement(const Value& arr, unsigned i, const Value& v) {
    return Slot<bool(__fastcall*)(void*, void*, unsigned, const Value*)>(arr, 0x68)(arr.objif, Data(arr), i, &v);
}
bool SetArraySize(const Value& arr, unsigned n) {
    return Slot<bool(__fastcall*)(void*, void*, unsigned)>(arr, 0x58)(arr.objif, Data(arr), n);
}
bool CreateObject(void* root, Value& out) {  // MovieRoot::CreateObject (vtable 0x108)
    using Fn = void(__fastcall*)(void*, Value*, const char*, const Value*, unsigned);
    reinterpret_cast<Fn>((*reinterpret_cast<void***>(root))[0x108 / 8])(root, &out, nullptr, nullptr, 0);
    return out.objif != nullptr;
}
bool MemberNumber(const Value& obj, const char* name, double& out) {
    Value v;
    bool ok = GetMember(obj, name, v) && v.Num(out);
    Release(v);
    return ok;
}
void MemberText(const Value& obj, const char* name, char* out, size_t cap) {
    out[0] = 0;
    Value v;
    if (GetMember(obj, name, v) && v.Str()) std::snprintf(out, cap, "%s", v.Str());
    Release(v);
}
bool IsStr(const Value& v, const char* s) { return v.Str() && std::strcmp(v.Str(), s) == 0; }

// ---- items (game thread; borrowed pointers: the inventory holds them)

void ReleaseHandle(void* p) {  // the game's intrusive reference count at +8
    auto* rc = reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8);
    if (_InterlockedDecrement(rc) == 0) {
        *rc = static_cast<long>(0xdeaddead);
        (*reinterpret_cast<void(__fastcall***)(void*, int)>(p))[0](p, 1);
    }
}

// Walks the player's containers: fn(containerNameCStr, index, item) returns true to stop. SEH: no C++ objects.
template <class Fn>
bool WalkInventory(Fn&& fn) {
    if (!g_getPlayer || !g_getInventory) return false;
    bool done = false;
    __try {
        void* player = g_getPlayer(nullptr);
        if (!player) return false;
        void* inv = nullptr;
        g_getInventory(player, &inv);
        if (!inv) return false;
        auto* b = static_cast<char*>(inv);
        int nc = *reinterpret_cast<int*>(b + kInvContainers + 8);
        void** cs = *reinterpret_cast<void***>(b + kInvContainers);
        for (int c = 0; c < nc && c < 64 && cs && !done; ++c) {
            auto* cont = static_cast<char*>(cs[c]);
            if (!cont) continue;
            const char* name = itemhelp::NameString(cont + kContName);
            int ni = *reinterpret_cast<int*>(cont + kContItems + 8);
            void** items = *reinterpret_cast<void***>(cont + kContItems);
            for (int i = 0; i < ni && i < 1024 && items && !done; ++i)
                if (items[i] && fn(name ? name : "", i, items[i])) done = true;
        }
        ReleaseHandle(inv);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return done;
}

// An EquippableItem: its vtable's getName is EquippableItem::getName.
bool Equippable(void* item) {
    if (!item || !g_getName) return false;
    __try {
        return (*reinterpret_cast<void***>(item))[kGetNameSlot / 8] == reinterpret_cast<void*>(g_getName);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool PossessedWeapon(void* item, int& level, int& cap) {
    int xp = 0;
    level = cap = 0;
    return Equippable(item) && sacrifice::IsPossessed(item) && sacrifice::PossessedLevel(item, level, cap, xp);
}

void ReadCustom(void* item, char* out, size_t cap) {
    out[0] = 0;
    __try {
        const Name* n = reinterpret_cast<const Name*>(static_cast<char*>(item) + g_field);
        if (*n == 0) return;
        const char* s = itemhelp::NameString(n);
        if (s) std::snprintf(out, cap, "%s", s);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
    }
}

void ReadDisplay(void* item, char* out, size_t cap) {
    out[0] = 0;
    __try {
        Name n = 0;
        g_getName(item, &n);
        const char* s = itemhelp::NameString(&n);
        if (s && *s == '$' && g_localize) {
            void* entry = nullptr;
            if (g_localize(s, &entry) && entry) {
                const char* t = *reinterpret_cast<const char* const*>(static_cast<char*>(entry) + 8);
                if (t && *t) s = t;
            }
        }
        if (s) std::snprintf(out, cap, "%s", s);
        g_dtor(&n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
    }
}

// The write itself: Name from the text (none for ""), assigned to UserCustomName, the temporary released.
bool WriteRaw(void* item, const char* utf8) {
    __try {
        Name tmp = 0;
        if (*utf8) g_ctor(&tmp, utf8, false);
        g_assign(reinterpret_cast<Name*>(static_cast<char*>(item) + g_field), &tmp);
        if (tmp) g_dtor(&tmp);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool LocalizeHas(const char* key) {
    __try {
        void* entry = nullptr;
        if (!g_localize || !g_localize(key, &entry) || !entry) return false;
        const char* t = *reinterpret_cast<const char* const*>(static_cast<char*>(entry) + 8);
        return t && *t;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void LocalizeRaw(const char* key, char* out, size_t cap) {
    out[0] = 0;
    __try {
        void* entry = nullptr;
        if (!g_localize || !g_localize(key, &entry) || !entry) return;
        const char* t = *reinterpret_cast<const char* const*>(static_cast<char*>(entry) + 8);
        if (t) std::snprintf(out, cap, "%s", t);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
    }
}

const char* RowLabel() {
    static int state = 0;  // 0 not checked, 1 the game's key, 2 English
    if (!state) {
        state = LocalizeHas(kRowKey) ? 1 : 2;
        logger::Info("Rename: popup row label: {}", state == 1 ? "the game's own text ($UI...Popup.ChangeName)"
                                                               : "\"Change Name\" (the key is not in the language table)");
    }
    return state == 1 ? kRowKey : "Change Name";
}

// ---- Steam's gamepad text input (steam_api64, flat API of this SDK: SteamUtils007)
struct SteamApi {
    void*(__cdecl* utils)() = nullptr;
    bool(__cdecl* show)(void*, int, int, const char*, uint32_t, const char*) = nullptr;
    uint32_t(__cdecl* length)(void*) = nullptr;
    bool(__cdecl* text)(void*, char*, uint32_t) = nullptr;
    void(__cdecl* reg)(void*, int) = nullptr;
    void(__cdecl* unreg)(void*) = nullptr;
    bool ok = false;
} g_steam;
constexpr int kDismissedId = 714;  // GamepadTextInputDismissed_t (k_iSteamUtilsCallbacks + 14)
struct Dismissed {
    bool submitted;
    uint32_t length;
};

// The SDK's CCallbackBase, same declarations in the same order (so the same vtable): steam_api64 calls Run.
class DismissedCallback {
public:
    virtual void Run(void* param);
    virtual void Run(void* param, bool /*ioFailure*/, uint64_t /*call*/) { Run(param); }
    virtual int GetCallbackSizeBytes() { return static_cast<int>(sizeof(Dismissed)); }
    uint8_t flags = 0;
    int id = kDismissedId;
};
DismissedCallback g_callback;
bool g_callbackRegistered = false;
std::mutex g_steamMutex;
bool g_steamDone = false, g_steamSubmitted = false;
std::string g_steamText;

uint32_t SteamTextRaw(void* utils, char* buf, uint32_t cap) {
    __try {
        uint32_t n = g_steam.length(utils);
        if (n == 0 || n > cap) return 0;
        if (!g_steam.text(utils, buf, n)) return 0;
        buf[n - 1] = 0;
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void DismissedCallback::Run(void* param) {
    bool submitted = param && static_cast<const Dismissed*>(param)->submitted;
    char buf[512];
    buf[0] = 0;
    if (submitted) {
        void* u = g_steam.utils ? g_steam.utils() : nullptr;
        if (!u || !SteamTextRaw(u, buf, sizeof buf)) buf[0] = 0;
    }
    std::lock_guard lock(g_steamMutex);
    g_steamDone = true;
    g_steamSubmitted = submitted;
    g_steamText = buf;
}

bool SteamShowRaw(void* utils, const char* existing) {
    __try {
        return g_steam.show(utils, 0 /*normal*/, 0 /*single line*/, "Weapon name", static_cast<uint32_t>(rl::kMaxChars),
                            existing);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void SteamUnregister() {
    if (!g_callbackRegistered) return;
    g_callbackRegistered = false;
    __try {
        g_steam.unreg(&g_callback);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// Steam's keyboard over the game (game thread). False: not available (desktop mode, no overlay).
bool SteamShow(const std::u16string& existing) {
    if (!g_steam.ok) return false;
    void* u = g_steam.utils();
    if (!u) return false;
    {
        std::lock_guard lock(g_steamMutex);
        g_steamDone = false;
        g_steamText.clear();
    }
    if (!g_callbackRegistered) {
        g_steam.reg(&g_callback, kDismissedId);
        g_callbackRegistered = true;
    }
    std::string ex = rl::ToUtf8(existing);
    if (SteamShowRaw(u, ex.c_str())) return true;
    SteamUnregister();
    static int logs = 0;
    if (logs++ < 3)
        logger::Write("Rename: Steam's gamepad keyboard is not available (Big Picture / Steam Deck only); "
                      "the name is typed on the keyboard");
    return false;
}

// ---- input while the editor is open

struct Event {
    enum Kind { Char, Back, Enter, Esc } kind;
    char16_t c;
    double at;
};
std::mutex g_queueMutex;
std::deque<Event> g_queue;
std::atomic<bool> g_editing{false};   // read by the input filters (window thread / XInput callers)
uint8_t g_hiddenKeys[256] = {};       // window thread: presses hidden from the game, their releases too
uint8_t g_hiddenButtons = 0;          // window thread: mouse buttons likewise
std::atomic<WORD> g_padMask{0};       // pad buttons held when the editor closed: hidden until released

void Push(Event::Kind k, char16_t c = 0) {
    std::lock_guard lock(g_queueMutex);
    if (g_queue.size() < 64) g_queue.push_back({k, c, timing::Seconds()});
}

// WM_KEYDOWN / WM_KEYUP / WM_CHAR of the game window (window thread): the editor's input; none reaches the game.
bool OnTextMessage(unsigned msg, uintptr_t wp, intptr_t lp) {
    if (!g_editing) return false;
    bool repeat = (lp >> 30) & 1;
    if (msg == WM_KEYDOWN) {
        if (wp == VK_BACK) Push(Event::Back);
        else if (wp == VK_RETURN && !repeat) Push(Event::Enter);
        else if (wp == VK_ESCAPE && !repeat) Push(Event::Esc);
    } else if (msg == WM_CHAR && wp >= 0x20 && wp != 0x7F && wp <= 0xFFFF) {
        Push(Event::Char, static_cast<char16_t>(wp));
    }
    return true;
}

std::atomic<bool> g_click{false};  // left button pressed while the editor is open, since its last Update

void KeyFilter(RAWKEYBOARD& k) {
    if (k.VKey >= 0xFF) return;
    bool up = (k.Flags & RI_KEY_BREAK) != 0;
    bool hide = false;
    if (!up && g_editing) {
        g_hiddenKeys[k.VKey] = 1;
        hide = true;
    } else if (up && g_hiddenKeys[k.VKey]) {
        g_hiddenKeys[k.VKey] = 0;
        hide = true;
    }
    if (hide) {
        k.VKey = 0xFF;
        k.MakeCode = 0;
    }
}

void MouseFilter(RAWMOUSE& m) {
    static const USHORT kDown[5] = {RI_MOUSE_LEFT_BUTTON_DOWN, RI_MOUSE_RIGHT_BUTTON_DOWN, RI_MOUSE_MIDDLE_BUTTON_DOWN,
                                    RI_MOUSE_BUTTON_4_DOWN, RI_MOUSE_BUTTON_5_DOWN};
    static const USHORT kUp[5] = {RI_MOUSE_LEFT_BUTTON_UP, RI_MOUSE_RIGHT_BUTTON_UP, RI_MOUSE_MIDDLE_BUTTON_UP,
                                  RI_MOUSE_BUTTON_4_UP, RI_MOUSE_BUTTON_5_UP};
    bool editing = g_editing;
    if (!editing && !g_hiddenButtons) return;
    USHORT f = m.usButtonFlags;
    if (editing) {
        // The pointer still moves (to reach the bar's Accept / Cancel), and a left press on a prompt is the bar's
        // (navbar hides it from the game and sends the prompt's key: Enter / Esc, which the editor takes).
        if ((f & RI_MOUSE_LEFT_BUTTON_DOWN) && fixes::navbar::PointerOnPrompt()) f &= ~RI_MOUSE_LEFT_BUTTON_DOWN;
        if (f & (RI_MOUSE_WHEEL | RI_MOUSE_HWHEEL)) {
            f &= ~static_cast<USHORT>(RI_MOUSE_WHEEL | RI_MOUSE_HWHEEL);
            m.usButtonData = 0;
        }
    }
    USHORT pass = m.usButtonFlags & ~f & RI_MOUSE_LEFT_BUTTON_DOWN;  // the bar's press: left alone
    for (int i = 0; i < 5; ++i) {
        if ((f & kDown[i]) && editing) {
            if (i == 0) g_click = true;
            g_hiddenButtons |= 1 << i;
            f &= ~kDown[i];
        }
        if ((f & kUp[i]) && (g_hiddenButtons & (1 << i))) {
            g_hiddenButtons &= ~(1 << i);
            f &= ~kUp[i];
        }
    }
    m.usButtonFlags = f | pass;
}

void PadFilter(DWORD, XINPUT_GAMEPAD& p) {
    if (g_editing) {
        p = XINPUT_GAMEPAD{};
        return;
    }
    WORD mask = g_padMask.load(std::memory_order_relaxed);
    if (!mask) return;
    WORD still = mask & p.wButtons;
    if (still != mask) g_padMask.compare_exchange_strong(mask, still);
    p.wButtons &= ~still;
}

WORD PadButtons() {
    XINPUT_STATE st{};
    return input::ReadPad(0, &st) == ERROR_SUCCESS ? st.Gamepad.wButtons : 0;
}

// ---- the editor (game thread)

struct Edit {
    bool on = false;
    bool steam = false;  // Steam's keyboard is open
    void* item = nullptr;
    void* root = nullptr;
    int serial = -1;
    std::u16string text;
    std::string savedHeader;
    double limit = 0;  // room for the text in the header field's own units (0: not measured)
    size_t charCap = 0;  // 0: renamelogic's cap; else this lower one (the header couldn't be measured)
    double started = 0;
    WORD padPrev = 0;
    bool box = false;  // typed in the window (else in the item header, if the window could not be made)
} g_edit;

struct Pending {
    void* item = nullptr;
    bool fromLevelUp = false;
    double at = 0;
} g_pending;

struct LevelUp {  // the last parent.selectPossessedOption: which item, and its level before the choice
    void* item = nullptr;
    int level = 0, cap = 0;
    double at = -1;
} g_levelUp;

// The sacrifice screen's level-up (PossessedFeedInterface: parent.mPossessedHelper.chooseLevelUpAndCommit) never
// calls nameWeapon, unlike the inventory's upgrade popup: the possessed weapons below their cap before the call, to
// see a few frames later which one it maxed.
struct FeedWatch {
    struct Entry {
        void* item = nullptr;
        int level = 0, cap = 0;
    } e[64];  // weapons and possessed armor
    int n = 0;
    double at = -1;
} g_feedWatch;

struct FeedMaxed {  // a weapon the sacrifice screen maxed: its editor opens once the inventory shows it again
    void* item = nullptr;
    double at = 0;
} g_feedMaxed;

void Sound(void* root, const char* name) {
    Value a[3] = {Value::Bool(true), Value::String(name), Value::String("")};
    gfx::Invoke(root, "_root.PlaySound", a, 3);
}

bool Num(void* root, const std::string& path, double& out) { return gfx::GetNumber(root, path.c_str(), out); }

void SetHeader(void* root, const std::string& text) {
    gfx::SetString(root, (std::string(kHeader) + ".text").c_str(), text.c_str());
}

// The bottom bar while the editor is open: Accept / Cancel (and the empty-name note) with the game's key glyphs for
// the device in use (renamelogic::BarPrompts); clicks send Enter / Esc to the editor. Every frame (device changes).
void ShowBar() {
    static const char* text[3] = {};
    if (!text[0]) {
        auto has = [](const char* k) { return LocalizeHas(k); };
        text[0] = rl::BarText(rl::BarLabel::Accept, has);
        text[1] = rl::BarText(rl::BarLabel::Cancel, has);
        text[2] = rl::BarText(rl::BarLabel::Note, has);
        logger::Info("Rename: bar prompts \"{}\", \"{}\", \"{}\"", text[0], text[1], text[2]);
    }
    rl::BarPrompt p[4];
    // The bar's glyphs are the game's pictures: they follow its prompt mode, not the device used last.
    int n = rl::BarPrompts(input::GamePromptsPad(), g_edit.steam, p);
    std::vector<navbar::Prompt> prompts;
    for (int i = 0; i < n; ++i)
        if (!g_edit.box || p[i].label != rl::BarLabel::Note)  // the window says what it is about itself
            prompts.push_back({p[i].slot, text[static_cast<int>(p[i].label)], p[i].glyph, p[i].vk});
    navbar::SetPrompts(prompts);
}

// ---- the window: a copy of the movie's level-up box (its frame, title and Accept, over a shaded screen), with the typed name
const char* RowLabel();
constexpr const char* kBox = "_root.ds2NameBox";
constexpr const char* kBoxClass = "PossessedFeedInterfaceLevelUp";  // its linkage name
constexpr double kBoxX = 638, kBoxY = 319;                          // where the movie has its own
constexpr int kBoxTitle = 5 - 16384, kBoxAccept = 6 - 16384, kBoxLine = 39 - 16384;  // timeline depths of its unnamed texts
constexpr double kNameY = -12, kNameSize = 28, kNameColor = 0xE0413A;  // box coordinates, 0 = its middle
constexpr double kAcceptY = 58, kCancelY = 86, kCancelColor = 0x808080;
constexpr double kRowX = 90, kRowH = 27;                               // the two rows, for clicks

std::string B(const char* m) { return std::string(kBox) + "." + m; }

// Stores the box's unnamed text at a timeline depth in a variable of the box.
bool BoxText(void* root, int depth, const char* var) {
    Value d = Value::Number(depth), child;
    if (!gfx::InvokeResult(root, B("getInstanceAtDepth").c_str(), &d, 1, child)) return false;
    bool ok = (child.type & 0x8F) >= 8 && gfx::SetValue(root, B(var).c_str(), child);
    gfx::ReleaseValue(child);
    std::string t;
    return ok && gfx::GetString(root, (B(var) + ".text").c_str(), t);
}

// The level-up box's own shade is a 1280 x 720 rectangle, which ends at the menu's edges on a wide screen, and any change of it
// makes it opaque (its tint is the timeline's). The copy hides it and shades the whole screen as the game's Yes / No box does (black, 60 %).
void Shade(void* root) {
    Value d = Value::Number(1 - 16384), own;
    if (gfx::InvokeResult(root, B("getInstanceAtDepth").c_str(), &d, 1, own) && (own.type & 0x8F) == 10 &&
        gfx::SetValue(root, B("ds2OwnShade").c_str(), own))
        gfx::SetBool(root, B("ds2OwnShade._visible").c_str(), false);
    gfx::ReleaseValue(own);
    gfx::Call(root, B("createEmptyMovieClip"), {Value::String("ds2Shade"), Value::Number(-16384)});  // under everything of the box
    gfx::Call(root, B("ds2Shade.beginFill"), {Value::Number(0x000000), Value::Number(60)});
    const double w = 2600, h = 1000;  // from the box's middle: 32:9 and 16:10 too
    for (auto [x, y] : {std::pair{-w, -h}, {w, -h}, {w, h}, {-w, h}, {-w, -h}})
        gfx::Call(root, B(x == -w && y == -h ? "ds2Shade.moveTo" : "ds2Shade.lineTo"), {Value::Number(x), Value::Number(y)});
    gfx::Call(root, B("ds2Shade.endFill"));
}

void CloseBox(void* root) {
    if (root) gfx::Call(root, B("removeMovieClip"));
}

// A centred text of the box with the font of one of its own texts (size 0: its size too).
bool Text(void* root, const char* name, double depth, const char* model, double y, double size, double color) {
    gfx::Call(root, B("createTextField"), {Value::String(name), Value::Number(depth), Value::Number(-195), Value::Number(y),
                                           Value::Number(390), Value::Number(44)});
    gfx::SetBool(root, (B(name) + ".embedFonts").c_str(), true);
    gfx::SetBool(root, (B(name) + ".selectable").c_str(), false);
    Value fmt;
    bool ok = gfx::InvokeResult(root, (B(model) + ".getTextFormat").c_str(), nullptr, 0, fmt) && (fmt.type & 0x8F) >= 8 &&
              gfx::SetValue(root, B("ds2Fmt").c_str(), fmt);
    gfx::ReleaseValue(fmt);
    if (!ok) return false;
    if (size > 0) gfx::SetNumber(root, B("ds2Fmt.size").c_str(), size);
    gfx::SetNumber(root, B("ds2Fmt.color").c_str(), color);
    ok = gfx::GetValue(root, B("ds2Fmt").c_str(), fmt) && (fmt.type & 0x8F) >= 8;
    if (ok) gfx::Invoke(root, (B(name) + ".setNewTextFormat").c_str(), &fmt, 1);
    gfx::ReleaseValue(fmt);
    return ok;
}

std::string CancelText() {
    return Translate(rl::BarText(rl::BarLabel::Cancel, [](const char* k) { return LocalizeHas(k); }));
}

bool OpenBox(void* root, const std::string& line) {
    CloseBox(root);
    gfx::Call(root, "_root.attachMovie", {Value::String(kBoxClass), Value::String("ds2NameBox"), Value::Number(20000)});
    double probe = 0;
    if (!Num(root, B("_x"), probe) || !BoxText(root, kBoxTitle, "ds2Title") || !BoxText(root, kBoxLine, "ds2Line") ||
        !BoxText(root, kBoxAccept, "ds2Accept")) {
        logger::Info("Rename: the naming window could not be made; the name is typed in the item's header");
        CloseBox(root);
        return false;
    }
    Shade(root);
    gfx::SetNumber(root, B("_x").c_str(), kBoxX);
    gfx::SetNumber(root, B("_y").c_str(), kBoxY);
    for (int i = 0; i < 5; ++i)
        for (const char* p : {"m_PassiveAttributeName", "m_PassiveAttributePreValue", "m_PassiveAttributePostValue",
                              "m_PassiveAttributeNew", "m_PassiveAttributeChange"})
            gfx::SetBool(root, (B(p) + std::to_string(i) + "._visible").c_str(), false);
    gfx::SetBool(root, B("m_SelectionPane._visible").c_str(), false);
    gfx::SetString(root, B("ds2Title.text").c_str(), RowLabel());
    gfx::SetString(root, B("ds2Line.text").c_str(), line.c_str());
    // As the game's own boxes: only text on the black. The name in the red possessed items have, Accept lit, Cancel grey below it.
    bool ok = Text(root, "ds2Input", 20002, "ds2Title", kNameY, kNameSize, kNameColor) &&
              Text(root, "ds2Cancel", 20003, "ds2Accept", kCancelY, 0, kCancelColor);
    gfx::SetNumber(root, B("ds2Accept._y").c_str(), kAcceptY);
    gfx::SetString(root, B("ds2Cancel.text").c_str(), CancelText().c_str());
    gfx::SetString(root, B("ds2Input.text").c_str(), "WWWW");
    double w = 0;
    if (!ok || !Num(root, B("ds2Input.textWidth"), w) || w <= 0) {
        logger::Info("Rename: the naming window has no text line; the name is typed in the item's header");
        CloseBox(root);
        return false;
    }
    gfx::SetString(root, B("ds2Input.text").c_str(), "");
    gfx::SetBool(root, B("_visible").c_str(), true);
    logger::Info("Rename: naming window open (\"{}\", \"WWWW\" {:.0f} wide)", line.substr(0, line.find('\n')), w);
    return true;
}

// The row under the pointer: 1 Accept, -1 Cancel, 0 none.
int RowUnderPointer(void* root) {
    double x = 0, y = 0;
    if (!Num(root, B("_xmouse"), x) || !Num(root, B("_ymouse"), y) || x < -kRowX || x > kRowX) return 0;
    return y >= kAcceptY && y < kAcceptY + kRowH ? 1 : y >= kCancelY && y < kCancelY + kRowH ? -1 : 0;
}

void End() {
    if (g_edit.box) CloseBox(g_edit.root);
    g_edit.box = false;
    g_edit.on = false;
    g_edit.steam = false;
    g_edit.item = nullptr;
    g_editing = false;
    input::SetTextEntry(false);
    g_padMask = PadButtons();  // held now: hidden from the game until released
    navbar::ClearPrompts();    // the game's own prompts come back at the bar's next draw
    SteamUnregister();
    std::lock_guard lock(g_queueMutex);
    g_queue.clear();
}

// The selected grid entry's name (what OnInventoryItemChange puts into the header), "" if unreadable. SEH.
void EntryName(void* root, double sel, char* out, size_t cap) {
    out[0] = 0;
    if (sel < 0) return;
    Value arr;
    __try {
        if (gfx::GetValue(root, kGridProvider, arr) && IsArray(arr) && sel < ArraySize(arr)) {
            Value e;
            if (GetElement(arr, static_cast<unsigned>(sel), e) && IsEntry(e)) MemberText(e, "name", out, cap);
            Release(e);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
    }
    gfx::ReleaseValue(arr);
}

void SelectedEntryName(void* root, char* out, size_t cap) {
    double sel = -1;
    out[0] = 0;
    if (gfx::GetNumber(root, kGridIndex, sel)) EntryName(root, sel, out, cap);
}

void Cancel(void* root, const char* why) {
    logger::Info("Rename: editor closed ({}), name unchanged", why);
    std::string saved = g_edit.savedHeader;
    End();
    SetHeader(root, saved);
    Sound(root, "UI_pause_inventory_item_cancel");
}

void Accept(void* root) {
    std::u16string name = rl::Trim(g_edit.text);
    void* item = g_edit.item;
    std::string utf8 = rl::ToUtf8(name);
    bool ok = SetName(item, utf8);
    std::string saved = g_edit.savedHeader;
    End();
    if (!ok) {
        SetHeader(root, saved);
        Sound(root, "UI_Error");
        return;
    }
    ++g_accepted;
    // The movie's own refresh (as the console script does after its keyboard): the grid's entries are built again
    // through getName, and the panel / stats. ForwardInvoke: the game's answers reach the other modules' filters.
    gfx::ForwardInvoke(root, "_root.refreshItemInventory", nullptr, 0);
    gfx::ForwardInvoke(root, "_root.refreshInformation", nullptr, 0);
    char header[160];
    SelectedEntryName(root, header, sizeof header);
    SetHeader(root, header[0] ? header : saved.c_str());
    Sound(root, "UI_inventory_item_activation");
    char shown[160];
    ReadDisplay(item, shown, sizeof shown);
    logger::Info("Rename: weapon {} (now shown as \"{}\")", utf8.empty() ? "name cleared" : "named \"" + utf8 + "\"",
                 shown);
    narration::Say(utf8.empty() ? std::string(shown) : utf8);
}

// The width of `text` in the header's TextField (its own units), set straight into the field (the Label would only
// pass it on at its next draw); -1 if unreadable. The next Update puts the shown text back through the Label.
double MeasureText(void* root, const std::string& text) {
    if (!gfx::SetString(root, (std::string(kHeaderField) + ".text").c_str(), text.c_str())) return -1;
    double w = -1;
    if (!Num(root, std::string(kHeaderField) + ".textWidth", w)) return -1;
    return w;
}

// The header's room for a name (game thread, at Start): the TextField's box in its own units minus the 2-unit
// gutters, and what fits into the sacrifice screen's name field at its size (scaled to the header's font size).
// 0 when it can't be measured (then g_edit.charCap applies).
double MeasureRoom(void* root) {
    double width = 0, xscale = 100, size = 0;
    std::string f = kHeaderField;
    if (!Num(root, f + "._width", width) || width <= 8 || !Num(root, f + "._xscale", xscale) || xscale <= 1) return 0;
    double room = width * 100.0 / xscale - 4;
    Value fmt;
    if (gfx::InvokeResult(root, (f + ".getTextFormat").c_str(), nullptr, 0, fmt) && (fmt.type & 0x8F) >= 8 &&
        gfx::SetValue(root, kFmtTmp, fmt))
        Num(root, std::string(kFmtTmp) + ".size", size);
    gfx::ReleaseValue(fmt);
    double feed = size > 0 ? (kFeedNameWidth - 4) * size / kFeedNameSize : 0;
    double probe = MeasureText(root, "WWWW");
    std::string shown;
    gfx::GetString(root, (std::string(kHeader) + ".text").c_str(), shown);
    MeasureText(root, shown);
    if (probe <= 0) return 0;
    double limit = feed > 0 && feed < room ? feed : room;
    static int logs = 0;
    if (logs++ < 5)
        logger::Info("Rename: header room {:.0f} (field {:.0f} wide, font size {:.0f}; sacrifice screen name {:.0f}); "
                     "\"WWWW\" is {:.1f} wide",
                     limit, room, size, feed, probe);
    return limit;
}

// Text from Steam's keyboard (already sanitized): cut to the editor's caps and the header's room.
std::u16string FitText(void* root, std::u16string text) {
    if (g_edit.charCap && text.size() > g_edit.charCap) text.resize(g_edit.charCap);
    while (!text.empty() && g_edit.limit > 0) {
        double w = MeasureText(root, rl::ToUtf8(text));
        if (w >= 0 && w <= g_edit.limit) break;
        text.pop_back();
    }
    return rl::Trim(text);
}

void TryAppend(void* root, char16_t c) {
    rl::Refuse r = rl::CanAppend(g_edit.text, c);
    bool wide = false;
    if (r == rl::Refuse::None && g_edit.charCap && g_edit.text.size() >= g_edit.charCap) r = rl::Refuse::TooManyChars;
    if (r == rl::Refuse::None && g_edit.limit > 0) {
        double w = MeasureText(root, rl::ToUtf8(g_edit.text + c));
        wide = w < 0 || w > g_edit.limit;  // unreadable now: refused (the cap must hold)
    }
    if (r == rl::Refuse::None && !wide) {
        g_edit.text += c;
        return;
    }
    Sound(root, "UI_Error");
    static int logs = 0;
    if (logs++ < 20)
        logger::Info("Rename: character U+{:04X} refused ({})", static_cast<unsigned>(c),
                     wide ? "past the header's width" : rl::RefuseText(r));
}

bool Start(void* root, void* item, bool fromLevelUp) {
    int level = 0, cap = 0;
    std::string container;
    int index = -1;
    if (!PossessedWeapon(item, level, cap) || !ItemPlace(item, container, index)) {
        logger::Write("Rename: the weapon to name is no possessed weapon in the inventory; no editor");
        return true;  // done with this request
    }
    double sel = 0, head = 0;
    if (!Num(root, kSelVisible, sel) || sel == 0 || !Num(root, std::string(kHeader) + "._visible", head) || head == 0)
        return false;  // the item panel isn't shown (yet): wait
    g_edit = Edit{};
    g_edit.item = item;
    g_edit.root = root;
    g_edit.serial = itemhelp::WindowSerial();
    gfx::GetString(root, (std::string(kHeader) + ".text").c_str(), g_edit.savedHeader);
    itemhelp::HeaderToGameSize(root);  // a tagged name may have been made smaller to fit: measure at the game's size
    g_edit.limit = MeasureRoom(root);
    if (g_edit.limit <= 0) {
        g_edit.charCap = kUnmeasuredChars;
        logger::Info("Rename: the item header could not be measured; names capped at {} characters", kUnmeasuredChars);
    }
    g_lastLimit = g_edit.limit;
    char custom[96];
    ReadCustom(item, custom, sizeof custom);
    g_edit.text = rl::Sanitize(rl::FromUtf8(custom));
    if (g_edit.charCap && g_edit.text.size() > g_edit.charCap) g_edit.text.resize(g_edit.charCap);
    g_edit.started = timing::Seconds();
    g_edit.padPrev = PadButtons();
    {
        std::lock_guard lock(g_queueMutex);
        g_queue.clear();
    }
    g_edit.on = true;
    g_editing = true;
    input::SetTextEntry(true);
    if (input::PadUsedLast()) g_edit.steam = SteamShow(g_edit.text);
    if (!g_edit.steam) {
        const std::string name = Translate(DisplayName(item));
        g_edit.box = OpenBox(root, name + "\n" + (fromLevelUp ? "Fully upgraded. " : "") + "You can name it once.");
        g_click = false;
    }
    logger::Info("Rename: editor open for {} {} (level {} of {}, {}{}; header width {:.0f}{})", container, index, level,
                 cap, fromLevelUp ? "after the level-up that maxed it" : "Change Name row",
                 custom[0] ? std::string(", now \"") + custom + "\"" : std::string(), g_edit.limit,
                 g_edit.steam ? "; Steam's keyboard" : "");
    ShowBar();
    if (g_edit.steam) {
        narration::Say("Name this item on Steam's keyboard.");
    } else {
        narration::Say("Name this item. Type a name, Enter to accept, Escape to cancel. An empty name gives it its "
                       "own name back.");
    }
    return true;
}

void Update(void* root) {
    if (g_edit.steam) {
        bool done = false, submitted = false;
        std::string text;
        {
            std::lock_guard lock(g_steamMutex);
            if (g_steamDone) {
                done = true;
                submitted = g_steamSubmitted;
                text = g_steamText;
                g_steamDone = false;
            }
        }
        if (done) {
            SteamUnregister();
            if (!submitted) return Cancel(root, "Steam's keyboard cancelled");
            g_edit.text = FitText(root, rl::Sanitize(rl::FromUtf8(text)));
            return Accept(root);
        }
    }
    std::deque<Event> events;
    {
        std::lock_guard lock(g_queueMutex);
        events.swap(g_queue);
    }
    for (const Event& e : events) {
        if (!g_edit.on) break;
        if (e.at < g_edit.started + kGrace) continue;  // the press that opened the editor
        if (g_edit.steam && e.kind != Event::Esc) continue;
        switch (e.kind) {
            case Event::Char: TryAppend(root, e.c); break;
            case Event::Back:
                if (!g_edit.text.empty()) g_edit.text.pop_back();
                break;
            case Event::Enter: Accept(root); break;
            case Event::Esc: Cancel(root, "Esc"); break;
        }
    }
    if (!g_edit.on) return;
    if (!g_edit.steam) {
        WORD pad = PadButtons();
        WORD pressed = pad & ~g_edit.padPrev;
        g_edit.padPrev = pad;
        if (pressed & XINPUT_GAMEPAD_A) return Accept(root);
        if (pressed & XINPUT_GAMEPAD_B) return Cancel(root, "pad B");
        if (g_click.exchange(false) && g_edit.box) {
            const int row = RowUnderPointer(root);
            if (row > 0) return Accept(root);
            if (row < 0) return Cancel(root, "Cancel clicked");
        }
    }
    ShowBar();
    bool caret = rl::CaretOn(timing::Seconds() - g_edit.started);
    const std::string typed = rl::ToUtf8(g_edit.text);
    if (!g_edit.box) return SetHeader(root, typed + (caret ? "|" : ""));
    SetHeader(root, g_edit.savedHeader);                      // measuring a key's width went through it
    gfx::SetBool(root, B("_visible").c_str(), true);          // the class hides itself once it is loaded
    gfx::SetString(root, B("ds2Input.text").c_str(), (typed + (caret ? "|" : " ")).c_str());
}

// ---- the popup row and the movie's calls

// The selected grid entry's item (container / containerIndex looked up in the inventory). SEH.
void* SelectedItem(void* root) {
    double sel = -1;
    if (!gfx::GetNumber(root, kGridIndex, sel) || sel < 0) return nullptr;
    char container[64] = {};
    double index = -1;
    Value arr;
    __try {
        if (gfx::GetValue(root, kGridProvider, arr) && IsArray(arr) && sel < ArraySize(arr)) {
            Value e;
            if (GetElement(arr, static_cast<unsigned>(sel), e) && IsEntry(e)) {
                MemberText(e, "container", container, sizeof container);
                if (!MemberNumber(e, "containerIndex", index)) index = -1;
            }
            Release(e);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        container[0] = 0;
    }
    gfx::ReleaseValue(arr);
    return container[0] && index >= 0 ? FindItem(container, static_cast<int>(index)) : nullptr;
}

// The popup array's row with this id (-1 none). SEH.
int FindRow(void* root, const char* id) {
    Value arr;
    int found = -1;
    __try {
        if (gfx::GetValue(root, kProvider, arr) && IsArray(arr)) {
            unsigned n = ArraySize(arr);
            for (unsigned i = 0; i < n && i < 16 && found < 0; ++i) {
                Value e, v;
                if (GetElement(arr, i, e) && IsEntry(e) && GetMember(e, "id", v) && IsStr(v, id))
                    found = static_cast<int>(i);
                Release(v);
                Release(e);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        found = -1;
    }
    gfx::ReleaseValue(arr);
    return found;
}

// The popup array's length; -1 if unreadable. SEH.
int PopupRows(void* root) {
    Value arr;
    int n = -1;
    __try {
        if (gfx::GetValue(root, kProvider, arr) && IsArray(arr)) n = static_cast<int>(ArraySize(arr));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        n = -1;
    }
    gfx::ReleaseValue(arr);
    return n;
}

// Takes row `row` out of the popup array (the rows after it move up). The list gets the array after the movie's
// handler, so the popup is built (and sized) with the rows left. SEH.
bool RemoveRow(void* root, int row) {
    Value arr;
    bool ok = false;
    __try {
        if (gfx::GetValue(root, kProvider, arr) && IsArray(arr)) {
            unsigned n = ArraySize(arr);
            if (row >= 0 && static_cast<unsigned>(row) < n) {
                ok = true;
                for (unsigned i = static_cast<unsigned>(row); ok && i + 1 < n; ++i) {
                    Value e;
                    ok = GetElement(arr, i + 1, e) && SetElement(arr, i, e);
                    Release(e);
                }
                ok = ok && SetArraySize(arr, n - 1) && ArraySize(arr) == n - 1;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    gfx::ReleaseValue(arr);
    return ok;
}

// Turns row `row` into the Change Name row ({label, id "changename", white, allowed}). SEH.
bool MakeRenameRow(void* root, int row, const char* label) {
    Value arr;
    bool ok = false;
    __try {
        if (gfx::GetValue(root, kProvider, arr) && IsArray(arr)) {
            Value e;
            if (GetElement(arr, static_cast<unsigned>(row), e) && IsEntry(e))
                ok = SetMember(e, "label", Value::String(label)) && SetMember(e, "id", Value::String(kIdRename)) &&
                     SetMember(e, "color", Value::Number(16777215)) && SetMember(e, "allow", Value::Number(1));
            Release(e);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    gfx::ReleaseValue(arr);
    return ok;
}

// The item popup is being built (Platform.isJapaneseBuild from fixPopupColors, inside the movie's handler).
void OnPopupBuilt(void* root) {
    double recent = 0, visible = 1;
    if (!gfx::GetNumber(root, "_root.g_SelectionPopupRecentlyOpened", recent) || recent == 0 ||
        !gfx::GetNumber(root, kPopupVisible, visible) || visible != 0)
        return;
    if (itemhelp::FeedListOpen()) return;
    int row = FindRow(root, kIdUpgradeFail);
    if (row < 0) return;
    void* item = SelectedItem(root);
    int level = 0, cap = 0;
    bool possessed = PossessedWeapon(item, level, cap);
    bool named = possessed && !CustomName(item).empty();
    switch (rl::UpgradeFailRow(possessed, level, cap, named, /*hide=*/true)) {
    case rl::UpgradeRow::Keep: {
        static int logs = 0;
        if (logs++ < 5)
            logger::Info("Rename: greyed Upgrade row kept (the popup's item {}, level {} of {})",
                         !item ? "was not found in the inventory"
                         : named ? "already has its name"
                                 : "is no maxed possessed weapon",
                         level, cap);
        return;
    }
    case rl::UpgradeRow::Remove: {
        bool ok = RemoveRow(root, row);
        static int logs = 0;
        if (logs++ < 20 || !ok)
            logger::Info("Rename: item popup: greyed Upgrade {} (named weapon, level {} of {}; {} rows)",
                         ok ? "removed" : "could NOT be removed", level, cap, PopupRows(root));
        return;
    }
    case rl::UpgradeRow::Rename:
        break;
    }
    bool ok = MakeRenameRow(root, row, RowLabel());
    if (ok) ++g_rowsShown;
    static int logs = 0;
    if (logs++ < 20 || !ok)
        logger::Info("Rename: item popup: Change Name {} (row {}, level {} of {})", ok ? "shown" : "could NOT be shown",
                     row + 1, level, cap);
}

bool OnExternal(void* root, const char* method, Value* args, unsigned n) {
    if (!g_ready || !method || std::strcmp(method, "A") != 0 || n < 2 || !root) return false;
    if (root != itemhelp::InventoryRoot()) return false;
    if (IsStr(args[0], "Platform") && IsStr(args[1], "isJapaneseBuild")) {
        OnPopupBuilt(root);
        return false;
    }
    if (IsStr(args[0], "parent.mPossessedHelper") && IsStr(args[1], "chooseLevelUpAndCommit")) {
        g_feedWatch = {};
        WalkInventory([](const char*, int, void* item) {
            int level = 0, cap = 0;
            if (g_feedWatch.n < static_cast<int>(std::size(g_feedWatch.e)) && PossessedWeapon(item, level, cap) && level < cap)
                g_feedWatch.e[g_feedWatch.n++] = {item, level, cap};
            return false;
        });
        if (g_feedWatch.n) g_feedWatch.at = timing::Seconds();
        return false;
    }
    if (!IsStr(args[0], "parent")) return false;
    if (IsStr(args[1], "selectPossessedOption") && n >= 6) {
        // (this, callback, container, containerIndex, choice): the level-up runs in the game's handler after this.
        double index = -1;
        void* item = args[5].Num(index) ? FindItem(args[4].Str(), static_cast<int>(index)) : nullptr;
        int level = 0, cap = 0;
        g_levelUp = {};
        if (PossessedWeapon(item, level, cap)) g_levelUp = {item, level, cap, timing::Seconds()};
        return false;
    }
    if (IsStr(args[1], "nameWeapon") && n >= 4) {
        double index = -1;
        void* item = args[3].Num(index) ? FindItem(args[2].Str(), static_cast<int>(index)) : nullptr;
        bool fromLevelUp = item && item == g_levelUp.item && timing::Seconds() - g_levelUp.at < 2.0;
        int level = 0, cap = 0;
        bool possessed = PossessedWeapon(item, level, cap);
        char custom[96];
        if (possessed) ReadCustom(item, custom, sizeof custom);
        else custom[0] = 0;
        bool open = possessed && !g_edit.on &&
                    rl::OpenEditor(fromLevelUp, g_levelUp.level, g_levelUp.cap, level, cap, custom[0] != 0);
        logger::Info("Rename: the movie asks for a name ({} {}, {}; level {} of {}{}): {}",
                     args[2].Str() ? args[2].Str() : "?", index,
                     fromLevelUp ? "after a level-up" : "Change Name row", level, cap,
                     fromLevelUp ? std::format(", was {}", g_levelUp.level) : std::string(),
                     open ? "editor opens" : "nothing (not the level-up that maxed it, or no possessed weapon)");
        g_levelUp = {};
        if (open) g_pending = {item, fromLevelUp, timing::Seconds()};
        return true;  // the game's script would only call its keyboard stub
    }
    return false;
}

void OnDraw(void* root) {
    if (!root || GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    if (root != itemhelp::InventoryRoot()) return;
    double now = timing::Seconds();
    for (int i = 0; i < g_feedWatch.n; ++i) {
        const FeedWatch::Entry& w = g_feedWatch.e[i];
        int level = 0, cap = 0;
        // Only while Death has it: the one sacrificed for this level-up is gone (its memory was read until the list ended).
        bool held = false;
        WalkInventory([&](const char*, int, void* item) { return held = held || item == w.item; });
        if (!held || !PossessedWeapon(w.item, level, cap)) continue;
        char custom[96];
        ReadCustom(w.item, custom, sizeof custom);
        if (!rl::OpenEditor(true, w.level, w.cap, level, cap, custom[0] != 0)) continue;
        g_feedMaxed = {w.item, now};
        logger::Info("Rename: the sacrifice screen's level-up maxed an unnamed weapon (level {} -> {} of {}): the "
                     "editor opens back in the inventory", w.level, level, cap);
        g_feedWatch = {};
        break;
    }
    if (g_feedWatch.n && now - g_feedWatch.at > 3.0) g_feedWatch = {};
    if (g_feedMaxed.item && !g_edit.on && !g_pending.item && !itemhelp::FeedListOpen()) {
        if (itemhelp::HighlightedItem() == g_feedMaxed.item) {
            g_pending = {g_feedMaxed.item, true, now};
            g_feedMaxed = {};
        } else if (now - g_feedMaxed.at > 60.0) {
            logger::Info("Rename: the maxed weapon wasn't shown in the inventory within 60 s; no editor (Change Name "
                         "is in its popup)");
            g_feedMaxed = {};
        }
    }
    if (g_pending.item && !g_edit.on) {
        if (Start(root, g_pending.item, g_pending.fromLevelUp)) g_pending = {};
    }
    if (g_edit.on && root == g_edit.root) Update(root);
}

void OnTick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    double now = timing::Seconds();
    if (g_pending.item && now - g_pending.at > kPendingSeconds) {
        logger::Write("Rename: the item panel did not show; no editor");
        g_pending = {};
    }
    if (!g_edit.on) return;
    const char* why = nullptr;
    if (!itemhelp::InventoryOpen() || itemhelp::InventoryRoot() != g_edit.root) why = "the inventory closed";
    else if (itemhelp::WindowSerial() != g_edit.serial) why = "the menu window changed";
    if (why) {
        logger::Info("Rename: editor closed ({}), name unchanged", why);
        End();
    }
}

template <class T>
bool Proc(HMODULE m, const char* name, T& out) {
    out = reinterpret_cast<T>(GetProcAddress(m, name));
    return out != nullptr;
}
}  // namespace

bool Ready() { return g_ready; }
bool Editing() { return g_edit.on; }
void* EditedItem() { return g_edit.on ? g_edit.item : nullptr; }
std::string EditText() { return rl::ToUtf8(g_edit.text); }
int Accepted() { return g_accepted; }
int RowsShown() { return g_rowsShown; }
double HeaderLimit() { return g_lastLimit; }

double HeaderTextWidth() {
    void* root = itemhelp::InventoryRoot();
    double w = -1;
    if (root) gfx::GetNumber(root, (std::string(kHeaderField) + ".textWidth").c_str(), w);
    return w;
}

void* FindItem(const char* container, int index) {
    if (!container || !*container || index < 0) return nullptr;
    void* found = nullptr;
    WalkInventory([&](const char* name, int i, void* item) {
        if (i != index || std::strcmp(name, container) != 0) return false;
        found = item;
        return true;
    });
    return found;
}

bool IsEquippable(void* item) { return Equippable(item); }

namespace {
int CollectHeld(Held* out, int cap) {
    int n = 0;
    if (!g_getPlayer || !g_getInventory) return 0;
    __try {
        void* player = g_getPlayer(nullptr);
        void* inv = nullptr;
        if (player) g_getInventory(player, &inv);
        if (!inv) return 0;
        auto* b = static_cast<char*>(inv);
        int nc = *reinterpret_cast<int*>(b + kInvContainers + 8);
        void** cs = *reinterpret_cast<void***>(b + kInvContainers);
        for (int c = 0; c < nc && c < 64 && cs; ++c) {
            auto* cont = static_cast<char*>(cs[c]);
            if (!cont) continue;
            int ni = *reinterpret_cast<int*>(cont + kContItems + 8);
            void** items = *reinterpret_cast<void***>(cont + kContItems);
            for (int i = 0; i < ni && i < 1024 && items && n < cap; ++i)
                if (items[i]) out[n++] = {cont, items[i]};
        }
        ReleaseHandle(inv);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
    return n;
}
}  // namespace

std::vector<Held> HeldItems() {
    std::vector<Held> v(1024);
    v.resize(static_cast<size_t>(CollectHeld(v.data(), static_cast<int>(v.size()))));
    return v;
}

bool ItemPlace(void* item, std::string& container, int& index) {
    if (!item) return false;
    char name[64] = {};
    int at = -1;
    WalkInventory([&](const char* c, int i, void* it) {
        if (it != item) return false;
        std::snprintf(name, sizeof name, "%s", c);
        at = i;
        return true;
    });
    if (at < 0) return false;
    container = name;
    index = at;
    return true;
}

std::string CustomName(void* item) {
    char buf[300];
    if (!g_ready || !Equippable(item)) return {};
    ReadCustom(item, buf, sizeof buf);
    return buf;
}

std::string DisplayName(void* item) {
    char buf[300];
    if (!g_ready || !Equippable(item)) return {};
    ReadDisplay(item, buf, sizeof buf);
    return buf;
}

bool SetName(void* item, const std::string& utf8) {
    int level = 0, cap = 0;
    std::u16string name = rl::FromUtf8(utf8);
    if (!g_ready || !PossessedWeapon(item, level, cap)) {
        logger::Write("Rename: NOT written (no possessed weapon)");
        return false;
    }
    if (utf8.size() > rl::kMaxBytes || !rl::Valid(name) || rl::ToUtf8(name) != utf8) {
        logger::Write("Rename: NOT written (the name breaks the rules)");
        return false;
    }
    if (!WriteRaw(item, utf8.c_str()) || CustomName(item) != utf8) {
        logger::Write("Rename: writing the name FAILED");
        return false;
    }
    return true;
}

namespace {
// The popup array's row ids (SEH; no C++ objects here). Returns the row count read, -1 unreadable.
int ReadRowIds(void* root, char (*ids)[32], int max) {
    int n = 0;
    Value arr;
    __try {
        if (gfx::GetValue(root, kProvider, arr) && IsArray(arr)) {
            unsigned size = ArraySize(arr);
            for (unsigned i = 0; i < size && n < max; ++i) {
                Value e;
                if (GetElement(arr, i, e) && IsEntry(e)) MemberText(e, "id", ids[n], sizeof ids[n]);
                Release(e);
                ++n;
            }
        } else {
            n = -1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        n = -1;
    }
    gfx::ReleaseValue(arr);
    return n;
}
}  // namespace

std::string PopupRowIds() {
    void* root = itemhelp::InventoryRoot();
    std::string out;
    if (!root) return out;
    char ids[16][32] = {};
    int n = ReadRowIds(root, ids, 16);
    for (int i = 0; i < n; ++i) out += (i ? "," : "") + std::string(ids[i]);
    return out;
}

std::string Translate(const std::string& text) {
    if (text.empty() || text[0] != '$') return text;
    char buf[300];
    LocalizeRaw(text.c_str(), buf, sizeof buf);
    return buf[0] ? std::string(buf) : text;
}

std::string GridEntryName(int index) {
    void* root = itemhelp::InventoryRoot();
    char buf[160];
    buf[0] = 0;
    if (root) EntryName(root, index, buf, sizeof buf);
    return buf;
}

bool ClickPopupRow(const char* id) {
    void* root = itemhelp::InventoryRoot();
    if (!root || !id) return false;
    int row = FindRow(root, id);
    if (row < 0) return false;
    Value e;
    bool ok = false;
    __try {
        if (CreateObject(root, e) && SetMember(e, "index", Value::Number(row)))
            ok = gfx::ForwardInvoke(root, kPopupClick, &e, 1);  // the movie's calls reach the filters (nameWeapon)
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    Release(e);
    return ok;
}

void Install() {
    auto call = [](uintptr_t insn) -> uintptr_t {
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    if (uintptr_t site = memory::Resolve(patches::kInventoryFind)) {
        g_getInventory = reinterpret_cast<HandleOut_t>(call(site + 7));
        g_ctor = reinterpret_cast<NameCtor_t>(call(site + 0x4A));
        g_dtor = reinterpret_cast<NameDtor_t>(call(site + 0xB9));
    }
    if (uintptr_t fn = memory::Resolve(patches::kItemGetName)) {
        const auto* lea = reinterpret_cast<const uint8_t*>(fn + patches::kItemGetNameField);
        if (lea[0] == 0x48 && lea[1] == 0x8D && lea[2] == 0x97) {
            int32_t off = 0;
            std::memcpy(&off, lea + 3, 4);
            if (off > 0x100 && off < 0x1000) {
                g_field = off;
                g_getName = reinterpret_cast<GetName_t>(fn);
            }
        }
    }
    g_assign = reinterpret_cast<NameAssign_t>(memory::Resolve(patches::kNameAssign));
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    g_localize = reinterpret_cast<Localize_t>(memory::Resolve(patches::kLocalize));
    if (!g_ctor || !g_dtor || !g_assign || !g_getName || !g_getPlayer || !g_getInventory || !sacrifice::Ready() ||
        !gfx::Install() || !gfx::InstallExternal()) {
        logger::Info("Rename: weapon renaming NOT installed (name {}/{}/{}, getName {}, player {}/{}, sacrifice {})",
                     g_ctor != nullptr, g_dtor != nullptr, g_assign != nullptr, g_getName != nullptr,
                     g_getPlayer != nullptr, g_getInventory != nullptr, sacrifice::Ready());
        buildcheck::MarkOff(buildcheck::Feature::Rename);
        return;
    }
    g_ready = true;
    if (HMODULE m = GetModuleHandleW(L"steam_api64.dll")) {
        g_steam.ok = Proc(m, "SteamUtils", g_steam.utils) &&
                     Proc(m, "SteamAPI_ISteamUtils_ShowGamepadTextInput", g_steam.show) &&
                     Proc(m, "SteamAPI_ISteamUtils_GetEnteredGamepadTextLength", g_steam.length) &&
                     Proc(m, "SteamAPI_ISteamUtils_GetEnteredGamepadTextInput", g_steam.text) &&
                     Proc(m, "SteamAPI_RegisterCallback", g_steam.reg) &&
                     Proc(m, "SteamAPI_UnregisterCallback", g_steam.unreg);
    }
    gfx::AddExternalFilter(OnExternal);
    hud::AddDrawListener(OnDraw);
    framelimiter::AddTickListener(OnTick);
    input::AddKeyFilter(KeyFilter);
    input::AddMouseFilter(MouseFilter);
    input::AddPadStateFilter(PadFilter);
    menu::SetTextListener(OnTextMessage);
    logger::Info("Rename: installed (Change Name on maxed possessed weapons; name field at item+{:#x}; Steam gamepad "
                 "keyboard {})",
                 g_field, g_steam.ok ? "available" : "not found");
}
}  // namespace fixes::rename
