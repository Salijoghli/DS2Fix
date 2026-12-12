// Possessed weapons' tile frames in the possessed red (see possessedframe.h; decisions in possessedframelogic.h;
// docs/development.md, "Possessed tile frames").
//
// The tiles are SH_CLIK_Library's InventorySlot (sprite 253): loadFrom(data) -> updateAfterStateChange ->
// m_Frame / m_HL / m_Equipped.gotoAndStop(data.rarity + 2). m_Frame (ui_IconFrameMC, sprite 251) has one shape per
// rarity frame, all cut from one texture; frame 7 ("possessed") is a pale grey-green of its own. The movie
// gives DS2Fix no call when a tile changes its item: the CLIK lists hand their renderers new data on scrolling,
// re-sorting and every refresh inside ActionScript. So every draw of an item tile screen reads each tile's
// m_Frame._currentframe (one read per tile of the lists shown) and only acts when it changed against what DS2Fix
// did to that tile: frame 7 -> its m_Frame gets the red colour transform (`_root.ds2PossRed`, multipliers only, so
// the texture's shading stays) and m_Equipped its own (`_root.ds2PossRedEq`: offsets onto its flat orange), another
// frame -> the plain transform again. The tile's clips are placed once by the slot's timeline and never moved again
// by it, so the transform stays until DS2Fix changes it. A tile DS2Fix tinted carries m_Frame.ds2Red = true; after a
// window switch (the same movie may come back) a tile's state is read from that marker before anything is done.
//
// Screens (the tile lists, their gate, and how many renderers):
//   inventory movie (itemhelp::InventoryRoot, ui_inventory/CharacterMenu_Inventory):
//     grid      _root.m_PageMC.m_ItemSelection.m_Inventory.m_InventoryListRenderer1..21.m_Slot (m_ItemSelection shown)
//     overview  _root.m_PageMC.m_CategoryList.m_Renderer1..8.m_Slot (equipped item per category; m_CategoryList shown)
//     sacrifice _root.m_FeedableInventory.m_InventoryListRenderer1..21.m_Slot (the possessed weapon's feed list)
//   merchant movie (shop::MerchantRoot, ui_merchant/MerchantMenu: merchants, Vulgrim, trainers):
//     rows      _root.m_PageMC.m_Renderer1..N.m_Item (MerchantListItemRenderer; 4 in the SWF)
// Not covered: the HUD's gear icons (HudActiveGear / hudcanvas draw their own frame clip, not InventorySlot).

#include "fixes/possessedframe.h"

#include <windows.h>
#include <atomic>
#include <cmath>
#include <format>
#include <string>
#include <vector>

#include "diag/perf.h"
#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "fixes/itemhelp.h"
#include "fixes/shop.h"
#include "gfx.h"
#include "itemhelplogic.h"
#include "log.h"
#include "possessedframelogic.h"

namespace fixes::possessedframe {
namespace {
namespace pl = possessedframelogic;

constexpr const char* kRedCt = "_root.ds2PossRed";      // m_Frame's red ColorTransform, kept in the movie
constexpr const char* kEqCt = "_root.ds2PossRedEq";     // m_Equipped's
constexpr const char* kPlainCt = "_root.ds2PossPlain";  // identity
constexpr int kMaxTiles = 32;

struct ListDef {
    const char* name;
    const char* gate;  // a _visible to check first (nullptr: always)
    const char* base;
    const char* prefix;
    const char* slot;
    int count;
};
constexpr ListDef kInventoryLists[] = {
    {"grid", "_root.m_PageMC.m_ItemSelection._visible", "_root.m_PageMC.m_ItemSelection.m_Inventory",
     "m_InventoryListRenderer", "m_Slot", 21},
    {"overview", "_root.m_PageMC.m_CategoryList._visible", "_root.m_PageMC.m_CategoryList", "m_Renderer", "m_Slot", 8},
    {"sacrifice", "_root.m_FeedableInventory._visible", "_root.m_FeedableInventory", "m_InventoryListRenderer",
     "m_Slot", 21},
};
constexpr ListDef kMerchantLists[] = {
    {"merchant", nullptr, "_root.m_PageMC", "m_Renderer", "m_Item", 16},
};

// Paths built once (no allocation per draw).
struct ListPaths {
    const ListDef* def = nullptr;
    std::vector<std::string> slot;   // "<base>.<prefix><i>.<slot>"
    std::vector<std::string> frame;  // slot + ".m_Frame._currentframe"
};
std::vector<ListPaths> Build(const ListDef* defs, size_t n) {
    std::vector<ListPaths> out;
    for (size_t k = 0; k < n; ++k) {
        ListPaths lp;
        lp.def = &defs[k];
        for (int i = 1; i <= defs[k].count && i <= kMaxTiles; ++i) {
            lp.slot.push_back(std::format("{}.{}{}.{}", defs[k].base, defs[k].prefix, i, defs[k].slot));
            lp.frame.push_back(lp.slot.back() + ".m_Frame._currentframe");
        }
        out.push_back(std::move(lp));
    }
    return out;
}

std::atomic<DWORD> g_gameThread{0};
std::atomic<bool> g_on{true};
// The dev toolkit's live frame transform (possct=): replaces pl::FrameCt until the game closes. Game thread only.
bool g_devCt = false;
pl::Ct g_devFrame;
int g_ctGen = 0;  // bumped by possct=: transforms rebuilt, red tiles tinted again
std::vector<ListPaths> g_inv, g_merchant;

struct Screen {
    void* root = nullptr;
    int serial = -1;
    bool ctReady = false, ctFailed = false;
    int ctGen = 0;
    pl::State st[3][kMaxTiles];
    int64_t ticks = 0, maxTicks = 0;
    int draws = 0;
    const char* name = "";
    Screen() {
        for (auto& l : st)
            for (auto& t : l) t = pl::State::Unknown;
    }
};
Screen g_s;
Stats g_stats;
int g_summaryLogs = 0, g_tintLogs = 0;
bool g_readBack = false;

void ResetStates() {
    for (auto& l : g_s.st)
        for (auto& t : l) t = pl::State::Unknown;
}

double Us(int64_t ticks) {
    static int64_t freq = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return static_cast<int64_t>(f.QuadPart);
    }();
    return freq ? ticks * 1e6 / static_cast<double>(freq) : 0;
}

void Summary() {
    if (!g_s.root || g_s.draws == 0) return;
    g_stats.draws = g_s.draws;
    g_stats.avgUs = Us(g_s.ticks) / g_s.draws;
    g_stats.maxUs = Us(g_s.maxTicks);
    if (g_summaryLogs < 12) {
        ++g_summaryLogs;
        logger::Info("PossessedFrame: {} closed: {} draws, {:.1f} us per draw (max {:.1f}); {} frames tinted, {} given back "
                     "so far",
                     g_s.name, g_s.draws, g_stats.avgUs, g_stats.maxUs, g_stats.tinted, g_stats.cleared);
    }
}

pl::Ct FrameCt() {
    return g_devCt ? g_devFrame : pl::FrameCt(pl::ParseHex(itemhelplogic::PossessedNameColour()));
}

// The three ColorTransform objects, made once per movie from a copy of _root's (transform.colorTransform hands a new
// object), as worldmap's legend tint does.
bool MakeTransforms(void* root) {
    pl::Rgb target = pl::ParseHex(itemhelplogic::PossessedNameColour());
    const pl::Ct cts[3] = {FrameCt(), pl::EquippedCt(target), pl::Ct{}};
    const char* names[3] = {kRedCt, kEqCt, kPlainCt};
    for (int k = 0; k < 3; ++k) {
        std::string dst = names[k];
        gfx::Value ct;
        bool ok = gfx::GetValue(root, "_root.transform.colorTransform", ct) && (ct.type & 0x8F) >= 8 &&
                  gfx::SetValue(root, dst.c_str(), ct);
        gfx::ReleaseValue(ct);
        if (!ok) return false;
        const pl::Ct& c = cts[k];
        gfx::SetNumber(root, (dst + ".redMultiplier").c_str(), c.mult.r);
        gfx::SetNumber(root, (dst + ".greenMultiplier").c_str(), c.mult.g);
        gfx::SetNumber(root, (dst + ".blueMultiplier").c_str(), c.mult.b);
        gfx::SetNumber(root, (dst + ".alphaMultiplier").c_str(), 1.0);
        gfx::SetNumber(root, (dst + ".redOffset").c_str(), c.off.r);
        gfx::SetNumber(root, (dst + ".greenOffset").c_str(), c.off.g);
        gfx::SetNumber(root, (dst + ".blueOffset").c_str(), c.off.b);
        gfx::SetNumber(root, (dst + ".alphaOffset").c_str(), 0.0);
    }
    const pl::Ct& f = cts[0];
    double g = -1;
    bool ok = gfx::GetNumber(root, (std::string(kRedCt) + ".greenMultiplier").c_str(), g) && std::abs(g - f.mult.g) < 0.01;
    static int logs = 0;
    if (logs < 8 || !ok) {
        ++logs;
        logger::Info("PossessedFrame: colour transform {}{} (frame: multipliers {:.2f} {:.2f} {:.2f}, offsets {:.0f} {:.0f} "
                     "{:.0f}; equipped border: offsets to the names' red {})",
                     ok ? "ready" : "FAILED (frames left as the game draws them)", g_devCt ? " (dev possct)" : "",
                     f.mult.r, f.mult.g, f.mult.b, f.off.r, f.off.g, f.off.b, itemhelplogic::PossessedNameColour());
    }
    return ok;
}

bool SetTint(void* root, const std::string& slot, bool red) {
    gfx::Value ct, eq;
    if (!gfx::GetValue(root, red ? kRedCt : kPlainCt, ct)) return false;
    bool ok = gfx::SetValue(root, (slot + ".m_Frame.transform.colorTransform").c_str(), ct);
    if (gfx::GetValue(root, red ? kEqCt : kPlainCt, eq)) {
        gfx::SetValue(root, (slot + ".m_Equipped.transform.colorTransform").c_str(), eq);
        gfx::ReleaseValue(eq);
    }
    gfx::ReleaseValue(ct);
    gfx::SetBool(root, (slot + ".m_Frame.ds2Red").c_str(), red);
    if (ok && red && !g_readBack) {
        g_readBack = true;
        double g = -1;
        gfx::GetNumber(root, (slot + ".m_Frame.transform.colorTransform.greenMultiplier").c_str(), g);
        logger::Info("PossessedFrame: first red frame {} (its greenMultiplier reads {:.2f})", slot, g);
    }
    return ok;
}

void DoList(void* root, const ListPaths& lp, pl::State* st, bool on, int& possessed, int& red) {
    if (lp.def->gate) {
        double vis = 0;
        if (!gfx::GetNumber(root, lp.def->gate, vis) || vis == 0) return;
    }
    for (size_t i = 0; i < lp.frame.size(); ++i) {
        double f = 0;
        if (!gfx::GetNumber(root, lp.frame[i].c_str(), f)) break;  // renderers are numbered without gaps
        int frame = static_cast<int>(f);
        if (st[i] == pl::State::Unknown) {
            double mark = 0;
            st[i] = gfx::GetNumber(root, (lp.slot[i] + ".m_Frame.ds2Red").c_str(), mark) && mark != 0 ? pl::State::Red
                                                                                                       : pl::State::Plain;
        }
        if (frame == pl::kPossessedFrame) ++possessed;
        pl::Act a = pl::Decide(frame, st[i], on);
        if (a != pl::Act::None) {
            bool tint = a == pl::Act::Tint;
            if (SetTint(root, lp.slot[i], tint)) {
                st[i] = tint ? pl::State::Red : pl::State::Plain;
                (tint ? g_stats.tinted : g_stats.cleared)++;
                if (g_tintLogs < 16) {
                    ++g_tintLogs;
                    logger::Info("PossessedFrame: {} tile {} {}", lp.def->name, i + 1,
                                 tint ? "possessed: frame red" : "now another item: frame back to the game's");
                }
            }
        }
        if (st[i] == pl::State::Red) ++red;
    }
}

void Draw(void* root, const std::vector<ListPaths>& lists, const char* name) {
    int serial = itemhelp::WindowSerial();
    if (root != g_s.root || serial != g_s.serial) {
        if (root != g_s.root) {
            Summary();
            g_s = Screen();
            g_s.root = root;
        }
        g_s.serial = serial;
        g_s.name = name;
        ResetStates();
    }
    if (g_s.ctFailed) return;
    bool on = g_on.load(std::memory_order_relaxed);
    if (g_s.ctReady && g_s.ctGen != g_ctGen) {  // possct=: new transform, every red tile gets it again
        g_s.ctReady = false;
        for (auto& l : g_s.st)
            for (auto& t : l)
                if (t == pl::State::Red) t = pl::State::Plain;
    }
    if (!g_s.ctReady) {
        if (!on) return;  // nothing was ever tinted in this movie
        if (!MakeTransforms(root)) {
            g_s.ctFailed = true;
            return;
        }
        g_s.ctReady = true;
        g_s.ctGen = g_ctGen;
    }
    int64_t t0 = diag::perf::Qpc();
    int possessed = 0, red = 0;
    for (size_t k = 0; k < lists.size() && k < 3; ++k) DoList(root, lists[k], g_s.st[k], on, possessed, red);
    int64_t dt = diag::perf::Qpc() - t0;
    g_s.ticks += dt;
    if (dt > g_s.maxTicks) g_s.maxTicks = dt;
    ++g_s.draws;
    g_stats.possessed = possessed;
    g_stats.red = red;
    g_stats.screen = name;
    g_stats.draws = g_s.draws;
    g_stats.avgUs = Us(g_s.ticks) / g_s.draws;
    g_stats.maxUs = Us(g_s.maxTicks);
}

bool SafeDraw(void* root, const std::vector<ListPaths>& lists, const char* name) {
    __try {
        Draw(root, lists, name);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnDraw(void* root) {
    if (!root || GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    const std::vector<ListPaths>* lists = nullptr;
    const char* name = nullptr;
    if (root == itemhelp::InventoryRoot()) lists = &g_inv, name = "inventory";
    else if (root == shop::MerchantRoot()) lists = &g_merchant, name = "merchant";
    if (!lists) return;
    static bool failedLogged = false;
    if (!SafeDraw(root, *lists, name)) {
        g_s.ctFailed = true;
        if (!failedLogged) {
            failedLogged = true;
            logger::Write("PossessedFrame: exception in the tile frame code; frames left as they are on this screen");
        }
    }
}

void OnTick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    if (g_s.root && g_s.root != itemhelp::InventoryRoot() && g_s.root != shop::MerchantRoot()) {
        Summary();
        g_s = Screen();
    }
}
}  // namespace

bool Enabled() { return g_on.load(std::memory_order_relaxed); }
void SetEnabled(bool on) {
    if (on != g_on.exchange(on)) logger::Info("PossessedFrame: red possessed frames {}", on ? "on" : "off");
}

Stats GetStats() { return g_stats; }

std::string SetDevFrameCt(const double* v, int n) {
    if (n == 0) {
        g_devCt = false;
    } else {
        g_devCt = true;
        g_devFrame = {{v[0], n > 1 ? v[1] : 0, n > 2 ? v[2] : 0},
                      {n > 3 ? v[3] : 0, n > 4 ? v[4] : 0, n > 5 ? v[5] : 0}};
    }
    ++g_ctGen;
    pl::Ct f = FrameCt();
    return std::format("possct {}: frame multipliers {:.2f} {:.2f} {:.2f}, offsets {:.0f} {:.0f} {:.0f}",
                       g_devCt ? "dev" : "built-in", f.mult.r, f.mult.g, f.mult.b, f.off.r, f.off.g, f.off.b);
}

void Install() {
    if (!gfx::Install()) {
        logger::Write("PossessedFrame: Scaleform hooks missing; possessed tile frames stay gold");
        return;
    }
    g_inv = Build(kInventoryLists, std::size(kInventoryLists));
    g_merchant = Build(kMerchantLists, std::size(kMerchantLists));
    ResetStates();
    hud::AddDrawListener(OnDraw);
    framelimiter::AddTickListener(OnTick);
    logger::Info("PossessedFrame: installed (possessed weapons' tile frames in the names' red: inventory grid, overview, "
                 "sacrifice list, merchant lists)");
}
}  // namespace fixes::possessedframe
