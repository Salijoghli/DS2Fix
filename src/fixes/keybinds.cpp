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
// loadMovie("img://ui_icons_small/<icon>"), scaled to kIconSize and placed by code: at the left of the name's text
// field, vertically centred on it (the field centres its text vertically, verticalAlign "center"). The name's text
// field itself is moved right by kNameIndent (and narrowed by as much) on rows with an icon, and put back on the
// others. The list recycles its renderers when it scrolls (wheel, keys, scroll bar: all inside ActionScript) and
// the movie rewrites their text whenever it likes, so every frame, when the movie is drawn (hud::AddDrawListener,
// the SetViewport each control draw calls), each renderer's index (the row it shows) picks its icon or hides it,
// and its text field's position is checked. Drawing proves the movie is alive, so the root is never used after the
// movie is gone. This needs the draw to happen on the game thread (where ActionScript runs); if the Key Bindings
// movie wasn't seen drawn there, the rows fall back to a 20 px inline <img> in the name. With clips the row names
// stay as the game sent them, so the remap prompt shows them as in the vanilla game.
//
// The remap prompt (m_RemapWindow in the CharacterMenu_MoveList movie) is a full-screen dimmer with fixed-size text
// fields, none auto-sized: header, action name, key, "already mapped to" (m_ErrorReason1), the other action
// (m_ErrorReason2, one line, 30.6 px) and the instructions. The added "press it again to swap" line makes
// m_ErrorReason2 two lines, so only while it is shown that field is made as tall as its text, and the two warning
// fields are moved so the gaps above and below them (key line .. warning .. instructions) are equal; the
// instructions stay where they are. Otherwise the fields are put back.
//
// The game's answer to a remap closes the prompt and reloads the list; the movie's closeRemapWindow sets the list's
// selectedIndex to -1, which scrolls it to the top. The scroll position is saved before the answer and set back.
// The answer is forwarded with gfx::ForwardInvoke, so the reloaded list (CallbackMoveList, called by the game while
// the answer runs) is decorated too (icons, combo names) without waiting for the next category change.
//
// Reset Keys: the movie's onResetKeyBindingsClick calls ExternalInterface "A", "Gamepad", "resetKeyBindings" (then
// reloads the list). DS2Fix drops that call and asks first, in the movie's own remap prompt window: header "Reset
// Key Bindings", the question, and "Press Space to confirm, or Esc to cancel" in a compact popup in the game's look
// (review in game: the full-size prompt had far too much empty space around three short lines; a plain black box didn't match
// the game's theme). The prompt window stays hidden. Its art is shape 51 of sprite 58: a black dimmer (alpha 91)
// over the whole stage plus the ink-brush frame band (bitmap "ui_Master_ink_frame_texturesheet", two mirrored
// halves, x -390..397, y -166..194). DS2Fix draws that band itself from the movie's exported bitmap (BitmapData.loadBitmap
// "ui_Master_ink_frame_texturesheet", the shape's own fill matrices), scaled so it fits the three lines with some
// padding (about 0.6-0.7, so the brush edges keep their look), over ONE dimmer of its own that covers the stage
// (BuildResetBand). Before (until 2026-12-10) it duplicated the window and scaled the copy: the copy's dimmer shrank
// with it and a second dimmer drawn around it met it edge to edge, and the two anti-aliased edges let a 1 px lighter
// line through round a large rectangle. That copy (BuildResetFrame) is now only the fallback if the bitmap can't load.
// A clip on m_PageMC above it, placed where the window is, holds three text fields copying the text formats of the
// prompt's header, action name and instructions fields (the header and the instructions are unnamed text fields,
// reached with getInstanceAtDepth at their timeline depths). If the copy can't be made, that clip draws a dimmer
// and a plain black box instead.
// While it is open the movie's g_IsRemapping is set, so the page ignores input as it does for the remap prompt.
// Space (the game's Accept key; Enter works too) / pad A / clicking Reset Keys again confirm: DS2Fix calls
// onResetKeyBindingsClick again and lets the resetKeyBindings call it makes through. That call arrives a few frames
// later (not inside onResetKeyBindingsClick), so it is let through for a short while after confirming; letting it
// through only while the question was still open made it open the question again instead. Esc / pad B cancel. Keys
// act on release, after the page has swallowed their press.
//
// Saving: the game writes controls.dcon only in its input owner's shutdown (0x140268554 calls the map's save,
// vtable +0x150, 0x14016C99C), which runs only when the game is left through its menu, so changes were lost on
// Alt+F4, a crash or closing the window. DS2Fix calls the same save on the game tick after each remap and reset.
//
// Modifier combos (Shift+1, ...) live in keycombos.cpp; this file shows their names in the rows and the prompt.
//
// Input map layout (from FindConflict / SetBinding): +0x88 std::map<int command, Action*>. Action +0x10/+0x18:
// array of context entries; entry +0x10/+0x18 array of bindings, +0x20 byte context; binding +0x10 int key code,
// +0x14 byte device. An action with a single context entry of context 0 applies in every context.
// Devices (as saved in %LOCALAPPDATA%\Darksiders2\controls.dcon): 1 keyboard (key = VK code), 2 mouse (key 0x00 / 0x01
// the axes, 0x14 left, 0x15 right, 0x16 middle button, 0x19 / 0x1A the wheel). Contexts: 0 gameplay, 1 menus (arrow
// keys, Enter, Esc), 2 riding Despair (the actions of the game's MOUNT move list but Block), 3 constructs, 4 swimming,
// 6 aiming / firing. Key 0xFB on the keyboard means "not bound" (the menus' entry of a gameplay-only action).

#include "fixes/keybinds.h"

#include <windows.h>
#include <algorithm>
#include <initializer_list>
#include <xinput.h>
#include <cstdint>
#include <cstdio>
#include <atomic>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "fixes/keycombos.h"
#include "fixes/padbinds.h"
#include "padbindslogic.h"
#include "gfx.h"
#include "input.h"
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
uintptr_t g_saveFn = 0;              // the input map's save (writes controls.dcon), 0 if not found
std::atomic<bool> g_saveDue{false};  // a remap or a reset happened: save on the next game tick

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

// Writes controls.dcon now, as the game's shutdown does (only when the map's +0x2D, set by its load, is set).
// The game saves the bindings only when it is left through its menu; quitting any other way lost every change.
bool SaveBindings() {
    __try {
        void* map = const_cast<void*>(InputMap());
        if (!map || !g_saveFn || !At<uint8_t>(map, 0x2D)) return false;
        auto vt = At<uintptr_t*>(map, 0);
        if (!vt || vt[0x150 / 8] != g_saveFn) return false;
        reinterpret_cast<void(__fastcall*)(void*)>(g_saveFn)(map);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game's device code for a key event's device (same mapping FindConflict and the remap use).
constexpr int kNoKey = 0xFB;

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
constexpr double kIconSize = 26;          // px: the icon next to the rows' 20 px text
constexpr double kNameIndent = 32;        // px: the name's text field moves right this much on rows with an icon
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
    bool base = false;           // fieldX / fieldW read
    double fieldX = 0, fieldW = 0;  // the name's text field as the movie placed it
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

void UpdateIconClips(void* root);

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
    bool restore = !clips && gfx::GetString(root, (std::string(kScratch) + ".htmlText").c_str(), saved);
    int added = 0, failed = 0;
    char path[96];
    std::vector<const char*> rows(count, nullptr);
    for (int i = 0; i < count; ++i) {
        const char* icon = IconFor(commands[i]);
        if (!icon) continue;
        if (clips) {  // the icon clip and a moved text field: the name stays as it is
            rows[i] = icon;
            ++added;
            continue;
        }
        std::snprintf(path, sizeof path, "_root.m_PageMC.m_List._dataProvider.%d.name", i);
        std::string key, name;
        if (!gfx::GetString(root, path, key) || key.compare(0, 1, "<") == 0) continue;
        if (!Translate(root, key, name)) {
            ++failed;
            continue;
        }
        std::string html = std::string("<img src='img://ui_icons_small/") + icon + "' width='20' height='20'> " + name;
        if (!gfx::SetString(root, path, html.c_str())) continue;
        rows[i] = icon;
        ++added;
    }
    if (clips) {
        g_rowIcons = std::move(rows);
        UpdateIconClips(root);  // now, not a frame later
    }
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
        // The name's text field: moved right on rows with an icon, back on the others (checked every frame).
        std::string field = b + ".m_MoveNameText";
        double fx = 0, fw = 0;
        if (gfx::GetNumber(root, (field + "._x").c_str(), fx) && gfx::GetNumber(root, (field + "._width").c_str(), fw)) {
            if (!r.base) {
                r.base = true;
                r.fieldX = fx;
                r.fieldW = fw;
            }
            double wantX = r.fieldX + (icon ? kNameIndent : 0), wantW = r.fieldW - (icon ? kNameIndent : 0);
            if (std::fabs(fx - wantX) > 0.25) gfx::SetNumber(root, (field + "._x").c_str(), wantX);
            if (std::fabs(fw - wantW) > 0.25) gfx::SetNumber(root, (field + "._width").c_str(), wantW);
        }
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
            r.icon = nullptr;
            r.visible = false;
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
        double ty = 0, th = 0;
        if (r.base && gfx::GetNumber(root, (field + "._y").c_str(), ty) &&
            gfx::GetNumber(root, (field + "._height").c_str(), th)) {
            gfx::SetNumber(root, (clip + "._x").c_str(), r.fieldX + kIconLeft);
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

// The prompt's warning fields. Their places in the movie are read once per movie, while not moved.
constexpr const char* kWindow = "_root.m_PageMC.m_RemapWindow";
constexpr const char* kErrorField = "_root.m_PageMC.m_RemapWindow.m_ErrorReason2";
constexpr double kInstructionsBelowError2 = 61.6;  // the instructions field's y - m_ErrorReason2's y (138.6 - 77)
struct WarningLayout {
    void* root = nullptr;
    double keyY = 0, keyH = 0, e1Y = 0, e1H = 0, e2Y = 0, e2H = 0;
};
WarningLayout g_layout;
bool g_errorTall = false;

double Num(void* root, const std::string& path) {
    double v = 0;
    gfx::GetNumber(root, path.c_str(), v);
    return v;
}

// tall: m_ErrorReason2 holds two lines (the other action and "press it again"); else the movie's own layout.
void LayoutWarning(void* root, bool tall) {
    std::string w(kWindow);
    if (g_layout.root != root || !g_errorTall) {
        WarningLayout l;
        l.root = root;
        l.keyY = Num(root, w + ".m_MoveKey._y");
        l.keyH = Num(root, w + ".m_MoveKey._height");
        l.e1Y = Num(root, w + ".m_ErrorReason1._y");
        l.e1H = Num(root, w + ".m_ErrorReason1._height");
        l.e2Y = Num(root, w + ".m_ErrorReason2._y");
        l.e2H = Num(root, w + ".m_ErrorReason2._height");
        if (l.keyH <= 0 || l.e1H <= 0 || l.e2H <= 0) return;
        g_layout = l;
    }
    const WarningLayout& l = g_layout;
    if (!tall) {
        if (g_errorTall) {
            gfx::SetNumber(root, (w + ".m_ErrorReason2._height").c_str(), l.e2H);
            gfx::SetNumber(root, (w + ".m_ErrorReason1._y").c_str(), l.e1Y);
            gfx::SetNumber(root, (w + ".m_ErrorReason2._y").c_str(), l.e2Y);
        }
        g_errorTall = false;
        return;
    }
    double text = Num(root, w + ".m_ErrorReason2.textHeight");  // without the field's 2 px gutters
    double e2H = text + 4 > l.e2H ? text + 4 : l.e2H;
    double keyBottom = l.keyY + l.keyH, instructions = l.e2Y + kInstructionsBelowError2;
    double gap = (instructions - keyBottom - l.e1H - e2H) / 2;
    if (gap < 0) gap = 0;
    gfx::SetNumber(root, (w + ".m_ErrorReason2._height").c_str(), e2H);
    gfx::SetNumber(root, (w + ".m_ErrorReason1._y").c_str(), keyBottom + gap);
    gfx::SetNumber(root, (w + ".m_ErrorReason2._y").c_str(), keyBottom + gap + l.e1H);
    g_errorTall = true;
}

// Combo hint: while the prompt waits for a key, its empty second warning line (m_ErrorReason2) says how to bind a combo,
// in the instructions' grey and a little smaller; it may wrap to two lines, so the warning layout makes room as for the
// swap line. Written when the movie asks for a key (requestKeyRemapping) with that line empty: the prompt has just
// opened, or a forbidden key cleared it. An "already mapped" message fills the line first and keeps it.
constexpr const char* kComboHint =
    "<p align='center'><font size='20' color='#999999'>For a combo, hold Shift / Ctrl / Alt and press a key, middle "
    "mouse or Mouse 4 / 5</font></p>";
bool g_comboHint = false;  // the hint was written during the current CallbackKeyRemapResponse (or since the prompt opened)

void ShowComboHint(void* root) {
    if (!keycombos::Enabled()) return;
    std::string text;
    if (!gfx::GetString(root, (std::string(kErrorField) + ".text").c_str(), text) || !text.empty()) return;
    if (!gfx::SetString(root, (std::string(kErrorField) + ".htmlText").c_str(), kComboHint)) return;
    g_comboHint = true;
    LayoutWarning(root, true);
    logger::Info("KeyBinds: key prompt shows the combo hint ({:.0f} px of text)", Num(root, std::string(kErrorField) + ".textHeight"));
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
        double scroll = -1;  // a remap closes the prompt, which scrolls the list to the top: keep its place
        gfx::GetNumber(root, "_root.m_PageMC.m_List.scrollPosition", scroll);
        g_comboHint = false;
        // The movie fills in "already mapped to: <action>", or closes the prompt and reloads the list.
        gfx::ForwardInvoke(root, path, args, n);
        if (!hint) g_saveDue = true;  // the game has bound the key (or the prompt was cancelled)
        if (hint) {
            std::string html;
            gfx::GetString(root, (std::string(kErrorField) + ".htmlText").c_str(), html);
            html += "<p align='center'><font color='#ffcc66'>Press it again to swap</font></p>";
            gfx::SetString(root, (std::string(kErrorField) + ".htmlText").c_str(), html.c_str());
        }
        LayoutWarning(root, hint || g_comboHint);  // a forbidden key asks again: the combo hint is back
        // The key the prompt shows: a combo's spare key reads "Unlocalizable_Key" (or F13); show the combo.
        const char* field = "_root.m_PageMC.m_RemapWindow.m_MoveKey.htmlText";
        std::string key;
        if (gfx::GetString(root, field, key) &&
            (spare ? keycombos::RewriteKeyText(key, &spare, 1) : keycombos::RewriteKeyText(key)))
            gfx::SetString(root, field, key.c_str());
        double now = -1;
        if (scroll > 0 && gfx::GetNumber(root, "_root.m_PageMC.m_List.scrollPosition", now) && now != scroll)
            gfx::SetNumber(root, "_root.m_PageMC.m_List.scrollPosition", scroll);
        if (root == g_iconRoot) UpdateIconClips(root);
        return true;
    }
    if (std::strcmp(path, "CallbackMoveList") == 0) {
        g_pending = {};
        if (g_errorTall) LayoutWarning(root, false);  // the prompt closed (the list reloads after every remap)
    }
    if (!g_listMenu || std::strcmp(path, "CallbackMoveList") != 0) return false;
    void* menu = g_listMenu;
    g_listMenu = nullptr;  // once per getMoveList
    gfx::ForwardInvoke(root, path, args, n);
    int changed = AddIcons(root, menu);
    changed += ShowCombos(root, menu);
    if (changed) gfx::Invoke(root, "_root.m_PageMC.m_List.invalidateData", nullptr, 0);
    return true;
}

// ---- Reset Keys confirmation (in the remap prompt window) ----
// Release-edge detector: fires on a release that follows a press seen while the question is open (a key already
// down when it opened, e.g. the Enter that pressed Reset Keys, doesn't count).
struct Edge {
    int phase = 0;  // 0: wait until up, 1: up, 2: down
    bool Update(bool down) {
        if (phase == 0) {
            if (!down) phase = 1;
        } else if (phase == 1) {
            if (down) phase = 2;
        } else if (!down) {
            phase = 1;
            return true;
        }
        return false;
    }
};

struct ResetQuestion {
    void* root = nullptr;     // movie showing it (game thread)
    bool header = false, help = false;  // the unnamed header / instructions fields were found
    bool popup = false;                 // DS2Fix's own popup was built (else the prompt's fields show the text)
    Edge space, enter, esc, padA, padB;
};
ResetQuestion g_reset;
double g_resetPassUntil = 0;  // confirmed: the movie's resetKeyBindings call is let through until then (game thread)

// Timeline depths (SWF depth - 16384) of the remap window's unnamed header and instructions text fields.
constexpr int kHeaderDepth = 7 - 16384, kHelpDepth = 3 - 16384;

// Stores clip w's child at a timeline depth in a variable of w, so paths reach it. True if it's a text field.
bool RefChild(void* root, const std::string& w, int depth, const char* var) {
    gfx::Value d = gfx::Value::Number(depth), child;
    if (!gfx::InvokeResult(root, (w + ".getInstanceAtDepth").c_str(), &d, 1, child)) return false;
    int type = child.type & 0x8F;
    bool ok = (type == 8 || type == 10) && gfx::SetValue(root, (w + "." + var).c_str(), child);
    gfx::ReleaseValue(child);
    std::string html;
    return ok && gfx::GetString(root, (w + "." + var + ".htmlText").c_str(), html);
}

void SetText(void* root, const char* field, const char* html) {
    gfx::SetString(root, (std::string(kWindow) + "." + field + ".htmlText").c_str(), html);
}

// Text fields of DS2Fix's popup: name, the prompt field whose text format it copies, its text.
struct PopupLine {
    const char* name;
    const char* from;
    const char* text;
};
constexpr PopupLine kPopupLines[3] = {{"ds2RkHead", "ds2Header", "Reset Key Bindings"},
                                      {"ds2RkQuestion", "m_MoveName", "Reset all key bindings to their defaults?"},
                                      {"ds2RkHelp", "ds2Help", "Press Space to confirm, or Esc to cancel"}};
constexpr double kPopupPadX = 56, kPopupPadY = 34, kPopupGap = 18;
constexpr double kStageW = 1280, kStageH = 720;  // CharacterMenu_MoveList stage
// Shape 51 of the window (sprite 58): its dimmer rect and the ink frame band within it (window coordinates).
constexpr double kDimX = 652, kDimY = 373;
constexpr double kBandL = -389.95, kBandR = 396.95, kBandT = -166, kBandB = 193.95;
constexpr double kDimAlpha = 91 * 100.0 / 255;  // the shape's dimmer alpha (91 of 255) as a drawing API alpha
constexpr double kFrameScaleMin = 0.45, kFrameScaleMax = 1.2;

void Draw(void* root, const std::string& clip, const char* fn, std::initializer_list<double> args) {
    gfx::Value v[4];
    unsigned n = 0;
    for (double d : args) v[n++] = gfx::Value::Number(d);
    gfx::Invoke(root, (clip + "." + fn).c_str(), v, n);
}

double NextDepth(void* root) {
    double depth = 0;
    gfx::Value d;
    if (gfx::InvokeResult(root, "_root.m_PageMC.getNextHighestDepth", nullptr, 0, d)) d.Num(depth);
    gfx::ReleaseValue(d);
    return depth > 0 ? depth : 1000;
}

// A closed path through four corners, in order (inside a beginFill / endFill).
void Path(void* root, const std::string& clip, std::initializer_list<std::pair<double, double>> pts) {
    const auto* first = pts.begin();
    Draw(root, clip, "moveTo", {first->first, first->second});
    for (const auto* p = first + 1; p != pts.end(); ++p) Draw(root, clip, "lineTo", {p->first, p->second});
    Draw(root, clip, "lineTo", {first->first, first->second});
}

// The game's prompt art for the popup: a copy of the window (_root.m_PageMC.ds2RkFrame, just below the popup clip)
// with its text fields hidden, scaled so the frame band spans window coordinates l..r, t..btm. False if a step fails.
constexpr const char* kFrame = "_root.m_PageMC.ds2RkFrame";
bool BuildResetFrame(void* root, double depth, double l, double t, double r, double btm) {
    std::string w(kWindow), fr(kFrame);
    gfx::Value dup[2] = {gfx::Value::String("ds2RkFrame"), gfx::Value::Number(depth)};
    if (!gfx::Invoke(root, (w + ".duplicateMovieClip").c_str(), dup, 2)) return false;
    double ws = 0;
    if (!gfx::GetNumber(root, (fr + "._xscale").c_str(), ws) || ws <= 0) return false;  // no copy
    // Its text fields (timeline depths 3-8) show the movie's placeholder texts: hidden.
    for (int at = 3; at <= 8; ++at) {
        if (!RefChild(root, fr, at - 16384, "ds2Field")) return false;
        gfx::SetValue(root, (fr + ".ds2Field._visible").c_str(), gfx::Value::Bool(false));
    }
    double sx = (r - l) / (kBandR - kBandL), sy = (btm - t) / (kBandB - kBandT);
    double x0 = Num(root, w + "._x"), y0 = Num(root, w + "._y");
    gfx::SetNumber(root, (fr + "._xscale").c_str(), sx * 100);
    gfx::SetNumber(root, (fr + "._yscale").c_str(), sy * 100);
    gfx::SetNumber(root, (fr + "._x").c_str(), x0 + l - kBandL * sx);
    gfx::SetNumber(root, (fr + "._y").c_str(), y0 + t - kBandT * sy);
    gfx::SetNumber(root, (fr + "._alpha").c_str(), 100);
    gfx::SetValue(root, (fr + "._visible").c_str(), gfx::Value::Bool(true));
    // The shape's dimmer shrank with the copy: the same dimmer around it, drawn in the copy's coordinates so its
    // inner edges lie exactly on the shape's. The inner rect runs the other way: a hole under either fill rule.
    gfx::Value dim[2] = {gfx::Value::String("ds2Dim"), gfx::Value::Number(1)};
    if (!gfx::Invoke(root, (fr + ".createEmptyMovieClip").c_str(), dim, 2)) return false;
    std::string dm = fr + ".ds2Dim";
    double ox = 8000 / sx, oy = 8000 / sy;
    Draw(root, dm, "beginFill", {0x000000, kDimAlpha});
    Path(root, dm, {{-ox, -oy}, {ox, -oy}, {ox, oy}, {-ox, oy}});
    Path(root, dm, {{-kDimX, -kDimY}, {-kDimX, kDimY}, {kDimX, kDimY}, {kDimX, -kDimY}});
    gfx::Invoke(root, (dm + ".endFill").c_str(), nullptr, 0);
    logger::Info("KeyBinds: Reset Keys popup in the game's ink frame: band scaled {:.3f} x {:.3f} to {:.0f} x {:.0f} "
                 "at ({:.0f}, {:.0f}) (window coordinates), copy at ({:.1f}, {:.1f}), {:.0f} px wide",
                 sx, sy, r - l, btm - t, l, t, Num(root, fr + "._x"), Num(root, fr + "._y"),
                 Num(root, fr + "._width"));
    return true;
}

constexpr const char* kPopup = "_root.m_PageMC.ds2RkPopup";

// The popup's frame drawn by DS2Fix from the band's own bitmap (no copy of the window): ONE dimmer over the stage
// (pp.bg's own fill) and the two band halves as bitmap fills on top (children of pp.bg). The copy of the window
// (BuildResetFrame) brought its own dimmer, shrunk with it, so two anti-aliased dimmer edges met on screen and let a
// 1 px lighter line through round a large rectangle (2026-12-09, user screenshot at 2560x1440). Each half is a clip
// whose local coordinates are the bitmap's pixels (the shape's bitmap fill matrix, ffdec: a = +-1.6996, d = 1), placed
// and scaled so the band spans l..r, t..btm of the popup's (= the window's) coordinates. False if the bitmap can't be
// loaded (exported by the movie as "ui_Master_ink_frame_texturesheet") or a step fails.
struct BandHalf {
    double a, tx, ty;   // bitmap fill matrix (x = a * u + tx, y = v + ty), shape coordinates
    int n;              // corners
    double pts[6][2];   // the half's outline in shape coordinates
};
constexpr const char* kBandBitmap = "ui_Master_ink_frame_texturesheet";
// MovieRoot::CreateObject (vtable 0x108): (root, out, class name, args, n), as appearancemenu uses it. SEH.
bool NewObject(void* root, const char* cls, gfx::Value& out) {
    using Fn = void(__fastcall*)(void*, gfx::Value*, const char*, const gfx::Value*, unsigned);
    __try {
        reinterpret_cast<Fn>((*reinterpret_cast<void***>(root))[0x108 / 8])(root, &out, cls, nullptr, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out = gfx::Value();
    }
    return out.objif != nullptr && (out.type & 0x8F) >= 8;
}
bool BuildResetBand(void* root, double l, double t, double r, double btm) {
    std::string pp(kPopup), bg = pp + ".bg";
    gfx::Value name = gfx::Value::String(kBandBitmap), bmp;
    bool loaded = false;
    for (const char* fn : {"flash.display.BitmapData.loadBitmap", "_global.flash.display.BitmapData.loadBitmap"}) {
        if (gfx::InvokeResult(root, fn, &name, 1, bmp) && (bmp.type & 0x8F) >= 8) {
            loaded = true;
            break;
        }
        gfx::ReleaseValue(bmp);
        bmp = {};
    }
    if (!loaded) {
        logger::Info("KeyBinds: Reset Keys popup: the band bitmap {} did not load (the window copy instead)",
                     kBandBitmap);
        return false;
    }
    bool ok = gfx::SetValue(root, (pp + ".ds2Bmp").c_str(), bmp);
    gfx::ReleaseValue(bmp);
    double bw = 0;
    if (!ok || !gfx::GetNumber(root, (pp + ".ds2Bmp.width").c_str(), bw) || bw <= 0) return false;
    // The one dimmer, over the whole stage (no inner edge anywhere on screen).
    Draw(root, bg, "beginFill", {0x000000, kDimAlpha});
    Path(root, bg, {{-4000, -4000}, {4000, -4000}, {4000, 4000}, {-4000, 4000}});
    gfx::Invoke(root, (bg + ".endFill").c_str(), nullptr, 0);
    double sx = (r - l) / (kBandR - kBandL), sy = (btm - t) / (kBandB - kBandT);
    // Shape 51's two halves (left mirrored), outlines and fill matrices as in the SWF.
    const BandHalf halves[2] = {
        {-1.6996, 1182.2, -773.95, 5, {{-30.55, -166}, {7.6, -166}, {7.6, 193.95}, {-389.95, 193.95}, {-389.95, -166}}},
        {1.6996, -1175.2, -774.95, 6,
         {{-30.55, -167}, {396.95, -167}, {396.95, 193.95}, {7.6, 193.95}, {7.6, -166}, {-30.55, -166}}}};
    for (int i = 0; i < 2; ++i) {
        const BandHalf& h = halves[i];
        std::string hn = "ds2Band" + std::to_string(i), hc = bg + "." + hn;
        gfx::Value mk[2] = {gfx::Value::String(hn.c_str()), gfx::Value::Number(10 + i)};
        if (!gfx::Invoke(root, (bg + ".createEmptyMovieClip").c_str(), mk, 2)) return false;
        gfx::SetNumber(root, (hc + "._xscale").c_str(), h.a * sx * 100);
        gfx::SetNumber(root, (hc + "._yscale").c_str(), sy * 100);
        gfx::SetNumber(root, (hc + "._x").c_str(), l + (h.tx - kBandL) * sx);
        gfx::SetNumber(root, (hc + "._y").c_str(), t + (h.ty - kBandT) * sy);
        // An explicit identity flash.geom.Matrix: without one Scaleform maps the bitmap in twips (a texel per 1/20 px:
        // seen 2026-12-10 as a plain black box, the clamped edge texel), with one as Flash does (a texel per unit).
        gfx::Value fill[4] = {gfx::Value(), gfx::Value(), gfx::Value::Bool(false), gfx::Value::Bool(true)};
        if (!gfx::GetValue(root, (pp + ".ds2Bmp").c_str(), fill[0])) return false;
        if (!NewObject(root, "flash.geom.Matrix", fill[1])) {
            gfx::ReleaseValue(fill[0]);
            logger::Info("KeyBinds: Reset Keys popup: no flash.geom.Matrix (the window copy instead)");
            return false;
        }
        bool filled = gfx::Invoke(root, (hc + ".beginBitmapFill").c_str(), fill, 4);
        gfx::ReleaseValue(fill[0]);
        gfx::ReleaseValue(fill[1]);
        if (!filled) return false;
        auto u = [&](int k) { return (h.pts[k][0] - h.tx) / h.a; };
        auto v = [&](int k) { return h.pts[k][1] - h.ty; };
        Draw(root, hc, "moveTo", {u(0), v(0)});
        for (int k = 1; k < h.n; ++k) Draw(root, hc, "lineTo", {u(k), v(k)});
        Draw(root, hc, "lineTo", {u(0), v(0)});
        gfx::Invoke(root, (hc + ".endFill").c_str(), nullptr, 0);
    }
    logger::Info("KeyBinds: Reset Keys popup: one dimmer and the ink frame band from its bitmap ({:.0f} px), scaled "
                 "{:.3f} x {:.3f} to {:.0f} x {:.0f} at ({:.0f}, {:.0f}) (window coordinates)",
                 bw, sx, sy, r - l, btm - t, l, t);
    return true;
}

// Builds the popup (clip _root.m_PageMC.ds2RkPopup at the window's position, so the window's coordinates apply,
// above the frame copy). False if any step fails (the caller then removes what was made).
bool BuildResetPopup(void* root) {
    std::string w(kWindow), pp(kPopup);
    double frameDepth = NextDepth(root), depth = frameDepth + 1;
    gfx::Value clip[2] = {gfx::Value::String("ds2RkPopup"), gfx::Value::Number(depth)};
    if (!gfx::Invoke(root, "_root.m_PageMC.createEmptyMovieClip", clip, 2)) return false;
    gfx::SetNumber(root, (pp + "._x").c_str(), Num(root, w + "._x"));
    gfx::SetNumber(root, (pp + "._y").c_str(), Num(root, w + "._y"));
    gfx::Value bg[2] = {gfx::Value::String("bg"), gfx::Value::Number(1)};
    if (!gfx::Invoke(root, (pp + ".createEmptyMovieClip").c_str(), bg, 2)) return false;
    double width[3] = {}, height[3] = {};
    for (int i = 0; i < 3; ++i) {
        const PopupLine& l = kPopupLines[i];
        std::string f = pp + "." + l.name, src = w + "." + l.from;
        gfx::Value a[6] = {gfx::Value::String(l.name), gfx::Value::Number(2 + i), gfx::Value::Number(0),
                           gfx::Value::Number(0), gfx::Value::Number(10), gfx::Value::Number(10)};
        if (!gfx::Invoke(root, (pp + ".createTextField").c_str(), a, 6)) return false;
        gfx::Value fmt;
        if (!gfx::InvokeResult(root, (src + ".getTextFormat").c_str(), nullptr, 0, fmt) || (fmt.type & 0x8F) < 8) {
            gfx::ReleaseValue(fmt);
            return false;
        }
        gfx::SetValue(root, (pp + ".fmt").c_str(), fmt);
        gfx::ReleaseValue(fmt);
        gfx::SetString(root, (pp + ".fmt.align").c_str(), "center");
        double embed = 1;
        gfx::GetNumber(root, (src + ".embedFonts").c_str(), embed);
        gfx::SetValue(root, (f + ".embedFonts").c_str(), gfx::Value::Bool(embed != 0));
        gfx::SetValue(root, (f + ".selectable").c_str(), gfx::Value::Bool(false));
        gfx::SetValue(root, (f + ".wordWrap").c_str(), gfx::Value::Bool(false));
        gfx::SetString(root, (f + ".autoSize").c_str(), "center");
        gfx::Value fv;
        if (gfx::GetValue(root, (pp + ".fmt").c_str(), fv)) {
            gfx::Invoke(root, (f + ".setNewTextFormat").c_str(), &fv, 1);
            gfx::ReleaseValue(fv);
        }
        gfx::SetString(root, (f + ".text").c_str(), l.text);
        width[i] = Num(root, f + "._width");
        height[i] = Num(root, f + "._height");
        if (width[i] <= 0 || height[i] <= 0) return false;
    }
    double textW = std::max(width[0], std::max(width[1], width[2]));
    double textH = height[0] + height[1] + height[2] + 2 * kPopupGap;
    // Centred on the screen (review in game: centring on the prompt's own fields left it ~100 px left of and below the middle).
    // The stage centre (640, 360 of the 1280x720 stage) converted into the popup's coordinates: the popup sits at
    // the window's _x/_y on m_PageMC, which may itself be moved or scaled.
    double pageSx = Num(root, "_root.m_PageMC._xscale") / 100, pageSy = Num(root, "_root.m_PageMC._yscale") / 100;
    if (pageSx <= 0) pageSx = 1;
    if (pageSy <= 0) pageSy = 1;
    double cx = (kStageW / 2 - Num(root, "_root.m_PageMC._x")) / pageSx - Num(root, pp + "._x");
    double cy = (kStageH / 2 - Num(root, "_root.m_PageMC._y")) / pageSy - Num(root, pp + "._y");
    double y = cy - textH / 2;
    for (int i = 0; i < 3; ++i) {
        std::string f = pp + "." + kPopupLines[i].name;
        gfx::SetNumber(root, (f + "._x").c_str(), cx - width[i] / 2);
        gfx::SetNumber(root, (f + "._y").c_str(), y);
        y += height[i] + kPopupGap;
    }
    // The frame band around the lines, its scale kept within limits so the brush edges don't squash or stretch.
    double bandW = kBandR - kBandL, bandH = kBandB - kBandT;
    double fw = std::clamp(textW + 2 * kPopupPadX, bandW * kFrameScaleMin, bandW * kFrameScaleMax);
    double fh = std::clamp(textH + 2 * kPopupPadY, bandH * kFrameScaleMin, bandH * kFrameScaleMax);
    double l = cx - fw / 2, r = cx + fw / 2, t = cy - fh / 2, btm = cy + fh / 2;
    if (BuildResetBand(root, l, t, r, btm)) return true;
    if (BuildResetFrame(root, frameDepth, l, t, r, btm)) return true;
    // No copy of the window: a dimmer and a plain black box of DS2Fix's own.
    gfx::Invoke(root, (std::string(kFrame) + ".removeMovieClip").c_str(), nullptr, 0);
    std::string b = pp + ".bg";
    auto rect = [&](double l, double t, double r, double btm, double alpha) {
        Draw(root, b, "beginFill", {0x000000, alpha});
        Path(root, b, {{l, t}, {r, t}, {r, btm}, {l, btm}});
        gfx::Invoke(root, (b + ".endFill").c_str(), nullptr, 0);
    };
    rect(-4000, -4000, 4000, 4000, kDimAlpha);
    l = cx - textW / 2 - kPopupPadX, r = cx + textW / 2 + kPopupPadX;
    t = cy - textH / 2 - kPopupPadY, btm = cy + textH / 2 + kPopupPadY;
    rect(l, t, r, btm, 92);
    logger::Info("KeyBinds: Reset Keys popup in a plain box (no copy of the window's frame) {:.0f} x {:.0f} at "
                 "({:.0f}, {:.0f})", r - l, btm - t, l, t);
    return true;
}

void RemoveResetPopup(void* root) {
    gfx::Invoke(root, (std::string(kPopup) + ".removeMovieClip").c_str(), nullptr, 0);
    gfx::Invoke(root, (std::string(kFrame) + ".removeMovieClip").c_str(), nullptr, 0);
}

void OpenResetQuestion(void* root) {
    std::string w(kWindow);
    g_reset = {};
    g_reset.root = root;
    g_reset.header = RefChild(root, w, kHeaderDepth, "ds2Header");
    g_reset.help = RefChild(root, w, kHelpDepth, "ds2Help");
    LayoutWarning(root, false);
    SetText(root, "m_ErrorReason1", "");
    SetText(root, "m_ErrorReason2", "");
    g_reset.popup = g_reset.header && g_reset.help && BuildResetPopup(root);
    if (!g_reset.popup) {  // fallback: the question in the prompt's own fields
        RemoveResetPopup(root);
        SetText(root, "m_MoveName", "Reset all key bindings to their defaults?");
        SetText(root, "m_MoveKey", "<font color='#ffcc66'>Space: reset    Esc: cancel</font>");
    }
    gfx::SetValue(root, "_root.g_IsRemapping", gfx::Value::Bool(true));  // the page ignores input, as for a remap
    gfx::SetValue(root, "_root.m_PageMC.m_List.disabled", gfx::Value::Bool(true));
    gfx::SetValue(root, (w + "._visible").c_str(), gfx::Value::Bool(!g_reset.popup));  // the popup replaces it
    logger::Info("KeyBinds: Reset Keys asks first ({})", g_reset.popup ? "popup" : "in the prompt's fields");
}

// reset: confirmed; call: DS2Fix makes the movie's reset call itself (not when the movie is already making it).
void CloseResetQuestion(bool reset, bool call = true) {
    void* root = g_reset.root;
    if (!root) return;
    std::string w(kWindow);
    gfx::SetValue(root, (w + "._visible").c_str(), gfx::Value::Bool(false));
    RemoveResetPopup(root);
    gfx::SetValue(root, "_root.g_IsRemapping", gfx::Value::Bool(false));
    gfx::SetValue(root, "_root.m_PageMC.m_List.disabled", gfx::Value::Bool(false));
    if (reset && call) {
        g_resetPassUntil = timing::Seconds() + 1.0;  // its resetKeyBindings calls go through
        gfx::ForwardInvoke(root, "_root.onResetKeyBindingsClick", nullptr, 0);
    }
    logger::Info("KeyBinds: Reset Keys {}", reset ? "confirmed" : "cancelled");
    g_reset = {};
}

void PollResetQuestion() {
    XINPUT_STATE pad = {};
    WORD buttons = input::ReadPad(0, &pad) == ERROR_SUCCESS ? pad.Gamepad.wButtons : 0;
    bool yes = g_reset.space.Update(input::KeyDown(VK_SPACE)) | g_reset.enter.Update(input::KeyDown(VK_RETURN)) |
               g_reset.padA.Update((buttons & XINPUT_GAMEPAD_A) != 0);
    bool no = g_reset.esc.Update(input::KeyDown(VK_ESCAPE)) | g_reset.padB.Update((buttons & XINPUT_GAMEPAD_B) != 0);
    if (yes) CloseResetQuestion(true);
    else if (no) CloseResetQuestion(false);
}

bool OnExternal(void* root, const char* method, gfx::Value* a, unsigned n) {
    if (std::strcmp(method, "A") != 0 || n < 2) return false;
    const char* target = a[0].Str();
    const char* fn = a[1].Str();
    if (!target || !fn) return false;
    if (std::strcmp(fn, "requestKeyRemapping") == 0) {  // the prompt waits for a key
        ShowComboHint(root);
        return false;
    }
    if (std::strcmp(target, "Gamepad") != 0 || std::strcmp(fn, "resetKeyBindings") != 0) return false;
    // Confirmed: the game resets. Every call within the window goes through: the movie makes a second
    // resetKeyBindings call a frame after the first (log: "confirmed", then the question again 16 ms later), and
    // resetting twice is harmless.
    if (timing::Seconds() < g_resetPassUntil) {
        g_saveDue = true;  // the game resets right after this call; saved on the next tick
        return false;
    }
    if (g_reset.root == root) {  // Reset Keys clicked again while asking: that's a yes, this very call resets
        CloseResetQuestion(true, false);
        g_resetPassUntil = timing::Seconds() + 1.0;
        g_saveDue = true;
        return false;
    }
    OpenResetQuestion(root);
    return true;  // dropped: nothing reset yet (the movie still reloads the list, unchanged)
}

std::atomic<unsigned> g_saves{0};
void OnTick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    if (g_saveDue.exchange(false) && SaveBindings()) {
        ++g_saves;
        logger::Info("KeyBinds: key bindings saved (controls.dcon)");
    }
}

// ---- Move guides follow the controller bindings (fixes/padbinds.cpp). The Move List's rows (CharacterMenu_MoveList,
// the character menu's controller tab) show each move's buttons through the game's text button replacement, which
// gives every token a fixed pad icon (Btn_Jump -> ui_Button_Face_3, ...), not the button in the pad map. While
// controller remapping is on, every frame the movie is drawn each row renderer's move text (m_Item<k>.m_MoveText)
// gets its pad icons rewritten for the layout (padbindslogic.h RemapIcons: the icon of an action's default button
// becomes the icon of the button it is on now). Only text the movie wrote since: a renderer's text as DS2Fix left it
// is remembered and skipped, so swapped icons never swap back.
constexpr int kMoveRows = 16;
void* g_moveRoot = nullptr;
std::string g_moveHtml[kMoveRows];
unsigned g_moveRewrites = 0;

void MoveGuideIcons(void* root) {
    // Remapping off: the game's buttons, or only the gear stepping moves (padbinds::Current).
    const ::padbinds::Layout l = padbinds::Current();
    if (l.IsDefault() && root != g_moveRoot) return;
    double sel = 0;
    if (!gfx::GetNumber(root, "_root.g_MoveListSelectedIndex", sel)) return;  // not the Move List
    if (root != g_moveRoot) {
        g_moveRoot = root;
        for (auto& h : g_moveHtml) h.clear();
    }
    char path[96];
    for (int k = 1; k <= kMoveRows; ++k) {
        std::snprintf(path, sizeof path, "_root.m_PageMC.m_Item%d.m_MoveText.htmlText", k);
        std::string html;
        if (!gfx::GetString(root, path, html)) break;
        std::string& done = g_moveHtml[k - 1];
        if (html == done) continue;
        std::string out = ::padbinds::RemapIcons(html, l);
        if (out != html && gfx::SetString(root, path, out.c_str())) {
            gfx::GetString(root, path, out);  // as the field keeps it
            if (g_moveRewrites++ < 10) logger::Info("KeyBinds: Move List row {} shows the controller bindings' buttons", k);
        }
        done = out;
    }
}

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
    if (root == g_reset.root) PollResetQuestion();
    MoveGuideIcons(root);
}
}  // namespace

int BoundKey(int command) {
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
            for (int j = 0; binds && j < nb && j < 64; ++j)
                if (binds[j] && At<uint8_t>(binds[j], 0x14) == 1) return At<int>(binds[j], 0x10);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return 0;
}

int ContextInputs(int command, int context, int* out, int max) {
    int n = 0;
    __try {
        const void* map = InputMap();
        const void* e = map ? FindContext(FindAction(map, command), context) : nullptr;
        if (!e) return 0;
        auto binds = At<const void* const*>(e, 0x10);
        int nb = At<int>(e, 0x18);
        for (int j = 0; binds && j < nb && j < 64 && n < max; ++j) {
            if (!binds[j]) continue;
            int key = At<int>(binds[j], 0x10), vk = 0;
            switch (At<uint8_t>(binds[j], 0x14)) {
                case 1:
                    if (key > 0 && key < 0xFF && key != kNoKey) vk = key;
                    break;
                case 2:
                    vk = key == 0x14 ? VK_LBUTTON : key == 0x15 ? VK_RBUTTON : key == 0x16 ? VK_MBUTTON : 0;
                    break;
            }
            if (vk) out[n++] = vk;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return n;
}

int ContextInput(int command, int context) {
    int vk = 0;
    return ContextInputs(command, context, &vk, 1) ? vk : 0;
}

int CommandsOn(int device, int key, int context, int* out, int max) {
    int n = 0;
    __try {
        const void* map = InputMap();
        if (!map) return -1;
        for (int cmd = 0; cmd < 0x80 && n < max; ++cmd) {
            const void* e = FindContext(FindAction(map, cmd), context);
            if (!e) continue;
            auto binds = At<const void* const*>(e, 0x10);
            int nb = At<int>(e, 0x18);
            for (int j = 0; binds && j < nb && j < 64; ++j)
                if (binds[j] && At<uint8_t>(binds[j], 0x14) == device && At<int>(binds[j], 0x10) == key) {
                    out[n++] = cmd;
                    break;
                }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

void TestRequestSave() { g_saveDue = true; }
unsigned Saves() { return g_saves.load(); }

bool TestSetBinding(int command, int context, int device, int key) {
    if (!g_setBinding) return false;
    __try {
        const void* map = InputMap();
        if (!map) return false;
        g_setBinding(const_cast<void*>(map), command, context, device, key);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int GameplayInput(int command) { return ContextInput(command, 0); }

void* InputOwner() {
    __try {
        return g_inputOwner ? *g_inputOwner : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

unsigned BoundContexts(int command) {
    unsigned mask = 0;
    __try {
        const void* map = InputMap();
        const void* action = map ? FindAction(map, command) : nullptr;
        if (!action) return 0;
        auto entries = At<const void* const*>(action, 0x10);
        int ne = At<int>(action, 0x18);
        for (int i = 0; entries && i < ne && i < 64; ++i)
            if (entries[i] && At<uint8_t>(entries[i], 0x20) < 32) mask |= 1u << At<uint8_t>(entries[i], 0x20);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return mask;
}

void** InputOwnerGlobal() { return g_inputOwner; }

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
    g_saveFn = memory::Resolve(patches::kKeyBindingsSave);
    hooks::Inline(g_hook, reinterpret_cast<void*>(at), reinterpret_cast<void*>(&FindConflictDetour));
    if (!g_hook) {
        logger::Info("KeyBinds: failed to hook {:#x}", at);
        return;
    }
    g_findConflict = g_hook.original<FindConflict_t>();

    uintptr_t list = memory::Resolve(patches::kKeyRemapGetMoveList);
    if (list && gfx::Install())
        hooks::Inline(g_moveListHook, reinterpret_cast<void*>(list), reinterpret_cast<void*>(&GetMoveListDetour));
    if (gfx::Install()) gfx::AddInvokeFilter(OnInvoke);
    if (gfx::InstallExternal()) gfx::AddExternalFilter(OnExternal);
    framelimiter::AddTickListener(OnTick);
    hud::AddDrawListener(OnDraw);
    logger::Info("KeyBinds: hooked at {:#x}, pressing a taken key twice swaps the two actions' keys; skill icons {}; save on change {}",
                 at, std::string(g_moveListHook ? "on" : "NOT applied"), std::string(g_saveFn ? "on" : "NOT applied"));
    keycombos::Install(&InputMap);
}
}  // namespace fixes::keybinds
