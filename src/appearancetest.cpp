// Armor appearance test probe (see appearancetest.h).

#include "appearancetest.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "appearancelist.h"
#include "config.h"
#include "fixes/appearance.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace appearancetest {
namespace {
namespace al = appearancelist;
namespace ap = fixes::appearance;

constexpr int kAttrCount = 128;      // Character attributes: ids 1..127 (the game's own range check)
constexpr int kStatsOffset = 0x3D0;  // Character: stats block; attribute id i at +0x14 + 4 * i
constexpr double kShotWait = 3.0, kApplyTimeout = 30.0;

using GetPlayer_t = void*(__fastcall*)(void*);
GetPlayer_t g_getPlayer = nullptr;

// Options from the flag file.
int g_slotOpt = al::kChest;
std::wstring g_lookOpt;
double g_delay = 0;

enum class Step { WaitGameplay, Shot1, WaitApplied, Shot2, WaitRestored, Shot3, Done };
Step g_step = Step::WaitGameplay;
double g_t = 0;
timing::Sustain g_steady;
int g_slot = -1, g_look = -1;
ap::SlotState g_before;
int g_attrA[kAttrCount], g_attrB[kAttrCount], g_attrC[kAttrCount];
bool g_haveAttrs = false;
int g_fails = 0;
std::string g_failText;

void* Player() {
    __try {
        return g_getPlayer ? g_getPlayer(nullptr) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool ReadAttrs(int (&out)[kAttrCount]) {
    void* p = Player();
    if (!p) return false;
    __try {
        auto* stats = *reinterpret_cast<char**>(static_cast<char*>(p) + kStatsOffset);
        if (!stats) return false;
        for (int i = 0; i < kAttrCount; ++i) out[i] = i == 0 ? 0 : *reinterpret_cast<int*>(stats + 0x14 + 4 * i);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::string Narrow(const wchar_t* w) {
    std::string s;
    for (; w && *w; ++w) s += *w < 128 ? static_cast<char>(*w) : '?';
    return s;
}

std::string LookName(int look) { return look >= 0 && look < al::kLookCount ? Narrow(al::kLooks[look].label) : "own/unknown"; }

void LogState(const char* when, const ap::SlotState& s) {
    logger::Info("AppearanceTest: {}: {} '{}' item {} desc {} visual {} load state {} merge state {} modifiers {} x{}, "
                 "own look {} ({:#x}), shows {} ({:#x}){}",
                 when, al::kSlots[g_slot].label, s.name, s.item, s.desc, s.visual, s.loadState, s.mergeState, s.modifiers,
                 s.modifierCount, LookName(s.ownLook), s.ownVisual, LookName(s.shownLook), s.shownVisual,
                 s.pending ? ", re-load running" : "");
}

void Check(bool ok, const std::string& what) {
    logger::Info("AppearanceTest: check {}: {}", ok ? "ok" : "FAILED", what);
    if (!ok) {
        ++g_fails;
        if (!g_failText.empty()) g_failText += "; ";
        g_failText += what;
    }
}

void Finish(const char* verdict, const std::string& why) {
    logger::Info("AppearanceTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

void Go(Step s, double now) {
    g_step = s;
    g_t = now;
}

// The ini's own value for the slot counts again (the test's override dropped).
void DropOverride() {
    config::ClearOverride(L"Appearance", al::kSlots[g_slot].key);
    ap::Reload();
}

// Same piece, still equipped; logs and counts what differs.
void CheckSamePiece(const ap::SlotState& now, const char* when) {
    Check(now.item == g_before.item, std::string(when) + ": the same piece is equipped in the slot");
    Check(now.desc == g_before.desc, std::string(when) + ": its description is the same");
    Check(now.modifiers == g_before.modifiers && now.modifierCount == g_before.modifierCount,
          std::string(when) + ": its modifiers (stats) are the same");
}

void CheckAttrs(const int (&now)[kAttrCount], const char* when) {
    if (!g_haveAttrs) return;
    std::string diff;
    int ignored = 0;
    for (int i = 1; i < kAttrCount; ++i) {
        if (g_attrA[i] != g_attrB[i]) {  // changes by itself
            ++ignored;
            continue;
        }
        if (now[i] != g_attrB[i]) {
            char buf[48];
            std::snprintf(buf, sizeof buf, " %d:%d->%d", i, g_attrB[i], now[i]);
            diff += buf;
        }
    }
    Check(diff.empty(), std::string(when) + ": Death's attributes unchanged" +
                            (diff.empty() ? "" : " (changed:" + diff + ")") +
                            (ignored ? " (" + std::to_string(ignored) + " ids that change by themselves ignored)" : ""));
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    switch (g_step) {
        case Step::WaitGameplay: {
            if (!g_steady.Update(fixes::gamestate::InGameplay() && Player(), now, 30, 2.0 + g_delay)) return;
            ap::SlotState s;
            for (int k = 0; k < al::kSlotCount && g_slot < 0; ++k) {
                int slot = (g_slotOpt + k) % al::kSlotCount;
                if (ap::Inspect(slot, s) && s.loadState == 2 && s.visual) g_slot = slot;
            }
            if (g_slot < 0) return Finish("SKIP", "no loaded armor piece equipped (or appearance not installed)");
            ap::Inspect(g_slot, g_before);
            g_look = g_lookOpt.empty() ? -1 : al::LookByLabel(g_lookOpt);
            if (!g_lookOpt.empty() && (g_look < 0 || !al::kLooks[g_look].visual[g_slot]))
                logger::Info("AppearanceTest: look '{}' has no piece for {}; picking one", Narrow(g_lookOpt.c_str()),
                             al::kSlots[g_slot].label);
            if (g_look < 0 || !al::kLooks[g_look].visual[g_slot] || g_look == g_before.shownLook) {
                g_look = -1;
                for (int i = 0; i < al::kLookCount && g_look < 0; ++i)
                    if (al::kLooks[i].visual[g_slot] && i != g_before.ownLook && i != g_before.shownLook) g_look = i;
            }
            if (g_look < 0) return Finish("SKIP", "no other look for the slot");
            g_haveAttrs = ReadAttrs(g_attrA);
            logger::Info("AppearanceTest: slot {}, override look {} ({}); [Appearance] {} in the ini = '{}'",
                         al::kSlots[g_slot].label, LookName(g_look), al::kLooks[g_look].visual[g_slot],
                         al::kSlots[g_slot].label, Narrow(config::GetString(L"Appearance", al::kSlots[g_slot].key).c_str()));
            LogState("before", g_before);
            logger::Info("AppearanceTest: SHOT before");
            Go(Step::Shot1, now);
            return;
        }
        case Step::Shot1:
            if (now - g_t < kShotWait) return;
            if (g_haveAttrs) g_haveAttrs = ReadAttrs(g_attrB);  // second snapshot: ids that change by themselves
            {
                std::wstring label = al::kLooks[g_look].label;
                config::SetOverride(L"Appearance", al::kSlots[g_slot].key, label);  // memory only, never written
                ap::Reload();
            }
            logger::Info("AppearanceTest: override set (in memory): {} = {}", al::kSlots[g_slot].label, LookName(g_look));
            Go(Step::WaitApplied, now);
            return;
        case Step::WaitApplied: {
            ap::SlotState s;
            bool have = ap::Inspect(g_slot, s);
            bool applied = have && s.shownLook == g_look && s.loadState == 2 && s.visual && s.mergeState != 0 && !s.pending;
            if (!applied && now - g_t < kApplyTimeout) return;
            if (have) LogState("after", s);
            logger::Info("AppearanceTest: {} after {:.1f} s", applied ? "look applied" : "look NOT applied", now - g_t);
            Check(applied, "the piece shows the override look (visual created from its Visual name, merged into Death)");
            if (have) {
                CheckSamePiece(s, "after");
                Check(s.visual != g_before.visual, "after: the piece has a new visual object");
                Check(s.ownVisual == g_before.ownVisual, "after: the description's own Visual name is back in place");
                void* asset = ap::AssetFor(s.item, s.shownVisual);
                void* ownAsset = ap::AssetFor(s.item, s.ownVisual);
                logger::Info("AppearanceTest: assets: override {} {}, own {} {}", al::kLooks[g_look].visual[g_slot], asset,
                             g_before.shownLook >= 0 ? al::kLooks[g_before.shownLook].visual[g_slot] : "?", ownAsset);
                Check(asset != nullptr && asset != ownAsset, "after: the override's visual asset is loaded (and not the own one)");
            }
            int attrs[kAttrCount];
            if (g_haveAttrs && ReadAttrs(attrs)) CheckAttrs(attrs, "after");
            logger::Info("AppearanceTest: SHOT after");
            Go(Step::Shot2, now);
            return;
        }
        case Step::Shot2:
            if (now - g_t < kShotWait) return;
            DropOverride();
            logger::Info("AppearanceTest: override dropped; {} = '{}' from the ini again", al::kSlots[g_slot].label,
                         Narrow(config::GetString(L"Appearance", al::kSlots[g_slot].key).c_str()));
            Go(Step::WaitRestored, now);
            return;
        case Step::WaitRestored: {
            ap::SlotState s;
            bool have = ap::Inspect(g_slot, s);
            bool back = have && s.shownVisual == g_before.shownVisual && s.loadState == 2 && s.visual &&
                        s.mergeState != 0 && !s.pending;
            if (!back && now - g_t < kApplyTimeout) return;
            if (have) LogState("restored", s);
            Check(back, "restored: the piece shows the look it had before");
            if (have) CheckSamePiece(s, "restored");
            int attrs[kAttrCount];
            if (g_haveAttrs && ReadAttrs(attrs)) CheckAttrs(attrs, "restored");
            logger::Info("AppearanceTest: SHOT restored");
            Go(Step::Shot3, now);
            return;
        }
        case Step::Shot3:
            if (now - g_t < kShotWait) return;
            Finish(g_fails ? "FAIL" : "PASS", g_fails ? g_failText : std::string(al::kSlots[g_slot].label) + " showed " +
                                                                       LookName(g_look) + " and went back, same piece and stats");
            return;
        default:
            return;
    }
}

void ParseOptions(const std::string& text) {
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find_first_of("\r\n;", pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        while (!line.empty() && (line.back() == ' ' || line.back() == '\t')) line.pop_back();
        while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.erase(line.begin());
        if (line.rfind("slot=", 0) == 0) {
            std::string v = line.substr(5);
            for (int s = 0; s < al::kSlotCount; ++s)
                if (_stricmp(v.c_str(), al::kSlots[s].label) == 0) g_slotOpt = s;
        } else if (line.rfind("look=", 0) == 0) {
            std::string v = line.substr(5);
            g_lookOpt.assign(v.begin(), v.end());
        } else if (line.rfind("delay=", 0) == 0) {
            double d = std::atof(line.c_str() + 6);
            if (d >= 0 && d <= 600) g_delay = d;
        }
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_appearancetest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[512]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    ParseOptions(buf);
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("AppearanceTest: probe on (slot {}, look '{}', delay {:.0f} s)", al::kSlots[g_slotOpt].label,
                 g_lookOpt.empty() ? std::string("auto") : Narrow(g_lookOpt.c_str()), g_delay);
}
}  // namespace appearancetest
