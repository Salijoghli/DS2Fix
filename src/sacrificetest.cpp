// Possessed weapon sacrifice test probe (see sacrificetest.h).

#include "sacrificetest.h"

#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "fixes/cheats.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/keybinds.h"
#include "fixes/sacrifice.h"
#include "fixes/sacrificefire.h"
#include "fixes/sacrificescript.h"
#include "input.h"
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
double g_fightSecs = 0;  // "fight=<s>": after the check, attack for that long and check that the abilities fire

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
    std::string fails, done;
    auto check = [&](bool ok, const std::string& what) {
        logger::Info("SacrificeTest:   {} {}", ok ? "ok  " : "FAIL", what);
        if (!ok) fails += (fails.empty() ? "" : "; ") + what;
    };
    // The question before a sacrifice: DS2Fix's text for the legendaries, the game's own for possessed weapons. Before
    // the row limit's SKIP below: the question doesn't depend on free rows.
    {
        std::string warn = sac::WarnFor(p, sources[0].item);
        logger::Info("SacrificeTest: sacrifice question for {}: \"{}\"", sac::ClassName(sources[0].item), warn);
        check(warn.find("legendary") != std::string::npos && warn.find("Sacrifice it?") != std::string::npos,
              "a legendary gets the sacrifice question");
        bool possessedText = false;
        for (void* q : possessed) possessedText = possessedText || !sac::WarnFor(p, q).empty();
        check(!possessedText, "possessed weapons keep the game's own question");
    }
    if (sac::RowCount(p) >= sacrificelogic::kMaxRows) {
        const Src* src = data ? data : script;
        logger::Info("SacrificeTest: panel note \"{}\"", sac::NoteFor(p, src->item));
        void* copy = sac::SacrificeAbility(p, src->ab, true);
        if (copy) {
            sac::RemoveCopiedAbility(p, copy);
            return Finish("FAIL", "an ability was added to a weapon with 4 attribute rows (removed again)");
        }
        if (!fails.empty()) return Finish("FAIL", fails);
        return Finish("SKIP", "every possessed weapon already shows 4 attribute rows; checked that nothing is added, "
                              "the note says so and the sacrifice questions");
    }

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
        // Possessed weapons: the game itself offers them (that is what its own sacrifice question is for); DS2Fix's
        // hook must leave its answer as it is.
        int offeredPossessed = 0;
        bool same = true;
        for (void* q : possessed) {
            bool hooked = sac::CanFeed(q);
            offeredPossessed += hooked;
            same = same && hooked == sac::GameCanFeed(q);
        }
        logger::Info("SacrificeTest: sacrifice list: {} of {} possessed weapons offered (the game's own rule)",
                     offeredPossessed, possessed.size());
        check(same, "possessed weapons: the sacrifice list keeps the game's own answer");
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

// ---- Fight phase ("fight=<s>") --------------------------------------------------------------------------------------
// Uses the equipped possessed weapon. If it has no special ability, one from the inventory is copied onto it for the
// fight (the roll forced, the 4-row limit not applied; taken off again at the end; the session restores the saves
// anyway). God mode on, then the primary attack key is tapped every 0.3 s for the given time, as a player would; the
// fire log (fixes/sacrificefire.cpp) counts hits, crits, script calls and the abilities' effects. Start next to
// enemies (a boss fight with the dev toolkit's boss=..., or an arena).
constexpr int kCmdAttack = 0x12;      // GAMEPLAY_PRIMARY_ATTACK
constexpr int kEquippedFlag = 0x330;  // item: equipped
enum class Fight { Off, Prepare, Wait, Attack, Done };
Fight g_fight = Fight::Off;
double g_fightT = 0, g_nextTap = 0;
int g_attackKey = 0;
bool g_keyDown = false;
void* g_fightWeapon = nullptr;
void* g_tempCopy = nullptr;  // copied for the fight, taken off at the end
int g_hits0 = 0, g_crits0 = 0;

bool EquippedRaw(void* item) {
    __try {
        return *reinterpret_cast<const uint8_t*>(static_cast<char*>(item) + kEquippedFlag) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void SendVk(int vk, bool up) {
    if (!vk) return;
    INPUT in{};
    if (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON) {
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = vk == VK_LBUTTON   ? (up ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_LEFTDOWN)
                        : vk == VK_RBUTTON ? (up ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_RIGHTDOWN)
                                           : (up ? MOUSEEVENTF_MIDDLEUP : MOUSEEVENTF_MIDDLEDOWN);
    } else {
        UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
        in.type = INPUT_KEYBOARD;
        in.ki.wScan = static_cast<WORD>(scan & 0xFF);
        in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    }
    input::Send(in);
}

void FightFinish(const char* verdict, const std::string& why) {
    if (g_keyDown) SendVk(g_attackKey, true);
    g_keyDown = false;
    if (g_tempCopy && g_fightWeapon) {
        bool removed = sac::RemoveCopiedAbility(g_fightWeapon, g_tempCopy);
        logger::Info("SacrificeTest: fight: the ability copied for the fight taken off again ({})", removed ? "ok" : "FAILED");
    }
    g_tempCopy = nullptr;
    logger::Info("SacrificeTest: FIGHT RESULT {} {}", verdict, why);
    g_fight = Fight::Done;
}

// The ability to copy for the fight: Defile first (a crit effect the log sees), then a data ability, then any.
bool BetterSource(const sac::Ability& a, const sac::Ability* best) {
    if (!best) return true;
    auto rank = [](const sac::Ability& x) {
        if (sacrificelogic::AbilityName(x.key.c_str()) == "Defile") return 0;
        return x.script ? 2 : 1;
    };
    return rank(a) < rank(*best);
}

void FightPrepare() {
    if (!fixes::sacrificefire::Ready()) return FightFinish("FAIL", "the fire log is not installed (see its install line)");
    static void* items[2048];
    int n = CollectRaw(items, 2048);
    void* weapon = nullptr;
    for (int i = 0; i < n && !weapon; ++i)
        if (EquippedRaw(items[i]) && sac::IsPossessed(items[i])) weapon = items[i];
    if (!weapon) return FightFinish("SKIP", "no possessed weapon equipped (equip one first)");
    g_fightWeapon = weapon;
    if (sac::Abilities(weapon).empty()) {
        sac::Ability best;
        bool have = false;
        void* from = nullptr;
        for (int i = 0; i < n; ++i) {
            if (sac::IsPossessed(items[i])) continue;
            for (auto& a : sac::Abilities(items[i]))
                if (a.transferable && BetterSource(a, have ? &best : nullptr)) {
                    best = a;
                    have = true;
                    from = items[i];
                }
        }
        if (!have) return FightFinish("SKIP", "the equipped possessed weapon has no special ability and the inventory "
                                              "has none to copy onto it");
        g_tempCopy = sac::SacrificeAbility(weapon, best, true, true);
        if (!g_tempCopy) return FightFinish("FAIL", "could not copy " + sac::AbilityLabel(best.key) + " onto the weapon");
        logger::Info("SacrificeTest: fight: {} of {} copied onto the equipped {} for the fight",
                     sac::AbilityLabel(best.key), sac::ClassName(from), sac::ClassName(weapon));
    }
    fixes::cheats::dev::SetGod(true);
    g_attackKey = fixes::keybinds::GameplayInput(kCmdAttack);
    if (!g_attackKey) g_attackKey = VK_LBUTTON;
    g_hits0 = fixes::sacrificefire::Hits();
    g_crits0 = fixes::sacrificefire::Crits();
    g_fightT = timing::Seconds() + 1.5;  // the equip watcher tracks (and arms) it first
    g_fight = Fight::Wait;
    std::string abil;
    for (auto& a : sac::Abilities(weapon)) abil += (abil.empty() ? "" : ", ") + sac::AbilityLabel(a.key);
    logger::Info("SacrificeTest: fight: {} with {}, god mode on, attack key {:#x} tapped for {:.0f} s",
                 sac::ClassName(weapon), abil, g_attackKey, g_fightSecs);
}

void FightResult() {
    int hits = fixes::sacrificefire::Hits() - g_hits0, crits = fixes::sacrificefire::Crits() - g_crits0;
    std::string fired, silent;
    for (auto& st : fixes::sacrificefire::Stats()) {
        logger::Info("SacrificeTest: fight: {}: {} fire(s), {} script call(s) ({} of its trigger handler, trigger met on "
                     "{}) in {} hit(s), {} crit(s){}",
                     st.label, st.fires, st.handlerCalls, st.triggerCalls, st.triggerMet, st.hits, st.crits,
                     st.watched || st.script ? "" : " (no effect known to watch)");
        bool ok = st.script ? st.triggerCalls > 0 : st.watched && st.fires > 0;
        std::string& list = ok ? fired : silent;
        list += (list.empty() ? "" : ", ") + st.label;
    }
    std::string counts = std::to_string(hits) + " hits, " + std::to_string(crits) + " crits";
    if (hits == 0) return FightFinish("SKIP", "no hit landed (" + counts + "): start next to enemies");
    if (!fired.empty())
        return FightFinish("PASS", "fired: " + fired + (silent.empty() ? "" : "; not seen: " + silent) + " (" + counts + ")");
    FightFinish("FAIL", "nothing fired: " + (silent.empty() ? std::string("no ability watched") : silent) + " (" + counts +
                            ")");
}

void FightTick() {
    double now = timing::Seconds();
    switch (g_fight) {
        case Fight::Prepare:
            FightPrepare();
            break;
        case Fight::Wait:
            if (now >= g_fightT) {
                g_fightT = now + g_fightSecs;
                g_nextTap = now;
                g_fight = Fight::Attack;
            }
            break;
        case Fight::Attack:
            if (now >= g_fightT) {
                FightResult();
                break;
            }
            if (!fixes::gamestate::InGameplay()) {  // a menu or scene: let go and wait
                if (g_keyDown) SendVk(g_attackKey, true);
                g_keyDown = false;
                break;
            }
            if (g_keyDown && now >= g_nextTap - 0.22) {  // held about 80 ms
                SendVk(g_attackKey, true);
                g_keyDown = false;
            } else if (!g_keyDown && now >= g_nextTap) {
                SendVk(g_attackKey, false);
                g_keyDown = true;
                g_nextTap = now + 0.3;
            }
            break;
        default:
            break;
    }
}

void OnTick() {
    if (g_done) {
        if (g_fight != Fight::Off && g_fight != Fight::Done) FightTick();
        return;
    }
    if (!g_steady.Update(fixes::gamestate::InGameplay(), timing::Seconds(), 30, 2.0)) return;
    Run();
    if (g_fightSecs > 0) g_fight = Fight::Prepare;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_sacrificetest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[128]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "fight=")) g_fightSecs = std::clamp(std::atof(s + 6), 5.0, 600.0);
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (uintptr_t site = memory::Resolve(patches::kInventoryFind))
        if (*reinterpret_cast<const uint8_t*>(site + 7) == 0xE8)
            g_getInventory = reinterpret_cast<GetInventory_t>(memory::RelTarget(site + 7, 1, 5));
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("SacrificeTest: probe on (player {}, inventory {}, sacrifice {}{})", g_getPlayer != nullptr,
                 g_getInventory != nullptr, sac::Ready(),
                 g_fightSecs > 0 ? ", then a " + std::to_string(static_cast<int>(g_fightSecs)) + " s fight" : std::string());
}
}  // namespace sacrificetest
