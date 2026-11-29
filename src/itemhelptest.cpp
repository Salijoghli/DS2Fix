// Item help test probe (see itemhelptest.h).
//
// Game functions through existing patch specs: getPlayer (kGetPlayer), getInventory (kInventoryFind +7). Inventory:
// +0x18 Container**, +0x20 count; Container: +0x10 Name, +0x30 Item**, +0x38 count (as invtest.cpp). Levels: object
// vtable slot 0x250.

#include "itemhelptest.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/itemhelp.h"
#include "itemhelplogic.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace itemhelptest {
namespace {
using GetPlayer_t = void*(__fastcall*)(void*);
using HandleOut_t = void**(__fastcall*)(void*, void**);
using VInt_t = int(__fastcall*)(void*);

GetPlayer_t g_getPlayer = nullptr;
HandleOut_t g_getInventory = nullptr;
double g_delay = 0, g_wait = 0;

constexpr int kInvContainers = 0x18, kInvCount = 0x20;
constexpr int kName = 0x10, kItems = 0x30, kCount = 0x38;
constexpr int kMaxItems = 256;
constexpr const char* kBags[] = {"PrimaryWeapon", "SecondaryWeapon", "Shoulder", "BodyArmor", "Gauntlet", "Boot",
                                 "Talisman"};

enum class Step { WaitGameplay, WaitPanel, Done };
Step g_step = Step::WaitGameplay;
timing::Sustain g_steady;
double g_t = 0;
int g_panelsBefore = 0;
std::string g_ownedResult;
bool g_ownedFail = false, g_ownedSkip = false;

void Release(void* p) {  // the game's intrusive ref-counted handle (refcount at +8)
    if (!p) return;
    __try {
        auto* rc = reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8);
        if (_InterlockedDecrement(rc) == 0) {
            *rc = static_cast<long>(0xdeaddead);
            (*reinterpret_cast<void (***)(void*, int)>(p))[0](p, 1);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void* Player() {
    __try {
        return g_getPlayer ? g_getPlayer(nullptr) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

int Level(void* obj) {
    __try {
        return reinterpret_cast<VInt_t>((*reinterpret_cast<void***>(obj))[0x250 / 8])(obj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void* Inventory(void* player) {
    __try {
        void* inv = nullptr;
        g_getInventory(player, &inv);
        return inv;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

struct Owned {
    void* item;
    char bag[24];
};

// Items of the seven gear containers. -1 on a fault.
int ReadGear(void* inventory, Owned* out) {
    int n = 0;
    __try {
        auto* inv = static_cast<char*>(inventory);
        int total = *reinterpret_cast<int*>(inv + kInvCount);
        void** list = total > 0 ? *reinterpret_cast<void***>(inv + kInvContainers) : nullptr;
        for (int i = 0; i < total && i < 64; ++i) {
            auto* c = static_cast<char*>(list[i]);
            if (!c) continue;
            const char* name = fixes::itemhelp::NameString(c + kName);
            if (!name) continue;
            bool gear = false;
            for (const char* b : kBags) gear = gear || std::strcmp(name, b) == 0;
            if (!gear) continue;
            int count = *reinterpret_cast<int*>(c + kCount);
            void** items = *reinterpret_cast<void***>(c + kItems);
            for (int k = 0; items && k < count && k < 64 && n < kMaxItems; ++k) {
                if (!items[k]) continue;
                out[n].item = items[k];
                strncpy_s(out[n].bag, name, _TRUNCATE);
                ++n;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

std::string OneLine(std::string s) {
    for (char& c : s)
        if (c == '\n' || c == '\r') c = '|';
    return s;
}

void CheckOwned() {
    void* player = Player();
    void* inv = player && g_getInventory ? Inventory(player) : nullptr;
    if (!inv) {
        g_ownedSkip = true;
        g_ownedResult = "SKIP: no inventory";
        return;
    }
    static Owned items[kMaxItems];
    int n = ReadGear(inv, items);
    Release(inv);
    int death = Level(player);
    if (n < 0) {
        g_ownedFail = true;
        g_ownedResult = "FAIL: could not read the gear containers";
        return;
    }
    logger::Info("ItemHelpTest: Death level {}, {} gear items", death, n);
    int scaling = 0, wrong = 0, missingLine = 0, strayLine = 0, withHelp = 0;
    std::string bad;
    for (int i = 0; i < n; ++i) {
        void* it = items[i].item;
        bool onLevelUp = false;
        bool sc = fixes::itemhelp::ScalesWithLevel(it, &onLevelUp);
        std::string cls = fixes::itemhelp::ItemClassName(it);
        std::string help = fixes::itemhelp::HelpText(it);
        bool hasLine = help.find(itemhelplogic::kScalingLabel) != std::string::npos;
        int level = Level(it);
        withHelp += !help.empty();
        logger::Info("ItemHelpTest: {:15s} {:45s} level {:2d}{}{}", items[i].bag, cls.empty() ? "?" : cls, level,
                     sc ? (onLevelUp ? "  SCALES (load + level up)" : "  SCALES (on load)") : "",
                     help.empty() ? "" : "  help: " + OneLine(help));
        if (sc) {
            ++scaling;
            if (level != death) {
                ++wrong;
                bad += " " + cls + " level " + std::to_string(level) + " (Death " + std::to_string(death) + ")";
            }
            if (!hasLine) {
                ++missingLine;
                bad += " " + cls + " without the scaling line";
            }
        } else if (hasLine) {
            ++strayLine;
            bad += " " + cls + " has the scaling line but is not on the list";
        }
    }
    char buf[200];
    std::snprintf(buf, sizeof buf, "%d gear items, %d with help, %d scaling (%d not at Death's level %d)", n, withHelp,
                  scaling, wrong, death);
    g_ownedFail = wrong || missingLine || strayLine;
    g_ownedSkip = !g_ownedFail && scaling == 0;
    g_ownedResult = std::string(g_ownedFail ? "FAIL: " : g_ownedSkip ? "SKIP: " : "PASS: ") + buf +
                    (g_ownedSkip ? "; no scaling item owned" : "") + (bad.empty() ? "" : ";" + bad);
}

void Finish(const std::string& other, bool otherFail, bool otherSkip) {
    bool fail = g_ownedFail || otherFail;
    bool skip = !fail && g_ownedSkip && otherSkip;
    logger::Info("ItemHelpTest: RESULT {} owned: {}; other screens: {}", fail ? "FAIL" : skip ? "SKIP" : "PASS",
                 g_ownedResult, other);
    g_step = Step::Done;
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    switch (g_step) {
        case Step::WaitGameplay:
            if (!g_steady.Update(fixes::gamestate::InGameplay() && Player(), now, 30, 2.0 + g_delay)) return;
            CheckOwned();
            if (g_wait <= 0) {
                Finish("SKIP (wait= not given)", false, true);
                return;
            }
            g_panelsBefore = fixes::itemhelp::OtherPanelShows();
            g_t = now;
            g_step = Step::WaitPanel;
            logger::Info("ItemHelpTest: open a merchant (or another item screen) and highlight an item with a special "
                         "ability or a scaling item; waiting {:.0f} s",
                         g_wait);
            return;
        case Step::WaitPanel: {
            std::string window;
            int shows = fixes::itemhelp::OtherPanelShows(&window);
            if (shows > g_panelsBefore) {
                logger::Info("ItemHelpTest: help text shown under the item rows in window {}", window);
                Finish("PASS: shown in " + window, false, false);
            } else if (now - g_t > g_wait) {
                Finish("SKIP: no other item screen showed it within " + std::to_string(static_cast<int>(g_wait)) + " s",
                       false, true);
            }
            return;
        }
        case Step::Done:
            return;
    }
}

void ParseOptions(const char* buf) {
    std::string s(buf);
    for (char& c : s)
        if (c == ';' || c == '\r') c = '\n';
    size_t p = 0;
    while (p < s.size()) {
        size_t e = s.find('\n', p);
        std::string line = s.substr(p, e == std::string::npos ? std::string::npos : e - p);
        p = e == std::string::npos ? s.size() : e + 1;
        while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.erase(line.begin());
        if (line.rfind("delay=", 0) == 0) {
            double d = std::atof(line.c_str() + 6);
            if (d >= 0 && d <= 600) g_delay = d;
        } else if (line.rfind("wait=", 0) == 0) {
            double d = std::atof(line.c_str() + 5);
            if (d >= 0 && d <= 900) g_wait = d;
        }
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_itemhelptest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    ParseOptions(buf);
    auto call = [](uintptr_t insn) -> uintptr_t {
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (uintptr_t s = memory::Resolve(patches::kInventoryFind)) g_getInventory = reinterpret_cast<HandleOut_t>(call(s + 7));
    if (!g_getPlayer || !g_getInventory) {
        logger::Info("ItemHelpTest: game functions missing (player {}, inventory {}); not run", g_getPlayer != nullptr,
                     g_getInventory != nullptr);
        return;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("ItemHelpTest: probe on (delay {:.0f} s, wait {:.0f} s)", g_delay, g_wait);
}
}  // namespace itemhelptest
