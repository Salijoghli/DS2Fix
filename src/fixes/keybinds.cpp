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
// that item (the radial's option table at 0x14018ACxx names them), as an <img> in the row's HTML name. The rows
// are the menu's remappable command list in order, so the row index gives the command (GameplayCommandId values,
// table at 0x1402685F8). The game answers getMoveList (0x1401A7A90) with CallbackMoveList(rows); DS2Fix forwards
// that call itself, then prefixes the icon to each hotkey row's name and has the list redraw (invalidateData).
// Icons load through the img:// protocol from the ui_icons_small texture package, as the HUD's gear icon does.
//
// Icon size. Scaleform puts an inline <img> with its bottom on the text baseline, and nothing in the <img> tag
// moves it relative to the text: the HTML parser (0x140C17678) reads only SRC, WIDTH, HEIGHT, ALIGN (left / right /
// baseline), VSPACE, HSPACE and ID. In game tests VSPACE only changed the room the image takes in the line (positive
// made the line taller and pushed the text down, negative changed nothing visible), and ALIGN left/right floats the
// image at the top of the paragraph. So the icon is centred on the text by its size: an image standing on the
// baseline is centred on the text when it's about twice as tall as the middle of the capitals (~0.35 em). The rows
// use a 20 px font, so 16 px. Smaller than the line's ascent, it also leaves the row's line height (and the text's
// position) exactly as in an icon-less row, and doesn't make the remap prompt's lines taller when the prompt shows
// the row's name.
//
// The remap prompt (m_RemapWindow in the CharacterMenu_MoveList movie) is a full-screen dimmer with fixed-size text
// fields, none auto-sized. The "already mapped to" field m_ErrorReason2 is one line high (30.6 px); the added "press
// it again to swap" line makes it two, so only while that line is shown the field is made as tall as its text (the
// next field, the instructions, starts 61 px lower, room for two lines), and put back to its own height otherwise.
//
// Reset Keys (not changed here): the movie's onResetKeyBindingsClick calls ExternalInterface "A", "Gamepad",
// "resetKeyBindings" and then reloads the list (getMoveList). A confirmation would hook that ExternalInterface call
// (gfx::AddExternalFilter): drop it on the first click and show a message, let it through on the second.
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
#include <cstring>
#include <string>

#include <safetyhook.hpp>

#include "fixes/keycombos.h"
#include "gfx.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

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
constexpr const char* kIconPx = "16";     // icon size in the rows' 20 px font (see the top of the file)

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

void __fastcall GetMoveListDetour(void* menu, void* movie, void* callback, int category) {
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

// Returns the number of rows changed.
int AddIcons(void* root, void* menu) {
    constexpr int kMax = 512;
    int commands[kMax];
    int count = 0;
    if (!ReadCommands(menu, commands, kMax, count)) return 0;
    double length = 0;
    if (!gfx::GetNumber(root, "_root.m_PageMC.m_List._dataProvider.length", length) || length != count) {
        if (!g_iconsLogged) logger::Info("KeyBinds: icons not added, list has {} rows, menu {}", length, count);
        g_iconsLogged = true;
        return 0;
    }
    std::string saved;
    bool restore = gfx::GetString(root, (std::string(kScratch) + ".htmlText").c_str(), saved);
    int added = 0, failed = 0;
    char path[96];
    for (int i = 0; i < count; ++i) {
        const char* icon = IconFor(commands[i]);
        if (!icon) continue;
        std::snprintf(path, sizeof path, "_root.m_PageMC.m_List._dataProvider.%d.name", i);
        std::string key, name;
        if (!gfx::GetString(root, path, key) || key.compare(0, 4, "<img") == 0) continue;
        if (!Translate(root, key, name)) {
            ++failed;
            continue;
        }
        std::string html = std::string("<img src='img://ui_icons_small/") + icon + "' width='" + kIconPx + "' height='" +
                           kIconPx + "'> " + name;
        if (gfx::SetString(root, path, html.c_str())) ++added;
    }
    if (restore) gfx::SetString(root, (std::string(kScratch) + ".htmlText").c_str(), saved.c_str());
    if (!g_iconsLogged) logger::Info("KeyBinds: added {} skill icons to the Key Bindings list ({} names not read)", added, failed);
    g_iconsLogged = true;
    return added;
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
    logger::Info("KeyBinds: hooked at {:#x}, pressing a taken key twice swaps the two actions' keys; skill icons {}", at,
                 std::string(g_moveListHook ? "on" : "NOT applied"));
    keycombos::Install(&InputMap);
}
}  // namespace fixes::keybinds
