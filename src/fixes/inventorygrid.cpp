// The inventory screen's item grid: full-capacity gear lists, the scroll indicator against the grid, the panel moved
// left by what the indicator adds.
//
// Movie (ui_inventory/CharacterMenu_Inventory, decompiled in D:\dev\re\as2; placements from the SWF, stage 1280 x 720):
//   _root.m_PageMC (sprite 137; slides in on the root timeline, at rest at (0, 0)) holds the left-hand panel as three
//   clips that the page never moves: an unnamed backdrop of the category header (sprite 117 at depth 2, i.e.
//   getInstanceAtDepth(-16382): the black band behind "Armor" and the category icons), m_ItemSelection (sprite 134 at
//   (145, 72): the item details panel, and m_Inventory = the SH_CLIK_Library Inventory component with the header text,
//   the category icons, the grid and its scroll indicator) and m_CategoryList (the overview's category buttons, shown
//   instead of the grid). m_Stats (Character Stats) is the right-hand panel. Death is the bitmap "!paperdoll-nopack"
//   (a render target) drawn by shape 136 at depth 1 of m_PageMC, the quad x 490..1002, y 100..612: Death is part of
//   the movie, so he scales with it, and his place relative to the panel is the same at every resolution and aspect.
//   The page title ("Inventory") and the tab icons are another movie (SH_CategoryHeader), shared by every page of the
//   tabbed menu (map, skills, ...): they stay where they are.
//   The grid (in m_Inventory): 21 tiles m_InventoryListRenderer1..21 at x 7 + 67 k, y 104 + 67 r (64 x 64 frames), the
//   CLIK TileList m_InventoryList driving them (external renderers, 7 columns, wrapping "stick"), and the scroll
//   indicator m_InventoryScrollIndicator (NonScaleScrollBar at (514, 143): its brush frame spans x -23..41, the bar
//   column track / upArrow / downArrow x 0..~25).
//
// 1. Full capacity. The game answers the movie's updateInventoryItems with Invoke(CallbackUpdateInventoryItems, array
//    of item entries). For a gear category (_root.g_LastItemType: PrimaryWeapon, SecondaryWeapon, Shoulder, BodyArmor,
//    Gauntlet, Boot, Talisman) the Invoke filter sets the array's length to 42 (inventorylogic::PaddedLength: the
//    capacity DS2Fix gives every gear category, or a full last row beyond it) before the movie sees it. The new
//    entries are undefined, exactly what the TileList hands a tile past the end of a short list: the tile hides its
//    slot (InventoryListItemRenderer.setData(undefined) -> m_Slot._visible = false), so the empty tiles look like the
//    game's own empty slots. The list is 6 rows, so the grid always scrolls and the indicator always shows (itemhelp's
//    UpdateGridBar). Not padded: the overview, quest items and the other non-gear categories (no slot capacity) and
//    the look catalog (appearancemenu; its tiles are looks, not slots).
// 2. Empty tiles are not items. The game's grid never selects an empty slot: keys "stick" at the last item, a click
//    on an empty slot clears the highlight, and Accept / a double click there opens nothing. With undefined entries in
//    the list the TileList would select them, and the component's onItemChanged (indexOf(undefined)) moves the
//    selection to the first empty tile; the page then shows no item (header cleared, getItemDetails not asked) and
//    sends parent.updateStats("", -1). The external filter takes that call while the selection is on an empty tile:
//    it moves the selection to the last item (inventorylogic::ClampSelection; -1 when there are no items), runs the
//    page's OnInventoryItemChange again for it (name, details, stats as for any highlight) and drops the "no item"
//    stats call. Mouse: the empty tiles' clips get enabled = false (MovieClip button events off), so a click or double
//    click on one does nothing (CLIK's own "disabled" is not used: it would change the tile's state frames and the list
//    resets it). Accept: if the item popup is still built while the selection is on an empty tile (its handler asks
//    Platform.isJapaneseBuild while building), the filter empties the popup's rows (the component then shows no
//    popup) and drops that call. No item action can come from an empty tile.
// 3. Indicator right of the grid, tight: measured once per movie in m_Inventory coordinates (getBounds of the tiles'
//    m_Slot.m_Frame and of the indicator's track / arrows), moved so the bar column starts kBarGap right of the grid.
// 4. Panel moved left by what the indicator adds: PanelShift = the placed indicator's right edge (its getBounds,
//    brush included) - the grid's right edge, converted to m_PageMC units; the header backdrop, m_ItemSelection and
//    m_CategoryList move left by it. So the indicator ends where the game's grid ended, and nothing of the panel
//    reaches further right (towards Death's hands) than in the game, whatever the resolution or aspect: all of it,
//    Death included, is in movie units. Kept every frame (if anything moved a clip, its new place is the new base).
//    Mouse hit areas move with the clips; DS2Fix's own panel coordinates (itemhelp kPanelLeft / kPanelRight /
//    kPanelBottom) are in m_ItemSelection's coordinates and move with it.

#include "fixes/inventorygrid.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <format>
#include <string>

#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "fixes/itemhelp.h"
#include "gfx.h"
#include "inventorylogic.h"
#include "log.h"

namespace fixes::inventorygrid {
namespace {
using Value = gfx::Value;

#define DS2_INV "_root.m_PageMC.m_ItemSelection.m_Inventory"
constexpr const char* kRootClip = "_root";
constexpr const char* kPage = "_root.m_PageMC";
constexpr const char* kSel = "_root.m_PageMC.m_ItemSelection";
constexpr const char* kCategories = "_root.m_PageMC.m_CategoryList";
constexpr const char* kHeaderBg = "_root.m_PageMC.ds2HeaderBg";  // our reference to the unnamed header backdrop
constexpr const char* kInv = DS2_INV;
constexpr const char* kList = DS2_INV ".m_InventoryList";
constexpr const char* kBar = DS2_INV ".m_InventoryScrollIndicator";
constexpr const char* kProvider = DS2_INV ".m_InventoryListDataProvider";
constexpr const char* kPopup = DS2_INV ".m_SelectionPopupDataProvider";
constexpr const char* kPopupVisible = DS2_INV ".m_SelectionPopup._visible";
constexpr const char* kRenderer = DS2_INV ".m_InventoryListRenderer";  // + 1..N
constexpr const char* kBounds = "_root.ds2GridBounds";                  // scratch for getBounds results
constexpr const char* kCatalog = "ds2fix_look";                          // appearancemenu's catalog entries
constexpr double kBarGap = 10;          // movie units between the grid's right edge and the indicator's bar column
constexpr int kHeaderDepth = 2 - 16384;  // the header backdrop: m_PageMC timeline depth 2
constexpr int kMaxRenderers = 64;
// A clip counts as moved by the movie past this (its _x is stored in twips, so what DS2Fix set reads back rounded).
constexpr double kMovedBy = 0.5;
// The paper doll's quad (shape 136 in m_PageMC), for the probe's log.
constexpr double kDollL = 490, kDollR = 1002, kDollT = 100, kDollB = 612;

std::atomic<DWORD> g_gameThread{0};
bool g_busy = false;  // our own calls into the movie are running (the filter leaves them alone)
Stats g_stats;
int g_padLogs = 0, g_clampLogs = 0, g_skipLogs = 0;

// ---- Scaleform object access (GFx 4.1 ObjectInterface slots, as itemhelp / appearancemenu use them)
template <class Fn>
Fn Slot(const Value& v, size_t off) {
    return reinterpret_cast<Fn>((*reinterpret_cast<void***>(v.objif))[off / 8]);
}
void* Data(const Value& v) { return *reinterpret_cast<void* const*>(&v.n); }
bool IsDObj(const Value& v) { return (v.type & 0x8F) == 10; }
bool IsArray(const Value& v) { return v.objif && (v.type & 0x8F) == 9; }
bool IsObject(const Value& v) { return v.objif && (v.type & 0x8F) >= 8; }
void Release(Value& v) {
    if (v.objif && (v.type & 0x40)) Slot<void(__fastcall*)(void*, Value*, void*)>(v, 0x10)(v.objif, &v, Data(v));
    v = Value();
}
bool GetMember(const Value& obj, const char* name, Value& out) {
    return Slot<bool(__fastcall*)(void*, void*, const char*, Value*, bool)>(obj, 0x20)(obj.objif, Data(obj), name, &out,
                                                                                       IsDObj(obj));
}
unsigned ArraySize(const Value& arr) { return Slot<unsigned(__fastcall*)(void*, void*)>(arr, 0x50)(arr.objif, Data(arr)); }
bool SetArraySize(const Value& arr, unsigned n) {
    return Slot<bool(__fastcall*)(void*, void*, unsigned)>(arr, 0x58)(arr.objif, Data(arr), n);
}
bool GetElement(const Value& arr, unsigned i, Value& out) {
    return Slot<bool(__fastcall*)(void*, void*, unsigned, Value*)>(arr, 0x60)(arr.objif, Data(arr), i, &out);
}
bool IsStr(const Value& v, const char* s) {
    const char* p = v.Str();
    return p && std::strcmp(p, s) == 0;
}

bool Num(void* root, const std::string& path, double& out) { return gfx::GetNumber(root, path.c_str(), out); }
std::string P(const char* base, const char* member) { return std::string(base) + "." + member; }
std::string Tile(int k) { return std::string(kRenderer) + std::to_string(k); }

// The movie is the inventory page (has the item panel), whether or not DS2Fix has seen it drawn yet.
bool IsInventoryMovie(void* root) {
    double v = 0;
    return root && (root == itemhelp::InventoryRoot() || gfx::GetNumber(root, DS2_INV ".m_InventoryList._visible", v)) &&
           gfx::GetNumber(root, "_root.m_PageMC.m_ItemSelection.m_MoreInfoMC._visible", v);
}

// The grid list: entries up to the first non-object (the padding), and its length. SEH.
bool ReadListOf(void* root, int& real, int& length) {
    real = length = -1;
    Value arr;
    bool ok = false;
    __try {
        if (gfx::GetValue(root, kProvider, arr) && IsArray(arr)) {
            unsigned n = ArraySize(arr);
            length = real = static_cast<int>(n);
            for (unsigned i = 0; i < n && i < 512; ++i) {
                Value e;
                bool obj = GetElement(arr, i, e) && IsObject(e);
                Release(e);
                if (!obj) {
                    real = static_cast<int>(i);
                    break;
                }
            }
            ok = true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    gfx::ReleaseValue(arr);
    return ok;
}

// ---- 1. Full capacity: the game's answer to a category request (game thread)

// Pads the entries array of a gear category. Returns the new length, 0 if left alone, -1 on failure. SEH.
int PadArray(const Value& arr, bool& catalog, int& real) {
    catalog = false;
    real = -1;
    __try {
        unsigned n = ArraySize(arr);
        real = static_cast<int>(n);
        if (n > 0) {
            Value e, c;
            if (GetElement(arr, 0, e) && IsObject(e) && GetMember(e, "container", c)) catalog = IsStr(c, kCatalog);
            Release(c);
            Release(e);
        }
        if (catalog) return 0;
        int want = inventorylogic::PaddedLength(real);
        if (want <= real) return 0;
        if (!SetArraySize(arr, static_cast<unsigned>(want))) return -1;
        return static_cast<int>(ArraySize(arr)) == want ? want : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool OnInvoke(void* root, const char* path, const Value* args, unsigned n) {
    if (!path || n < 1 || !IsArray(args[0])) return false;
    size_t len = std::strlen(path);
    constexpr size_t kCbLen = sizeof("CallbackUpdateInventoryItems") - 1;
    if (len < kCbLen || std::strcmp(path + len - kCbLen, "CallbackUpdateInventoryItems") != 0) return false;
    if (!IsInventoryMovie(root)) return false;
    std::string type;
    gfx::GetString(root, "_root.g_LastItemType", type);
    if (!inventorylogic::IsGearCategory(type.c_str())) {
        if (g_skipLogs < 12) {
            ++g_skipLogs;
            logger::Info("InventoryGrid: category '{}' is not a gear category: its list is not padded", type);
        }
        return false;
    }
    bool catalog = false;
    int real = -1;
    int padded = PadArray(args[0], catalog, real);
    if (padded > 0) ++g_stats.padded;
    if (g_padLogs < 30 && (padded != 0 || catalog)) {
        ++g_padLogs;
        if (catalog)
            logger::Info("InventoryGrid: '{}' shows the look catalog ({} tiles): not padded", type, real);
        else if (padded > 0)
            logger::Info("InventoryGrid: '{}': {} items + {} empty tiles = {} slots", type, real, padded - real, padded);
        else
            logger::Info("InventoryGrid: '{}': could not pad the list ({} items)", type, real);
    }
    return false;
}

// ---- 2. Empty tiles are not items (ExternalInterface calls of the inventory movie, game thread)

// Clears the item popup's rows: the component then doesn't show it (SEH).
bool ClearPopup(void* root) {
    Value arr;
    bool ok = false;
    __try {
        if (gfx::GetValue(root, kPopup, arr) && IsArray(arr)) ok = SetArraySize(arr, 0) && ArraySize(arr) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    gfx::ReleaseValue(arr);
    return ok;
}

// The page asks for the stats of "no item": if that is because the selection went onto an empty tile, it goes to the
// last item instead (as the game's grid sticks there) and the page shows that one. True: drop the call.
bool ClampSelection(void* root) {
    int real = 0, length = 0;
    double sel = -1;
    if (!ReadListOf(root, real, length) || real >= length || !Num(root, P(kList, "selectedIndex"), sel)) return false;
    int from = static_cast<int>(sel);
    int to = inventorylogic::ClampSelection(from, real, length);
    if (to == from) return false;
    g_busy = true;
    gfx::SetNumber(root, P(kList, "selectedIndex").c_str(), to);
    bool shown = to >= 0 && gfx::ForwardInvoke(root, "_root.OnInventoryItemChange", nullptr, 0);
    g_busy = false;
    ++g_stats.clamped;
    if (g_clampLogs < 20) {
        ++g_clampLogs;
        double now = -2;
        Num(root, P(kList, "selectedIndex"), now);
        logger::Info("InventoryGrid: selection on empty tile {} -> {} ({} items; selected now {:.0f}{})", from + 1,
                     to >= 0 ? std::to_string(to + 1) : std::string("none"), real, now,
                     to >= 0 ? (shown ? ", item shown" : ", item NOT shown") : "");
    }
    return shown;
}

bool OnExternal(void* root, const char* method, Value* args, unsigned n) {
    if (g_busy || !method || std::strcmp(method, "A") != 0 || n < 2 || !root) return false;
    bool stats = IsStr(args[0], "parent") && IsStr(args[1], "updateStats") && n >= 6;
    bool popup = IsStr(args[0], "Platform") && IsStr(args[1], "isJapaneseBuild");
    if (!stats && !popup) return false;
    if (!IsInventoryMovie(root)) return false;
    if (stats) {
        double index = 0;
        if (!args[5].Num(index) || index != -1) return false;
        return ClampSelection(root);
    }
    // The item popup is being built (the movie's onShowInventorySelectionPopup asks this from fixPopupColors).
    double recent = 0, visible = 1, sel = -1;
    if (!gfx::GetNumber(root, "_root.g_SelectionPopupRecentlyOpened", recent) || recent == 0 ||
        !gfx::GetNumber(root, kPopupVisible, visible) || visible != 0)
        return false;
    int real = 0, length = 0;
    if (!ReadListOf(root, real, length) || real >= length || !Num(root, P(kList, "selectedIndex"), sel) || sel < real)
        return false;
    bool cleared = ClearPopup(root);
    ++g_stats.popupsBlocked;
    logger::Info("InventoryGrid: Accept on empty tile {:.0f} ({} items): item popup {}", sel + 1, real,
                 cleared ? "not shown" : "could NOT be emptied");
    return true;  // the movie gets undefined (not a Japanese build) and returns
}

// ---- 3. / 4. Layout (draw listener, game thread)

// clip.getBounds(target) (a clip path, `target` a clip path). Invalid for an empty clip. SEH not needed: plain calls.
bool Bounds(void* root, const std::string& clip, const char* target, Rect& out) {
    out = Rect();
    Value t;
    if (!gfx::GetValue(root, target, t) || !IsDObj(t)) {
        gfx::ReleaseValue(t);
        return false;
    }
    Value res;
    bool ok = gfx::InvokeResult(root, (clip + ".getBounds").c_str(), &t, 1, res) && IsObject(res) &&
              gfx::SetValue(root, kBounds, res);
    gfx::ReleaseValue(res);
    gfx::ReleaseValue(t);
    if (!ok) return false;
    ok = Num(root, P(kBounds, "xMin"), out.l) && Num(root, P(kBounds, "xMax"), out.r) &&
         Num(root, P(kBounds, "yMin"), out.t) && Num(root, P(kBounds, "yMax"), out.b);
    out.ok = ok && out.r >= out.l && out.b >= out.t && std::fabs(out.l) < 1e6 && std::fabs(out.r) < 1e6;
    return out.ok;
}

void Grow(Rect& a, const Rect& b) {
    if (!b.ok) return;
    if (!a.ok) {
        a = b;
        return;
    }
    a.l = std::min(a.l, b.l);
    a.r = std::max(a.r, b.r);
    a.t = std::min(a.t, b.t);
    a.b = std::max(a.b, b.b);
}

// The grid's tiles (their 64 x 64 frames) in `target` coordinates. Tiles whose frame clip is empty (a hidden slot
// never filled) count with the size of a filled one; if none is filled, with the column step.
Rect GridRect(void* root, const char* target, int& renderers, bool& fallback) {
    Rect grid;
    renderers = 0;
    fallback = false;
    double minX = 1e9, maxX = -1e9, minY = 1e9, maxY = -1e9, step = 1e9, x0 = 0;
    Rect frame;
    double offL = 0, offR = 0, offT = 0, offB = 0;
    bool haveFrame = false;
    for (int k = 1; k <= kMaxRenderers; ++k) {
        double x = 0, y = 0;
        if (!Num(root, Tile(k) + "._x", x) || !Num(root, Tile(k) + "._y", y)) break;
        ++renderers;
        if (k > 1 && std::fabs(x - x0) > 1) step = std::min(step, std::fabs(x - x0));
        x0 = x;
        minX = std::min(minX, x), maxX = std::max(maxX, x), minY = std::min(minY, y), maxY = std::max(maxY, y);
        if (!haveFrame && Bounds(root, Tile(k) + ".m_Slot.m_Frame", kInv, frame)) {
            haveFrame = true;
            offL = frame.l - x, offR = frame.r - x, offT = frame.t - y, offB = frame.b - y;
        }
    }
    if (renderers == 0) return grid;
    if (!haveFrame) {
        fallback = true;
        offL = offT = 0;
        offR = offB = step < 1e8 ? step : 0;
    }
    Rect inv{minX + offL, maxX + offR, minY + offT, maxY + offB, true};
    if (std::strcmp(target, kInv) == 0) return inv;
    // Other coordinates: the corner tiles' frames there (same offsets), via the inventory clip's bounds mapping.
    Rect invHere, invOwn;
    if (!Bounds(root, kInv, target, invHere) || !Bounds(root, kInv, kInv, invOwn) || invOwn.r - invOwn.l <= 0)
        return grid;
    double sx = (invHere.r - invHere.l) / (invOwn.r - invOwn.l), sy = (invHere.b - invHere.t) / (invOwn.b - invOwn.t);
    grid = Rect{invHere.l + (inv.l - invOwn.l) * sx, invHere.l + (inv.r - invOwn.l) * sx,
                invHere.t + (inv.t - invOwn.t) * sy, invHere.t + (inv.b - invOwn.t) * sy, true};
    return grid;
}

// The indicator's bar column (track and arrows; not its wide brush frame) in m_Inventory coordinates.
Rect ColumnRect(void* root) {
    Rect col, part;
    for (const char* c : {"track", "upArrow", "downArrow"})
        if (Bounds(root, P(kBar, c), kInv, part)) Grow(col, part);
    if (!col.ok) Bounds(root, kBar, kInv, col);
    return col;
}

struct Moved {
    const char* path;
    bool found = false;
    double base = 0, set = 0;
};

struct LayoutState {
    void* root = nullptr;
    int serial = -1;
    bool done = false, failed = false;
    int tries = 0;
    double shift = 0, barX = 0;
    Rect gridInv, columnInv, barInv;
    Moved clips[3] = {{kHeaderBg}, {kSel}, {kCategories}};
    int fixes = 0;
};
LayoutState g_ls;

// Points kHeaderBg at m_PageMC's child at AS depth `depth`; its name ("" if none).
bool RefAtDepth(void* root, int depth, std::string& name) {
    name.clear();
    Value d = Value::Number(depth), clip;
    bool ok = gfx::InvokeResult(root, P(kPage, "getInstanceAtDepth").c_str(), &d, 1, clip) && IsDObj(clip) &&
              gfx::SetValue(root, kHeaderBg, clip);
    gfx::ReleaseValue(clip);
    double x = 0;
    if (!ok || !Num(root, P(kHeaderBg, "_x"), x)) return false;
    gfx::GetString(root, P(kHeaderBg, "_name").c_str(), name);
    return true;
}

// The header backdrop: the band behind the category name and icons (sprite 117, timeline depth 2 of m_PageMC, x 83..586,
// y 151..271 of the page in the SWF). Not one of the named clips; checked by its bounds (a wide, short band above the
// grid, left of Death), and if depth 2 doesn't hold it, the page's other timeline depths are searched for one.
bool FindHeaderBackdrop(void* root, std::string& name) {
    auto fits = [&](const std::string& n) {
        if (n == "m_ItemSelection" || n == "m_CategoryList" || n == "m_Stats" || n.rfind("ds2", 0) == 0) return false;
        Rect b;
        return Bounds(root, kHeaderBg, kPage, b) && b.r - b.l > 300 && b.r - b.l < 800 && b.b - b.t < 250 &&
               b.l < 400 && b.r < kDollL + 200;
    };
    if (RefAtDepth(root, kHeaderDepth, name) && fits(name)) return true;
    for (int d = -16383; d < -16383 + 120; ++d) {
        std::string n;
        if (d == kHeaderDepth || !RefAtDepth(root, d, n) || !fits(n)) continue;
        name = n + std::format(" (depth {})", d + 16384);
        return true;
    }
    gfx::SetNull(root, kHeaderBg);
    return false;
}

void PlaceLayout(void* root) {
    if (++g_ls.tries > 300) {  // ~5 s of frames
        g_ls.failed = true;
        logger::Write("InventoryGrid: the grid could not be measured; indicator and panel left where the game has them");
        return;
    }
    int renderers = 0;
    bool fallback = false;
    Rect grid = GridRect(root, kInv, renderers, fallback);
    Rect col = ColumnRect(root);
    double barX = 0;
    if (!grid.ok || !col.ok || !Num(root, P(kBar, "_x"), barX)) return;  // not built yet: next frame
    double dx = inventorylogic::IndicatorDx(grid.r, kBarGap, col.l);
    g_ls.barX = std::round((barX + dx) * 20) / 20;
    gfx::SetNumber(root, P(kBar, "_x").c_str(), g_ls.barX);
    Rect barInv, barPage, barOwn;
    g_ls.columnInv = ColumnRect(root);
    Bounds(root, kBar, kInv, barInv);
    double shiftInv = inventorylogic::PanelShift(barInv.r, grid.r);
    // m_Inventory units -> m_PageMC units (both scale 1 in the game's movie; measured anyway).
    double k = 1;
    if (Bounds(root, kBar, kPage, barPage) && barInv.ok && barInv.r - barInv.l > 0)
        k = (barPage.r - barPage.l) / (barInv.r - barInv.l);
    g_ls.shift = std::round(shiftInv * k * 20) / 20;  // whole twips: _x is kept in 1/20 units
    g_ls.gridInv = grid;
    g_ls.barInv = barInv;
    std::string headerName;
    g_ls.clips[0].found = FindHeaderBackdrop(root, headerName);
    for (Moved& m : g_ls.clips) {
        if (m.path != kHeaderBg) m.found = Num(root, P(m.path, "_x"), m.base);
        else if (m.found) Num(root, P(m.path, "_x"), m.base);
        if (!m.found) continue;
        // The game's place, kept on the clip: a movie DS2Fix already moved (the same page shown again after a window
        // switch) must not be moved twice.
        double kept = 0;
        if (Num(root, P(m.path, "ds2BaseX"), kept)) m.base = kept;
        else gfx::SetNumber(root, P(m.path, "ds2BaseX").c_str(), m.base);
        m.set = m.base - g_ls.shift;
        gfx::SetNumber(root, P(m.path, "_x").c_str(), m.set);
    }
    g_ls.done = true;
    logger::Info("InventoryGrid: grid x {:.1f}..{:.1f}, y {:.1f}..{:.1f} ({} tiles{}); indicator moved {:+.1f} to x "
                 "{:.1f}: bar column {:.1f}..{:.1f} (gap {:.1f}), whole indicator {:.1f}..{:.1f}",
                 grid.l, grid.r, grid.t, grid.b, renderers, fallback ? ", tile size from the column step" : "", dx,
                 g_ls.barX, g_ls.columnInv.l, g_ls.columnInv.r, g_ls.columnInv.l - grid.r, barInv.l, barInv.r);
    logger::Info("InventoryGrid: panel moved left by {:.1f} (indicator reaches {:.1f} past the grid): m_ItemSelection x "
                 "{:.1f} -> {:.1f}, m_CategoryList {:.1f} -> {:.1f}, header backdrop {}",
                 g_ls.shift, shiftInv, g_ls.clips[1].base, g_ls.clips[1].set, g_ls.clips[2].base, g_ls.clips[2].set,
                 g_ls.clips[0].found ? std::format("'{}' {:.1f} -> {:.1f}", headerName, g_ls.clips[0].base,
                                                   g_ls.clips[0].set)
                                     : std::string("NOT found (stays)"));
}

// Keeps the placement: a clip something else moved gets its new place as the base.
void Keep(void* root) {
    double x = 0;
    if (Num(root, P(kBar, "_x"), x) && std::fabs(x - g_ls.barX) > kMovedBy) {
        gfx::SetNumber(root, P(kBar, "_x").c_str(), g_ls.barX);
        if (g_ls.fixes++ < 10) logger::Info("InventoryGrid: indicator moved to x {:.1f} by the movie; put back", x);
    }
    for (Moved& m : g_ls.clips) {
        if (!m.found || !Num(root, P(m.path, "_x"), x) || std::fabs(x - m.set) <= kMovedBy) continue;
        m.base = x;
        m.set = x - g_ls.shift;
        gfx::SetNumber(root, P(m.path, "ds2BaseX").c_str(), m.base);
        gfx::SetNumber(root, P(m.path, "_x").c_str(), m.set);
        if (g_ls.fixes++ < 10) logger::Info("InventoryGrid: {} moved to x {:.1f} by the movie; now {:.1f}", m.path, x, m.set);
    }
}

// Empty tiles take no mouse clicks (MovieClip.enabled), tiles with an item do.
void TileClicks(void* root) {
    int real = 0, length = 0;
    if (!ReadListOf(root, real, length)) return;
    for (int k = 1; k <= kMaxRenderers; ++k) {
        double index = -1, enabled = 1;
        std::string t = Tile(k);
        if (!Num(root, t + ".index", index)) {
            double x = 0;
            if (!Num(root, t + "._x", x)) break;  // no such tile
            continue;
        }
        bool want = !(real < length && index >= real);
        if (!Num(root, t + ".enabled", enabled)) enabled = 1;
        if ((enabled != 0) != want) gfx::SetBool(root, (t + ".enabled").c_str(), want);
    }
}

void Draw(void* root) {
    if (g_ls.root != root || g_ls.serial != itemhelp::WindowSerial()) {
        g_ls = LayoutState();
        g_ls.root = root;
        g_ls.serial = itemhelp::WindowSerial();
    }
    if (!g_ls.done && !g_ls.failed) PlaceLayout(root);
    else if (g_ls.done) Keep(root);
    TileClicks(root);
}

bool SafeDraw(void* root) {
    __try {
        Draw(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnDraw(void* root) {
    if (!root || GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    if (root != itemhelp::InventoryRoot()) return;
    static bool logged = false;
    if (!SafeDraw(root)) {
        g_ls.failed = true;
        if (!logged) {
            logged = true;
            logger::Write("InventoryGrid: exception in the grid layout code; layout left as it is");
        }
    }
}

void OnTick() { g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed); }
}  // namespace

bool ReadList(int& real, int& length) {
    void* root = itemhelp::InventoryRoot();
    return root && ReadListOf(root, real, length);
}

int TileClickState(int& emptyClickable, int& itemBlocked) {
    emptyClickable = itemBlocked = 0;
    void* root = itemhelp::InventoryRoot();
    int real = 0, length = 0;
    if (!root || !ReadListOf(root, real, length)) return -1;
    int tiles = 0;
    for (int k = 1; k <= kMaxRenderers; ++k) {
        double index = -1, enabled = 1, x = 0;
        if (!Num(root, Tile(k) + "._x", x)) break;
        ++tiles;
        if (!Num(root, Tile(k) + ".index", index)) continue;
        Num(root, Tile(k) + ".enabled", enabled);
        bool empty = index >= real;
        if (empty && enabled != 0) ++emptyClickable;
        if (!empty && enabled == 0) ++itemBlocked;
    }
    return tiles;
}

bool ReadLayout(Layout& out) {
    out = Layout();
    void* root = itemhelp::InventoryRoot();
    if (!root) return false;
    out.placed = g_ls.done && g_ls.root == root;
    out.gap = kBarGap;
    out.shift = g_ls.shift;
    int renderers = 0;
    bool fallback = false;
    out.gridInv = GridRect(root, kInv, renderers, fallback);
    out.columnInv = ColumnRect(root);
    Bounds(root, kBar, kInv, out.barInv);
    out.gridRoot = GridRect(root, kRootClip, renderers, fallback);
    Bounds(root, kBar, kRootClip, out.barRoot);
    Bounds(root, kSel, kRootClip, out.panelRoot);
    Bounds(root, kCategories, kRootClip, out.categoriesRoot);
    out.headerFound = g_ls.clips[0].found;
    if (out.headerFound) Bounds(root, kHeaderBg, kRootClip, out.headerRoot);
    Num(root, P(kSel, "_x"), out.panelX);
    Num(root, P(kCategories, "_x"), out.categoriesX);
    if (out.headerFound) Num(root, P(kHeaderBg, "_x"), out.headerX);
    out.panelBase = g_ls.clips[1].base;
    out.categoriesBase = g_ls.clips[2].base;
    out.headerBase = g_ls.clips[0].base;
    double px = 0, py = 0, sx = 100, sy = 100, vis = 0;
    if (Num(root, P(kPage, "_x"), px) && Num(root, P(kPage, "_y"), py) && Num(root, P(kPage, "_xscale"), sx) &&
        Num(root, P(kPage, "_yscale"), sy))
        out.dollRoot = Rect{px + kDollL * sx / 100, px + kDollR * sx / 100, py + kDollT * sy / 100,
                            py + kDollB * sy / 100, true};
    out.barVisible = Num(root, P(kBar, "_visible"), vis) && vis != 0;
    return true;
}

Stats GetStats() { return g_stats; }

void Install() {
    if (!gfx::Install() || !gfx::InstallExternal()) {
        logger::Write("InventoryGrid: Scaleform hooks missing; the inventory grid stays as the game has it");
        return;
    }
    gfx::AddInvokeFilter(OnInvoke);
    gfx::AddExternalFilter(OnExternal);
    hud::AddDrawListener(OnDraw);
    framelimiter::AddTickListener(OnTick);
    logger::Info("InventoryGrid: installed (gear categories show {} slots, indicator {:.0f} units right of the grid, "
                 "panel moved left by what it adds)",
                 inventorylogic::kSlots, kBarGap);
}
}  // namespace fixes::inventorygrid
