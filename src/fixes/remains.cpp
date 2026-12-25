// Killed skeletons' bones block Death (see remains.h).
//
// The character physics (component: +0x10 its object, +0x130 the character) collects the contacts of each step in
// lists of Havok root contact points (hkpRootCdPoint: +0x00 position, +0x10 normal and distance, +0x30 the other
// collidable) and runs them through 0x14073599C: per contact, when the caller asks for it, the filter
// 0x14073559C(component, collidable) (false: the character doesn't collide with it: its own body, objects on its
// ignore list +0x30, ...), then the contact handler 0x140735A9C(component, point, ...) (false: dropped too); dropped
// contacts leave the list, so they neither stop nor carry the character. The collidable's owner (+0x20: signed offset
// to the hkpEntity) keeps the game's body in its user data (+0x18): +0x50 a 16-bit kind, +0x53 its type byte, +0x58
// the physics component whose +0x18 is the game object.
//
// A killed skeleton falls apart into loose ragdoll bones; each stays a body of type 2 (character) that belongs to the
// dead skeleton until the game removes it seconds later, so a few of them together hold Death like a wall.
//
// DS2Fix: both are hooked; for Death's component a contact with a dead skeleton's body is dropped before the game
// looks at it. Other characters, other objects and the bones' own physics against the world are untouched.
#include "fixes/remains.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <string>

#include <safetyhook.hpp>

#include "fixes/cheats.h"
#include "fixes/framelimiter.h"
#include "inlinehook.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "remainslogic.h"
#include "scriptvm.h"

namespace fixes::remains {
namespace {
SafetyHookInline g_filterHook, g_contactHook;
std::atomic<bool> g_on{true};
std::atomic<unsigned> g_passes{0};
std::atomic<void*> g_player{nullptr};  // the game's getPlayer, read on the game thread each frame

struct Body {
    void* object = nullptr;
    uint8_t type = 0;
};

// The game object behind a Havok collidable (see the top). SEH: contacts can name bodies being torn down.
bool BodyOf(const void* collidable, Body* out) {
    if (!collidable) return false;
    __try {
        auto c = reinterpret_cast<uintptr_t>(collidable);
        int8_t ownerOffset = *reinterpret_cast<const int8_t*>(c + 0x20);
        if (!ownerOffset) return false;
        uintptr_t body = *reinterpret_cast<const uintptr_t*>(c + ownerOffset + 0x18);
        if (!body) return false;
        out->type = *reinterpret_cast<const uint8_t*>(body + 0x53);
        uintptr_t comp = *reinterpret_cast<const uintptr_t*>(body + 0x58);
        out->object = comp ? *reinterpret_cast<void* const*>(comp + 0x18) : nullptr;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* CharacterOf(const void* component) {
    if (!component) return nullptr;
    __try {
        return *reinterpret_cast<void* const*>(static_cast<const char*>(component) + 0x130);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

const void* PointCollidable(const void* point) {
    if (!point) return nullptr;
    __try {
        return *reinterpret_cast<const void* const*>(static_cast<const char*>(point) + 0x30);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// Death's component touching a dead skeleton's body: true = drop the contact.
bool PassThrough(void* component, const void* collidable) {
    if (!g_on.load(std::memory_order_relaxed)) return false;
    void* chr = CharacterOf(component);
    if (!chr || chr != g_player.load(std::memory_order_relaxed)) return false;
    Body b;
    if (!BodyOf(collidable, &b) || !b.object || b.type != remainslogic::kCharacterBody) return false;
    std::string cls = scriptvm::ClassName(b.object);
    if (!remainslogic::IsSkeletonClass(cls)) return false;  // before the member read
    std::string hp = scriptvm::MemberText(b.object, "HitPoints");
    if (!remainslogic::IsRemains(b.type, cls, !hp.empty(), std::atof(hp.c_str()))) return false;
    if (g_passes.fetch_add(1, std::memory_order_relaxed) == 0)
        logger::Info("Remains: Death walks through the bones of a killed {} (first contact this session)", cls);
    return true;
}

void OnTick() { g_player.store(fixes::cheats::dev::Player(), std::memory_order_relaxed); }

bool __fastcall FilterDetour(void* component, void* collidable, void* a3, void* a4) {
    if (PassThrough(component, collidable)) return false;
    return g_filterHook.call<bool>(component, collidable, a3, a4);
}

bool __fastcall ContactDetour(void* component, void* point, void* a3, uintptr_t a4, void* a5) {
    if (PassThrough(component, PointCollidable(point))) return false;
    return g_contactHook.call<bool>(component, point, a3, a4, a5);
}
}  // namespace

void Install() {
    uintptr_t filter = memory::Resolve(patches::kCharContactFilter);
    uintptr_t contact = memory::Resolve(patches::kCharContactHandler);
    if (!filter || !contact || !scriptvm::Init()) {
        logger::Write("Remains: skeleton bones pass-through NOT applied (character contact functions not found)");
        return;
    }
    framelimiter::AddTickListener(&OnTick);
    hooks::Inline(g_filterHook, reinterpret_cast<void*>(filter), reinterpret_cast<void*>(&FilterDetour));
    hooks::Inline(g_contactHook, reinterpret_cast<void*>(contact), reinterpret_cast<void*>(&ContactDetour));
    logger::Info("Remains: killed skeletons' bones don't block Death ({})",
                 g_filterHook && g_contactHook ? "on" : "NOT hooked");
}

bool Enabled() { return g_on.load(); }
void SetEnabled(bool on) {
    g_on = on;
    logger::Info("Remains: walking through skeleton bones {} (test switch)", on ? "on" : "off");
}
unsigned Passes() { return g_passes.load(); }
}  // namespace fixes::remains
