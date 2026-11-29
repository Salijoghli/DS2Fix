// Armor appearance test probe (see appearancetest.h).

#include "appearancetest.h"

#include <windows.h>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "appearancelist.h"
#include "config.h"
#include "fixes/appearance.h"
#include "fixes/appearancemenu.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "settings.h"
#include "timing.h"

namespace appearancetest {
namespace {
namespace al = appearancelist;
namespace ap = fixes::appearance;
namespace am = fixes::appearancemenu;

constexpr int kAttrCount = 128;      // Character attributes: ids 1..127 (the game's own range check)
constexpr int kStatsOffset = 0x3D0;  // Character: stats block; attribute id i at +0x14 + 4 * i
constexpr double kShotWait = 3.0, kApplyTimeout = 30.0;

using GetPlayer_t = void*(__fastcall*)(void*);
GetPlayer_t g_getPlayer = nullptr;

// Options from the flag file.
int g_slotOpt = al::kChest, g_weaponOpt = al::kPrimary;
std::wstring g_lookOpt, g_weaponLookOpt;
double g_delay = 0;
bool g_catalogOpt = true;  // catalog=0 skips the catalog phase

// Rounds: one armor slot, then one weapon slot.
constexpr int kRounds = 2;
int g_round = 0;
int g_skipped = 0;
std::string g_passText, g_skipText;

enum class Step { WaitGameplay, Setup, Shot1, WaitApplied, Shot2, WaitRestored, Shot3, Catalog, Done };
Step g_step = Step::WaitGameplay;
double g_t = 0;
timing::Sustain g_steady;
int g_slot = -1, g_look = -1;
ap::SlotState g_before;
int g_attrA[kAttrCount], g_attrB[kAttrCount];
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
    g_step = g_catalogOpt ? Step::Catalog : Step::Done;
    g_t = timing::Seconds();
}

// "SHOT <slot>_<what>" (e.g. chest_before): the session script takes a screenshot.
void Shot(const char* what) {
    std::string slot = al::kSlots[g_slot].label;
    std::string name;
    for (char c : slot) name += c == ' ' ? '_' : static_cast<char>(tolower(static_cast<unsigned char>(c)));
    logger::Info("AppearanceTest: SHOT {}_{}", name, what);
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

// Weapons: the new visual's StowInfo root nodes hang under Death's hand / back helper for the show state (the bug
// where a re-loaded weapon vanished: they stayed under the mesh's own parent).
void CheckPlaced(const ap::SlotState& s, const char* when) {
    if (!al::IsWeaponSlot(g_slot)) return;
    logger::Info("AppearanceTest: {}: show state {}, stow nodes {} of {} under the helper the state wants", when,
                 s.showState, s.stowNodesPlaced, s.stowNodes);
    if (s.stowNodes == 0) return;  // no StowInfo (the secondaries): nothing to place
    Check(s.stowNodesPlaced == s.stowNodes,
          std::string(when) + ": the weapon's nodes are in Death's hand / back helpers (attached and visible)");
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

// ---- Catalog phase: the "Appearance..." button opens the inventory with the catalog; each slot's grid is checked
// (Default first, Show my items last, the expected number of looks, every tile with an icon, the icons loaded), a look
// of an item the player doesn't hold is picked the way the player does (highlight + Accept) and must show on Death and
// be saved, then Default and the slot's original ini value are put back. Then with AnyLook off the grid must list held
// looks only, and "Show my items" must give the items back. "AppearanceTest: CATALOG RESULT PASS|FAIL|SKIP ...".
enum class CStep { Start, WaitInv, Slot, WaitGrid, Icons, Apply, WaitApplied, Revert, WaitReverted, WaitRestored,
                   Owned, WaitOwned, Back, WaitBack, Done };
CStep g_cstep = CStep::Start;
double g_ct = 0, g_cLog = 0;
int g_cslot = 0, g_clook = -1, g_cpicks = 0;
ap::SlotState g_cbefore;
std::wstring g_corig[al::kSlotCount];
int g_cfails = 0, g_cslotsDone = 0, g_capplied = 0;
std::string g_cfailText, g_cnotes;
constexpr int kMaxTiles = 128;
am::CatalogEntry g_tiles[kMaxTiles];

void CGo(CStep s, double now) {
    g_cstep = s;
    g_ct = now;
}

void CCheck(bool ok, const std::string& what) {
    logger::Info("AppearanceTest: catalog check {}: {}", ok ? "ok" : "FAILED", what);
    if (!ok) {
        ++g_cfails;
        g_cfailText += (g_cfailText.empty() ? "" : "; ") + what;
    }
}

std::string SlotName() { return al::kSlots[g_cslot].label; }

std::string SlotTag() {
    std::string out;
    for (char c : SlotName()) out += c == ' ' ? '_' : static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return out;
}

const settings::Setting* SettingFor(const wchar_t* key) {
    for (auto& s : settings::All())
        if (_wcsicmp(s.section, L"Appearance") == 0 && _wcsicmp(s.key, key) == 0) return &s;
    return nullptr;
}

void CFinish(const char* why = nullptr) {
    config::ClearOverride(L"Appearance", L"AnyLook");
    ap::Reload();
    if (why) CCheck(false, why);
    const char* verdict = g_cfails ? "FAIL" : (g_capplied == 0 && g_cslotsDone == 0) ? "SKIP" : "PASS";
    logger::Info("AppearanceTest: CATALOG RESULT {} {} slot grid(s) checked, {} look(s) applied and reverted{}{}",
                 verdict, g_cslotsDone, g_capplied, g_cfails ? ": " + g_cfailText : std::string(),
                 g_cnotes.empty() ? std::string() : " (" + g_cnotes + ")");
    g_cstep = CStep::Done;
    g_step = Step::Done;
}

int Tiles(bool& catalog) {
    int n = am::ReadCatalog(g_tiles, kMaxTiles, catalog);
    return n < 0 ? -1 : (n > kMaxTiles ? kMaxTiles : n);
}

int TileOf(int look, int n) {
    for (int i = 0; i < n; ++i)
        if (g_tiles[i].look == look) return i;
    return -1;
}

int ExpectedLooks(int slot) {  // with AnyLook on
    int count = 0;
    for (int i = 0; i < al::kLookCount; ++i)
        if (al::kLooks[i].visual[slot] && (!al::IsWeaponSlot(slot) || al::Fits(i, slot, ap::EquippedLook(slot)))) ++count;
    return count;
}

bool Shows(int slot, int look) {  // the slot's piece shows `look` (its own look for -1), loaded and on Death
    ap::SlotState s;
    if (!ap::Inspect(slot, s)) return false;
    bool which = look < 0 ? s.shownVisual == s.ownVisual : s.shownLook == look;
    return which && s.loadState == 2 && s.visual && s.mergeState != 0 && !s.pending;
}

void CatalogTick(double now) {
    if (g_cstep != CStep::Start && g_cstep != CStep::WaitInv && g_cstep != CStep::WaitBack && !am::CatalogOn())
        return CFinish("the catalog closed during the test (inventory closed?)");
    switch (g_cstep) {
        case CStep::Start:
            if (now - g_t < 2) return;
            for (int s = 0; s < al::kSlotCount; ++s) g_corig[s] = config::GetString(L"Appearance", al::kSlots[s].key);
            config::SetOverride(L"Appearance", L"AnyLook", L"1");  // memory only: every look in the grids
            ap::Reload();
            logger::Write("AppearanceTest: catalog: Appearance... (AnyLook on in memory); opening the inventory");
            am::OpenCatalog();
            g_cLog = now;
            return CGo(CStep::WaitInv, now);
        case CStep::WaitInv: {
            int slot = -1;
            if (am::CatalogShown(slot)) {
                logger::Info("AppearanceTest: catalog: shown ({} grid) after {:.1f} s", al::kSlots[slot].label, now - g_ct);
                g_cslot = 0;
                return CGo(CStep::Slot, now);
            }
            if (now - g_cLog > 10) {
                g_cLog = now;
                logger::Info("AppearanceTest: catalog: waiting for the inventory page (menu window '{}'; click "
                             "Inventory if the character menu opened on another page)",
                             fixes::gamestate::ActiveWindowName());
            }
            if (now - g_ct > 90) return CFinish("the catalog did not show within 90 s");
            return;
        }
        case CStep::Slot:
            if (g_cslot >= al::kSlotCount) return CGo(CStep::Owned, now);
            CCheck(am::ShowSlot(g_cslot), SlotName() + ": the category was switched");
            return CGo(CStep::WaitGrid, now);
        case CStep::WaitGrid: {
            int slot = -1;
            bool shown = am::CatalogShown(slot) && slot == g_cslot;
            if (!shown || now - g_ct < 0.5) {
                if (now - g_ct > 8) {
                    CCheck(false, SlotName() + ": the grid shows its catalog");
                    ++g_cslot;
                    return CGo(CStep::Slot, now);
                }
                return;
            }
            bool catalog = false;
            int n = Tiles(catalog);
            int looks = 0, noIcon = 0, dim = 0, current = 0;
            for (int i = 0; i < n; ++i) {
                if (g_tiles[i].look >= 0) ++looks;
                if (g_tiles[i].look >= 0 && !g_tiles[i].icon[0]) ++noIcon;
                dim += g_tiles[i].dim;
                current += g_tiles[i].current;
            }
            int expected = ExpectedLooks(g_cslot);
            logger::Info("AppearanceTest: catalog: {} grid: {} tiles ({} looks, expected {}; {} not held; first '{}' "
                         "icon '{}', second '{}' icon '{}')",
                         SlotName(), n, looks, expected, dim, n > 0 ? g_tiles[0].name : "", n > 0 ? g_tiles[0].icon : "",
                         n > 1 ? g_tiles[1].name : "", n > 1 ? g_tiles[1].icon : "");
            CCheck(catalog && n >= 2, SlotName() + ": the grid holds catalog tiles");
            CCheck(n >= 2 && g_tiles[0].look == -1 && g_tiles[n - 1].look == -2,
                   SlotName() + ": Default look first, Show my items last");
            CCheck(looks == expected, SlotName() + ": " + std::to_string(looks) + " looks listed, " +
                                          std::to_string(expected) + " expected (AnyLook on)");
            CCheck(noIcon == 0, SlotName() + ": every look tile has an icon (" + std::to_string(noIcon) + " without)");
            CCheck(current == 1, SlotName() + ": one tile carries the shown-look mark (" + std::to_string(current) + ")");
            ++g_cslotsDone;
            return CGo(CStep::Icons, now);
        }
        case CStep::Icons: {
            if (now - g_ct < 2.0) return;  // the tiles load their icons ("img://" + image)
            int checked = 0;
            int loaded = am::IconsLoaded(21, checked);
            logger::Info("AppearanceTest: catalog: {} grid: {} of {} visible tiles show a loaded icon", SlotName(), loaded,
                         checked);
            CCheck(checked > 0 && loaded == checked, SlotName() + ": the tiles' icons loaded (" + std::to_string(loaded) +
                                                         "/" + std::to_string(checked) + ")");
            logger::Info("AppearanceTest: SHOT catalog_{}", SlotTag());
            return CGo(CStep::Apply, now);
        }
        case CStep::Apply: {
            if (now - g_ct < kShotWait) return;
            bool have = ap::Inspect(g_cslot, g_cbefore) && g_cbefore.loadState == 2 && g_cbefore.visual;
            bool catalog = false;
            int n = Tiles(catalog);
            int pick = -1;
            for (int pass = 0; pass < 2 && pick < 0 && have; ++pass)
                for (int i = 0; i < n && pick < 0; ++i) {
                    int look = g_tiles[i].look;
                    if (look < 0 || look == g_cbefore.shownLook || look == g_cbefore.ownLook) continue;
                    if (pass == 0 && (!g_tiles[i].dim || ap::Owned(g_cslot, look))) continue;  // not held first
                    pick = i;
                }
            if (pick < 0) {
                std::string why = have ? "no other look to pick" : "nothing loaded equipped";
                logger::Info("AppearanceTest: catalog: {}: apply skipped ({})", SlotName(), why);
                g_cnotes += (g_cnotes.empty() ? "" : "; ") + SlotName() + ": apply skipped, " + why;
                ++g_cslot;
                return CGo(CStep::Slot, now);
            }
            g_clook = g_tiles[pick].look;
            g_cpicks = am::CatalogPicks();
            logger::Info("AppearanceTest: catalog: {}: picking tile {} '{}' ({}held; slot shows {}, own {})", SlotName(),
                         pick, g_tiles[pick].name, ap::Owned(g_cslot, g_clook) ? "" : "not ",
                         LookName(g_cbefore.shownLook), LookName(g_cbefore.ownLook));
            CCheck(am::PickEntry(pick), SlotName() + ": the tile was highlighted and Accept pressed");
            return CGo(CStep::WaitApplied, now);
        }
        case CStep::WaitApplied: {
            bool applied = Shows(g_cslot, g_clook);
            if (!applied && now - g_ct < kApplyTimeout) return;
            ap::SlotState s;
            if (ap::Inspect(g_cslot, s)) {
                g_slot = g_cslot;  // LogState names g_slot
                LogState("catalog after", s);
            }
            std::wstring ini = config::GetString(L"Appearance", al::kSlots[g_cslot].key);
            CCheck(am::CatalogPicks() > g_cpicks, SlotName() + ": the pick went through the catalog");
            CCheck(applied, SlotName() + ": Death shows " + LookName(g_clook) + " (after " +
                                std::to_string(static_cast<int>(now - g_ct)) + " s)");
            CCheck(_wcsicmp(ini.c_str(), al::kLooks[g_clook].label) == 0,
                   SlotName() + ": saved in DS2Fix.ini (" + Narrow(ini.c_str()) + ")");
            CCheck(s.item == g_cbefore.item && s.modifiers == g_cbefore.modifiers,
                   SlotName() + ": the same item and stats stay equipped");
            bool catalog = false;
            int n = Tiles(catalog);
            int t = TileOf(g_clook, n);
            CCheck(t >= 0 && g_tiles[t].current, SlotName() + ": the picked tile carries the shown-look mark now");
            logger::Info("AppearanceTest: SHOT catalog_{}_look", SlotTag());
            if (applied) ++g_capplied;
            return CGo(CStep::Revert, now);
        }
        case CStep::Revert: {
            if (now - g_ct < kShotWait) return;
            bool catalog = false;
            int n = Tiles(catalog);
            int def = TileOf(-1, n);
            g_cpicks = am::CatalogPicks();
            CCheck(def >= 0 && am::PickEntry(def), SlotName() + ": Default look picked");
            return CGo(CStep::WaitReverted, now);
        }
        case CStep::WaitReverted: {
            bool back = Shows(g_cslot, -1);
            if (!back && now - g_ct < kApplyTimeout) return;
            std::wstring ini = config::GetString(L"Appearance", al::kSlots[g_cslot].key);
            CCheck(back, SlotName() + ": Default look: Death shows the item's own look");
            CCheck(_wcsicmp(ini.c_str(), al::kDefault) == 0, SlotName() + ": Default saved (" + Narrow(ini.c_str()) + ")");
            const std::wstring& orig = g_corig[g_cslot];
            if (!orig.empty() && _wcsicmp(orig.c_str(), al::kDefault) != 0) {
                if (const settings::Setting* st = SettingFor(al::kSlots[g_cslot].key)) {
                    settings::Value v;
                    v.text = orig;
                    settings::Write(*st, v);
                }
                logger::Info("AppearanceTest: catalog: {}: the ini's value '{}' written back", SlotName(),
                             Narrow(orig.c_str()));
                return CGo(CStep::WaitRestored, now);
            }
            ++g_cslot;
            return CGo(CStep::Slot, now);
        }
        case CStep::WaitRestored: {
            ap::SlotState s;
            bool back = ap::Inspect(g_cslot, s) && s.shownVisual == g_cbefore.shownVisual && s.loadState == 2 && !s.pending;
            if (!back && now - g_ct < kApplyTimeout) return;
            CCheck(back, SlotName() + ": the look from before the test shows again");
            ++g_cslot;
            return CGo(CStep::Slot, now);
        }
        case CStep::Owned:
            config::SetOverride(L"Appearance", L"AnyLook", L"0");
            ap::Reload();
            logger::Write("AppearanceTest: catalog: AnyLook off (in memory); Body Armor grid again");
            CCheck(am::ShowSlot(al::kChest), "owned only: the category was switched");
            return CGo(CStep::WaitOwned, now);
        case CStep::WaitOwned: {
            int slot = -1;
            if ((!am::CatalogShown(slot) || slot != al::kChest || now - g_ct < 1.0) && now - g_ct < 8) return;
            bool catalog = false;
            int n = Tiles(catalog);
            int looks = 0, foreign = 0;
            for (int i = 0; i < n; ++i) {
                if (g_tiles[i].look < 0) continue;
                ++looks;
                if (!ap::Owned(al::kChest, g_tiles[i].look) && !g_tiles[i].current) ++foreign;
            }
            logger::Info("AppearanceTest: catalog: owned only: Body Armor grid {} tiles, {} looks, {} not held", n, looks,
                         foreign);
            CCheck(catalog && n >= 2 && foreign == 0, "owned only: the grid lists looks of held items only");
            return CGo(CStep::Back, now);
        }
        case CStep::Back: {
            if (now - g_ct < 1.0) return;
            bool catalog = false;
            int n = Tiles(catalog);
            int back = TileOf(-2, n);
            CCheck(back >= 0 && am::PickEntry(back), "Show my items picked");
            return CGo(CStep::WaitBack, now);
        }
        case CStep::WaitBack: {
            bool catalog = true;
            int n = Tiles(catalog);
            bool items = n >= 0 && !catalog && !am::CatalogOn();
            if (!items && now - g_ct < 5) return;
            CCheck(items, "Show my items: the grid shows the items again");
            logger::Info("AppearanceTest: SHOT catalog_items");
            return CFinish();
        }
        case CStep::Done:
            return;
    }
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    switch (g_step) {
        case Step::WaitGameplay:
            if (!g_steady.Update(fixes::gamestate::InGameplay() && Player(), now, 30, 2.0 + g_delay)) return;
            Go(Step::Setup, now);
            return;
        case Step::Setup: {
            bool weapon = g_round == 1;
            // The asked slot first, then the others of the same kind (armor / weapon) with a loaded piece.
            int first = weapon ? (al::IsWeaponSlot(g_weaponOpt) ? g_weaponOpt : al::kPrimary)
                               : (al::IsWeaponSlot(g_slotOpt) ? al::kChest : g_slotOpt);
            int count = weapon ? 2 : al::kArmorSlots, base = weapon ? al::kPrimary : 0;
            const std::wstring& lookOpt = weapon ? g_weaponLookOpt : g_lookOpt;
            ap::SlotState s;
            g_slot = -1;
            for (int k = 0; k < count && g_slot < 0; ++k) {
                int slot = base + (first - base + k) % count;
                if (ap::Inspect(slot, s) && s.loadState == 2 && s.visual) g_slot = slot;
            }
            auto skip = [&](const std::string& why) {
                logger::Info("AppearanceTest: {} round SKIP: {}", weapon ? "weapon" : "armor", why);
                ++g_skipped;
                g_skipText += (g_skipText.empty() ? "" : "; ") + std::string(weapon ? "weapon: " : "armor: ") + why;
                if (++g_round < kRounds) return Go(Step::Setup, now);
                if (g_skipped == kRounds) return Finish("SKIP", g_skipText);
                Finish(g_fails ? "FAIL" : "PASS", (g_fails ? g_failText : g_passText) + " (skipped: " + g_skipText + ")");
            };
            if (g_slot < 0)
                return skip(weapon ? "no loaded weapon equipped (or appearance not installed)"
                                   : "no loaded armor piece equipped (or appearance not installed)");
            ap::Inspect(g_slot, g_before);
            g_look = lookOpt.empty() ? -1 : al::LookByLabel(lookOpt);
            if (!lookOpt.empty() && !al::Fits(g_look, g_slot, g_before.ownLook))
                logger::Info("AppearanceTest: look '{}' doesn't fit {}; picking one", Narrow(lookOpt.c_str()),
                             al::kSlots[g_slot].label);
            if (!al::Fits(g_look, g_slot, g_before.ownLook) || g_look == g_before.shownLook) {
                g_look = -1;
                for (int i = 0; i < al::kLookCount && g_look < 0; ++i)
                    if (al::Fits(i, g_slot, g_before.ownLook) && i != g_before.ownLook && i != g_before.shownLook)
                        g_look = i;
            }
            if (g_look < 0)
                return skip(g_before.ownLook < 0 ? "the equipped item's look is not in DS2Fix's list"
                                                 : "no other look for the slot");
            g_haveAttrs = ReadAttrs(g_attrA);
            logger::Info("AppearanceTest: slot {}, override look {} ({}); [Appearance] {} in the ini = '{}'",
                         al::kSlots[g_slot].label, LookName(g_look), al::kLooks[g_look].visual[g_slot],
                         al::kSlots[g_slot].label, Narrow(config::GetString(L"Appearance", al::kSlots[g_slot].key).c_str()));
            LogState("before", g_before);
            Shot("before");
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
                CheckPlaced(s, "after");
                Check(s.ownVisual == g_before.ownVisual, "after: the description's own Visual name is back in place");
                void* asset = ap::AssetFor(s.item, s.shownVisual);
                void* ownAsset = ap::AssetFor(s.item, s.ownVisual);
                logger::Info("AppearanceTest: assets: override {} {}, own {} {}", al::kLooks[g_look].visual[g_slot], asset,
                             g_before.shownLook >= 0 ? al::kLooks[g_before.shownLook].visual[g_slot] : "?", ownAsset);
                Check(asset != nullptr && asset != ownAsset, "after: the override's visual asset is loaded (and not the own one)");
            }
            int attrs[kAttrCount];
            if (g_haveAttrs && ReadAttrs(attrs)) CheckAttrs(attrs, "after");
            Shot("after");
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
            if (have) CheckPlaced(s, "restored");
            if (have) CheckSamePiece(s, "restored");
            int attrs[kAttrCount];
            if (g_haveAttrs && ReadAttrs(attrs)) CheckAttrs(attrs, "restored");
            Shot("restored");
            Go(Step::Shot3, now);
            return;
        }
        case Step::Shot3:
            if (now - g_t < kShotWait) return;
            g_passText += (g_passText.empty() ? "" : "; ") + std::string(al::kSlots[g_slot].label) + " showed " +
                          LookName(g_look) + " and went back, same item and stats";
            if (++g_round < kRounds) return Go(Step::Setup, now);
            Finish(g_fails ? "FAIL" : "PASS",
                   (g_fails ? g_failText : g_passText) + (g_skipText.empty() ? "" : " (skipped: " + g_skipText + ")"));
            return;
        case Step::Catalog:
            return CatalogTick(now);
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
        } else if (line.rfind("weapon=", 0) == 0) {
            std::string v = line.substr(7);
            for (int s = al::kPrimary; s <= al::kSecondary; ++s)
                if (_stricmp(v.c_str(), al::kSlots[s].label) == 0 || _stricmp(v.c_str(), Narrow(al::kSlots[s].key).c_str()) == 0)
                    g_weaponOpt = s;
        } else if (line.rfind("weaponlook=", 0) == 0) {
            std::string v = line.substr(11);
            g_weaponLookOpt.assign(v.begin(), v.end());
        } else if (line.rfind("look=", 0) == 0) {
            std::string v = line.substr(5);
            g_lookOpt.assign(v.begin(), v.end());
        } else if (line.rfind("catalog=", 0) == 0) {
            g_catalogOpt = line.substr(8) != "0";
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
    logger::Info("AppearanceTest: probe on (slot {}, look '{}'; weapon {}, look '{}'; catalog {}; delay {:.0f} s)",
                 al::kSlots[g_slotOpt].label, g_lookOpt.empty() ? std::string("auto") : Narrow(g_lookOpt.c_str()),
                 al::kSlots[g_weaponOpt].label, g_weaponLookOpt.empty() ? std::string("auto") : Narrow(g_weaponLookOpt.c_str()),
                 g_catalogOpt ? "on" : "off", g_delay);
}
}  // namespace appearancetest
