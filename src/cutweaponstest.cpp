#include "cutweaponstest.h"

#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>
#include <vector>

#include "cutweaponslogic.h"
#include "fixes/cutweapons.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/sacrificefire.h"
#include "input.h"
#include "log.h"
#include "timing.h"

namespace cutweaponstest {
namespace {
namespace cw = cutweaponslogic;
namespace cut = fixes::cutweapons;

constexpr int kPerTick = 10;         // table rolls per frame

double g_delay = 5, g_equipAt = 8;
int g_rollsPerKind = 150;
bool g_equipOn = true;

enum class Step { Wait, Off, Share, NotChest, Chest, Plain, Give, Equip, Done };
Step g_step = Step::Wait;
double g_played = 0, g_last = 0, g_playedAtGive = 0;
int g_sub = 0, g_rolls = 0;
std::string g_fail;
int g_found[cw::kCount] = {};  // cut weapons that came out in the current step
void* g_keep[cw::kCount] = {};
bool g_given[cw::kCount] = {};  // in the inventory: our reference went with it
cut::Counts g_c0;
// The secondary attack: right mouse by default ("key=0x.." for another; the input map command 0x0E is the gear
// radial menu's Tab key, not the attack: run 2026-12-11 opened the radial menu and stalled).
int g_key = VK_RBUTTON;
double g_t = 0;
int g_equipIdx = 0, g_equipSub = 0;
int g_fightTaps = 0, g_tap = 0, g_hits0 = 0;  // "fight=<n>": n more taps per weapon, hits counted (an enemy near)

void Fail(const std::string& why) {
    logger::Info("CutWeaponsTest: FAIL {}", why);
    g_fail += (g_fail.empty() ? "" : "; ") + why;
}

// Rolls `table` once and counts the cut weapons in it; keep = hold the first of each.
void RollOnce(const char* table, int level, bool keep) {
    for (void* it : cut::Roll(table, level)) {
        int i = cw::IndexOf(cut::ClassOf(it).c_str());
        if (i >= 0) {
            ++g_found[i];
            if (keep && !g_keep[i]) {
                g_keep[i] = it;
                continue;
            }
        }
        cut::Release(it);
    }
    ++g_rolls;
}

void Go(Step s) {
    g_step = s;
    g_sub = 0;
    g_rolls = 0;
    for (int& f : g_found) f = 0;
    g_c0 = cut::GetCounts();
}

int Total(const int* a) {
    int n = 0;
    for (int i = 0; i < cw::kCount; ++i) n += a[i];
    return n;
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

void Finish() {
    for (int i = 0; i < cw::kCount; ++i) {
        if (!g_given[i]) cut::Release(g_keep[i]);  // Give took the reference of those given
        g_keep[i] = nullptr;
    }
    cut::SetTestMode(false, false);
    cut::Reload();  // the ini's value again
    logger::Info("CutWeaponsTest: RESULT {}{}", g_fail.empty() ? "PASS" : "FAIL ", g_fail);
    g_step = Step::Done;
}

// Rolls of the current step this frame; true when the step is done.
bool RollStep() {
    switch (g_step) {
        case Step::Off: {  // option off, forced, any roll: nothing
            for (int k = 0; k < kPerTick && g_rolls < 50; ++k) RollOnce("Weapon_Axe", 20, false);
            if (g_rolls < 50) return false;
            cut::Counts c = cut::GetCounts();
            int replaced = Total(c.replaced) - Total(g_c0.replaced);
            logger::Info("CutWeaponsTest: off: 50 Weapon_Axe rolls at 20, {} cut weapons, {} replacements", Total(g_found),
                         replaced);
            if (Total(g_found) || replaced) Fail("a cut weapon came out with the option off");
            return true;
        }
        case Step::Share: {  // on, not forced, every roll: the band share
            static const char* kTables[] = {"Weapon_Axe", "Weapon_Claws", "Weapon_Hammer", "Weapon_Polearm", "Weapon_Tonfa"};
            for (int k = 0; k < kPerTick && g_sub < cw::kCount; ++k) {
                RollOnce(kTables[g_sub], cw::kCuts[g_sub].minLevel + 2, false);
                if (g_rolls >= g_rollsPerKind) {
                    ++g_sub;
                    g_rolls = 0;
                }
            }
            if (g_sub < cw::kCount) return false;
            cut::Counts c = cut::GetCounts();
            for (int i = 0; i < cw::kCount; ++i) {
                int picked = c.picked[i] - g_c0.picked[i], rep = c.replaced[i] - g_c0.replaced[i];
                double share = picked ? static_cast<double>(rep) / picked : 0, want = 1.0 / (cw::kCuts[i].nSiblings + 1);
                logger::Info("CutWeaponsTest: share: {}: {} of {} band picks ({:.0f}%, expected {:.0f}%), {} came out",
                             cw::kCuts[i].label, rep, picked, share * 100, want * 100, g_found[i]);
                if (picked < 20) Fail(std::string(cw::kCuts[i].label) + ": band picked only " + std::to_string(picked) + " times");
                else if (share < want * 0.5 || share > want * 1.6)
                    Fail(std::format("{}: share {:.0f}% (expected {:.0f}%)", cw::kCuts[i].label, share * 100, want * 100));
                if (g_found[i] != rep) Fail(std::format("{}: {} replaced but {} came out", cw::kCuts[i].label, rep, g_found[i]));
            }
            return true;
        }
        case Step::NotChest: {  // on, not forced, chests only: a direct Weapon_Axe roll isn't looked at
            for (int k = 0; k < kPerTick && g_rolls < 100; ++k) RollOnce("Weapon_Axe", 20, false);
            if (g_rolls < 100) return false;
            cut::Counts c = cut::GetCounts();
            int picked = Total(c.picked) - Total(g_c0.picked);
            logger::Info("CutWeaponsTest: not a chest: 100 Weapon_Axe rolls at 20, {} looked at, {} cut weapons", picked,
                         Total(g_found));
            if (picked || Total(g_found)) Fail("a roll outside a chest was changed");
            return true;
        }
        case Step::Chest: {  // on, forced, chests only: each of the five from Loot_ChestLarge
            for (int k = 0; k < kPerTick && g_rolls < 800; ++k) {
                bool needLow = !g_keep[0] || !g_keep[1];
                bool needHigh = !g_keep[2] || !g_keep[3] || !g_keep[4];
                if (!needLow && !needHigh) break;
                RollOnce("Loot_ChestLarge", needLow ? 20 : 27, true);
            }
            bool all = true;
            for (void* p : g_keep) all = all && p;
            if (!all && g_rolls < 800) return false;
            logger::Info("CutWeaponsTest: chest (forced): {} Loot_ChestLarge rolls, cut weapons out: {} {} {} {} {}", g_rolls,
                         g_found[0], g_found[1], g_found[2], g_found[3], g_found[4]);
            for (int i = 0; i < cw::kCount; ++i)
                if (!g_keep[i]) Fail(std::string(cw::kCuts[i].label) + " never came out of a chest roll");
            return true;
        }
        case Step::Plain: {  // on, not forced: plain chest rolls (counts only)
            for (int k = 0; k < kPerTick && g_rolls < 400; ++k) RollOnce("Loot_ChestLarge", g_rolls < 200 ? 20 : 27, false);
            if (g_rolls < 400) return false;
            cut::Counts c = cut::GetCounts();
            logger::Info("CutWeaponsTest: plain chests: 200 Loot_ChestLarge rolls at 20 and 200 at 27: {} band picks, {} "
                         "replaced, cut weapons out {} {} {} {} {}",
                         Total(c.picked) - Total(g_c0.picked), Total(c.replaced) - Total(g_c0.replaced), g_found[0],
                         g_found[1], g_found[2], g_found[3], g_found[4]);
            return true;
        }
        default:
            return true;
    }
}

void GiveAll() {
    for (int i = 0; i < cw::kCount; ++i) {
        void* it = g_keep[i];
        if (!it) continue;
        std::string name = cut::NameOf(it), cls = cut::ClassOf(it);
        int rarity = cut::RarityOf(it);
        bool ok = cut::Give(it);
        g_given[i] = ok;
        logger::Info("CutWeaponsTest: gave {}: '{}' ({}), rarity {} -> {}", cw::kCuts[i].label, name, cls, rarity,
                     ok ? "inventory" : "FAILED");
        if (!ok) {
            Fail(std::string("could not give ") + cw::kCuts[i].label);
        } else if (rarity < 0 || rarity > 3) {
            Fail(std::format("{}: rarity {} (a rolled base model is 0-3; 5 = possessed is possible too)",
                             cw::kCuts[i].label, rarity));
        }
    }
    for (const char* key : {"$Item.Tome_Legendary_Giver.TomeGifterName", "$Item.Tome_Legendary.TomeLetter",
                            "$Item.Tome_TarotCard_04_Devil.TomeLocation", "$Item.GnoMAD.Letter.GifterName",
                            "$Item.Tome_TarotCard_04_Devil.TomeGifterName"})
        logger::Info("CutWeaponsTest: gift text {} = \"{}\"", key, cut::Localize(key));
}

void EquipTick(double now) {
    if (g_equipIdx >= cw::kCount) {
        Finish();
        return;
    }
    void* it = g_given[g_equipIdx] ? g_keep[g_equipIdx] : nullptr;
    if (!it) {
        ++g_equipIdx;
        return;
    }
    std::string tag = std::format("cut_{}", g_equipIdx + 1);
    switch (g_equipSub) {
        case 0:
            logger::Info("CutWeaponsTest: equip {} ('{}'): {}", cw::kCuts[g_equipIdx].label, cut::NameOf(it),
                         cut::Equip(it) ? "equipExclusive called" : "FAILED");
            g_t = now;
            g_equipSub = 1;
            return;
        case 1:
            if (now - g_t < 2.0) return;
            logger::Info("CutWeaponsTest: SHOT {}_idle", tag);
            SendVk(g_key, false);
            g_t = now;
            g_equipSub = 2;
            return;
        case 2:
            if (now - g_t < 0.15) return;
            SendVk(g_key, true);
            g_equipSub = 3;
            return;
        case 3:
            if (now - g_t < 0.45) return;
            logger::Info("CutWeaponsTest: SHOT {}_swing1", tag);
            g_equipSub = 4;
            return;
        case 4:
            if (now - g_t < 1.6) return;
            SendVk(g_key, false);
            g_t = now;
            g_equipSub = 5;
            return;
        case 5:
            if (now - g_t < 0.15) return;
            SendVk(g_key, true);
            g_equipSub = 6;
            return;
        case 6:
            if (now - g_t < 0.6) return;
            logger::Info("CutWeaponsTest: SHOT {}_swing2", tag);
            g_equipSub = g_fightTaps > 0 ? 8 : 7;
            g_tap = 0;
            g_hits0 = fixes::sacrificefire::Hits();
            return;
        case 8:  // fight: a tap every 0.7 s
            if (now - g_t < 0.7) return;
            if (g_tap >= g_fightTaps) {
                int hits = fixes::sacrificefire::Hits() - g_hits0;
                logger::Info("CutWeaponsTest: fight {}: {} taps, {} hits by Death", cw::kCuts[g_equipIdx].label,
                             g_fightTaps, hits);
                if (hits <= 0) Fail(std::string(cw::kCuts[g_equipIdx].label) + ": no hit landed in the fight");
                g_equipSub = 7;
                return;
            }
            SendVk(g_key, false);
            g_t = now;
            g_equipSub = 9;
            return;
        case 9:
            if (now - g_t < 0.15) return;
            SendVk(g_key, true);
            if (++g_tap == g_fightTaps / 2) logger::Info("CutWeaponsTest: SHOT {}_fight", tag);
            g_equipSub = 8;
            return;
        default:
            if (now - g_t < 2.5) return;
            g_equipSub = 0;
            ++g_equipIdx;
            return;
    }
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    bool playing = fixes::gamestate::InGameplay() && !fixes::framelimiter::Loading();
    if (playing && g_last > 0) g_played += std::min(now - g_last, 0.1);
    g_last = now;
    if (!playing) return;
    switch (g_step) {
        case Step::Wait:
            if (g_played < g_delay) return;
            if (!cut::Installed()) {
                Fail("the fix is not installed");
                Finish();
                return;
            }
            logger::Info("CutWeaponsTest: start (option {} in the ini; {} rolls per kind)", cut::Enabled() ? "on" : "off",
                         g_rollsPerKind);
            cut::SetEnabledForTest(false);
            cut::SetTestMode(true, true);
            Go(Step::Off);
            return;
        case Step::Off:
            if (!RollStep()) return;
            cut::SetEnabledForTest(true);
            cut::SetTestMode(false, true);
            Go(Step::Share);
            return;
        case Step::Share:
            if (!RollStep()) return;
            cut::SetTestMode(false, false);
            Go(Step::NotChest);
            return;
        case Step::NotChest:
            if (!RollStep()) return;
            cut::SetTestMode(true, false);
            Go(Step::Chest);
            return;
        case Step::Chest:
            if (!RollStep()) return;
            cut::SetTestMode(false, false);
            Go(Step::Plain);
            return;
        case Step::Plain:
            if (!RollStep()) return;
            GiveAll();
            g_playedAtGive = g_played;
            logger::Info("CutWeaponsTest: rolls done; equip {} after {:.0f} s of gameplay (secondary attack key {:#x})",
                         g_equipOn ? "on" : "off", g_equipAt, g_key);
            g_step = Step::Equip;
            return;
        case Step::Equip:
            if (!g_equipOn) {
                Finish();
                return;
            }
            if (g_played - g_playedAtGive < g_equipAt) return;
            EquipTick(now);
            return;
        default:
            return;
    }
}

void ParseOptions(const char* buf) {
    auto num = [&](const char* key, double def, double lo, double hi) {
        const char* k = std::strstr(buf, key);
        if (!k) return def;
        double v = std::atof(k + std::strlen(key));
        return v < lo ? lo : v > hi ? hi : v;
    };
    g_delay = num("delay=", 5, 0, 600);
    g_equipAt = num("equipat=", 8, 0, 600);
    g_rollsPerKind = static_cast<int>(num("rolls=", 150, 20, 2000));
    g_equipOn = num("equip=", 1, 0, 1) != 0;
    g_fightTaps = static_cast<int>(num("fight=", 0, 0, 60));
    if (const char* k = std::strstr(buf, "key=")) g_key = static_cast<int>(std::strtol(k + 4, nullptr, 0));
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_cutweaponstest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    ParseOptions(buf);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("CutWeaponsTest: probe on (delay {:.0f} s, {} rolls per kind, equip {} after {:.0f} s)", g_delay,
                 g_rollsPerKind, g_equipOn ? "on" : "off", g_equipAt);
}
}  // namespace cutweaponstest
