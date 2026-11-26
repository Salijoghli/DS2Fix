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
// Input map layout (from FindConflict / SetBinding): +0x88 std::map<int command, Action*>. Action +0x10/+0x18:
// array of context entries; entry +0x10/+0x18 array of bindings, +0x20 byte context; binding +0x10 int key code,
// +0x14 byte device. An action with a single context entry of context 0 applies in every context.

#include "fixes/keybinds.h"

#include <windows.h>
#include <cstdint>

#include <safetyhook.hpp>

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
FindConflict_t g_findConflict = nullptr;  // original
SetBinding_t g_setBinding = nullptr;
void** g_inputOwner = nullptr;

template <class T>
T At(const void* p, int off) {
    return *reinterpret_cast<const T*>(static_cast<const char*>(p) + off);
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

int __fastcall FindConflictDetour(void* menu, int device, int key, int context) {
    int conflict = g_findConflict(menu, device, key, context);
    if (conflict < 0) return conflict;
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
    logger::Info("KeyBinds: hooked at {:#x}, a taken key swaps the two actions' keys", at);
}
}  // namespace fixes::keybinds
