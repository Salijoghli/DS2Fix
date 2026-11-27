// Key Bindings: choosing a key that another action already uses swaps the two actions' keys.
//
// The Key Bindings page (CharacterMenu_MoveList movie) calls CharacterMenu.requestKeyRemapping, and the game waits
// for the next key press (CharacterMenu input handler 0x1401A8488). It checks the key with FindConflict
// (0x1401A8C00): the list index of another action that has this key in the same input context, or -1. On a
// conflict it answers CallbackKeyRemapResponse({error:"AlreadyMapped"}) and the player has to pick another key.
// Otherwise it binds the key through the input map's SetBinding (0x14016E940) and answers without an error, which
// closes the prompt and reloads the list.
//
// DS2Fix hooks FindConflict. On a conflict it gives the other action the old key of the action being remapped,
// through the same SetBinding call, and then reports no conflict, so the game binds the new key and reloads the
// list as after any remap. Both changes go through the function a normal remap uses, so they're saved the same way.
// The game's own error stays when the swap can't be done cleanly: the other action isn't player-remappable, the
// action being remapped has no key to give, or a third action also has the key.
//
// Skill icons: the list rows for the skill, potion and gear hotkeys get the icon the game's radial menu uses for
// that item (the radial's option table at 0x14018ACxx names them). The rows are the menu's remappable command list
// in order, so the row index gives the command (GameplayCommandId values, table at 0x1402685F8). The game answers
// getMoveList (0x1401A7A90) with CallbackMoveList(rows); DS2Fix forwards that call itself, then decorates the rows
// and has the list redraw (invalidateData). Icons load through the img:// protocol from the ui_icons_small texture
// package, as the HUD's gear icon does.
//
// Icon clips. An inline <img> in the row's HTML can't be centred on the text: Scaleform stands it on the text
// baseline, and its HTML parser (0x140C17678) reads only SRC, WIDTH, HEIGHT, ALIGN (left / right / baseline),
// VSPACE, HSPACE and ID, none of which moves the image against the text (in game tests VSPACE only changed the
// room it takes in the line, ALIGN left/right floats it at the top of the paragraph). So each row clip (the list's
// renderers m_Item1..N) gets its own movie clip, ds2Icon, made with createEmptyMovieClip and filled with
// loadMovie("img://ui_icons_small/<icon>"), scaled to kIconSize and placed by code: left of the name, vertically
// centred on the name's text field (the field centres its text vertically, verticalAlign "center"). The name gets a
// block indent (<textformat blockindent>) to make room. The list recycles its renderers when it scrolls (wheel,
// keys, scroll bar: all inside ActionScript), so every frame, when the movie is drawn (hud::AddDrawListener, the
// SetViewport each control draw calls), each renderer's index (the row it shows) picks its icon, or hides it.
// Drawing proves the movie is alive, so the root is never used after the movie is gone. This needs the draw to
// happen on the game thread (where ActionScript runs); if the Key Bindings movie wasn't seen drawn there, the rows
// fall back to a 20 px inline <img>.
//
// The remap prompt (m_RemapWindow in the CharacterMenu_MoveList movie) is a full-screen dimmer with fixed-size text
// fields, none auto-sized. The "already mapped to" field m_ErrorReason2 is one line high (30.6 px); the added "press
// it again to swap" line makes it two, so only while that line is shown the field is made as tall as its text (the
// next field, the instructions, starts 61 px lower, room for two lines), and put back to its own height otherwise.
// The prompt shows a row's name (m_MoveName, and the other action in m_ErrorReason2): the name's block indent is
// taken out there, so the prompt looks as in the vanilla game.
//
// Reset Keys: the movie's onResetKeyBindingsClick calls ExternalInterface "A", "Gamepad", "resetKeyBindings" and
// then reloads the list. The first click's call is dropped and the page's title (m_CategoryText) asks to click
// again; a second click within kResetConfirmSeconds lets the call through. The title comes back after that time.
//
// Modifier combos (Shift+1, ...) live in keycombos.cpp; this file shows their names in the rows and the prompt.
//
// Input map layout (from FindConflict / SetBinding): +0x88 std::map<int command, Action*>. Action +0x10/+0x18:
// array of context entries; entry +0x10/+0x18 array of bindings, +0x20 byte context; binding +0x10 int key code,
// +0x14 byte device. An action with a single context entry of context 0 applies in every context.

#include "fixes/keybinds.h"

#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <atomic>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "fixes/keycombos.h"
#include "gfx.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::keybinds {
namespace {
// CharacterMenu fields: the remappable command list (0x38-byte entries) and the index being remapped.
constexpr int kEntries = 0x2F8, kEntryCount = 0x300, kRemapIndex = 0x330;
constexpr int kEntrySize = 0x38, kEntryCommand = 0x20, kEntryCanRemap = 0x34, kEntryLineBreak = 0x35;
constexpr int kOwnerInputMap = 0x58;  // input map pointer in the object FindConflict reads from its global

using FindConflict_t = int(__fastcall*)(void* menu, int device, int key, int context);
using SetBinding_t = void(__fastcall*)(void* map, int command, int context, int device, int key);

SafetyHookInline g_hook;
SafetyHookInline g_moveListHook;
FindConflict_t g_findConflict = nullptr;  // original
SetBinding_t g_setBinding = nullptr;
void** g_inputOwner = nullptr;

template <class T>
T At(const void* p, int off) {
    return *reinterpret_cast<const T*>(static_cast<const char*>(p) + off);
}

// The input map (nullptr if not readable).
const void* InputMap() {
    __try {
        void* owner = g_inputOwner ? *g_inputOwner : nullptr;
        return owner ? At<const void*>(owner, kOwnerInputMap) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// The game's device code for a key event's device (same mapping FindConflict and the remap use).
int DeviceCode(int device) { return device == 0 ? 2 : device == 1 ? 1 : 0; }

const void* FindAction(const void* map, int command) {
    const void* head = At<const void*>(map, 0x88);
    if (!head) return nullptr;
    const void* best = head;
    for (const void* n = At<const void*>(head, 8); n && !At<uint8_t>(n, 0x19);) {
        if (At<int>(n, 0x20) < command) {
            n = At<const void*>(n, 0x10);
        } else {
            best = n;
            n = At<const void*>(n, 0);
        }
    }
    if (best == head || command < At<int>(best, 0x20)) return nullptr;
    return At<const void*>(best, 0x28);
}

// The context entry FindConflict looks at for this context.
const void* FindContext(const void* action, int context) {
    if (!action) return nullptr;
    auto entries = At<const void* const*>(action, 0x10);
    int n = At<int>(action, 0x18);
    if (!entries || n <= 0) return nullptr;
    if (n == 1) {
        int c = At<uint8_t>(entries[0], 0x20);
        return c == 0 || c == context ? entries[0] : nullptr;
    }
    for (int i = 0; i < n; ++i)
        if (entries[i] && At<uint8_t>(entries[i], 0x20) == context) return entries[i];
    return nullptr;
}

struct Swap {
    int cmdA = 0, cmdB = 0, oldKey = 0, oldDevice = 0;
};
enum class Result { kNone, kSameAction, kSwapped, kRefused };

// Gives the conflicting action the remapped action's old key. Plain data only (runs under SEH).
Result TrySwap(void* menu, int conflict, int device, int key, int context, Swap& s) {
    int cur = At<int>(menu, kRemapIndex), count = At<int>(menu, kEntryCount);
    auto entries = At<const char*>(menu, kEntries);
    if (!entries || cur < 0 || cur >= count || conflict >= count) return Result::kNone;
    if (conflict == cur) return Result::kSameAction;  // its own key: nothing to swap
    const char* a = entries + cur * kEntrySize;
    const char* b = entries + conflict * kEntrySize;
    if (!At<uint8_t>(b, kEntryCanRemap) || At<uint8_t>(b, kEntryLineBreak)) return Result::kRefused;
    s.cmdA = At<int>(a, kEntryCommand);
    s.cmdB = At<int>(b, kEntryCommand);

    void* owner = *g_inputOwner;
    void* map = owner ? At<void*>(owner, kOwnerInputMap) : nullptr;
    if (!map) return Result::kNone;

    // The remapped action's current key in this context: the one on the same device if it has several.
    const void* ctxA = FindContext(FindAction(map, s.cmdA), context);
    if (!ctxA) return Result::kRefused;
    auto bindsA = At<const void* const*>(ctxA, 0x10);
    int nA = At<int>(ctxA, 0x18);
    const void* old = nullptr;
    int dev = DeviceCode(device);
    for (int i = 0; bindsA && i < nA; ++i) {
        if (!bindsA[i]) continue;
        if (At<uint8_t>(bindsA[i], 0x14) == dev) {
            old = bindsA[i];
            break;
        }
        if (!old) old = bindsA[i];
    }
    if (!old) return Result::kRefused;
    s.oldKey = At<int>(old, 0x10);
    s.oldDevice = At<uint8_t>(old, 0x14);
    if (s.oldKey == key && s.oldDevice == dev) return Result::kSameAction;  // both already had it; nothing to give

    // The conflicting action's entry that holds the new key; SetBinding replaces that entry's keys.
    const void* ctxB = FindContext(FindAction(map, s.cmdB), context);
    if (!ctxB) return Result::kNone;
    int ctxBValue = At<uint8_t>(ctxB, 0x20);
    g_setBinding(map, s.cmdB, ctxBValue, s.oldDevice, s.oldKey);

    int again = g_findConflict(menu, device, key, context);
    if (again >= 0 && again != cur) {  // a third action also has the key: undo, keep the game's error
        g_setBinding(map, s.cmdB, ctxBValue, dev, key);
        return Result::kRefused;
    }
    return Result::kSwapped;
}

Result TrySwapGuarded(void* menu, int conflict, int device, int key, int context, Swap& s) {
    __try {
        return TrySwap(menu, conflict, device, key, context, s);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return Result::kNone;
    }
}

// Two-step swap: the first press of a taken key gets the game's "already mapped to <action>" message, with a
// line added that pressing the same key again swaps them; the second press of that key (same row, same prompt)
// swaps. Game thread.
struct Pending {
    void* menu = nullptr;
    int row = -1, device = -1, key = -1;
};
Pending g_pending;
bool g_addHint = false;  // add the "press again" line to the next AlreadyMapped message

int RemapRow(void* menu) {
    __try {
        return At<int>(menu, kRemapIndex);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// The conflicting row is an action the player may remap (else the swap is refused and no "press again" is shown).
bool CanSwapWith(void* menu, int conflict) {
    __try {
        int count = At<int>(menu, kEntryCount);
        auto entries = At<const char*>(menu, kEntries);
        if (!entries || conflict < 0 || conflict >= count) return false;
        const char* b = entries + conflict * kEntrySize;
        return At<uint8_t>(b, kEntryCanRemap) && !At<uint8_t>(b, kEntryLineBreak);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int __fastcall FindConflictDetour(void* menu, int device, int key, int context) {
    int conflict = g_findConflict(menu, device, key, context);
    if (conflict < 0) {
        g_pending = {};
        return conflict;
    }
    int row = RemapRow(menu);
    if (conflict != row && !CanSwapWith(menu, conflict)) {  // the game's message, no swap offered
        g_pending = {};
        return conflict;
    }
    if (conflict != row) {
        bool confirmed = g_pending.menu == menu && g_pending.row == row && g_pending.device == device &&
                         g_pending.key == (key & 0xFFFF);
        if (!confirmed) {  // first press: let the game warn, and remember the key
            g_pending = {menu, row, device, key & 0xFFFF};
            g_addHint = true;
            return conflict;
        }
    }
    g_pending = {};
    Swap s;
    switch (TrySwapGuarded(menu, conflict, device, key & 0xFFFF, context, s)) {
        case Result::kSameAction:
            return -1;
        case Result::kSwapped:
            logger::Info("KeyBinds: swapped, command {} gets key {:#x}, command {} gets key {:#x}", s.cmdA, key & 0xFFFF,
                         s.cmdB, s.oldKey);
            return -1;
        case Result::kRefused:
            logger::Info("KeyBinds: key {:#x} kept on command {} (no clean swap), game shows its message", key & 0xFFFF,
                         s.cmdB);
            return conflict;
        default:
            return conflict;
    }
}

// ---- Skill icons ----

constexpr int kKeyBindingsCategory = 4;  // the movie's isRemapScreen(): category 4 is Key Bindings
constexpr double kIconSize = 20;          // px: the icon next to the rows' 20 px text
constexpr int kNameIndent = 26;           // px: the name's block indent, room for the icon and a gap
constexpr double kIconLeft = 2;           // px: icon's left edge inside the name's text field (its gutter)
constexpr int kMaxRenderers = 32;

// GameplayCommandId -> icon (ui_icons_small package). Same pictures as the radial menu: Reaper Storm is the
// radial's Bone Storm; Unstoppable, Teleport Slash and Aegis Guard use the passive-ability pictures the radial
// gives them. The wrath potion uses the blue potion (the radial's red chalice isn't known in ui_icons_small).
struct CommandIcon {
    int command;
    const char* icon;
};
constexpr CommandIcon kIcons[] = {
    {0x2A, "ui_hudicon_consumable_potion_green"},             // GAMEPLAY_HOTKEY_CONSUMABLE1: health potion
    {0x2B, "ui_hudicon_consumable_potion_blue"},              // CONSUMABLE2: wrath potion
    {0x2C, "ui_hudicon_skill_bone_storm"},                    // ABILITY1: Reaper Storm
    {0x2D, "ui_hudicon_passiveability_secrets_of_the_tomb"},  // ABILITY2: Unstoppable
    {0x2E, "ui_hudicon_skill_harvest"},                       // ABILITY3: Harvest
    {0x2F, "ui_hudicon_passiveability_improved_agility"},     // ABILITY4: Teleport Slash
    {0x30, "ui_hudicon_skill_exhume"},                        // ABILITY5: Exhume
    {0x31, "ui_hudicon_passiveability_improved_evasion"},     // ABILITY6: Aegis Guard
    {0x32, "ui_hudicon_skill_feast_of_crows"},                // ABILITY7: Murder
    {0x33, "ui_hudicon_skill_frenzy"},                        // ABILITY8: Frenzy
    {0x34, "ui_hudicon_item_strifes_gun"},                    // GEAR1: Redemption
    {0x35, "ui_hudicon_ghost_hook"},                          // GEAR2: Deathgrip
    {0x36, "ui_hudicon_splitter"},                            // GEAR3: Soul Splitter
    {0x37, "ui_hudicon_phasewalker"},                         // GEAR4: Voidwalker
};

const char* IconFor(int command) {
    for (auto& e : kIcons)
        if (e.command == command) return e.icon;
    return nullptr;
}

void* g_listMenu = nullptr;  // game thread: the menu while getMoveList runs on the Key Bindings category
bool g_iconsLogged = false;

// Icon clips (game thread). g_rowIcons: Key Bindings row -> icon (nullptr: none); empty while another category
// (or nothing) is listed, then every icon clip is hidden.
std::atomic<DWORD> g_gameThread{0};
void* g_iconRoot = nullptr;
std::vector<const char*> g_rowIcons;
struct RendererIcon {
    const char* icon = nullptr;  // icon loaded into its clip
    bool visible = false;
};
RendererIcon g_renderers[kMaxRenderers];
struct Seen {
    void* root = nullptr;
    double at = 0;
};
Seen g_drawn[8];  // movies drawn on the game thread lately

void __fastcall GetMoveListDetour(void* menu, void* movie, void* callback, int category) {
    if (category != kKeyBindingsCategory) g_rowIcons.clear();
    void* outer = g_listMenu;
    g_listMenu = category == kKeyBindingsCategory ? menu : nullptr;
    if (category == kKeyBindingsCategory) keycombos::OnKeyBindingsList();
    g_moveListHook.call<void>(menu, movie, callback, category);
    g_listMenu = outer;
}

// The spare keys (F13-F24, key combos) bound to a command, in any context; returns how many (up to max).
int SpareKeysOf(int command, int* out, int max) {
    int n = 0;
    __try {
        const void* map = InputMap();
        const void* action = map ? FindAction(map, command) : nullptr;
        if (!action) return 0;
        auto entries = At<const void* const*>(action, 0x10);
        int ne = At<int>(action, 0x18);
        for (int i = 0; entries && i < ne && i < 64; ++i) {
            const void* e = entries[i];
            if (!e) continue;
            auto binds = At<const void* const*>(e, 0x10);
            int nb = At<int>(e, 0x18);
            for (int j = 0; binds && j < nb && j < 64 && n < max; ++j) {
                if (!binds[j]) continue;
                int key = At<int>(binds[j], 0x10);
                if (key < VK_F13 || key > VK_F24) continue;
                bool dup = false;
                for (int k = 0; k < n; ++k) dup |= out[k] == key;
                if (!dup) out[n++] = key;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
    return n;
}

// Command of each list row (-1 for headers); false if the menu's list doesn't look valid. Plain data (runs under SEH).
bool ReadCommands(void* menu, int* commands, int max, int& count) {
    __try {
        count = At<int>(menu, kEntryCount);
        auto entries = At<const char*>(menu, kEntries);
        if (!entries || count <= 0 || count > max) return false;
        for (int i = 0; i < count; ++i) {
            const char* e = entries + i * kEntrySize;
            commands[i] = At<uint8_t>(e, kEntryLineBreak) ? -1 : At<int>(e, kEntryCommand);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Row names are localization keys ("$MoveList.FOOT.GAMEPLAY_EXHUME") that Scaleform translates only when the whole
// text is the key, so the key is translated first: written to a text field of the hidden remap prompt, then its
// plain text read back (the prompt's own code resets that field whenever it opens).
constexpr const char* kScratch = "_root.m_PageMC.m_RemapWindow.m_ErrorReason2";

bool Translate(void* root, const std::string& key, std::string& out) {
    if (!gfx::SetString(root, (std::string(kScratch) + ".htmlText").c_str(), key.c_str())) return false;
    std::string text;
    if (!gfx::GetString(root, (std::string(kScratch) + ".text").c_str(), text)) return false;
    out.clear();
    for (char c : text) {  // back to HTML: escape, drop line breaks
        if (c == '\r' || c == '\n') continue;
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else out += c;
    }
    return !out.empty();
}

bool DrawnLately(void* root) {
    double now = timing::Seconds();
    for (auto& d : g_drawn)
        if (d.root == root && now - d.at < 1.0) return true;
    return false;
}

// Returns the number of rows changed.
int AddIcons(void* root, void* menu) {
    constexpr int kMax = 512;
    int commands[kMax];
    int count = 0;
    g_rowIcons.clear();
    if (!ReadCommands(menu, commands, kMax, count)) return 0;
    double length = 0;
    if (!gfx::GetNumber(root, "_root.m_PageMC.m_List._dataProvider.length", length) || length != count) {
        if (!g_iconsLogged) logger::Info("KeyBinds: icons not added, list has {} rows, menu {}", length, count);
        g_iconsLogged = true;
        return 0;
    }
    bool clips = DrawnLately(root);
    if (clips && root != g_iconRoot) {  // another movie: its renderers have no icon clips yet
        g_iconRoot = root;
        for (auto& r : g_renderers) r = {};
    }
    std::string saved;
    bool restore = gfx::GetString(root, (std::string(kScratch) + ".htmlText").c_str(), saved);
    int added = 0, failed = 0;
    char path[96];
    std::vector<const char*> rows(count, nullptr);
    for (int i = 0; i < count; ++i) {
        const char* icon = IconFor(commands[i]);
        if (!icon) continue;
        std::snprintf(path, sizeof path, "_root.m_PageMC.m_List._dataProvider.%d.name", i);
        std::string key, name;
        if (!gfx::GetString(root, path, key) || key.compare(0, 1, "<") == 0) continue;
        if (!Translate(root, key, name)) {
            ++failed;
            continue;
        }
        std::string html =
            clips ? "<textformat blockindent='" + std::to_string(kNameIndent) + "'>" + name + "</textformat>"
                  : std::string("<img src='img://ui_icons_small/") + icon + "' width='20' height='20'> " + name;
        if (!gfx::SetString(root, path, html.c_str())) continue;
        rows[i] = icon;
        ++added;
    }
    if (clips) g_rowIcons = std::move(rows);
    if (restore) gfx::SetString(root, (std::string(kScratch) + ".htmlText").c_str(), saved.c_str());
    if (!g_iconsLogged)
        logger::Info("KeyBinds: added {} skill icons to the Key Bindings list as {} ({} names not read)", added,
                     clips ? "icon clips" : "inline images (the movie isn't drawn on the game thread)", failed);
    g_iconsLogged = true;
    return added;
}

// Every frame the Key Bindings movie is drawn: each renderer's icon clip shows the icon of the row it shows now.
void UpdateIconClips(void* root) {
    double count = 0;
    if (!gfx::GetNumber(root, "_root.m_PageMC.m_List.renderers.length", count)) return;
    int n = static_cast<int>(count);
    if (n > kMaxRenderers) n = kMaxRenderers;
    char base[64];
    for (int k = 0; k < n; ++k) {
        std::snprintf(base, sizeof base, "_root.m_PageMC.m_Item%d", k + 1);
        std::string b(base), clip = b + ".ds2Icon";
        RendererIcon& r = g_renderers[k];
        const char* icon = nullptr;
        double index = -1;
        if (!g_rowIcons.empty() && gfx::GetNumber(root, (b + ".index").c_str(), index) && index >= 0 &&
            index < static_cast<double>(g_rowIcons.size()))
            icon = g_rowIcons[static_cast<size_t>(index)];
        double x = 0;
        bool exists = gfx::GetNumber(root, (clip + "._x").c_str(), x);
        if (!icon) {
            if (exists && r.visible) gfx::SetValue(root, (clip + "._visible").c_str(), gfx::Value::Bool(false));
            r.visible = false;
            continue;
        }
        if (!exists) {
            gfx::Value a[2] = {gfx::Value::String("ds2Icon"), gfx::Value::Number(16000)};
            if (!gfx::Invoke(root, (b + ".createEmptyMovieClip").c_str(), a, 2)) continue;
            if (!gfx::GetNumber(root, (clip + "._x").c_str(), x)) continue;
            r = {};
        }
        if (r.icon != icon) {
            std::string url = std::string("img://ui_icons_small/") + icon;
            gfx::Value a = gfx::Value::String(url.c_str());
            gfx::Invoke(root, (clip + ".loadMovie").c_str(), &a, 1);
            r.icon = icon;
        }
        double w = 0, h = 0;  // 0 until the image has loaded; then scaled to kIconSize
        if (gfx::GetNumber(root, (clip + "._width").c_str(), w) && gfx::GetNumber(root, (clip + "._height").c_str(), h) &&
            w > 0 && h > 0 && (std::fabs(w - kIconSize) > 0.5 || std::fabs(h - kIconSize) > 0.5)) {
            gfx::SetNumber(root, (clip + "._width").c_str(), kIconSize);
            gfx::SetNumber(root, (clip + "._height").c_str(), kIconSize);
        }
        double tx = 0, ty = 0, th = 0;
        std::string field = b + ".m_MoveNameText";
        if (gfx::GetNumber(root, (field + "._x").c_str(), tx) && gfx::GetNumber(root, (field + "._y").c_str(), ty) &&
            gfx::GetNumber(root, (field + "._height").c_str(), th)) {
            gfx::SetNumber(root, (clip + "._x").c_str(), tx + kIconLeft);
            gfx::SetNumber(root, (clip + "._y").c_str(), ty + (th - kIconSize) / 2);
        }
        if (!r.visible) gfx::SetValue(root, (clip + "._visible").c_str(), gfx::Value::Bool(true));
        r.visible = true;
    }
}

// Key combos: the rows' key text shows the combo instead of its spare key. The game names every spare key
// "Unlocalizable_Key", so each row's own spare keys are looked up in the input map. Returns the number of rows changed.
int ShowCombos(void* root, void* menu) {
    constexpr int kMax = 512;
    int commands[kMax];
    int count = 0;
    if (!ReadCommands(menu, commands, kMax, count)) return 0;
    double length = 0;
    if (!gfx::GetNumber(root, "_root.m_PageMC.m_List._dataProvider.length", length) || length != count) return 0;
    static int lastShown = -1;
    int changed = 0;
    char path[96];
    for (int i = 0; i < count; ++i) {
        int spares[12];
        int n = commands[i] >= 0 ? SpareKeysOf(commands[i], spares, 12) : 0;
        if (n == 0) continue;
        std::snprintf(path, sizeof path, "_root.m_PageMC.m_List._dataProvider.%d.move", i);
        std::string move;
        if (!gfx::GetString(root, path, move)) continue;
        if (keycombos::RewriteKeyText(move, spares, n) && gfx::SetString(root, path, move.c_str())) ++changed;
    }
    if (changed != lastShown) logger::Info("KeyCombos: {} Key Bindings rows show a combo", changed);
    lastShown = changed;
    return changed;
}

// Takes the name's block indent (room for the row's icon clip) out of an HTML text: BLOCKINDENT="26" as Scaleform
// writes it back, or blockindent='26' as DS2Fix set it.
bool StripIndent(std::string& html) {
    bool changed = false;
    for (;;) {
        size_t at = std::string::npos;
        for (size_t i = 0; i + 11 < html.size(); ++i)
            if (_strnicmp(html.c_str() + i, "blockindent", 11) == 0) {
                at = i;
                break;
            }
        if (at == std::string::npos) return changed;
        size_t q = html.find_first_of("\"'", at);
        size_t end = q == std::string::npos ? std::string::npos : html.find(html[q], q + 1);
        if (end == std::string::npos) return changed;
        size_t from = at > 0 && html[at - 1] == ' ' ? at - 1 : at;
        html.erase(from, end + 1 - from);
        changed = true;
    }
}

void StripFieldIndent(void* root, const char* field) {
    std::string path = std::string(field) + ".htmlText", html;
    if (gfx::GetString(root, path.c_str(), html) && StripIndent(html)) gfx::SetString(root, path.c_str(), html.c_str());
}

// The prompt's "already mapped to" field: one line high in the movie; two lines while "press it again" is shown.
constexpr const char* kErrorField = "_root.m_PageMC.m_RemapWindow.m_ErrorReason2";
double g_errorHeight = 0;  // the field's own height (read while not enlarged)
bool g_errorTall = false;

void SetErrorFieldTall(void* root, bool tall) {
    std::string field(kErrorField);
    if (!g_errorTall) {
        double h = 0;
        if (gfx::GetNumber(root, (field + "._height").c_str(), h) && h > 0) g_errorHeight = h;
    }
    if (g_errorHeight <= 0) return;
    double want = g_errorHeight;
    if (tall) {
        double text = 0;  // textHeight leaves out the field's 2 px gutters
        if (gfx::GetNumber(root, (field + ".textHeight").c_str(), text) && text + 4 > want) want = text + 4;
    }
    if (want != g_errorHeight || g_errorTall) gfx::SetNumber(root, (field + "._height").c_str(), want);
    g_errorTall = want != g_errorHeight;
}

// The game answering getMoveList on the Key Bindings category: forward it, then decorate the rows. Also adds the
// "press again to swap" line under the game's AlreadyMapped message, and shows a combo's name as the prompt's key.
bool OnInvoke(void* root, const char* path, const gfx::Value* args, unsigned n) {
    if (std::strcmp(path, "CallbackKeyRemapResponse") == 0) {
        int spare = keycombos::PromptSpare();  // before the movie runs: it may open the next prompt right away
        keycombos::OnRemapResponse();
        bool hint = g_addHint;
        g_addHint = false;
        if (!hint) g_pending = {};  // a remap, Esc or another message: a later press of the same key warns again
        gfx::Invoke(root, path, args, n);  // the movie fills in "already mapped to: <action>"
        StripFieldIndent(root, kErrorField);
        if (hint) {
            std::string html;
            gfx::GetString(root, (std::string(kErrorField) + ".htmlText").c_str(), html);
            html += "<p align='center'><font color='#ffcc66'>Press it again to swap</font></p>";
            gfx::SetString(root, (std::string(kErrorField) + ".htmlText").c_str(), html.c_str());
        }
        SetErrorFieldTall(root, hint);
        // The key the prompt shows: a combo's spare key reads "Unlocalizable_Key" (or F13); show the combo.
        const char* field = "_root.m_PageMC.m_RemapWindow.m_MoveKey.htmlText";
        std::string key;
        if (gfx::GetString(root, field, key) &&
            (spare ? keycombos::RewriteKeyText(key, &spare, 1) : keycombos::RewriteKeyText(key)))
            gfx::SetString(root, field, key.c_str());
        return true;
    }
    if (std::strcmp(path, "CallbackMoveList") == 0) {
        g_pending = {};
        if (g_errorTall) SetErrorFieldTall(root, false);  // the prompt closed (the list reloads after every remap)
    }
    if (!g_listMenu || std::strcmp(path, "CallbackMoveList") != 0) return false;
    void* menu = g_listMenu;
    g_listMenu = nullptr;  // once per getMoveList
    gfx::Invoke(root, path, args, n);
    int changed = AddIcons(root, menu);
    changed += ShowCombos(root, menu);
    if (changed) gfx::Invoke(root, "_root.m_PageMC.m_List.invalidateData", nullptr, 0);
    return true;
}
// ---- Reset Keys confirmation, prompt name ----
constexpr double kResetConfirmSeconds = 5;
constexpr const char* kTitle = "_root.m_PageMC.m_CategoryText.htmlText";
void* g_resetRoot = nullptr;  // movie whose Reset Keys was clicked once (game thread)
double g_resetAt = 0;
std::string g_resetTitle;

void EndResetConfirm(void* root, bool restoreTitle) {
    if (restoreTitle && root == g_resetRoot && !g_resetTitle.empty()) gfx::SetString(root, kTitle, g_resetTitle.c_str());
    g_resetRoot = nullptr;
    g_resetTitle.clear();
}

bool OnExternal(void* root, const char* method, gfx::Value* a, unsigned n) {
    if (std::strcmp(method, "A") != 0 || n < 2) return false;
    const char* target = a[0].Str();
    const char* fn = a[1].Str();
    if (!target || !fn) return false;
    double now = timing::Seconds();
    if (std::strcmp(target, "Gamepad") == 0 && std::strcmp(fn, "resetKeyBindings") == 0) {
        if (root == g_resetRoot && now - g_resetAt <= kResetConfirmSeconds) {
            EndResetConfirm(root, true);
            logger::Info("KeyBinds: Reset Keys confirmed");
            return false;  // the game resets
        }
        EndResetConfirm(root, true);
        gfx::GetString(root, kTitle, g_resetTitle);
        gfx::SetString(root, kTitle, "<font color='#ffcc66'>Click Reset again to reset all keys</font>");
        g_resetRoot = root;
        g_resetAt = now;
        logger::Info("KeyBinds: Reset Keys clicked once, waiting {} s for a second click", kResetConfirmSeconds);
        return true;  // dropped: nothing reset yet
    }
    if (std::strcmp(target, "parent") != 0) return false;
    if (std::strcmp(fn, "requestKeyRemapping") == 0) {
        StripFieldIndent(root, "_root.m_PageMC.m_RemapWindow.m_MoveName");  // set by openRemapWindow just before
        if (root == g_resetRoot) EndResetConfirm(root, true);
    } else if (std::strcmp(fn, "getMoveList") == 0 && root == g_resetRoot) {
        double category = -1;  // another category: the movie has just written its title
        if (n >= 5 && a[4].Num(category) && category != kKeyBindingsCategory) EndResetConfirm(root, false);
    } else if (std::strcmp(fn, "onExit") == 0 && root == g_resetRoot) {
        EndResetConfirm(root, false);
    }
    return false;
}

void OnTick() { g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed); }

// A UI control draws its movie (every frame). ActionScript may only be touched on the game thread.
void OnDraw(void* root) {
    if (GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    double now = timing::Seconds();
    Seen* slot = &g_drawn[0];
    for (auto& d : g_drawn) {
        if (d.root == root) {
            slot = &d;
            break;
        }
        if (d.at < slot->at) slot = &d;
    }
    *slot = {root, now};
    if (root == g_iconRoot) UpdateIconClips(root);
    if (root == g_resetRoot && now - g_resetAt > kResetConfirmSeconds) EndResetConfirm(root, true);
}
}  // namespace

void Install() {
    uintptr_t at = memory::Resolve(patches::kKeyRemapFindConflict);
    uintptr_t set = memory::Resolve(patches::kKeyRemapSetBinding);
    if (!at || !set) {
        logger::Write("KeyBinds: NOT applied");
        return;
    }
    // FindConflict+0x32: mov rcx, [rip+X], X = the object holding the input map.
    g_inputOwner = reinterpret_cast<void**>(memory::RelTarget(at + 0x32, 3, 7));
    g_setBinding = reinterpret_cast<SetBinding_t>(set);
    g_hook = safetyhook::create_inline(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&FindConflictDetour));
    if (!g_hook) {
        logger::Info("KeyBinds: failed to hook {:#x}", at);
        return;
    }
    g_findConflict = g_hook.original<FindConflict_t>();

    uintptr_t list = memory::Resolve(patches::kKeyRemapGetMoveList);
    if (list && gfx::Install())
        g_moveListHook =
            safetyhook::create_inline(reinterpret_cast<void*>(list), reinterpret_cast<void*>(&GetMoveListDetour));
    if (gfx::Install()) gfx::AddInvokeFilter(OnInvoke);
    if (gfx::InstallExternal()) gfx::AddExternalFilter(OnExternal);
    framelimiter::AddTickListener(OnTick);
    hud::AddDrawListener(OnDraw);
    logger::Info("KeyBinds: hooked at {:#x}, pressing a taken key twice swaps the two actions' keys; skill icons {}", at,
                 std::string(g_moveListHook ? "on" : "NOT applied"));
    keycombos::Install(&InputMap);
}
}  // namespace fixes::keybinds
