// Possessed weapon sacrifice test probe (see sacrificetest.h).

#include "sacrificetest.h"

#include <windows.h>
#include <string>
#include <vector>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/sacrifice.h"
#include "fixes/sacrificescript.h"
#include "sacrificelogic.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace sacrificetest {
namespace {
namespace sac = fixes::sacrifice;
namespace scr = fixes::sacrificescript;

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

    // The possessed weapon with the fewest attribute rows (the limit counts them); one data ability and one script
    // ability it lacks.
    void* p = possessed[0];
    for (void* q : possessed)
        if (sac::RowCount(q) < sac::RowCount(p)) p = q;
    logger::Info("SacrificeTest: possessed weapon {} shows {} attribute row(s)", sac::ClassName(p), sac::RowCount(p));
    auto before = sac::Abilities(p);
    const Src* data = nullptr;
    const Src* script = nullptr;
    for (auto& s : sources) {
        if (HasKey(before, s.ab.key)) continue;
        if (s.ab.script) {
            // Fate (Guillotine) first: its onEquip adds a buff item to the inventory, an effect the check can see.
            if (!script || sacrificelogic::AbilityName(s.ab.key.c_str()) == "Fate") script = &s;
        } else if (!data) {
            data = &s;
        }
    }
    if (!data && !script) return Finish("SKIP", "the possessed weapon already has every carry-over ability in the inventory");
    if (sac::RowCount(p) >= sacrificelogic::kMaxRows) {
        const Src* src = data ? data : script;
        logger::Info("SacrificeTest: panel note \"{}\"", sac::NoteFor(p, src->item));
        void* copy = sac::SacrificeAbility(p, src->ab, true);
        if (copy) {
            sac::RemoveCopiedAbility(p, copy);
            return Finish("FAIL", "an ability was added to a weapon with 4 attribute rows (removed again)");
        }
        return Finish("SKIP", "every possessed weapon already shows 4 attribute rows; checked that nothing is added and "
                              "the note says so");
    }

    std::string fails, done;
    auto check = [&](bool ok, const std::string& what) {
        logger::Info("SacrificeTest:   {} {}", ok ? "ok  " : "FAIL", what);
        if (!ok) fails += (fails.empty() ? "" : "; ") + what;
    };
    // The sacrifice list: the game's canFeed (through DS2Fix's hook) must offer the special ability weapons (vanilla
    // leaves every legendary out) and never a possessed weapon.
    {
        int offered = 0, refused = 0;
        std::string refusedNames;
        for (auto& s : sources) {
            if (sac::CanFeed(s.item)) {
                ++offered;
            } else if (refusedNames.find(sac::ClassName(s.item)) == std::string::npos) {
                ++refused;
                refusedNames += (refusedNames.empty() ? "" : ", ") + sac::ClassName(s.item);
            }
        }
        logger::Info("SacrificeTest: sacrifice list: {} of {} carry-over abilities on items the game offers{}{}", offered,
                     sources.size(), refused ? "; not offered: " : "", refusedNames);
        check(offered > 0, "special ability weapons are in the sacrifice list (canFeed)");
        bool anyPossessed = false;
        for (void* q : possessed) anyPossessed = anyPossessed || sac::CanFeed(q);
        check(!anyPossessed, "possessed weapons are not in the sacrifice list");
        // The question before a sacrifice: DS2Fix's text for the legendaries, the game's own for possessed weapons.
        std::string warn = sac::WarnFor(p, sources[0].item);
        logger::Info("SacrificeTest: sacrifice question for {}: \"{}\"", sac::ClassName(sources[0].item), warn);
        check(warn.find("legendary") != std::string::npos && warn.find("Sacrifice it?") != std::string::npos,
              "a legendary gets the sacrifice question");
        bool possessedText = false;
        for (void* q : possessed) possessedText = possessedText || !sac::WarnFor(p, q).empty();
        check(!possessedText, "possessed weapons keep the game's own question");
    }
    auto countClass = [&](const char* cls) {
        int c = 0, m = CollectRaw(items, 2048);
        for (int i = 0; i < m; ++i) c += sac::ClassName(items[i]) == cls;
        return c;
    };
    // One round: forced copy, checks, (script: run its source script and stop it again), copy removed.
    auto round = [&](const Src& src) {
        std::string label = sac::AbilityLabel(src.ab.key);
        logger::Info("SacrificeTest: --- {} from {} to {} ({} ability)", label, sac::ClassName(src.item),
                     sac::ClassName(p), src.ab.script ? "script" : "data");
        done += (done.empty() ? "" : ", ") + label;
        std::string note = sac::NoteFor(p, src.item);
        logger::Info("SacrificeTest: panel note \"{}\"", note);
        check(note.find('%') != std::string::npos, label + ": note shows the chance");
        int mods = sac::ModifierCount(p);
        size_t abilities = sac::Abilities(p).size();
        void* copy = sac::SacrificeAbility(p, src.ab, true);
        check(copy != nullptr, label + ": copied with the roll forced to win");
        if (!copy) return;
        auto after = sac::Abilities(p);
        check(sac::ModifierCount(p) == mods + 1, label + ": the weapon has one more modifier");
        check(HasKey(after, src.ab.key) && after.size() == abilities + 1, label + ": listed on the weapon");
        check(sac::CopyOwner(copy) == p, label + ": the copy is attached to the weapon");
        check(sac::AbilitiesLast(p) == 0, label + ": the weapon's special abilities come after its stats");
        check(sac::AttributeCount(copy) == sac::AttributeCount(src.ab.modifier) &&
                  sac::EffectCount(copy) == sac::EffectCount(src.ab.modifier),
              label + ": same attribute and combat effect modifiers as the source");
        check(sac::NoteFor(p, src.item).find("already has") != std::string::npos,
              label + ": the note then says the weapon already has it");
        check(sac::WarnFor(p, src.item).find("already has") != std::string::npos,
              label + ": the sacrifice question then says the weapon already has it");
        check(sac::SacrificeAbility(p, src.ab, true) == nullptr, label + ": a second copy is refused");
        if (src.ab.script) {
            std::string cls = scr::ClassFor(p, src.ab.key);
            check(!cls.empty(), label + ": script class " + (cls.empty() ? "?" : cls));
            const char* buff = "items/enhancement_guillotine_buff";
            bool fate = cls == "weapons/weapon_scythe_guillotine";
            int buffsBefore = fate ? countClass(buff) : 0;
            void* standIn = cls.empty() ? nullptr : scr::Arm(p, cls.c_str());
            check(standIn != nullptr, label + ": its script started (stand-in attached, onEquip raised)");
            if (standIn) {
                void* owner = scr::Owner(standIn);
                check(owner && owner == scr::Owner(p), label + ": the script's getOwner() is the weapon's owner");
                if (fate) check(countClass(buff) == buffsBefore + 1, label + ": onEquip added the Guillotine buff item");
                check(scr::Disarm(standIn), label + ": script stopped (onUnequip, detach)");
                if (fate) check(countClass(buff) == buffsBefore, label + ": onUnequip removed the buff item again");
            }
            if (!fate)
                logger::Info("SacrificeTest: {}: the effect itself needs a hit / kill with the weapon equipped (see the "
                             "\"script running\" log line); Fate's buff is the effect this check can see",
                             label);
        }
        bool removed = sac::RemoveCopiedAbility(p, copy);
        check(removed && sac::ModifierCount(p) == mods && sac::Abilities(p).size() == abilities,
              label + ": taken off again (weapon restored)");
    };
    if (data) round(*data);
    else logger::Write("SacrificeTest: no data ability to check (none in the inventory the weapon lacks)");
    if (script) round(*script);
    else logger::Write("SacrificeTest: no script ability to check (bring Goldbringer, Guillotine, Executioner's Hooks, "
                       "... for that part)");
    Finish(fails.empty() ? "PASS" : "FAIL",
           done + " to " + sac::ClassName(p) + (fails.empty() ? "" : ": " + fails) +
               (script ? "" : " (script abilities not checked)"));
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
