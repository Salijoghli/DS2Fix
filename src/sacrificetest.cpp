// Possessed weapon sacrifice test probe (see sacrificetest.h).

#include "sacrificetest.h"

#include <windows.h>
#include <string>
#include <vector>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/sacrifice.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace sacrificetest {
namespace {
namespace sac = fixes::sacrifice;

using GetPlayer_t = void*(__fastcall*)(void*);
using GetInventory_t = void**(__fastcall*)(void*, void**);
GetPlayer_t g_getPlayer = nullptr;
GetInventory_t g_getInventory = nullptr;
constexpr int kInvContainers = 0x18;  // Inventory: Container** (count +0x20)
constexpr int kContItems = 0x30;      // Container: Item** (count +0x38), as the save writer reads them

bool g_done = false;
timing::Sustain g_steady;

void Finish(const char* verdict, const std::string& why) {
    logger::Info("SacrificeTest: RESULT {} {}", verdict, why);
    g_done = true;
}

// Every item in the player's containers (borrowed pointers; the inventory reference is released before returning).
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
        if (_InterlockedDecrement(reinterpret_cast<volatile long*>(b + 8)) == 0) {  // release, as the game does
            *reinterpret_cast<uint32_t*>(b + 8) = 0xDEADDEAD;
            (*reinterpret_cast<void(__fastcall***)(void*, int)>(inv))[0](inv, 1);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -3;
    }
    return n;
}

std::string List(const std::vector<sac::Ability>& a) {
    std::string s;
    for (auto& x : a)
        s += (s.empty() ? "" : ", ") + sac::AbilityLabel(x.key) + (x.transferable ? "" : std::string(" (") + x.why + ")");
    return s.empty() ? "none" : s;
}

bool HasKey(const std::vector<sac::Ability>& a, const std::string& key) {
    for (auto& x : a)
        if (x.key == key) return true;
    return false;
}

void Run() {
    if (!sac::Ready()) return Finish("FAIL", "sacrifice game functions not found (see the Sacrifice: install line)");
    if (!g_getPlayer || !g_getInventory) return Finish("FAIL", "player / inventory lookup not found");
    static void* items[2048];
    int n = CollectRaw(items, 2048);
    if (n < 0) return Finish("FAIL", "inventory not readable (" + std::to_string(n) + ")");
    std::vector<void*> possessed;
    struct Src {
        void* item;
        sac::Ability ab;
    };
    std::vector<Src> sources;
    int withAbility = 0;
    for (int i = 0; i < n; ++i) {
        auto ab = sac::Abilities(items[i]);
        bool pos = sac::IsPossessed(items[i]);
        if (pos) {
            possessed.push_back(items[i]);
            logger::Info("SacrificeTest: possessed weapon {}: {} modifiers, special abilities: {}", sac::ClassName(items[i]),
                         sac::ModifierCount(items[i]), List(ab));
        }
        if (ab.empty() || pos) continue;
        ++withAbility;
        logger::Info("SacrificeTest: {}: {}", sac::ClassName(items[i]), List(ab));
        for (auto& a : ab)
            if (a.transferable) sources.push_back({items[i], a});
    }
    logger::Info("SacrificeTest: {} items, {} possessed, {} with a special ability, {} carry-over abilities", n,
                 possessed.size(), withAbility, sources.size());
    if (possessed.empty()) return Finish("SKIP", "no possessed weapon in the inventory");
    if (sources.empty())
        return Finish("SKIP", withAbility ? "only abilities that can't carry over in the inventory (reasons above)"
                                          : "no weapon with a special ability in the inventory");

    // The possessed weapon with the fewest abilities, and a source ability it lacks.
    void* p = possessed[0];
    for (void* q : possessed)
        if (sac::Abilities(q).size() < sac::Abilities(p).size()) p = q;
    auto before = sac::Abilities(p);
    const Src* src = nullptr;
    for (auto& s : sources)
        if (!HasKey(before, s.ab.key)) {
            src = &s;
            break;
        }
    if (!src) return Finish("SKIP", "the possessed weapon already has every carry-over ability in the inventory");
    std::string note = sac::NoteFor(p, src->item);
    logger::Info("SacrificeTest: {} -> {}: panel note \"{}\"", sac::ClassName(src->item), sac::ClassName(p), note);
    if (before.size() >= 4) {
        void* copy = sac::SacrificeAbility(p, src->ab, true);
        if (copy) {
            sac::RemoveCopiedAbility(p, copy);
            return Finish("FAIL", "a fifth special ability was added (removed again)");
        }
        return Finish("SKIP", "the possessed weapon already has 4 special abilities; checked that nothing is added and "
                              "the note says so");
    }

    int mods = sac::ModifierCount(p);
    std::string fails;
    auto check = [&](bool ok, const char* what) {
        logger::Info("SacrificeTest:   {} {}", ok ? "ok  " : "FAIL", what);
        if (!ok) fails += (fails.empty() ? "" : "; ") + std::string(what);
    };
    check(note.find('%') != std::string::npos, "note shows the chance");
    void* copy = sac::SacrificeAbility(p, src->ab, true);
    check(copy != nullptr, "ability copied with the roll forced to win");
    if (copy) {
        auto after = sac::Abilities(p);
        check(sac::ModifierCount(p) == mods + 1, "the weapon has one more modifier");
        check(HasKey(after, src->ab.key) && after.size() == before.size() + 1, "the ability is listed on the weapon");
        check(sac::CopyOwner(copy) == p, "the copy is attached to the weapon");
        check(sac::AttributeCount(copy) == sac::AttributeCount(src->ab.modifier) &&
                  sac::EffectCount(copy) == sac::EffectCount(src->ab.modifier),
              "the copy has the source's attribute and combat effect modifiers");
        std::string again = sac::NoteFor(p, src->item);
        logger::Info("SacrificeTest: note afterwards \"{}\"", again);
        check(again.find("already has") != std::string::npos, "the note then says the weapon already has it");
        check(sac::SacrificeAbility(p, src->ab, true) == nullptr, "a second copy of the same ability is refused");
        bool removed = sac::RemoveCopiedAbility(p, copy);
        check(removed && sac::ModifierCount(p) == mods && sac::Abilities(p).size() == before.size(),
              "the copy is taken off again (weapon restored)");
    }
    logger::Info("SacrificeTest: source modifier: {} attribute(s), {} combat effect(s)",
                 sac::AttributeCount(src->ab.modifier), sac::EffectCount(src->ab.modifier));
    Finish(fails.empty() ? "PASS" : "FAIL",
           sac::AbilityLabel(src->ab.key) + " from " + sac::ClassName(src->item) + " to " + sac::ClassName(p) +
               (fails.empty() ? "" : ": " + fails));
}

void OnTick() {
    if (g_done) return;
    if (!g_steady.Update(fixes::gamestate::InGameplay(), timing::Seconds(), 30, 2.0)) return;
    Run();
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_sacrificetest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    DeleteFileW(flag.c_str());
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (uintptr_t site = memory::Resolve(patches::kInventoryFind))
        if (*reinterpret_cast<const uint8_t*>(site + 7) == 0xE8)
            g_getInventory = reinterpret_cast<GetInventory_t>(memory::RelTarget(site + 7, 1, 5));
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("SacrificeTest: probe on (player {}, inventory {}, sacrifice {})", g_getPlayer != nullptr,
                 g_getInventory != nullptr, sac::Ready());
}
}  // namespace sacrificetest
