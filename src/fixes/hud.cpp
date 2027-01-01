// HUD: hide all of it (always or with a toggle key) or hide individual elements.
//
// Whole HUD: the UIManager (static singleton, pointer resolved from its getter at 0x140124C24) has a hideUI
// byte at +0x08 and a refcount at +0x1D8; the game sets the flag for cutscenes (script setHideUI). Every UI
// control without IgnoreHideUI then stops drawing, and Flash clips get _visible = false. Menus, the quest
// popup and the death menu ignore it. We write the flag each frame as (game wants it hidden || we do), right
// before Hud::Update reads it, and give it back when we stop hiding.
//
// Elements: the Hud object stores each widget's ID (minimap +0x210, prompts +0x20C, ...). Widgets are found
// with UIElement::FindByID (vtable 0x238) and hidden with SetVisible(false) (vtable 0x68), the same path as
// the script setControlVisible. Done after Hud::Update each frame so the game can't re-show them in between.
//
// Layout: parts with their own SWF (health, souls, top-right icon) are UIFlashControls. Each frame the control's
// draw (0x140A0458C) gives its movie a viewport = the control's screen rectangle (position +0x114, size +0x11C *
// scale +0x130, in pixels), and the movie (stage 600x256 / 550x85 / 300x300, ShowAll) is drawn and clipped inside
// it. Moving the clip inside the movie cut it off at the box edge, so these parts are moved and scaled by moving and
// scaling the viewport itself (hook on MovieImpl::SetViewport). The other parts are clips of the full-screen
// hudcanvas movie (1280x720 stage) and are still moved with _x/_y/_xscale/_yscale. Either way a part's Scale is
// applied about its anchor: the point of its visible content nearest the screen edge / corner it sits at (Health:
// top-left, gear icon: top-right; hudpresets::ScaleAnchor), so scaling keeps it in place, and the result is kept on
// screen (hudpresets::Place). The content is measured live (Measure, MovieClip.getBounds).
//
// Gem / Boatman coin counter: a second HudSouls control (scripts.obsp "hudboatmancoins", AnchorRelOffset to
// "hudsouls", currency mode boatman) the game puts right of the gilt counter, on the same baseline. It has its own
// movie and viewport, so moving only the gilt counter broke the row (Compact: gilt in the corner, gems left behind).
// It is not a part of its own: the Souls part is both counters (the union of their content, anchored at its
// bottom-left), and both viewports get the same scale and shift (hudpresets::PlacePiece), so they stay one row.
//
// Health on the right ([HUDLayout] HealthSide = Right): a mirror image of the game's layout. Health, Potions and the
// gear icon are placed where the mirror image of their place is (hudpresets::PlaceSide; their X counts toward the
// screen centre), so Health sits at the top-right, the potions under it and the gear icon at the top-left. Only the
// health movie's art is flipped (HudHealth _root._xscale negative, _x = stage width - _x: the bars grow from the right
// edge toward the centre; it has no text). In the medallion (HealthControl_mc.specialMeter_MC, HudHealth sprite 176)
// only the Reaper energy glyph is flipped back, so it reads as in the game: its spiked black frame (child at SWF depth
// 5, sprite 53: HUDMisc atlas art) stays mirrored with the bars, because in the game its wide side covers the square
// end of the bars' backing (flipping the whole medallion back left that end showing past it). The medallion is
// flipped back about the glyph's centre (child at depth 7, sprite 55) and the frame flipped again about the same line.
// Potions (docked under the bars, hudpresets::PlaceDocked) and the gear icon keep their art; the gun ammo pips and
// overheat meter next to the gear icon are mirrored about the icon (left of it -> right of it).
//
// HUD corner Bottom left / Bottom right (the same setting, hudpresets::CornerDef): every part is placed from its
// "corner place" instead of the game's: the health part at the bottom edge (art upright; flipped as above on the
// right), the potion slots above the bars and the combo counter above them (DockToHealth), the gilt / gem row beside
// the bars, the boss bar and the button prompts at the top edge, the gear icon at the top-left (mirrored as with Top
// right, so the pips and the Splitter prompt follow as there). No corner moves the minimap; with Bottom right
// the cluster sits at the bottom edge left of it (where it is drawn, moved or not). The potion slots and the gilt row dock to the bars (HealthControl_mc.HealthBar_mc +
// wrathBar_mc, measured: kBarsRect), not to the health part's box (its medallion glow runs past the screen edge).
// The places need the health part (live) and the potion slots / minimap as last measured (SceneNow).
//
// Minimap (the screen's corner on screens wider than 16:9 with Original, Compact and Large; [HUDLayout] MinimapX /
// MinimapY / MinimapScale with Custom; minimapmovelogic.h, ApplyMinimap): HudMinimap's
// draw (0x140289688) puts the marker pass at a canvas offset of its own (+0x1C8 / +0x1CC, MapOffset scaled), not at the
// clip's place, so the clip and the markers are moved by one hudcanvas stage transform (minimapmovelogic.h): the clip
// here (_x / _y / _xscale / _yscale), the markers' circle in fixes/minimap.cpp (fixes::minimap::SetMove). Scaled about
// its anchor and kept on screen as the other parts; at the game's place the clip is untouched.
//
// Soul Splitter prompt (_root.splitterprompt, a hudcanvas clip): not user-movable. It is pinned under the top-right
// gear icon (the ActiveGear control's box, as the SetViewport hook last drew it, moved or not), converted into
// hudcanvas stage units, and scales with that box; with the icon at the top-left (HealthSide = Right) its text is the
// mirror image (left-aligned under the icon), and it always stays a margin inside the screen. [HUD] SplitterPrompt =
// Hidden (and GearIcon = Hidden, and the whole HUD hidden) forces it invisible and off screen every frame (dropping the SplitterPrompt_Show call alone did not hide it).
//
// Combo counter (_root.hudcombo): follows the health group like the potion slots (ApplyCombo), so on the right it sits
// under the bars instead of under the Splitter prompt. The boss health bar is kept clear of the gilt / gem row and the
// button prompts by the presets (hudpresets::KeepClear).
//
// Button prompts and subtitles: while a subtitle line is up (subtitles::LineOnScreen, pixels), the prompts (the
// cutscene "Skip" prompt among them) are placed as the layout says and then moved straight up or down off the area
// the current run of lines takes (hudpresets::SubtitleZone / KeepOff; ApplyLayout), with the game's layout too.
//
// Gun ammo pips (_root.gunPipsContainer, "IIIIIIIIII" left of the icon) and the gun overheat meter
// (_root.hudGunOverheat) are hudcanvas clips too, placed next to the gear icon but not part of its movie, so moving
// the ActiveGear box left them behind. They follow the box: shifted by the box's move and scaled with it about its
// top-left corner (box as the game draws it -> box as we draw it), which keeps their place relative to the icon.
// With the icon at the top-left (HUD corner Top right / the bottom corners) they go to its other side, at the mirror
// image of their place about the icon's own centre (the icon art, activeDisplay.iconGear.iconMC.iconMCSub, measured
// in the gear movie; hudpresets::MirrorBeside). Mirrored about the gear movie's whole content they sat far right of
// the icon: its ink frame and Ruin bar make that content lopsided (v0.6.0-90 report, Compact + Top right). The pips
// also swap places there (pip i at pip 9-i's x; the art isn't flipped): the game empties them from pip 9 down, which
// is the pip farthest from the icon in its layout, so mirrored the farthest one still empties first.
//
// Always show ([HUD] HealthBars / Potions / Gilt = Always): the parts the game fades out when nothing
// happens. Each is kept up through the game's own "show it" path, only in gameplay (gamestate::InGameplay: no menu,
// NPC dialogue, cutscene or loading screen) and only while the hide-UI flag is clear (the game's cutscene hide, our
// HideAll / toggle key); outside that the game's fade runs as usual. Hidden for the same part wins.
//   - Health, wrath and experience bars (HudHealth.swf, root timeline off / buildOn / on / buildOff). Their
//     controller (HudHealthWrathControl+0x1D0, update 0x14025977C) plays buildOn when something changed (byte +0x4C
//     "changed", cleared at the end of each update; health / wrath / combat ...) and the bars are off (+0x53 state:
//     0 off, 1 fading on, 2 on, 3 fading off, set by the movie's signalBar* calls), and restarts a 4.5 s timer (+0x68
//     from +0x78); when it runs out while on (+0x50 auto-hide, 1) it plays buildOff. We set +0x4C every HUD update.
//   - Potion slots (hudcanvas _root.gearmenu): the HudGear update tells the movie stayGearActive(+0x1A4 || +0x1A5),
//     +0x1A5 = the bars are on, so they follow the bars; otherwise the movie fades them out 0.1 s after the last
//     change (onGearUpdate). The kHudGearUpdate hook sets +0x1A4 (the input reason) before the game's update runs, so
//     its own gates still apply.
//   - Gilt counter (HudSouls.swf): the HudSouls control keeps the movie's forceShow on while its display timer
//     (+0x1E4, seconds) runs (setForceShow on change, InitialDisplayTime after a change); the movie fades out 5 s after
//     the last change unless forceShow. We keep that timer at 1 s or more.
// Not auto-hiding (nothing to do): the top-right gear icon (shown while gear, a secondary weapon or Ruin is there),
// the minimap (only scripted fadeOn / fadeOff); combo counter, wrath quick-select and item pop-ups are events.

#include "fixes/hud.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <atomic>
#include <cstring>
#include <format>
#include <iterator>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "config.h"
#include "diag/perf.h"
#include "fixes/cheats.h"
#include "fixes/devtools.h"
#include "fixes/dialogwide.h"
#include "fixes/enemyinfo.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
#include "fixes/gun.h"
#include "fixes/levelscaling.h"
#include "fixes/minimap.h"
#include "fixes/captions.h"
#include "fixes/subtitles.h"
#include "hudhidelogic.h"
#include "hudpresetlogic.h"
#include "hudstartlogic.h"
#include "mazebooklogic.h"
#include "minimapmovelogic.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "menuhealthlogic.h"
#include "memory.h"
#include "patches.h"
#include "perflogic.h"
#include "settings.h"
#include "timing.h"

namespace fixes::hud {
namespace {
constexpr const wchar_t* kSection = L"HUD";
constexpr int kSoulsIdOffset = 0x1D0;  // Hud: HudSoulsID (the gilt counter)

struct Element {
    int part;            // hudhide::Part (its [HUD] row)
    const char* name;
    int idOffset;        // offset of the widget ID in the Hud object
    bool hide = false;
    bool reshow = false;  // was hidden, now shown again: SetVisible(true) once
};
// [HUD] part rows (hudhidelogic.h), in hudhide::Part order: Auto / Always / Hidden.
std::atomic<int> g_mode[hudhide::kPartCount] = {};
std::atomic<bool> g_noMap{false};  // Death is in a level the game has no map of (UpdateNoMap)
using IsInCombat_t = bool(__fastcall*)(void*);
IsInCombat_t g_isInCombat = nullptr;
// ShowWhen = Fights (UpdateFightView): the gear icon / the minimap are away while Death explores; the bars stay up.
std::atomic<bool> g_onlyFights{false}, g_noFightGear{false}, g_noFightMap{false}, g_fightBars{false};
bool PartHidden(int part) {
    const int mode = g_mode[part].load(std::memory_order_relaxed);
    if (mode != hudhide::kAlways && ((part == hudhide::kGearIcon && g_noFightGear.load(std::memory_order_relaxed)) ||
                                     (part == hudhide::kMinimap && g_noFightMap.load(std::memory_order_relaxed))))
        return true;
    return mode == hudhide::kHidden ||
           (part == hudhide::kMinimap && g_noMap.load(std::memory_order_relaxed));
}
// Widgets hidden with SetVisible(false) (Hidden). The other parts are hudcanvas / own-movie clips: the Soul Splitter
// prompt (ApplySplitterPrompt), the wrath quick menu, the potion slots, the health bars and the minimap's picture
// (ApplyHiddenClips).
Element g_elements[] = {
    {hudhide::kMinimap, "minimap", 0x210},
    {hudhide::kButtonPrompts, "button prompts", 0x20C},
    {hudhide::kBossHealth, "boss health", 0x1EC},
    {hudhide::kComboCounter, "combo counter", 0x1DC},
    {hudhide::kGilt, "gilt counter and pop-ups", 0x1D0},  // and the gem / Boatman coin counter (ApplyElements)
    {hudhide::kReticle, "target reticle", 0x21C},
    // The top-right active gear icon (HudActiveGear, own SWF). Its ammo pips, overheat meter and Soul Splitter prompt
    // are hudcanvas clips: hidden with it by ApplyGearFollowers / ApplySplitterPrompt (hudhide).
    {hudhide::kGearIcon, "gear icon", 0x1F4},
};

SafetyHookInline g_hook;
void** g_uiManagerPtr = nullptr;  // global holding UIManager*
bool g_hideAll = false;           // current state (ini HideAll, flipped by the toggle key)
bool g_weHid = false;             // we forced the flag on last frame
int g_toggleKey = 'H';
bool g_keyWasDown = false;

using FindById_t = void*(__fastcall*)(void*, int);
using IsVisible_t = bool(__fastcall*)(void*);
using SetVisible_t = void(__fastcall*)(void*, bool);

void** Vtbl(void* obj) { return *reinterpret_cast<void***>(obj); }

std::atomic<int> g_editorHide{-1};  // camera editor: -1 none, 0 HUD shown, 1 hidden (overrides g_hideAll)

void PollToggle() {
    if (!g_toggleKey) return;
    bool down = input::KeyDown(g_toggleKey);
    if (down && !g_keyWasDown && g_editorHide.load(std::memory_order_relaxed) < 0 &&  // the editor has its own key
        input::HotkeysAllowed()) {  // not with Alt / a Windows key held, not on the way back to the game
        g_hideAll = !g_hideAll;
        logger::Write(g_hideAll ? "HUD: hidden (toggle key)" : "HUD: shown (toggle key)");
    }
    g_keyWasDown = down;
}

void ApplyHideAll() {
    if (!g_uiManagerPtr) return;
    auto ui = reinterpret_cast<uint8_t*>(*g_uiManagerPtr);
    if (!ui) return;
    bool gameWants = *reinterpret_cast<int32_t*>(ui + 0x1D8) > 0;  // refcount from script setHideUI
    int editor = g_editorHide.load(std::memory_order_relaxed);
    if (editor >= 0 ? editor == 1 : g_hideAll) {
        ui[0x08] = 1;
        g_weHid = true;
    } else if (g_weHid) {
        ui[0x08] = gameWants ? 1 : 0;  // hand the flag back to the game
        g_weHid = false;
    }
}

// What hides the hudcanvas clips this frame (hudhidelogic.h): the hide-UI flag as it is now (ours or the game's).
hudhide::State HideState() {
    hudhide::State s;
    auto ui = g_uiManagerPtr ? reinterpret_cast<uint8_t*>(*g_uiManagerPtr) : nullptr;
    s.hudHidden = ui && ui[0x08] != 0;
    s.hideGearIcon = PartHidden(hudhide::kGearIcon);
    s.hideSplitter = PartHidden(hudhide::kSplitterPrompt);
    s.hideBoss = PartHidden(hudhide::kBossHealth);
    s.hideWrath = PartHidden(hudhide::kWrathMenu);
    s.hidePotions = PartHidden(hudhide::kPotions);
    s.hideHealth = PartHidden(hudhide::kHealthBars);
    return s;
}

// ---- diagnostic: log the Flash paths the game reads/calls ([HUD] LogClipPaths = 1, undocumented) ----
SafetyHookInline g_getVarHook;
SafetyHookInline g_invokeHook;
std::mutex g_pathMutex;
std::set<std::string> g_seenPaths;

void LogPath(const char* kind, void* root, const char* path) {
    if (!path) return;
    std::lock_guard lock(g_pathMutex);
    if (g_seenPaths.size() > 2000) return;
    std::string key = std::string(kind) + path;
    if (!g_seenPaths.insert(key).second) return;
    logger::Info("HUD[paths]: {} root={:#x} {}", kind, reinterpret_cast<uintptr_t>(root), path);
}

bool __fastcall GetVariableDetour(void* root, void* out, const char* path) {
    LogPath("get", root, path);
    return g_getVarHook.call<bool>(root, out, path);
}

bool __fastcall InvokeDetour(void* root, const char* path, void* result, const void* args, unsigned n) {
    LogPath("invoke", root, path);
    return g_invokeHook.call<bool>(root, path, result, args, n);
}

// Probe likely clip names on the main HUD movie once, and log the AS2 ObjectInterface vtable.
struct GfxValue {
    void* objif;
    uint32_t type;
    uint32_t pad;
    union {
        double n;
        bool b;
        void* p;
        const char* s;
    };
};
using GetVariable_t = bool(__fastcall*)(void*, GfxValue*, const char*);
// ---- Flash clip helpers ----
// True if p points into the game exe's image (used to sanity-check vtable pointers before calling through them).
bool InImage(const void* p) {
    static uintptr_t lo = 0, hi = 0;
    if (!lo) {
        lo = memory::ModuleBase();
        auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(lo + reinterpret_cast<IMAGE_DOS_HEADER*>(lo)->e_lfanew);
        hi = lo + nt->OptionalHeader.SizeOfImage;
    }
    auto v = reinterpret_cast<uintptr_t>(p);
    return v >= lo && v < hi;
}

using SetVariable_t = bool(__fastcall*)(void*, const char*, const GfxValue*, int);

// AS2::MovieRoot of the main HUD movie (ui_core/HudHealth), reached through the minimap clip widget.
void* MainHudRoot(void* hud) {
    auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
    int id = *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(hud) + 0x210);
    auto w = reinterpret_cast<uint8_t*>(findById(hud, id));
    if (!w) return nullptr;
    void* movie = *reinterpret_cast<void**>(w + 0x190);
    return movie ? *reinterpret_cast<void**>(reinterpret_cast<uint8_t*>(movie) + 0x18) : nullptr;
}

void ReleaseValue(GfxValue& v) {
    if ((v.type & 0x40) && v.objif)
        reinterpret_cast<void(__fastcall*)(void*, GfxValue*, void*)>(Vtbl(v.objif)[2])(v.objif, &v, v.p);
    v = {};
}

bool GetNumber(void* root, const std::string& path, double& out) {
    GfxValue v{};
    bool ok = reinterpret_cast<GetVariable_t>(Vtbl(root)[0x128 / 8])(root, &v, path.c_str());
    uint32_t t = v.type & 0x8F;
    bool num = ok && (t == 3 || t == 4 || t == 5);
    if (num) out = t == 5 ? v.n : t == 3 ? static_cast<double>(*reinterpret_cast<int32_t*>(&v.n)) : static_cast<double>(*reinterpret_cast<uint32_t*>(&v.n));
    ReleaseValue(v);
    return num;
}

void SetNumber(void* root, const std::string& path, double n) {
    GfxValue v{};
    v.type = 5;
    v.n = n;
    reinterpret_cast<SetVariable_t>(Vtbl(root)[0x120 / 8])(root, path.c_str(), &v, 1);
}

void SetBool(void* root, const std::string& path, bool b) {
    GfxValue v{};
    v.type = 2;
    v.b = b;
    reinterpret_cast<SetVariable_t>(Vtbl(root)[0x120 / 8])(root, path.c_str(), &v, 1);
}

// [HUD] DebugHidePath = "id:path, id:path, ..." (diagnostic). id 0 = main HUD movie. F9 cycles which one is hidden.
std::vector<std::pair<int, std::string>> g_debugList;
size_t g_debugIndex = 0;
bool g_f9WasDown = false;

// Root of the movie owned by the control with this id (family A: own SWF at +0x188), or the main HUD movie for 0.
void* RootForId(void* hud, int id) {
    if (id == 0) return MainHudRoot(hud);
    auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
    auto c = reinterpret_cast<uint8_t*>(findById(hud, id));
    if (!c) return nullptr;
    void* movie = *reinterpret_cast<void**>(c + 0x188);
    if (!movie || !InImage(Vtbl(movie))) return nullptr;
    void* root = *reinterpret_cast<void**>(reinterpret_cast<uint8_t*>(movie) + 0x18);
    return root && InImage(Vtbl(root)) ? root : nullptr;
}

void ApplyDebugHide(void* hud) {
    if (g_debugList.empty()) return;
    bool down = input::KeyDown(VK_F9);
    if (down && !g_f9WasDown) {
        auto& [oid, opath] = g_debugList[g_debugIndex];
        if (void* r = RootForId(hud, oid)) SetBool(r, opath + "._visible", true);  // restore previous
        g_debugIndex = (g_debugIndex + 1) % g_debugList.size();
        logger::Info("HUD[debug]: hiding {}:{}", g_debugList[g_debugIndex].first, g_debugList[g_debugIndex].second);
    }
    g_f9WasDown = down;
    auto& [id, path] = g_debugList[g_debugIndex];
    if (void* r = RootForId(hud, id)) SetBool(r, path + "._visible", false);
}

// Last viewports drawn (pixels). Written by the SetViewport hook, read by the HUD update (pinning the Soul Splitter
// prompt under the gear icon, measuring the parts for the layout presets).
struct Box {
    int32_t left = 0, top = 0, width = 0, height = 0;
    int32_t bufferWidth = 0, bufferHeight = 0;
    bool valid = false;
};

// The square in the middle of the gear movie's box: where its 300 x 300 stage is drawn (the box is wider on wide screens).
Box GearSquare(Box b) {
    if (b.width > b.height) b.left += (b.width - b.height) / 2, b.width = b.height;
    return b;
}

// ---- layout: move / scale elements ([HUDLayout]) ----
struct LayoutElem {
    const wchar_t* key;   // ini key prefix: <key>X, <key>Y, <key>Scale
    int controlId;        // 0 = main HUD movie, else the control owning its own movie
    const char* path;     // clip path in that movie
    float dx = 0, dy = 0, scale = 100;
    void* cachedRoot = nullptr;
    double baseX = 0, baseY = 0, baseSX = 100, baseSY = 100;
    bool restore = false;  // was moved, now default again: write the original transform once
    std::atomic<void*> movie{nullptr};  // own-SWF parts: the control's GFx::MovieImpl (moved via its viewport)
    void* loggedMovie = nullptr;        // movie whose viewport was logged
    bool badMovieLogged = false;
    double stageW = 0, stageH = 0;  // own-SWF parts: the movie's stage (shown whole and centred in its viewport)
    Box defBox, drawnBox;           // own-SWF parts: viewport as the game gives it / as drawn (g_boxMutex)
    // The part's visible content where the game puts it, in its movie's stage units (own-SWF: its own stage, under
    // g_boxMutex; hudcanvas clips: _root, game thread). Scale is applied about its anchor (hudpresets::ScaleAnchor).
    hudpresets::Rect content;
    bool haveContent = false;
    hudpresets::SteadyRect steady;  // the gear icon: its content kept steady through the use flash (Measure)
    bool mirror = false;  // placed as the mirror image of the game's place (Top right; the gear icon also in the
                          // bottom corners: hudpresets::CornerMirrorX)
    bool corner = false;  // HUD corner Bottom left / right: placed from its corner place (hudpresets::CornerDef)
    bool docked = false;  // Potions while the health bars are moved: placed under them (PlacePotions)
    bool offSubs = false;  // ButtonPrompts: moved off the subtitle line this frame (SubtitleZoneNow)
    std::atomic<bool> drawnWithoutContent{false};  // own-SWF parts: last drawn moved from its whole stage (no content)
    bool active() const { return dx != 0 || dy != 0 || scale != 100 || mirror || docked || corner; }
};
// In hudpresets::kPartKeys order (the presets index both the same way).
LayoutElem g_layout[] = {
    {L"Health", 5000, "_root"},
    {L"Potions", 0, "_root.gearmenu"},
    {L"ActiveGear", 5017, "_root"},
    // The minimap is not a preset part: ApplyMinimap moves it together with its markers.
    {L"BossHealth", 0, "_root.bosshealth"},
    {L"ButtonPrompts", 0, "_root.cinemaHelper"},
    {L"Souls", 5005, "_root"},
};
static_assert(std::size(g_layout) == hudpresets::kParts);
constexpr int kHealthPart = 0;
constexpr int kPotionsPart = 1;
constexpr int kSoulsPart = 5;  // g_layout / kPartKeys index of Souls: gilt counter + gem counter
constexpr int kPromptsPart = 4;  // ButtonPrompts
constexpr int kSoulsControlId = 5005;

// HealthSide = Right: the health movie's root is flipped (ApplyHealthFlip, game thread). SetViewportDetour and Measure
// map its content flipped only while the flip is really on the movie.
std::atomic<bool> g_healthFlipped{false};
std::atomic<int> g_corner{hudpresets::kTopLeft};  // [HUDLayout] HealthSide ("HUD corner"), LoadSettings

// The gem / Boatman coin counter (see the top of the file): found each HUD update (FindBoatman), moved with Souls.
struct {
    std::atomic<void*> movie{nullptr};  // its GFx::MovieImpl (SetViewportDetour)
    int id = 0;                         // its control id (game thread; 0 = not found)
    uint64_t scanAt = 0;                // frame of the last search
    Box defBox, drawnBox;               // viewport as the game gives it / as drawn (g_boxMutex)
    hudpresets::Rect content;           // visible content in its stage (HudSouls 550x85), g_boxMutex
    bool haveContent = false;
} g_boatman;
struct StageSize {
    int controlId;
    double w, h;
};
constexpr StageSize kStageSizes[] = {{5000, 600, 256}, {5017, 300, 300}, {5005, 550, 85}};  // own-SWF movies
constexpr double kStageW = 1280.0, kStageH = 720.0;  // hudcanvas stage
bool ClipBounds(void* root, const std::string& clip, hudpresets::Rect& out);  // MovieClip.getBounds(_root), below

// A rect in a movie's stage, mirrored in it (the movie's root flipped: x -> stage width - x).
hudpresets::Rect FlipInStage(const hudpresets::Rect& r, double sw) { return {sw - r.r, r.t, sw - r.l, r.b}; }

// Stage rect -> pixels in a viewport that shows the stage whole and centred.
hudpresets::Rect StageToBox(const hudpresets::Rect& r, const Box& b, double sw, double sh, double* scaleOut = nullptr) {
    double s = std::min(b.width / sw, b.height / sh);
    double ox = b.left + (b.width - sw * s) / 2, oy = b.top + (b.height - sh * s) / 2;
    if (scaleOut) *scaleOut = s;
    return {ox + r.l * s, oy + r.t * s, ox + r.r * s, oy + r.b * s};
}

void StageSizeOf(int controlId, double& sw, double& sh) {
    sw = sh = 0;
    for (auto& st : kStageSizes)
        if (st.controlId == controlId) sw = st.w, sh = st.h;
}

hudpresets::CornerScene SceneNow(double w, double h);  // below

// Part `e`'s content (pixels where the game puts it: `def`) with its [HUDLayout] values applied on a w x h screen:
// scaled about its anchor, moved by X / Y (`unit` pixels each), kept on screen (hudpresets::Place); the mirror image
// with HealthSide = Right (hudpresets::PlaceSide).
hudpresets::Rect PlaceElem(const LayoutElem& e, const hudpresets::Rect& def, double unit, double w, double h) {
    hudpresets::Part p;
    p.valid = true;
    p.def = def;
    p.unit = unit;
    hudpresets::ScaleAnchor(def, w, h, p.px, p.py);
    if (e.corner) {  // a bottom corner: from its corner place (hudpresets::CornerDef)
        int i = static_cast<int>(&e - g_layout);
        hudpresets::CornerScene sc = SceneNow(w, h);
        if (i == kHealthPart) sc.health = def, sc.haveHealth = true;
        if (sc.haveHealth || (i != kSoulsPart && i != kPotionsPart))
            return hudpresets::Place(hudpresets::CornerPart(sc, i, p), hudpresets::CornerValues(sc.corner, i, {e.dx, e.dy, e.scale}),
                                     w, h);
    }
    return hudpresets::PlaceSide(p, {e.dx, e.dy, e.scale}, w, h, e.mirror);
}

// The potion slots' visible content in _root's coordinates: the slot row's backing (potionIconContainer's shape at
// 0,0 - 102.65,51.6 in the container, hudcanvas sprite 537), through the container's and gearmenu's transforms. Not
// MovieClip.getBounds of the clips: _root.gearmenu also holds the d-pad glyph, its backing and two more slots far
// off to the side (1765x920 px at 1440p), which put the group's anchor and on-screen clamp in the wrong place.
bool PotionContent(void* root, hudpresets::Rect& out) {
    const std::string g = "_root.gearmenu", c = g + ".potionIconContainer";
    double gx, gy, gsx = 100, gsy = 100, cx, cy, csx = 100, csy = 100;
    if (!GetNumber(root, g + "._x", gx) || !GetNumber(root, g + "._y", gy) || !GetNumber(root, c + "._x", cx) ||
        !GetNumber(root, c + "._y", cy))
        return false;
    GetNumber(root, g + "._xscale", gsx);
    GetNumber(root, g + "._yscale", gsy);
    GetNumber(root, c + "._xscale", csx);
    GetNumber(root, c + "._yscale", csy);
    constexpr double kW = 102.65, kH = 51.6;
    double ax = gsx / 100, ay = gsy / 100;
    double l = gx + ax * cx, t = gy + ay * cy;
    double r = l + ax * csx / 100 * kW, b = t + ay * csy / 100 * kH;
    out = {std::min(l, r), std::min(t, b), std::max(l, r), std::max(t, b)};
    return out.w() > 0 && out.h() > 0;
}

// A hudcanvas part's content in _root's coordinates as drawn now.
bool CanvasContent(void* root, const LayoutElem& e, hudpresets::Rect& out) {
    return &e == &g_layout[kPotionsPart] ? PotionContent(root, out) : ClipBounds(root, e.path, out);
}

// ---- layout through the movie viewport (own-SWF parts) ----
struct Viewport {  // Scaleform Render::Viewport, as the control draw fills it (0x140A0476F)
    int32_t bufferWidth, bufferHeight;
    int32_t left, top, width, height;  // the control's rectangle in pixels
    int32_t scissorLeft, scissorTop, scissorWidth, scissorHeight;
    uint32_t flags;
    float scale, aspectRatio;
};
static_assert(sizeof(Viewport) == 0x34);

SafetyHookInline g_viewportHook;
uintptr_t g_setViewport = 0;          // hooked MovieImpl::SetViewport; 0 = viewport layout off (clip fallback)
std::atomic<void*> g_mainMovie{nullptr};  // hudcanvas movie (parent movie of the minimap clip)
void* g_loggedMainMovie = nullptr;

std::mutex g_boxMutex;

std::atomic<int> g_presetLevel{hudpresets::kOriginal};  // [HUDLayout] Preset line (LoadSettings)
std::atomic<int> g_presetW{0}, g_presetH{0};           // screen the preset was last worked out for
std::atomic<int> g_presetCorner{-1};                   // and the HUD corner
// A part with its own movie was not on screen when the preset was worked out (the gilt counter, shown only when gilt
// changes): its [HUDLayout] values were kept, whatever they were. Worked out again once it has been drawn.
std::atomic<bool> g_presetMissing{false};
std::atomic<bool> g_measureNow{false};

// ---- the first frames in the world (hudstartlogic.h): the HUD's movies are drawn off screen until the layout is known
constexpr uint64_t kMaxHoldFrames = 30;
std::atomic<bool> g_holdUpdate{false};       // the last HUD update wants the HUD held (hudstart::HoldFor)
std::atomic<unsigned> g_holdReasons{0};      // what held it in this run (bits: first update, preset, content, screen)
std::atomic<int> g_layoutW{0}, g_layoutH{0};  // main HUD screen the last HUD update placed the hudcanvas parts on
std::atomic<bool> g_anyActive{false};         // some part is moved or scaled ([HUDLayout] values, corner)
std::atomic<uint64_t> g_hudFrame{0};          // framelimiter frame of the last Hud::Update
hudstart::HoldGate g_gate;                    // drawing thread
hudstart::OddRun g_partOdd[hudpresets::kParts], g_boatmanOdd;  // drawing thread (OddViewport)
hudstart::ViewEcho g_echo[8];  // per movie we move or hold (Forward's `which`: kTraceGem is the last), drawing thread
int g_oddLogs = 0;
std::atomic<void (*)(const DrawTrace&)> g_drawTrace{nullptr};  // hudtest
Box g_mainBox;  // hudcanvas movie
Box g_gearBox;  // ActiveGear control, after our move/scale
Box g_gearDefaultBox;  // ActiveGear control, as the game draws it

bool SameScreen(const Box& b, const Viewport& v) {
    std::lock_guard lock(g_boxMutex);
    return b.valid && b.bufferWidth == v.bufferWidth && b.bufferHeight == v.bufferHeight;
}

void StoreBox(Box& b, const Viewport& v) {
    std::lock_guard lock(g_boxMutex);
    b = {v.left, v.top, v.width, v.height, v.bufferWidth, v.bufferHeight, v.width > 0 && v.height > 0};
}

// The health part's content where the game puts it (pixels), on a w x h screen; false while its movie was not drawn
// on that screen yet.
bool HealthDef(double w, double h, hudpresets::Rect& out) {
    const LayoutElem& e = g_layout[kHealthPart];
    Box b;
    hudpresets::Rect c;
    bool have;
    {
        std::lock_guard lock(g_boxMutex);
        b = e.defBox;
        c = e.content;
        have = e.haveContent;
    }
    if (!g_setViewport || !b.valid || b.bufferWidth != static_cast<int>(w) || b.bufferHeight != static_cast<int>(h))
        return false;
    double sw = 0, sh = 0;
    StageSizeOf(e.controlId, sw, sh);
    if (!have) c = {0, 0, sw, sh};
    out = StageToBox(c, b, sw, sh);
    return true;
}

// hudpresets::HealthDrift of the health movie's box on this screen (0 = 16:9 or not seen yet). Any thread.
double DriftNow(double w, double h) {
    const LayoutElem& e = g_layout[kHealthPart];
    Box b;
    {
        std::lock_guard lock(g_boxMutex);
        b = e.defBox;
    }
    if (!b.valid || b.bufferWidth != static_cast<int>(w) || b.bufferHeight != static_cast<int>(h)) return 0;
    double sw = 0, sh = 0;
    StageSizeOf(e.controlId, sw, sh);
    return sw > 0 && sh > 0 ? hudpresets::HealthDrift(StageToBox({}, b, sw, sh).l, w, h) : 0;
}

// The potion slots (content `def`, pixels where the game puts it) docked under the health bars wherever those go:
// the game's offset from the health part's final rect, scaled with its Scale, the mirror image with HealthSide =
// Right (hudpresets::PlaceDockedSide); their own X / Y / Scale move and size them from there. Without a measured
// health part: placed on their own (PlaceElem).
// A clip that belongs to the health group (content `def`, pixels where the game puts it) docked to the health part
// wherever it goes (hudpresets::PlaceDockedSide with its own layout `own`); false without a measured health part.
// In a bottom corner both go to their corner places first (the potion slots above the bars, the combo counter
// above them: hudpresets::CornerDef / CornerCombo). `combo`: the clip is the combo counter.
bool DockToHealth(const hudpresets::Rect& game, double unit, const hudpresets::Layout& own, double w, double h,
                  hudpresets::Rect& out, bool combo = false) {
    hudpresets::Rect hd;
    if (!HealthDef(w, h, hd)) return false;
    const hudpresets::Rect def = hudpresets::BesideHealth(game, DriftNow(w, h));  // wide screens: the game's 16:9 distance
    const LayoutElem& he = g_layout[kHealthPart];
    hudpresets::Part lead, f;
    lead.valid = f.valid = true;
    lead.def = hd;
    lead.unit = h / 720.0;  // own-SWF parts: 1 unit = 1 pixel at 720p (SetViewportDetour)
    hudpresets::ScaleAnchor(hd, w, h, lead.px, lead.py);
    f.def = def;
    f.unit = unit;
    hudpresets::ScaleAnchor(def, w, h, f.px, f.py);
    if (he.corner) {
        hudpresets::CornerScene sc = SceneNow(w, h);
        sc.haveHealth = true;
        sc.health = hd;
        hudpresets::Part vf = f;
        vf.def = combo ? hudpresets::CornerCombo(sc, def) : hudpresets::CornerDef(sc, kPotionsPart, def);
        hudpresets::ScaleAnchor(vf.def, w, h, vf.px, vf.py);
        hudpresets::Layout ownV = combo ? own : hudpresets::CornerValues(sc.corner, kPotionsPart, own);
        out = hudpresets::PlaceDocked(vf, ownV, hudpresets::CornerPart(sc, kHealthPart, lead),
                                      hudpresets::CornerValues(sc.corner, kHealthPart, {he.dx, he.dy, he.scale}), w, h);
        return true;
    }
    out = hudpresets::PlaceDockedSide(f, own, lead, {he.dx, he.dy, he.scale}, w, h, he.mirror);
    return true;
}

hudpresets::Rect PlacePotions(const LayoutElem& e, const hudpresets::Rect& def, double unit, double w, double h) {
    hudpresets::Rect r;
    if (!DockToHealth(def, unit, {e.dx, e.dy, e.scale}, w, h, r)) return PlaceElem(e, def, unit, w, h);
    return r;
}

std::string Narrow(const wchar_t* w) {
    std::string s;
    for (; *w; ++w) s += static_cast<char>(*w);
    return s;
}

void LogViewport(const char* what, const Viewport& v) {
    bool full = v.left <= 0 && v.top <= 0 && v.left + v.width >= v.bufferWidth && v.top + v.height >= v.bufferHeight;
    logger::Info("HUD: {} viewport {},{} {}x{} on {}x{}{}", what, v.left, v.top, v.width, v.height, v.bufferWidth,
                 v.bufferHeight, full ? " (full screen)" : "");
}

// Listeners with their registration site (file, line): each call is timed, the slowest of a frame is named in the long
// frame line (diag/perf).
template <class Fn>
struct Listener {
    Fn fn;
    const char* site;
    int line;
};
using DrawFn = void (*)(void* root);
using UpdateFn = void (*)(void* hud, void* movie);
Listener<DrawFn> g_drawListeners[32] = {};      // 9 in use on 2026-11-30 (8 dropped the 9th silently)
Listener<UpdateFn> g_updateListeners[16] = {};  // up to 8 in use on 2026-12-14 (with the update probes)

template <class Fn, size_t N>
bool AddTo(Listener<Fn> (&list)[N], Fn fn, const std::source_location& at) {
    for (auto& slot : list)
        if (!slot.fn) {
            slot.site = perflogic::BaseName(at.file_name());
            slot.line = static_cast<int>(at.line());
            slot.fn = fn;  // last: the game thread may already be going through the list
            return true;
        }
    return false;
}

template <class L, class... A>
void Call(const L& l, A... args) {
    int64_t t0 = diag::perf::Qpc();
    l.fn(args...);
    diag::perf::NoteListener(l.site, l.line, diag::perf::Qpc() - t0);
}

// The Souls part where the game puts it (pixels): the gilt counter's content `gilt` joined with the gem counter's, when
// that was drawn on this screen (else the gilt counter alone).
hudpresets::Rect SoulsGroup(const hudpresets::Rect& gilt, int bufferW, int bufferH) {
    Box b;
    hudpresets::Rect c;
    bool have;
    {
        std::lock_guard lock(g_boxMutex);
        b = g_boatman.defBox;
        c = g_boatman.content;
        have = g_boatman.haveContent;
    }
    if (!b.valid || b.bufferWidth != bufferW || b.bufferHeight != bufferH) return gilt;
    double sw = 0, sh = 0;
    StageSizeOf(kSoulsControlId, sw, sh);
    if (!have) c = {0, 0, sw, sh};  // not measured yet: the whole stage
    return hudpresets::Union(gilt, StageToBox(c, b, sw, sh));
}

// The viewport `vp` (the box the game gives a piece of a part whose content `d` goes to `n` at Scale `scale`), scaled
// and shifted with it (hudpresets::PlacePiece).
Viewport MovedViewport(const Viewport& vp, const hudpresets::Rect& d, const hudpresets::Rect& n, double scale) {
    hudpresets::Rect box{double(vp.left), double(vp.top), double(vp.left) + vp.width, double(vp.top) + vp.height};
    hudpresets::Rect m = hudpresets::PlacePiece(d, n, scale, box);
    Viewport v = vp;
    v.width = std::max(1, static_cast<int32_t>(std::lround(m.w())));
    v.height = std::max(1, static_cast<int32_t>(std::lround(m.h())));
    v.left = static_cast<int32_t>(std::lround(m.l));
    v.top = static_cast<int32_t>(std::lround(m.t));
    return v;
}

// A part's own movie given a viewport that is not its place on the screen: the whole buffer (a movie made again on a
// level load first gets its full size, e.g. the gear icon 0,0 1280x720 or Souls 0,0 550x85 on 550x85) or another
// buffer than the hudcanvas movie's. Not where the game puts the part: not stored (the followers would follow it).
bool OddViewport(const Viewport& vp) {
    if (vp.left <= 0 && vp.top <= 0 && vp.width >= vp.bufferWidth && vp.height >= vp.bufferHeight) return true;
    std::lock_guard lock(g_boxMutex);
    return g_mainBox.valid && (vp.bufferWidth != g_mainBox.bufferWidth || vp.bufferHeight != g_mainBox.bufferHeight);
}

// Is the HUD held off screen for this draw (hudstartlogic.h)? Drawing thread; once per draw of one of our movies.
bool HoldNow(const Viewport& vp) {
    int w = vp.bufferWidth, h = vp.bufferHeight;
    // Only while the gameplay HUD updates (a movie pointer kept from the last level is never held).
    bool live = framelimiter::Frame() - g_hudFrame.load(std::memory_order_relaxed) <= 2;
    bool pending = live && hudstart::PresetPending(g_presetLevel.load(std::memory_order_relaxed), hudpresets::kCount,
                                                   g_presetW, g_presetH, g_presetCorner, w, h,
                                                   g_corner.load(std::memory_order_relaxed));
    // A new screen size: the hudcanvas parts were placed for the old one (the last HUD update).
    bool screen = live && (g_layoutW != w || g_layoutH != h) &&
                  (g_anyActive.load(std::memory_order_relaxed) ||
                   (minimapmove::InCorner(g_presetLevel.load(std::memory_order_relaxed)) &&
                    minimapmove::CornerShift(g_layoutW, g_layoutH) != minimapmove::CornerShift(w, h)));
    bool want = live && (g_holdUpdate.load(std::memory_order_relaxed) || pending || screen);
    if (pending) g_holdReasons |= 2;
    if (screen) g_holdReasons |= 8;
    bool was = g_gate.on, gaveUp = g_gate.gaveUp;
    uint64_t held = g_gate.held;
    bool hold = g_gate.Step(want, framelimiter::Frame(), kMaxHoldFrames);
    if (was && !g_gate.on) {
        unsigned r = g_holdReasons.exchange(0);
        logger::Info("HUD: shown after {} frame(s) off screen until its layout was known ({}{}{}{}) on {}x{}", held,
                     r & 1 ? "first frame in the world " : "", r & 2 ? "preset worked out " : "",
                     r & 4 ? "part content measured " : "", r & 8 ? "new screen size " : "", w, h);
    }
    if (g_gate.gaveUp && !gaveUp)
        logger::Info("HUD: layout still not known after {} frames on {}x{}: the HUD is shown anyway", kMaxHoldFrames, w, h);
    return hold;
}

hudstart::ViewRect ViewRectOf(const Viewport& v) { return {v.left, v.top, v.width, v.height, v.bufferWidth, v.bufferHeight}; }

// A gilt / gem counter (HudSouls) the layout doesn't know yet (issue #9). The game makes the HUD's movies again when a menu closes and
// first gives each one the whole screen as its viewport; what is drawn next is the movie as it was then: the coin, no digits, about
// 4.4 times its size at the middle left. For the counters it knows DS2Fix keeps that off screen (OddViewport), but it knows them by
// their address, and that changes when other UI memory was used in between: most of all by the Skills menu, after a level-up. So a
// new one is known by its coin clip. The set-up viewport comes three times, first before the clips are there, so a movie is asked a
// few times. Drawing thread.
constexpr int kCounterCache = 16, kCounterAsks = 6;
struct {
    void* movie = nullptr;
    bool counter = false;
    int asked = 0;
    hudstart::OddRun odd;
} g_unknown[kCounterCache];
int g_unknownNext = 0;
bool NewCounterHeld(void* movie, void* root, const Viewport& vp) {
    if (!OddViewport(vp)) return false;
    int i = 0;
    while (i < kCounterCache && g_unknown[i].movie != movie) ++i;
    if (i == kCounterCache) {
        i = g_unknownNext;
        g_unknownNext = (g_unknownNext + 1) % kCounterCache;
        g_unknown[i] = {movie};
    }
    auto& u = g_unknown[i];
    if (!u.counter && u.asked < kCounterAsks) {
        ++u.asked;
        double x = 0;
        u.counter = root && GetNumber(root, "_root.soulDisplay._x", x) && GetNumber(root, "_root.soulDisplayHL._x", x);
        if (u.counter)
            logger::Info("HUD: new gilt / gem counter at {} given its set-up viewport {},{} {}x{} on {}x{} before the layout knows it: "
                         "drawn off screen", movie, vp.left, vp.top, vp.width, vp.height, vp.bufferWidth, vp.bufferHeight);
    }
    return u.counter && u.odd.Step(true, framelimiter::Frame(), kMaxHoldFrames);
}

void ForgetUnknown(void* movie) {  // its address may come back as another movie
    for (auto& u : g_unknown)
        if (u.movie == movie) u = {};
}

// Hands the viewport to the game; held: moved past the screen's right edge (nothing of the movie is drawn; the movie,
// its show / hide state and the viewport the layout worked out are untouched). `which`: hudtest trace id.
void Forward(void* movie, const Viewport& def, const Viewport& v, bool hold, int which) {
    Viewport out = v;
    if (hold) out.left = v.bufferWidth + 16;
    g_echo[which].Handed(movie, ViewRectOf(def), ViewRectOf(out));
    if (auto trace = g_drawTrace.load(std::memory_order_relaxed))
        trace({framelimiter::Frame(), which, hold, v.left, v.top, v.width, v.height, def.left, def.top, def.width,
               def.height, v.bufferWidth, v.bufferHeight, GetCurrentThreadId()});
    g_viewportHook.call<void>(movie, &out);
}

// The gem counter's viewport: moved and scaled with the Souls part (the gilt counter's box as the game last gave it).
void BoatmanViewport(void* movie, const Viewport* vp, bool hold, bool odd) {
    if (odd) {  // its full-size set-up viewport: kept off screen, not stored
        Forward(movie, *vp, *vp, true, kTraceGem);
        return;
    }
    StoreBox(g_boatman.defBox, *vp);
    LayoutElem& e = g_layout[kSoulsPart];
    Box souls;
    hudpresets::Rect c;
    bool have;
    {
        std::lock_guard lock(g_boxMutex);
        souls = e.defBox;
        c = e.content;
        have = e.haveContent;
    }
    if (!e.active() || !souls.valid || souls.bufferWidth != vp->bufferWidth || souls.bufferHeight != vp->bufferHeight) {
        StoreBox(g_boatman.drawnBox, *vp);
        Forward(movie, *vp, *vp, hold, kTraceGem);
        return;
    }
    double sw = 0, sh = 0;
    StageSizeOf(kSoulsControlId, sw, sh);
    if (!have) c = {0, 0, sw, sh};
    hudpresets::Rect d = SoulsGroup(StageToBox(c, souls, sw, sh), vp->bufferWidth, vp->bufferHeight);
    hudpresets::Rect n = PlaceElem(e, d, vp->bufferHeight / 720.0, vp->bufferWidth, vp->bufferHeight);
    Viewport v = MovedViewport(*vp, d, n, e.scale);
    StoreBox(g_boatman.drawnBox, v);
    Forward(movie, *vp, v, hold, kTraceGem);
}

thread_local const Viewport* g_drawViewport = nullptr;  // the viewport while the draw listeners run (DrawViewport)

// Every Scaleform movie given a viewport lately (any movie, not only the HUD's): for the dev toolkit's `movies` /
// `movieget` / `movieset` commands (finding which movie draws something on screen) and transition.cpp. Drawing thread
// writes. A movie is forgotten as the game destroys it (MovieDtorDetour): a menu closed a few frames ago was still in
// the list with its memory freed, and reading it crashed (two test sessions, 2026-12-17).
constexpr int kSeenMovies = 48;
struct SeenMovie {
    void* movie = nullptr;
    int l = 0, t = 0, w = 0, h = 0;
    uint64_t frame = 0;
};
SeenMovie g_seen[kSeenMovies];
std::mutex g_seenMutex;
void NoteMovie(void* movie, const Viewport* vp) {
    std::lock_guard lock(g_seenMutex);
    uint64_t f = framelimiter::Frame();
    int slot = -1, oldest = 0;
    for (int i = 0; i < kSeenMovies; ++i) {
        if (g_seen[i].movie == movie) {
            slot = i;
            break;
        }
        if (g_seen[i].frame < g_seen[oldest].frame) oldest = i;
    }
    if (slot < 0) slot = oldest;
    g_seen[slot] = {movie, vp->left, vp->top, vp->width, vp->height, f};
}

SafetyHookInline g_movieDtorHook;
std::atomic<unsigned> g_moviesForgotten{0};
void __fastcall MovieDtorDetour(void* movie) {
    ForgetUnknown(movie);
    {
        std::lock_guard lock(g_seenMutex);
        for (SeenMovie& m : g_seen)
            if (m.movie == movie) {
                m = {};
                g_moviesForgotten.fetch_add(1, std::memory_order_relaxed);
            }
    }
    dialogwide::Forget(movie);
    g_movieDtorHook.call<void>(movie);
}

// The character menu's Character and Inventory pages draw a second HudHealth movie over the Character Stats panel; the
// game places it by fractions of the window, which leaves the panel on screens that aren't 16:9 (menuhealthlogic.h).
// Its viewport goes where the menu's stage has it. `movie` is none of the HUD's; the URL is read once per menu opening
// (again after 2 frames without a draw: the address may be another movie's by then). Drawing thread.
MenuHealthSeen g_menuHealth;
std::mutex g_menuHealthMutex;
bool MenuHealthViewport(void* movie, void* root, const Viewport& vp, Viewport& out) {
    namespace mh = menuhealth;
    const mh::Box b{vp.left, vp.top, vp.width, vp.height};
    if (!root || !mh::Candidate(b, vp.bufferWidth, vp.bufferHeight)) return false;
    static struct {
        void* movie = nullptr;
        uint64_t frame = 0;
        bool health = false;
    } seen[4];
    static unsigned next = 0;
    const uint64_t frame = framelimiter::Frame();
    auto* s = &seen[0];
    for (auto& e : seen)
        if (e.movie == movie) s = &e;
    if (s->movie != movie || s->frame + 2 < frame) {
        if (s->movie != movie) s = &seen[next++ % std::size(seen)];
        std::string url;
        s->movie = movie;
        s->health = gfx::GetString(root, "_root._url", url) && url.find("HudHealth") != std::string::npos;
    }
    s->frame = frame;
    if (!s->health) return false;
    mh::Box n = b;
    const bool moved = mh::Fix(b, vp.bufferWidth, vp.bufferHeight, n);
    {
        std::lock_guard lock(g_menuHealthMutex);
        g_menuHealth = {movie, frame, b.l, b.t, b.w, b.h, n.l, n.t, n.w, n.h, vp.bufferWidth, vp.bufferHeight};
    }
    if (!moved) return false;
    static int loggedW = 0, loggedH = 0;
    if (loggedW != vp.bufferWidth || loggedH != vp.bufferHeight) {
        loggedW = vp.bufferWidth, loggedH = vp.bufferHeight;
        logger::Info("HUD: character menu health block {},{} {}x{} -> {},{} {}x{} on {}x{} (on its panel)", b.l, b.t, b.w, b.h,
                     n.l, n.t, n.w, n.h, vp.bufferWidth, vp.bufferHeight);
    }
    out = vp;
    out.left = n.l, out.top = n.t, out.width = n.w, out.height = n.h;
    return true;
}

void __fastcall SetViewportDetour(void* movie, const Viewport* vp) {
    if (movie && vp) NoteMovie(movie, vp);
    if (movie)
        if (void* root = *reinterpret_cast<void**>(reinterpret_cast<uint8_t*>(movie) + 0x18)) {
            g_drawViewport = vp;
            diag::perf::CpuScope perfScope(diag::perf::kOurHud);
            for (const auto& l : g_drawListeners)
                if (l.fn) Call(l, root);
            g_drawViewport = nullptr;
        }
    if (movie && vp && vp->bufferWidth > 0 && vp->bufferHeight > 0 && vp->bufferHeight < 32768) {
        bool main = movie == g_mainMovie.load(std::memory_order_relaxed);
        bool boatman = movie == g_boatman.movie.load(std::memory_order_relaxed);
        LayoutElem* part = nullptr;
        for (auto& e : g_layout)
            if (e.controlId != 0 && movie == e.movie.load(std::memory_order_relaxed)) part = &e;
        if (!main && !boatman && !part) {
            Viewport v;
            void* root = *reinterpret_cast<void**>(reinterpret_cast<uint8_t*>(movie) + 0x18);
            if (NewCounterHeld(movie, root, *vp)) {
                v = *vp;
                v.left = vp->bufferWidth + 16;  // past the right edge, as Forward's hold
                g_viewportHook.call<void>(movie, &v);
                return;
            }
            if (MenuHealthViewport(movie, root, *vp, v)) {
                g_viewportHook.call<void>(movie, &v);
                return;
            }
            ::dialogwide::Box box;
            if (dialogwide::OnViewport(movie, root, {vp->left, vp->top, vp->width, vp->height}, vp->bufferWidth,
                                       vp->bufferHeight, box)) {
                v = *vp;
                v.left = box.l, v.top = box.t, v.width = box.w, v.height = box.h;
                g_viewportHook.call<void>(movie, &v);
                return;
            }
            g_viewportHook.call<void>(movie, vp);
            return;
        }
        // Our own viewport handed back by the game (hudstart::ViewEcho): the game's it stands for.
        Viewport game = *vp;
        hudstart::ViewRect g;
        if (g_echo[main ? kTraceMain : boatman ? kTraceGem : static_cast<int>(part - g_layout)].Echo(movie, ViewRectOf(*vp), g)) {
            game.left = g.l, game.top = g.t, game.width = g.w, game.height = g.h;
            vp = &game;
        }
        // A part's set-up viewport: off screen and not stored, also while the HUD doesn't update (a load, a menu).
        hudstart::OddRun* run = boatman ? &g_boatmanOdd : part ? &g_partOdd[part - g_layout] : nullptr;
        bool odd = run && run->Step(OddViewport(*vp), framelimiter::Frame(), kMaxHoldFrames);
        if (odd && g_oddLogs < 10) {
            ++g_oddLogs;
            logger::Info("HUD: {} movie given its set-up viewport {},{} {}x{} on {}x{}: drawn off screen, not taken as its "
                         "place", boatman ? "gem counter" : Narrow(part->key), vp->left, vp->top, vp->width, vp->height,
                         vp->bufferWidth, vp->bufferHeight);
        }
        bool hold = HoldNow(*vp) || odd;
        if (main) {
            StoreBox(g_mainBox, *vp);
            if (movie != g_loggedMainMovie) {
                g_loggedMainMovie = movie;
                LogViewport("main HUD movie", *vp);
            }
            Forward(movie, *vp, *vp, hold, kTraceMain);
            return;
        }
        if (boatman) {
            BoatmanViewport(movie, vp, hold, odd);
            return;
        }
        {
            LayoutElem& e = *part;
            int which = static_cast<int>(part - g_layout);
            if (odd) {  // its set-up viewport (OddViewport): kept off screen, not stored
                Forward(movie, *vp, *vp, true, which);
                return;
            }
            if (e.loggedMovie != movie) {
                e.loggedMovie = movie;
                LogViewport(Narrow(e.key).c_str(), *vp);
            }
            bool gear = e.controlId == 5017;
            if (gear) StoreBox(g_gearDefaultBox, *vp);
            StoreBox(e.defBox, *vp);
            // First seen on this screen while the preset was worked out without it: measured in the next update.
            if (g_presetMissing.load(std::memory_order_relaxed) && !SameScreen(e.drawnBox, *vp)) g_measureNow = true;
            if (!e.active()) {
                if (gear) StoreBox(g_gearBox, *vp);
                StoreBox(e.drawnBox, *vp);
                e.drawnWithoutContent = false;
                Forward(movie, *vp, *vp, hold, which);
                return;
            }
            // HUD units: 1 unit = 1 pixel at 720p. The content is scaled about its anchor (the corner / edge nearest
            // the screen edge it sits at) and kept on screen; the box moves with it (same scale, same shift). Souls:
            // the content is both counters (SoulsGroup); the gem counter's box moves the same way (BoatmanViewport).
            double k = vp->bufferHeight / 720.0;
            double sw = 0, sh = 0;
            StageSizeOf(e.controlId, sw, sh);
            hudpresets::Rect c{0, 0, sw, sh};  // not measured yet: the whole stage
            {
                std::lock_guard lock(g_boxMutex);
                if (e.haveContent) c = e.content;
                e.drawnWithoutContent = !e.haveContent;
            }
            Box gameBox{vp->left, vp->top, vp->width, vp->height, vp->bufferWidth, vp->bufferHeight, true};
            hudpresets::Rect d = StageToBox(c, gameBox, sw, sh);
            if (&e == &g_layout[kSoulsPart]) d = SoulsGroup(d, vp->bufferWidth, vp->bufferHeight);
            hudpresets::Rect n = PlaceElem(e, d, k, vp->bufferWidth, vp->bufferHeight);
            // Flipped health art: the content sits mirrored in its stage, so the box is placed from that.
            hudpresets::Rect from = d;
            if (&e == &g_layout[kHealthPart] && g_healthFlipped.load(std::memory_order_relaxed))
                from = StageToBox(FlipInStage(c, sw), gameBox, sw, sh);
            Viewport v = MovedViewport(*vp, from, n, e.scale);
            if (gear) StoreBox(g_gearBox, v);
            StoreBox(e.drawnBox, v);
            Forward(movie, *vp, v, hold, which);
            return;
        }
    }
    g_viewportHook.call<void>(movie, vp);
}

// A control's movie, if it is a GFx::MovieImpl whose SetViewport is the function we hooked (else nullptr).
void* CheckedMovie(void* movie) {
    if (!movie || !InImage(Vtbl(movie))) return nullptr;
    return reinterpret_cast<uintptr_t>(Vtbl(movie)[0x50 / 8]) == g_setViewport ? movie : nullptr;
}

// The gem counter's movie: the HudSouls control other than the gilt counter (same class: same update function, vtable
// slot 0x228). The Hud object has no id field for it: the HUD window's ids (5000-5099) are searched, about every 2 s
// until found, and the id is kept while it still holds such a control.
constexpr int kBoatmanFirstId = 5000, kBoatmanLastId = 5099;
void* FindBoatman(void* hud) {
    auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
    int giltId = *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(hud) + kSoulsIdOffset);
    auto gilt = reinterpret_cast<uint8_t*>(findById(hud, giltId));
    if (!gilt || !InImage(Vtbl(gilt))) return nullptr;
    void* update = Vtbl(gilt)[0x228 / 8];
    auto souls = [&](int id) -> uint8_t* {
        if (id == giltId || id == kSoulsControlId) return nullptr;  // the gilt counter (g_layout's Souls control)
        auto c = reinterpret_cast<uint8_t*>(findById(hud, id));
        return c && InImage(Vtbl(c)) && Vtbl(c)[0x228 / 8] == update ? c : nullptr;
    };
    uint8_t* c = g_boatman.id ? souls(g_boatman.id) : nullptr;
    if (!c) {
        g_boatman.id = 0;
        uint64_t frame = framelimiter::Frame();
        if (g_boatman.scanAt && frame - g_boatman.scanAt < 120) return nullptr;
        g_boatman.scanAt = frame;
        for (int id = kBoatmanFirstId; id <= kBoatmanLastId && !c; ++id)
            if ((c = souls(id))) g_boatman.id = id;
        if (!c) return nullptr;
        logger::Info("HUD: gem counter found (control {}, gilt counter {}): moves and scales with Souls", g_boatman.id,
                     giltId);
    }
    return CheckedMovie(*reinterpret_cast<void**>(c + 0x188));
}

void ApplyElements(void* hud) {
    auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
    auto apply = [&](int id, bool reshow) {
        void* w = findById(hud, id);
        if (!w) return;
        if (reshow) reinterpret_cast<SetVisible_t>(Vtbl(w)[0x68 / 8])(w, true);
        else if (reinterpret_cast<IsVisible_t>(Vtbl(w)[0x70 / 8])(w))
            reinterpret_cast<SetVisible_t>(Vtbl(w)[0x68 / 8])(w, false);
    };
    for (auto& e : g_elements) {
        if (!e.hide && !e.reshow) continue;
        apply(*reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(hud) + e.idOffset), e.reshow);
        // Gilt: the gem / Boatman coin counter beside it is a second HudSouls control (see the top of the file).
        if (e.part == hudhide::kGilt) {
            if (e.hide && !g_boatman.id) FindBoatman(hud);
            if (g_boatman.id) apply(g_boatman.id, e.reshow);
        }
        e.reshow = false;
    }
}

// Each frame on the game thread: publish the movies whose viewport the SetViewport hook adjusts.
void UpdateLayoutMovies(void* hud) {
    if (!g_setViewport) return;
    auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
    int mapId = *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(hud) + 0x210);
    auto map = reinterpret_cast<uint8_t*>(findById(hud, mapId));
    g_mainMovie = map ? CheckedMovie(*reinterpret_cast<void**>(map + 0x190)) : nullptr;
    for (auto& e : g_layout) {
        if (e.controlId == 0) continue;
        auto c = reinterpret_cast<uint8_t*>(findById(hud, e.controlId));
        void* raw = c ? *reinterpret_cast<void**>(c + 0x188) : nullptr;
        void* movie = CheckedMovie(raw);
        if (raw && !movie && !e.badMovieLogged) {
            e.badMovieLogged = true;
            logger::Info("HUD: {} control has no recognised movie at +0x188, it can't be moved", Narrow(e.key));
        }
        e.movie = movie;
        // Not measured since the game started: its content now, so the first draw already places the content (Measure
        // needs a drawn frame and refines it).
        bool have;
        {
            std::lock_guard lock(g_boxMutex);
            have = e.haveContent;
        }
        if (movie && !have) {
            hudpresets::Rect c;
            double sw = 0, sh = 0;
            StageSizeOf(e.controlId, sw, sh);
            void* root = *reinterpret_cast<void**>(reinterpret_cast<uint8_t*>(movie) + 0x18);
            if (root && ClipBounds(root, "_root", c)) {
                c = {std::max(c.l, 0.0), std::max(c.t, 0.0), std::min(c.r, sw), std::min(c.b, sh)};
                if (c.w() > 0 && c.h() > 0) {
                    {
                        std::lock_guard lock(g_boxMutex);
                        e.content = c;
                        e.haveContent = true;
                    }
                    logger::Info("HUD: {} content before its first draw {:.1f},{:.1f} {:.1f}x{:.1f} (stage units)",
                                 Narrow(e.key), c.l, c.t, c.w(), c.h());
                }
            }
        }
    }
    g_boatman.movie = FindBoatman(hud);
}

// Button prompts kept off the subtitles (hudpresets::SubtitleZone / KeepOff): the area the current run of subtitle
// lines takes on this screen (pixels), false while no line is up (and for 1 s after the last one).
hudpresets::SubtitleZone g_subZone;
int g_offSubsLogs = 0;
bool SubtitleZoneNow(const Box& main, hudpresets::Rect& out) {
    double l = 0, t = 0, r = 0, b = 0;
    int bw = 0, bh = 0;
    uint64_t ms = 0;
    bool up = subtitles::LineOnScreen(l, t, r, b, bw, bh, ms) && bw == main.bufferWidth && bh == main.bufferHeight &&
              timing::Ms() - ms < 250;  // drawn in the last frames (the movie stops drawing when hidden)
    double cl = 0, ct = 0, cr = 0, cb = 0;
    if (captions::LinesOnScreen(cl, ct, cr, cb, bw, bh, ms) && bw == main.bufferWidth && bh == main.bufferHeight &&
        timing::Ms() - ms < 250) {  // the sound captions, in the same place
        if (up) l = std::min(l, cl), t = std::min(t, ct), r = std::max(r, cr), b = std::max(b, cb);
        else l = cl, t = ct, r = cr, b = cb;
        up = true;
    }
    g_subZone.Step(up, {l, t, r, b}, timing::Seconds());
    out = g_subZone.r;
    return g_subZone.have;
}

void ApplyLayout(void* hud) {
    Box mainNow;
    {
        std::lock_guard lock(g_boxMutex);
        mainNow = g_mainBox;
    }
    hudpresets::Rect subZone;
    bool subUp = mainNow.valid && SubtitleZoneNow(mainNow, subZone);
    for (auto& e : g_layout) {
        if (e.controlId != 0 && g_setViewport) {  // moved through its viewport (SetViewportDetour)
            e.restore = false;
            continue;
        }
        // The button prompts while a subtitle line is up: placed (also with the game's layout) and kept off the line.
        bool keepOff = &e == &g_layout[kPromptsPart] && subUp;
        bool wasOff = e.offSubs;
        if (!keepOff && e.offSubs) {
            e.offSubs = false;
            if (!e.active()) e.restore = true;  // back where the game puts them
        }
        if (e.restore) {
            if (void* root = RootForId(hud, e.controlId); root && root == e.cachedRoot) {
                std::string p(e.path);
                SetNumber(root, p + "._x", e.baseX);
                SetNumber(root, p + "._y", e.baseY);
                SetNumber(root, p + "._xscale", e.baseSX);
                SetNumber(root, p + "._yscale", e.baseSY);
            }
            e.restore = false;
            e.cachedRoot = nullptr;
        }
        if (!e.active() && !keepOff) continue;
        void* root = RootForId(hud, e.controlId);
        if (!root) continue;
        std::string p(e.path);
        if (root != e.cachedRoot) {  // new movie instance (level load): read the clip's original transform
            if (!GetNumber(root, p + "._x", e.baseX) || !GetNumber(root, p + "._y", e.baseY)) continue;
            GetNumber(root, p + "._xscale", e.baseSX);
            GetNumber(root, p + "._yscale", e.baseSY);
            e.haveContent = CanvasContent(root, e, e.content);  // not moved yet: where the game puts it
            e.cachedRoot = root;
            std::wstring k(e.key);
            logger::Info("HUD: {} original x {:.1f} y {:.1f} scale {:.1f}/{:.1f}", std::string(k.begin(), k.end()), e.baseX,
                         e.baseY, e.baseSX, e.baseSY);
        }
        double s = e.scale / 100.0, x = e.baseX + e.dx, y = e.baseY + e.dy;  // not measured: about the clip's origin
        Box main;
        {
            std::lock_guard lock(g_boxMutex);
            main = g_mainBox;
        }
        if (e.haveContent && main.valid && main.bufferWidth > 0 && main.bufferHeight > 0) {
            // Content scaled about its anchor and kept on screen, in pixels; the clip's origin moves with it.
            double ms = 0;
            hudpresets::Rect d = StageToBox(e.content, main, kStageW, kStageH, &ms);
            hudpresets::Rect n = &e == &g_layout[kPotionsPart]
                                     ? PlacePotions(e, d, ms, main.bufferWidth, main.bufferHeight)
                                     : PlaceElem(e, d, ms, main.bufferWidth, main.bufferHeight);
            if (keepOff) {
                hudpresets::Rect k = hudpresets::KeepOff(n, subZone, main.bufferHeight, 4 * ms);
                bool off = k.t != n.t;
                if (off && !wasOff && g_offSubsLogs < 20) {
                    ++g_offSubsLogs;
                    logger::Info("HUD: button prompts {:.0f},{:.0f} - {:.0f},{:.0f} moved {:.0f} px off the subtitles "
                                 "({:.0f},{:.0f} - {:.0f},{:.0f}) on {}x{}", n.l, n.t, n.r, n.b, k.t - n.t, subZone.l,
                                 subZone.t, subZone.r, subZone.b, main.bufferWidth, main.bufferHeight);
                }
                e.offSubs = off;
                n = k;
            }
            hudpresets::Rect o = StageToBox({}, main, kStageW, kStageH);  // stage origin in pixels
            x = (n.l - o.l) / ms + s * (e.baseX - e.content.l);
            y = (n.t - o.t) / ms + s * (e.baseY - e.content.t);
        } else if (!e.active()) {
            continue;  // not measured yet: left where the game puts it
        }
        // The game's layout and nothing in the way: left alone (written once more when it was just moved off a line).
        if (!e.active() && !e.offSubs && !wasOff) continue;
        SetNumber(root, p + "._x", x);
        SetNumber(root, p + "._y", y);
        SetNumber(root, p + "._xscale", e.baseSX * e.scale / 100.0);
        SetNumber(root, p + "._yscale", e.baseSY * e.scale / 100.0);
    }
}

// ---- Minimap: moved with its markers (see the top of the file) ----
const std::string kMinimapPath = "_root.hudminimap";
std::atomic<float> g_minimapIni[3] = {0.0f, 0.0f, 100.0f};  // [HUDLayout] MinimapX / Y / Scale (LoadSettings)
// The preset just went to Custom from one with the minimap in the corner: its X there, for the settings to keep
// (TakeMinimapCorner), so it stays where the player saw it like the other parts.
std::atomic<float> g_minimapCarry{0.0f};
struct {
    void* root = nullptr;  // hudcanvas root the originals below belong to
    minimapmove::ClipXform base;
    hudpresets::Rect content;  // the clip's content where the game puts it (stage units)
    bool haveContent = false;
    bool moved = false;        // the clip carries our transform
    minimapmove::Xform applied;  // that one
    minimapmove::Xform logged;
    bool loggedAny = false;
} g_minimap;

hudpresets::Layout MinimapIni() {
    return {g_minimapIni[0].load(std::memory_order_relaxed), g_minimapIni[1].load(std::memory_order_relaxed),
            g_minimapIni[2].load(std::memory_order_relaxed)};
}

// The minimap as drawn on a w x h screen with preset `level` (pixels), from its measured place `m` (its d*) on a
// mw x mh screen. Any thread.
hudpresets::Rect MinimapDrawn(const MeasuredRect& m, int mw, int mh, int level, double w, double h) {
    return minimapmove::DrawnAt({m.dl, m.dt, m.dr, m.db}, mw, mh, minimapmove::InUse(level == hudpresets::kCustom, MinimapIni()),
                                minimapmove::InCorner(level), w, h);
}

void RestoreMinimap(void* root) {
    if (g_minimap.moved && root && root == g_minimap.root) {
        SetNumber(root, kMinimapPath + "._x", g_minimap.base.x);
        SetNumber(root, kMinimapPath + "._y", g_minimap.base.y);
        SetNumber(root, kMinimapPath + "._xscale", g_minimap.base.sx);
        SetNumber(root, kMinimapPath + "._yscale", g_minimap.base.sy);
    }
    g_minimap.moved = false;
    fixes::minimap::SetMove(1, 0, 0);
}

void ApplyMinimap(void* hud) {
    void* root = MainHudRoot(hud);
    int level = g_presetLevel.load(std::memory_order_relaxed);
    hudpresets::Layout l = minimapmove::InUse(level == hudpresets::kCustom, MinimapIni());
    if (!root) return;
    Box main;
    {
        std::lock_guard lock(g_boxMutex);
        main = g_mainBox;
    }
    const bool screen = main.valid && main.bufferWidth > 0 && main.bufferHeight > 0;
    const bool corner = screen && minimapmove::InCorner(level) &&
                        minimapmove::CornerShift(main.bufferWidth, main.bufferHeight) > 0;
    if (root != g_minimap.root) {  // new movie instance (level load): nothing of ours on it, read its original transform
        g_minimap.root = nullptr;
        g_minimap.moved = false;
        fixes::minimap::SetMove(1, 0, 0);
        if (minimapmove::IsDefault(l) && !corner) return;  // read only once it is to be moved: the game's clip as it is then
        minimapmove::ClipXform b;
        if (!GetNumber(root, kMinimapPath + "._x", b.x) || !GetNumber(root, kMinimapPath + "._y", b.y)) return;
        GetNumber(root, kMinimapPath + "._xscale", b.sx);
        GetNumber(root, kMinimapPath + "._yscale", b.sy);
        g_minimap.base = b;
        g_minimap.haveContent = ClipBounds(root, kMinimapPath, g_minimap.content);  // not moved yet
        g_minimap.root = root;
        g_minimap.loggedAny = false;
        logger::Info("HUD: Minimap original x {:.1f} y {:.1f} scale {:.1f}/{:.1f}, content {:.1f},{:.1f} - {:.1f},{:.1f}",
                     b.x, b.y, b.sx, b.sy, g_minimap.content.l, g_minimap.content.t, g_minimap.content.r,
                     g_minimap.content.b);
    }
    minimapmove::Xform x;
    if (screen && (corner || g_minimap.haveContent))
        x = minimapmove::Compute(g_minimap.content, l, main.bufferWidth, main.bufferHeight, corner);
    if (x.Identity()) {
        if (g_minimap.moved) {
            RestoreMinimap(root);
            logger::Info("HUD: Minimap back where the game puts it");
        }
        return;
    }
    minimapmove::ClipXform c = minimapmove::Apply(x, g_minimap.base);
    SetNumber(root, kMinimapPath + "._x", c.x);
    SetNumber(root, kMinimapPath + "._y", c.y);
    SetNumber(root, kMinimapPath + "._xscale", c.sx);
    SetNumber(root, kMinimapPath + "._yscale", c.sy);
    g_minimap.moved = true;
    g_minimap.applied = x;
    fixes::minimap::SetMove(x.k, x.tx, x.ty);
    if (!g_minimap.loggedAny || std::fabs(x.k - g_minimap.logged.k) > 1e-4 || std::fabs(x.tx - g_minimap.logged.tx) > 0.05 ||
        std::fabs(x.ty - g_minimap.logged.ty) > 0.05) {
        g_minimap.loggedAny = true;
        g_minimap.logged = x;
        hudpresets::Rect n = minimapmove::ToPixels(minimapmove::Apply(x, g_minimap.content), main.bufferWidth, main.bufferHeight);
        logger::Info("HUD: Minimap {} on {}x{}: clip x {:.1f} y {:.1f} scale {:.1f}%, content {:.0f},{:.0f} - {:.0f},{:.0f} "
                     "px; markers follow",
                     corner ? std::string("in the screen's corner")
                            : std::format("moved (X {:.0f} Y {:.0f} Scale {:.0f}%)", l.x, l.y, l.scale), main.bufferWidth, main.bufferHeight, c.x, c.y, c.sx, n.l, n.t, n.r, n.b);
    }
}

// ---- HealthSide = Right: the health movie's art flipped (see the top of the file) ----
const std::string kMedallionPath = "_root.HealthControl_mc.specialMeter_MC";
const std::string kMedFrameRef = "_root.ds2fixMedFrame";  // our reference to the medallion's frame (unnamed child)
constexpr int kMedFrameDepth = 5, kMedGlyphDepth = 7;      // SWF depths in sprite 176 (AS depth = SWF depth - 16384)
struct {
    void* root = nullptr;  // health movie root the originals below belong to
    double baseX = 0, baseSX = 100;            // _root
    double medX = 0, medSX = 100;              // the medallion
    double frameX = 0, frameSX = 100;          // its frame (kMedFrameRef)
    double axisLocal = 0;                      // the glyph's centre line, in the medallion's coordinates
    bool haveMedallion = false, haveFrame = false;
    bool flipped = false, medFlipped = false;  // we flipped it last frame
} g_flip;

// MovieClip.getBounds(space) of `clip`.
bool ClipBoundsIn(void* root, const std::string& clip, const std::string& space, hudpresets::Rect& out);

// Points `var` at the child of `parent` placed at SWF depth `depth`.
bool RefAtDepth(void* root, const std::string& parent, int depth, const std::string& var) {
    gfx::Value d = gfx::Value::Number(depth - 16384), clip;
    bool ok = gfx::InvokeResult(root, (parent + ".getInstanceAtDepth").c_str(), &d, 1, clip) && (clip.type & 0x8F) == 10 &&
              gfx::SetValue(root, var.c_str(), clip);
    gfx::ReleaseValue(clip);
    double x = 0;
    return ok && GetNumber(root, var + "._x", x);
}

// The medallion's originals (not flipped by us yet): its transform, its frame's, and the glyph's centre line.
void ReadMedallion(void* root) {
    g_flip.haveMedallion = GetNumber(root, kMedallionPath + "._x", g_flip.medX) &&
                           GetNumber(root, kMedallionPath + "._xscale", g_flip.medSX) && g_flip.medSX > 0;
    if (!g_flip.haveMedallion) return;
    hudpresets::Rect b;
    std::string glyph = "_root.ds2fixMedGlyph";
    bool haveGlyph = RefAtDepth(root, kMedallionPath, kMedGlyphDepth, glyph) && ClipBoundsIn(root, glyph, kMedallionPath, b);
    if (!haveGlyph && !ClipBoundsIn(root, kMedallionPath, kMedallionPath, b)) {
        g_flip.haveMedallion = false;
        return;
    }
    g_flip.axisLocal = (b.l + b.r) / 2;
    g_flip.haveFrame = RefAtDepth(root, kMedallionPath, kMedFrameDepth, kMedFrameRef) &&
                       GetNumber(root, kMedFrameRef + "._x", g_flip.frameX) &&
                       GetNumber(root, kMedFrameRef + "._xscale", g_flip.frameSX) && g_flip.frameSX > 0;
    logger::Info("HUD: health medallion: glyph {} (centre line x {:.1f}), frame {}", haveGlyph ? "found" : "NOT found (whole medallion)",
                 g_flip.axisLocal, g_flip.haveFrame ? "found (stays mirrored with the bars)" : "NOT found (flipped back too)");
}

void ApplyHealthFlip(void* hud) {
    LayoutElem& e = g_layout[kHealthPart];
    void* root = RootForId(hud, e.controlId);
    if (!root || !g_setViewport) {  // no viewport hook: the health part is not mirrored at all (moved in its box)
        g_flip.root = nullptr;
        g_healthFlipped = false;
        return;
    }
    if (root != g_flip.root) {  // new movie instance: read the original transforms
        g_flip = {};
        if (!GetNumber(root, "_root._x", g_flip.baseX) || !GetNumber(root, "_root._xscale", g_flip.baseSX)) {
            g_healthFlipped = false;
            return;
        }
        if (g_flip.baseSX < 0) {  // still flipped by us (the root was briefly not found): take the original back
            double sw0 = 0, sh0 = 0;
            StageSizeOf(e.controlId, sw0, sh0);
            g_flip.baseSX = -g_flip.baseSX;
            g_flip.baseX = sw0 - g_flip.baseX;
        }
        ReadMedallion(root);
        g_flip.root = root;
    }
    double sw = 0, sh = 0;
    StageSizeOf(e.controlId, sw, sh);
    bool want = e.mirror;
    if (want) {
        SetNumber(root, "_root._xscale", -g_flip.baseSX);
        SetNumber(root, "_root._x", sw - g_flip.baseX);
        if (!g_flip.flipped) logger::Info("HUD: health bars on the right: art flipped (stage {:.0f})", sw);
        g_flip.flipped = true;
    } else if (g_flip.flipped) {
        SetNumber(root, "_root._xscale", g_flip.baseSX);
        SetNumber(root, "_root._x", g_flip.baseX);
        g_flip.flipped = false;
    }
    g_healthFlipped = g_flip.flipped;
    // The glyph flipped back: the medallion about the glyph's centre line (axis, in its parent), the frame again about
    // the same line (in the medallion), so the frame ends up as the bars: mirrored.
    bool med = want && g_flip.haveMedallion;
    double axis = g_flip.medX + g_flip.medSX / 100 * g_flip.axisLocal;
    double fx = 0;
    bool frame = g_flip.haveFrame && GetNumber(root, kMedFrameRef + "._x", fx);
    if (med) {
        SetNumber(root, kMedallionPath + "._xscale", -g_flip.medSX);
        SetNumber(root, kMedallionPath + "._x", 2 * axis - g_flip.medX);
        if (frame) {
            SetNumber(root, kMedFrameRef + "._xscale", -g_flip.frameSX);
            SetNumber(root, kMedFrameRef + "._x", 2 * g_flip.axisLocal - g_flip.frameX);
        }
        g_flip.medFlipped = true;
    } else if (g_flip.medFlipped) {
        SetNumber(root, kMedallionPath + "._xscale", g_flip.medSX);
        SetNumber(root, kMedallionPath + "._x", g_flip.medX);
        if (frame) {
            SetNumber(root, kMedFrameRef + "._xscale", g_flip.frameSX);
            SetNumber(root, kMedFrameRef + "._x", g_flip.frameX);
        }
        g_flip.medFlipped = false;
    }
}

// Pixels -> hudcanvas stage units, for a rect.
hudpresets::Rect PxToStage(const Box& main, const hudpresets::Rect& r) {
    double s = std::min(main.width / kStageW, main.height / kStageH);
    double ox = main.left + (main.width - kStageW * s) / 2;
    double oy = main.top + (main.height - kStageH * s) / 2;
    return {(r.l - ox) / s, (r.t - oy) / s, (r.r - ox) / s, (r.b - oy) / s};
}

// ---- Soul Splitter "Switch Forms (Hold)" prompt: pinned under the gear icon, or hidden ----
// Where the prompt's origin goes, as a fraction of the gear box (box top-left = 0,0, bottom-right = 1,1), and its
// size relative to the original, for a gear box of kGearBoxUnits stage units (the default box: 300x300 units).
// Taken from a hand placement under the default icon: box at 941.5,10.5 (300x300), prompt origin 994,169.7
// (original 598,112.7 moved by 396,57) at 94% size.
constexpr double kAnchorX = (994.0 - 941.5) / 300.0;
constexpr double kAnchorY = (169.7 - 10.5) / 300.0;
constexpr double kPromptScale = 0.94;
constexpr double kGearBoxUnits = 300.0;
constexpr double kPromptMargin = 16.0;  // stage units the text keeps from the screen's left / right edge
constexpr double kPromptGap = 2.0;      // stage units: extra room once the text is moved off the gear icon
const std::string kPromptPath = "_root.splitterprompt";
constexpr int kGearPart = 2;

struct {
    void* root = nullptr;  // hudcanvas root the originals below belong to
    double baseX = 0, baseY = 0, baseSX = 100, baseSY = 100, baseVisible = 1;
    bool forcedHidden = false;  // we hid it last frame
    bool pinned = false;        // we moved it last frame
    bool noBoxLogged = false;
    double loggedX = -1e9, loggedY = -1e9;
} g_prompt;

// The prompt's text in its own units (x: where the text is, y: the field's height). The text field (SwitchForms in
// internal_mc, hudcanvas sprite 438) is far wider than its text and right-aligned, so the clip's bounds start
// hundreds of units left of the "E"; the text is its right end, TextField.textWidth wide (+ 2 units gutter each side).
// Without textWidth: the whole field.
bool PromptTextLocal(void* root, hudpresets::Rect& out) {
    hudpresets::Rect lb;
    if (!ClipBoundsIn(root, kPromptPath, kPromptPath, lb)) return false;
    double tw = 0;
    out = lb;
    if (GetNumber(root, kPromptPath + ".internal_mc.SwitchForms.textWidth", tw) && tw > 0 && tw + 4 < lb.w())
        out.l = lb.r - tw - 4;
    return true;
}

// The prompt's text on screen in _root's units (as drawn now): its local text rect through the clip's bounds.
bool PromptText(void* root, hudpresets::Rect& out) {
    hudpresets::Rect lb, b, t;
    if (!ClipBoundsIn(root, kPromptPath, kPromptPath, lb) || !ClipBounds(root, kPromptPath, b) || !PromptTextLocal(root, t))
        return false;
    double kx = b.w() / lb.w(), ky = b.h() / lb.h();
    out = {b.l + (t.l - lb.l) * kx, b.t + (t.t - lb.t) * ky, b.l + (t.r - lb.l) * kx, b.t + (t.b - lb.t) * ky};
    return true;
}

void RestorePrompt(void* root) {
    SetNumber(root, kPromptPath + "._x", g_prompt.baseX);
    SetNumber(root, kPromptPath + "._y", g_prompt.baseY);
    SetNumber(root, kPromptPath + "._xscale", g_prompt.baseSX);
    SetNumber(root, kPromptPath + "._yscale", g_prompt.baseSY);
    g_prompt.pinned = false;
}

void ApplySplitterPrompt(void* hud) {
    void* root = MainHudRoot(hud);
    if (!root) {
        g_prompt.root = nullptr;
        return;
    }
    if (root != g_prompt.root) {  // new movie instance (level load): read the clip's original state
        if (!GetNumber(root, kPromptPath + "._x", g_prompt.baseX) || !GetNumber(root, kPromptPath + "._y", g_prompt.baseY))
            return;
        GetNumber(root, kPromptPath + "._xscale", g_prompt.baseSX);
        GetNumber(root, kPromptPath + "._yscale", g_prompt.baseSY);
        if (!gfx::GetNumber(root, (kPromptPath + "._visible").c_str(), g_prompt.baseVisible)) g_prompt.baseVisible = 1;
        g_prompt.root = root;
        g_prompt.forcedHidden = g_prompt.pinned = false;
        g_prompt.loggedX = g_prompt.loggedY = -1e9;
        logger::Info("HUD: SplitterPrompt original x {:.1f} y {:.1f} scale {:.1f}/{:.1f} visible {}", g_prompt.baseX,
                     g_prompt.baseY, g_prompt.baseSX, g_prompt.baseSY, g_prompt.baseVisible != 0);
    }
    if (hudhide::HideSplitterPrompt(HideState())) {
        // Invisible and far off screen: whatever shows it (a call, its own timeline) can't bring it back into view.
        SetBool(root, kPromptPath + "._visible", false);
        SetNumber(root, kPromptPath + "._y", hudstart::kParkedY);
        g_prompt.forcedHidden = true;
        g_prompt.pinned = true;  // the position is ours: restored or re-pinned below once shown again
        return;
    }
    if (g_prompt.forcedHidden) {
        SetBool(root, kPromptPath + "._visible", g_prompt.baseVisible != 0);
        g_prompt.forcedHidden = false;
    }
    Box main, gear, gearDef;
    hudpresets::Rect icon;
    bool haveIcon;
    {
        std::lock_guard lock(g_boxMutex);
        main = g_mainBox;
        gear = g_gearBox;
        gearDef = g_gearDefaultBox;
        icon = g_layout[kGearPart].content;
        haveIcon = g_layout[kGearPart].haveContent;
    }
    gear = GearSquare(gear), gearDef = GearSquare(gearDef);  // the box kAnchorX / kAnchorY are for
    if (!main.valid || !gear.valid) {  // gear icon not drawn yet (or no viewport hook): leave it where the game has it
        if (g_prompt.pinned) RestorePrompt(root);
        if (!g_prompt.noBoxLogged && !g_setViewport) {
            g_prompt.noBoxLogged = true;
            logger::Write("HUD: no viewport hook, the Soul Splitter prompt stays at its original place");
        }
        return;
    }
    // Pixels -> hudcanvas stage units (the stage is shown whole and centred in its viewport).
    double s = std::min(main.width / kStageW, main.height / kStageH);
    double ox = main.left + (main.width - kStageW * s) / 2;
    double oy = main.top + (main.height - kStageH * s) / 2;
    // HealthSide = Right (gear icon at the top-left): placed under the box mirrored back to the game's side, then its
    // text mirrored (hudpresets::MirrorTextOrigin): left-aligned under the icon, as far from the left edge as the
    // game's is from the right edge. Either way the text stays kPromptMargin inside the screen.
    // The box mirrored back is the box whose content is the mirror image of the drawn content (the icon's art is not
    // flipped and need not be centred in its box, so this is not the mirror image of the box itself).
    bool mirror = g_layout[kGearPart].mirror;
    double isw = 0, ish = 0;
    StageSizeOf(g_layout[kGearPart].controlId, isw, ish);
    if (!haveIcon) icon = {0, 0, isw, ish};
    hudpresets::Rect iconPx = StageToBox(icon, gear, isw, ish);
    double boxLeft = mirror ? main.bufferWidth - iconPx.r - iconPx.l + gear.left : gear.left;
    double sl = (0 - ox) / s, sr = (main.bufferWidth - ox) / s;  // the screen's left / right edge in stage units
    hudpresets::Rect t;
    bool haveText = PromptTextLocal(root, t);
    // Origin, scale and text rect (stage units) of the prompt under a gear box at `left`,`top` (pixels), `bh` high.
    auto place = [&](double left, double top, double bw, double bh, bool mirrored, double& px, double& py, double& pk,
                     hudpresets::Rect& text) {
        double gx = (left - ox) / s, gy = (top - oy) / s, gw = bw / s, gh = bh / s;
        px = gx + kAnchorX * gw;
        py = gy + kAnchorY * gh;
        pk = kPromptScale * gh / kGearBoxUnits;
        if (!haveText) return;
        double f = g_prompt.baseSX * pk / 100.0, fy = g_prompt.baseSY * pk / 100.0;
        if (mirrored) px = hudpresets::MirrorTextOrigin(px, t.l, t.r, f, sl + sr);
        px += hudpresets::MarginShift(px + f * t.l, px + f * t.r, sl, sr, kPromptMargin);
        text = {px + f * t.l, py + fy * t.t, px + f * t.r, py + fy * t.b};
    };
    double x, y, k;
    hudpresets::Rect text;
    place(boxLeft, gear.top, gear.width, gear.height, mirror, x, y, k, text);
    double gx = (boxLeft - ox) / s, gy = (gear.top - oy) / s, gw = gear.width / s, gh = gear.height / s;
    // Never over the icon more than in the game's layout (the prompt under the box as the game draws it; grown with a
    // larger box, never shrunk): the text moved sideways off the icon, plus a small gap (Compact with the icon at the
    // top-left had it 334 px across the icon's frame against the game's ~305).
    if (haveText && gearDef.valid && gearDef.height > 0 && gearDef.bufferWidth == gear.bufferWidth) {
        double rx, ry, rk;
        hudpresets::Rect refText;
        place(gearDef.left, gearDef.top, gearDef.width, gearDef.height, false, rx, ry, rk, refText);
        hudpresets::Rect iconNow = PxToStage(main, iconPx), iconRef = PxToStage(main, StageToBox(icon, gearDef, isw, ish));
        int dir = mirror ? 1 : -1;  // away from the icon: the text runs from under it toward the screen centre
        double grow = std::max(1.0, double(gear.height) / gearDef.height);  // the game's overlap, grown with the box
        double dx = hudpresets::ClearAside(text, iconNow, refText, iconRef, grow, kPromptGap, dir);
        x += dir * dx;
    }
    SetNumber(root, kPromptPath + "._x", x);
    SetNumber(root, kPromptPath + "._y", y);
    SetNumber(root, kPromptPath + "._xscale", g_prompt.baseSX * k);
    SetNumber(root, kPromptPath + "._yscale", g_prompt.baseSY * k);
    g_prompt.pinned = true;
    if (std::abs(x - g_prompt.loggedX) > 0.5 || std::abs(y - g_prompt.loggedY) > 0.5) {
        g_prompt.loggedX = x;
        g_prompt.loggedY = y;
        logger::Info("HUD: SplitterPrompt under the gear icon (box {:.1f},{:.1f} {:.1f}x{:.1f}): x {:.1f} y {:.1f} scale {:.1f}%",
                     gx, gy, gw, gh, x, y, k * 100.0);
    }
}

// ---- Gun ammo pips and overheat meter: follow the gear icon's box ----
constexpr int kPips = 10;  // _root.gunPipsContainer.holder.pip0..pip9 (GunPips_SetAmmo: pip i is on while i < ammo)
struct Follower {
    const char* path;  // hudcanvas clip
    const char* name;  // for the log
    bool pips = false;     // the ammo pips (reversed while mirrored)
    void* root = nullptr;  // hudcanvas root the originals below belong to
    double baseX = 0, baseY = 0, baseSX = 100, baseSY = 100;
    double pipX[kPips] = {};  // the pips' original x in their holder (pips only)
    bool havePips = false;
    bool reversed = false;  // the pips are in reverse order
    bool pinned = false;    // we moved it last frame
    bool hidden = false;    // hidden by us (Soul Splitter shown in the gear icon)
    double loggedX = -1e9, loggedY = -1e9, loggedK = 0;  // last place logged
};
Follower g_followers[] = {
    {"_root.gunPipsContainer", "Ammo pips", true},
    {"_root.hudGunOverheat", "Gun overheat meter"},
};

std::string PipPath(const Follower& f, int i) { return std::string(f.path) + ".holder.pip" + std::to_string(i) + "._x"; }

// The pips in reverse order (mirrored beside the icon) or back in the game's.
void ReversePips(void* root, Follower& f, bool reverse) {
    if (!f.havePips || f.reversed == reverse) return;
    for (int i = 0; i < kPips; ++i) SetNumber(root, PipPath(f, i), f.pipX[reverse ? kPips - 1 - i : i]);
    f.reversed = reverse;
}

struct StageRect {
    double x, y, w, h;
};

// Pixels -> hudcanvas stage units (the stage is shown whole and centred in its viewport).
StageRect ToStage(const Box& main, const Box& b) {
    double s = std::min(main.width / kStageW, main.height / kStageH);
    double ox = main.left + (main.width - kStageW * s) / 2;
    double oy = main.top + (main.height - kStageH * s) / 2;
    return {(b.left - ox) / s, (b.top - oy) / s, b.width / s, b.height / s};
}

double GearDriftNow(const Box& main, const Box& def) {  // hudcanvas stage units
    const StageRect d = ToStage(main, def);
    return hudpresets::GearDrift(d.x, d.w, d.h, main.bufferWidth, main.bufferHeight);
}

void RestoreFollower(void* root, Follower& f) {
    std::string p(f.path);
    SetNumber(root, p + "._x", f.baseX);
    SetNumber(root, p + "._y", f.baseY);
    SetNumber(root, p + "._xscale", f.baseSX);
    SetNumber(root, p + "._yscale", f.baseSY);
    ReversePips(root, f, false);
    f.pinned = false;
}

// The gear icon's art (without its ink frame and the Ruin bar) in the gear movie's stage; false if not measurable.
bool GearIconArt(void* hud, hudpresets::Rect& out) {
    void* root = RootForId(hud, g_layout[kGearPart].controlId);
    return root && ClipBounds(root, "_root.activeDisplay.iconGear.iconMC.iconMCSub", out) && out.w() > 1 && out.h() > 1;
}

void ApplyGearFollowers(void* hud) {
    void* root = MainHudRoot(hud);
    Box main, gear, def;
    hudpresets::Rect icon;
    bool haveIcon;
    {
        std::lock_guard lock(g_boxMutex);
        main = g_mainBox;
        gear = g_gearBox;
        def = g_gearDefaultBox;
        icon = g_layout[kGearPart].content;
        haveIcon = g_layout[kGearPart].haveContent;
    }
    // Wide screens: the icon's own place, and the game's distance between it and these two at 16:9.
    const double drift = main.valid && def.valid ? GearDriftNow(main, def) : 0;
    gear = GearSquare(gear), def = GearSquare(def);
    // HealthSide = Right: the gear icon is at the top-left, the pips and the meter go to its other side.
    bool mirror = g_layout[kGearPart].mirror;
    hudpresets::Rect iconDef, iconNow;  // the icon art in hudcanvas stage units: game's place / drawn
    if (mirror && main.valid && gear.valid && def.valid) {
        double sw = 0, sh = 0;
        StageSizeOf(g_layout[kGearPart].controlId, sw, sh);
        hudpresets::Rect art;
        if (GearIconArt(hud, art)) icon = art;  // else the movie's whole content (lopsided, see above)
        else if (!haveIcon) icon = {0, 0, sw, sh};
        iconDef = PxToStage(main, StageToBox(icon, def, sw, sh));
        iconNow = PxToStage(main, StageToBox(icon, gear, sw, sh));
        iconDef.l -= drift, iconDef.r -= drift;
    }
    // Box not moved or scaled (or not drawn yet): the game's own place.
    bool follow = main.valid && gear.valid && def.valid &&
                  (drift > 0.5 || gear.left != def.left || gear.top != def.top || gear.width != def.width || gear.height != def.height);
    StageRect g{}, d{};
    if (follow) {
        g = ToStage(main, gear);
        d = ToStage(main, def);
        d.x -= drift;
    }
    for (auto& f : g_followers) {
        if (!root) {
            f.root = nullptr;
            continue;
        }
        std::string p(f.path);
        if (root != f.root) {  // new movie instance (level load): read the clip's original transform
            if (!GetNumber(root, p + "._x", f.baseX) || !GetNumber(root, p + "._y", f.baseY)) continue;
            GetNumber(root, p + "._xscale", f.baseSX);
            GetNumber(root, p + "._yscale", f.baseSY);
            f.havePips = f.pips;
            for (int i = 0; f.havePips && i < kPips; ++i) f.havePips = GetNumber(root, PipPath(f, i), f.pipX[i]);
            f.reversed = false;
            f.hidden = false;
            f.root = root;
            f.pinned = false;
            f.loggedX = f.loggedY = -1e9;
        }
        // Soul Splitter shown in the gear icon (DS2Fix's selection; the real active gear under it is often Redemption,
        // whose pips and heat the game keeps showing): hidden until a gear is shown again. Not while the aim camera is
        // up: a pickup gun in hand (it forces the aim camera) shows its own overheat meter.
        // The whole HUD hidden or Hide gear icon: kept hidden every frame (a gear change plays the pips' fade-on).
        hudhide::State hs = HideState();
        hs.splitterInIcon = gearscroll::InstantInIcon() && !gun::AimingNow();
        bool force = hudhide::ForceGearFollowers(hs);
        if (bool hide = hudhide::HideGearFollowers(hs); hide != f.hidden || force) {
            SetBool(root, p + "._visible", !hide);
            if (hide != f.hidden) {
                static int logs = 0;
                if (logs++ < 10)
                    logger::Info("HUD: {} {} ({})", f.name, hide ? "hidden" : "shown again",
                                 force ? (hs.hudHidden ? "HUD hidden" : hs.hideGearIcon ? "Hide gear icon" : "Soul Splitter shown in the gear icon")
                                       : hs.splitterInIcon ? "Soul Splitter shown in the gear icon" : "nothing hides it now");
            }
            f.hidden = hide;
        }
        if (!follow) {
            if (f.pinned) RestoreFollower(root, f);
            continue;
        }
        double k = g.h / d.h;
        double x = g.x + (f.baseX - d.x) * k;
        double y = g.y + (f.baseY - d.y) * k;
        hudpresets::Rect b;
        double curX = 0, curSX = 0;
        if (mirror && ClipBounds(root, p, b) && GetNumber(root, p + "._x", curX) && GetNumber(root, p + "._xscale", curSX) &&
            curSX != 0 && f.baseSX != 0) {
            // Its content relative to its origin at the original size, then mirrored about the icon's centre.
            double r = curSX / f.baseSX;
            double lo = (b.l - curX) / r, hi = (b.r - curX) / r;
            x = hudpresets::MirrorBeside(f.baseX, lo, hi, (iconDef.l + iconDef.r) / 2, (iconNow.l + iconNow.r) / 2, k);
        }
        ReversePips(root, f, mirror);
        SetNumber(root, p + "._x", x);
        SetNumber(root, p + "._y", y);
        SetNumber(root, p + "._xscale", f.baseSX * k);
        SetNumber(root, p + "._yscale", f.baseSY * k);
        f.pinned = true;
        if (std::abs(x - f.loggedX) > 0.5 || std::abs(y - f.loggedY) > 0.5 || std::abs(k - f.loggedK) > 0.005) {
            f.loggedX = x;
            f.loggedY = y;
            f.loggedK = k;
            logger::Info("HUD: {} follow the gear icon (box {:.1f},{:.1f} {:.1f}x{:.1f}, game's {:.1f},{:.1f} {:.1f}x{:.1f}): "
                         "x {:.1f} y {:.1f} (original {:.1f},{:.1f}) scale {:.1f}%",
                         f.name, g.x, g.y, g.w, g.h, d.x, d.y, d.w, d.h, x, y, f.baseX, f.baseY, k * 100.0);
        }
    }
}

// ---- Combo counter ("x12", _root.hudcombo, hudcanvas): follows the health group ----
// The game puts it under the health bars and potions (top-left). It is not a part of its own: it is docked to the
// health part like the potion slots (DockToHealth: the game's offset, scaled with the bars, the mirror image with
// HealthSide = Right), so with the bars at the top-right it sits under them on the right, away from the gear icon and
// the Soul Splitter prompt now at the top-left, and it grows with Large instead of running into the potion slots.
// Its content: the glyphs (attached by _UpdateComboDisplay into all.combo_mc.combo_sub, "x" then the digits from the
// left) in combo_sub's own units, at the rest offset of all / combo_mc in hudcombo (hudcanvas sprites 508 / 507:
// all at -38.05,8, combo_mc at -49.5,-48.65; the "t" / fade frames only wobble them a few units about that). On the
// right the content is mirrored, so more digits grow toward the screen centre. Without glyphs (never shown yet) or a
// measured health part: the game's place.
const std::string kComboPath = "_root.hudcombo";
const std::string kComboGlyphs = "_root.hudcombo.all.combo_mc.combo_sub";
constexpr double kComboRestX = -38.05 - 49.5, kComboRestY = 8.0 - 48.65;
struct {
    void* root = nullptr;  // hudcanvas root the originals below belong to
    double baseX = 0, baseY = 0, baseSX = 100, baseSY = 100;
    bool pinned = false;
    double loggedK = 0;  // last scale / side logged (its x changes with every count on the right: not logged)
    bool loggedMirror = false;
} g_combo;

void RestoreCombo(void* root) {
    SetNumber(root, kComboPath + "._x", g_combo.baseX);
    SetNumber(root, kComboPath + "._y", g_combo.baseY);
    SetNumber(root, kComboPath + "._xscale", g_combo.baseSX);
    SetNumber(root, kComboPath + "._yscale", g_combo.baseSY);
    g_combo.pinned = false;
}

// The combo counter's glyphs (hudtest's measure) at their rest place, in hudcanvas stage units: as hudcombo shows them
// now (`game` false) or where the game puts them (`game`: hudcombo's original transform). Measured in combo_sub's own
// units and placed through the rest offsets as ApplyCombo does: the bounds as drawn also include the counter's own
// pulse and fade frames (295x174 to 454x331 px at the same scale over one combo; regression suite 2026-12-08). The
// glyphs still pulse on their own, so hudtest compares them with the same glyphs at the game's place (`game`), not with
// another moment's. False without glyphs (no combo shown yet).
bool ComboAtRest(void* root, bool game, hudpresets::Rect& out) {
    hudpresets::Rect g;
    if (!ClipBoundsIn(root, kComboGlyphs, kComboGlyphs, g) || !(g.w() > 0.5 && g.h() > 0.5 && g.w() < 1e5 && g.h() < 1e5))
        return false;
    double x = 0, y = 0, sx = 100, sy = 100;
    if (game) {
        x = g_combo.baseX, y = g_combo.baseY, sx = g_combo.baseSX, sy = g_combo.baseSY;
    } else if (!GetNumber(root, kComboPath + "._x", x) || !GetNumber(root, kComboPath + "._y", y) ||
               !GetNumber(root, kComboPath + "._xscale", sx) || !GetNumber(root, kComboPath + "._yscale", sy)) {
        return false;
    }
    double l = x + sx / 100 * (g.l + kComboRestX), r = x + sx / 100 * (g.r + kComboRestX);
    double t = y + sy / 100 * (g.t + kComboRestY), b = y + sy / 100 * (g.b + kComboRestY);
    out = {std::min(l, r), std::min(t, b), std::max(l, r), std::max(t, b)};
    return true;
}

void ApplyCombo(void* hud) {
    void* root = MainHudRoot(hud);
    if (!root) {
        g_combo.root = nullptr;
        return;
    }
    if (root != g_combo.root) {  // new movie instance (level load): read the clip's original transform
        if (!GetNumber(root, kComboPath + "._x", g_combo.baseX) || !GetNumber(root, kComboPath + "._y", g_combo.baseY)) return;
        GetNumber(root, kComboPath + "._xscale", g_combo.baseSX);
        GetNumber(root, kComboPath + "._yscale", g_combo.baseSY);
        g_combo.root = root;
        g_combo.pinned = false;
        g_combo.loggedK = 0;
    }
    const LayoutElem& he = g_layout[kHealthPart];
    Box main;
    {
        std::lock_guard lock(g_boxMutex);
        main = g_mainBox;
    }
    hudpresets::Rect g;
    if (!he.active() || !main.valid || main.bufferWidth <= 0 || main.bufferHeight <= 0 ||
        !ClipBoundsIn(root, kComboGlyphs, kComboGlyphs, g)) {
        if (g_combo.pinned) RestoreCombo(root);
        g_combo.loggedK = 0;
        return;
    }
    // The content where the game puts it (stage units), then in pixels, docked to the health part.
    double ax = g_combo.baseSX / 100.0, ay = g_combo.baseSY / 100.0;
    hudpresets::Rect d{g_combo.baseX + ax * (g.l + kComboRestX), g_combo.baseY + ay * (g.t + kComboRestY),
                       g_combo.baseX + ax * (g.r + kComboRestX), g_combo.baseY + ay * (g.b + kComboRestY)};
    double ms = 0;
    hudpresets::Rect dp = StageToBox(d, main, kStageW, kStageH, &ms), n;
    if (ms <= 0 || !DockToHealth(dp, ms, {0, 0, he.scale}, main.bufferWidth, main.bufferHeight, n, true)) {
        if (g_combo.pinned) RestoreCombo(root);
        return;
    }
    hudpresets::Rect o = StageToBox({}, main, kStageW, kStageH);  // stage origin in pixels
    double k = he.scale / 100.0;
    double x = (n.l - o.l) / ms + k * (g_combo.baseX - d.l);
    double y = (n.t - o.t) / ms + k * (g_combo.baseY - d.t);
    SetNumber(root, kComboPath + "._x", x);
    SetNumber(root, kComboPath + "._y", y);
    SetNumber(root, kComboPath + "._xscale", g_combo.baseSX * k);
    SetNumber(root, kComboPath + "._yscale", g_combo.baseSY * k);
    g_combo.pinned = true;
    if (std::abs(k - g_combo.loggedK) > 0.005 || he.mirror != g_combo.loggedMirror) {
        g_combo.loggedK = k;
        g_combo.loggedMirror = he.mirror;
        logger::Info("HUD: combo counter follows the health bars{}: x {:.1f} y {:.1f} (original {:.1f},{:.1f}) scale {:.1f}%",
                     he.corner ? " (above the potion slots, bottom corner)" : he.mirror ? " (mirrored, top right)" : "", x,
                     y, g_combo.baseX, g_combo.baseY, k * 100.0);
    }
}

// ---- measuring the parts for the layout presets (hudpresetlogic.h) and the hudtest probe ----
// About once a second on the game thread (and when asked): each movable part's visible content (MovieClip.getBounds)
// in screen pixels, as drawn now and where the game itself puts it, plus the pips and the Splitter prompt.
//   Own-SWF parts: content bounds in the movie's stage (cut to the stage: the movie is clipped to its viewport),
//   mapped through the viewport the game gives (default) and the one we draw (now). 1 HUD unit = screen height / 720
//   pixels (SetViewportDetour).
//   hudcanvas clips: bounds in _root (stage units, our _x/_y/_xscale applied), mapped through the hudcanvas viewport
//   (stage shown whole and centred). The game's place is the same bounds without our move: origin + (bounds - moved
//   origin) / scale. 1 HUD unit = 1 stage unit.
// Every part is scaled about its anchor (hudpresets::ScaleAnchor of where the game puts its content); the measured
// content (stage units) is kept in LayoutElem::content for SetViewportDetour / ApplyLayout. The gear icon's content
// changes only once a new measurement has held for 2 s (its use flash is short; hudpresets::SteadyRect).
struct Snapshot {
    bool valid = false;
    int w = 0, h = 0;
    uint64_t frame = 0;
    MeasuredRect rects[kMeasuredRects];
};
std::mutex g_snapMutex;
Snapshot g_snap;
uint64_t g_lastMeasure = 0;

// What the bottom corners' places depend on (hudpresets::CornerScene), on a w x h screen: the health part where the game
// puts it (live), the potion slots and the minimap as last measured. Any thread.
hudpresets::CornerScene SceneNow(double w, double h) {
    hudpresets::CornerScene s;
    s.corner = g_corner.load(std::memory_order_relaxed);
    s.w = w;
    s.h = h;
    s.haveHealth = HealthDef(w, h, s.health);
    std::lock_guard lock(g_snapMutex);
    if (g_snap.valid && g_snap.w == static_cast<int>(w) && g_snap.h == static_cast<int>(h)) {
        const MeasuredRect& p = g_snap.rects[kPotionsPart];
        if (p.valid && p.dr > p.dl && p.db > p.dt) s.havePotions = true, s.potions = {p.dl, p.dt, p.dr, p.db};
        const MeasuredRect& m = g_snap.rects[kMinimapRect];
        if (m.valid && m.dr > m.dl && m.db > m.dt)
            s.haveMinimap = true, s.minimap = MinimapDrawn(m, g_snap.w, g_snap.h, g_presetLevel, w, h);
        const MeasuredRect& b = g_snap.rects[kBarsRect];
        if (b.valid && b.dr > b.dl && b.db > b.dt) s.haveBars = true, s.bars = {b.dl, b.dt, b.dr, b.db};
    }
    return s;
}
constexpr const char* kPartNames[hudpresets::kParts] = {"Health", "Potions", "Gear", "BossHealth", "ButtonPrompts", "Souls"};

template <class Fn>
Fn ObjSlot(const gfx::Value& v, size_t off) {
    return reinterpret_cast<Fn>((*reinterpret_cast<void***>(v.objif))[off / 8]);
}
// GFx 4 ObjectInterface::GetMember (vtable 0x20), as itemhelp.cpp uses it.
bool ObjMember(const gfx::Value& obj, const char* name, gfx::Value& out) {
    void* data = *reinterpret_cast<void* const*>(&obj.n);
    return ObjSlot<bool(__fastcall*)(void*, void*, const char*, gfx::Value*, bool)>(obj, 0x20)(
        obj.objif, data, name, &out, (obj.type & 0x8F) == 10);
}

// MovieClip.getBounds(_root) of `clip`, in _root's coordinates.
bool ClipBounds(void* root, const std::string& clip, hudpresets::Rect& out) { return ClipBoundsIn(root, clip, "_root", out); }

bool ClipBoundsIn(void* root, const std::string& clip, const std::string& spacePath, hudpresets::Rect& out) {
    gfx::Value space, b;
    if (!gfx::GetValue(root, spacePath.c_str(), space)) return false;
    bool ok = gfx::InvokeResult(root, (clip + ".getBounds").c_str(), &space, 1, b) && (b.type & 0x8F) >= 8 && b.objif;
    gfx::ReleaseValue(space);
    double v[4] = {};
    const char* names[4] = {"xMin", "yMin", "xMax", "yMax"};
    for (int i = 0; i < 4 && ok; ++i) {
        gfx::Value m;
        ok = ObjMember(b, names[i], m) && m.Num(v[i]);
        gfx::ReleaseValue(m);
    }
    gfx::ReleaseValue(b);
    out = {v[0], v[1], v[2], v[3]};
    return ok && out.w() > 0 && out.h() > 0 && out.w() < 1e5 && out.h() < 1e5;
}

bool ClipVisible(void* root, const std::string& clip) {
    double v = 1;
    return !gfx::GetNumber(root, (clip + "._visible").c_str(), v) || v != 0;
}

// The gem counter's content on screen, as drawn and where the game puts it, on the screen of `souls` (the gilt
// counter's box). Also keeps its content (stage units) for SoulsGroup.
bool MeasureBoatman(void* hud, const Box& souls, MeasuredRect& m) {
    m.name = "Gem counter";
    if (!g_boatman.id) return false;
    Box def, drawn;
    {
        std::lock_guard lock(g_boxMutex);
        def = g_boatman.defBox;
        drawn = g_boatman.drawnBox;
    }
    if (!def.valid || !drawn.valid || def.bufferWidth != souls.bufferWidth || def.bufferHeight != souls.bufferHeight)
        return false;
    void* root = RootForId(hud, g_boatman.id);
    if (!root) return false;
    double sw = 0, sh = 0;
    StageSizeOf(kSoulsControlId, sw, sh);
    hudpresets::Rect c;
    if (!ClipBounds(root, "_root", c)) return false;
    c = {std::max(c.l, 0.0), std::max(c.t, 0.0), std::min(c.r, sw), std::min(c.b, sh)};
    if (c.w() <= 0 || c.h() <= 0) return false;
    {
        std::lock_guard lock(g_boxMutex);
        g_boatman.content = c;
        g_boatman.haveContent = true;
    }
    hudpresets::Rect d = StageToBox(c, def, sw, sh), n = StageToBox(c, drawn, sw, sh);
    m.valid = true;
    m.visible = ClipVisible(root, "_root");
    m.l = n.l, m.t = n.t, m.r = n.r, m.b = n.b;
    m.dl = d.l, m.dt = d.t, m.dr = d.r, m.db = d.b;
    return true;
}

void Measure(void* hud) {
    Box main;
    {
        std::lock_guard lock(g_boxMutex);
        main = g_mainBox;
    }
    void* hudRoot = MainHudRoot(hud);
    if (!main.valid || !hudRoot || main.bufferWidth <= 0 || main.bufferHeight <= 0) return;
    Snapshot snap;
    snap.w = main.bufferWidth;
    snap.h = main.bufferHeight;
    snap.frame = framelimiter::Frame();
    double ms = 0;
    StageToBox({}, main, kStageW, kStageH, &ms);
    for (int i = 0; i < hudpresets::kParts; ++i) {
        LayoutElem& e = g_layout[i];
        MeasuredRect& m = snap.rects[i];
        m.name = kPartNames[i];
        m.mirrored = e.mirror;
        m.x = e.dx;
        m.y = e.dy;
        m.scale = e.scale;
        if (e.controlId != 0) {
            if (!g_setViewport) continue;  // moved inside its box only: not measured
            Box def, drawn;
            {
                std::lock_guard lock(g_boxMutex);
                def = e.defBox;
                drawn = e.drawnBox;
            }
            void* root = RootForId(hud, e.controlId);
            if (!root || !def.valid || !drawn.valid) continue;
            // Last drawn on another screen size (a part not shown since the resolution changed): not its place here.
            if (def.bufferWidth != main.bufferWidth || def.bufferHeight != main.bufferHeight) continue;
            double sw = 0, sh = 0;
            StageSizeOf(e.controlId, sw, sh);
            hudpresets::Rect c;
            bool bounds = ClipBounds(root, "_root", c);
            if (bounds && i == kGearPart) {  // from the icon art, which never moves (hudpresets::GearContent)
                hudpresets::Rect art;
                c = hudpresets::GearContent(c, GearIconArt(hud, art), art);
            }
            if (!bounds) c = {0, 0, sw, sh};
            c = {std::max(c.l, 0.0), std::max(c.t, 0.0), std::min(c.r, sw), std::min(c.b, sh)};
            if (c.w() <= 0 || c.h() <= 0) c = {0, 0, sw, sh}, bounds = false;
            // The gear icon: a measure during its ink flash (a gear use, a Soul Splitter split / rejoin, a gear
            // change: the burst reaches the stage edges) moved the box by a unit or two for a second, and the pips,
            // the overheat meter and the Splitter prompt with it (v0.6.0-90 report: "the icon moves 2-5 pixels after
            // using it"). Its content is only replaced once a new one has held for 2 s (hudpresets::SteadyRect).
            if (i == kGearPart) {  // the icon art's centre at the game's place (hudtest: the pips sit beside it)
                hudpresets::Rect art;
                if (GearIconArt(hud, art)) {
                    hudpresets::Rect ad = StageToBox(art, def, sw, sh);
                    m.artC = (ad.l + ad.r) / 2;
                }
            }
            if (bounds && i == kGearPart) {
                if (e.steady.Step(c, timing::Seconds()))
                    logger::Info("HUD: gear icon content {:.1f},{:.1f} {:.1f}x{:.1f} (stage units)", e.steady.cur.l,
                                 e.steady.cur.t, e.steady.cur.w(), e.steady.cur.h());
                c = e.steady.cur;
            }
            if (bounds) {  // the anchor SetViewportDetour scales the box about
                std::lock_guard lock(g_boxMutex);
                e.content = c;
                e.haveContent = true;
            }
            hudpresets::Rect d = StageToBox(c, def, sw, sh), n = StageToBox(c, drawn, sw, sh);
            if (i == kHealthPart && g_healthFlipped.load(std::memory_order_relaxed))
                n = StageToBox(FlipInStage(c, sw), drawn, sw, sh);
            m.valid = true;
            m.visible = ClipVisible(root, "_root");
            if (i == kSoulsPart) {  // the part is both counters; each one on its own for the hudtest row check
                MeasuredRect& g = snap.rects[kGiltRect];
                g.name = "Gilt counter";
                g.valid = true;
                g.visible = m.visible;
                g.l = n.l, g.t = n.t, g.r = n.r, g.b = n.b;
                g.dl = d.l, g.dt = d.t, g.dr = d.r, g.db = d.b;
                MeasuredRect& b = snap.rects[kBoatmanRect];
                if (MeasureBoatman(hud, def, b)) {
                    d = hudpresets::Union(d, {b.dl, b.dt, b.dr, b.db});
                    n = hudpresets::Union(n, {b.l, b.t, b.r, b.b});
                    m.visible = m.visible || b.visible;
                }
            }
            if (i == kHealthPart) {  // the medallion as drawn (its bounds in the health stage, flipped with it)
                MeasuredRect& md = snap.rects[kMedallionRect];
                hudpresets::Rect mc;
                if (ClipBoundsIn(root, kMedallionPath, "_root", mc)) {
                    if (g_healthFlipped.load(std::memory_order_relaxed)) mc = FlipInStage(mc, sw);
                    hudpresets::Rect mn = StageToBox(mc, drawn, sw, sh);
                    md.name = "Medallion";
                    md.valid = true;
                    md.visible = m.visible;
                    md.l = mn.l, md.t = mn.t, md.r = mn.r, md.b = mn.b;
                }
                // The bars (health with XP, wrath): the bottom corners put the potion slots and the gilt row next to
                // them (hudpresets::CornerScene::bars).
                hudpresets::Rect hb, wb;
                bool hbOk = ClipBoundsIn(root, "_root.HealthControl_mc.HealthBar_mc", "_root", hb);
                bool wbOk = ClipBoundsIn(root, "_root.HealthControl_mc.wrathBar_mc", "_root", wb);
                if (hbOk || wbOk) {
                    hudpresets::Rect bc = hbOk && wbOk ? hudpresets::Union(hb, wb) : hbOk ? hb : wb;
                    hudpresets::Rect bd = StageToBox(bc, def, sw, sh);
                    if (g_healthFlipped.load(std::memory_order_relaxed)) bc = FlipInStage(bc, sw);
                    hudpresets::Rect bn = StageToBox(bc, drawn, sw, sh);
                    MeasuredRect& br = snap.rects[kBarsRect];
                    br.name = "Health bars";
                    br.valid = true;
                    br.visible = m.visible;
                    br.l = bn.l, br.t = bn.t, br.r = bn.r, br.b = bn.b;
                    br.dl = bd.l, br.dt = bd.t, br.dr = bd.r, br.db = bd.b;
                }
            }
            m.l = n.l, m.t = n.t, m.r = n.r, m.b = n.b;
            m.dl = d.l, m.dt = d.t, m.dr = d.r, m.db = d.b;
            hudpresets::ScaleAnchor(d, snap.w, snap.h, m.px, m.py);
            m.unit = def.bufferHeight / 720.0;
        } else {
            hudpresets::Rect c;
            double x = 0, y = 0;
            std::string p(e.path);
            if (!CanvasContent(hudRoot, e, c) || !GetNumber(hudRoot, p + "._x", x) || !GetNumber(hudRoot, p + "._y", y)) continue;
            double bx = x, by = y, k = 1;
            if (e.active() || e.offSubs) {  // our move is on the clip (ApplyLayout this frame): take it off again
                if (e.cachedRoot != hudRoot) continue;
                bx = e.baseX;
                by = e.baseY;
                k = e.scale / 100.0;
            }
            hudpresets::Rect d = {bx + (c.l - x) / k, by + (c.t - y) / k, bx + (c.r - x) / k, by + (c.b - y) / k};
            e.content = d;  // the anchor ApplyLayout scales the clip about
            e.haveContent = true;
            hudpresets::Rect n = StageToBox(c, main, kStageW, kStageH), dp = StageToBox(d, main, kStageW, kStageH);
            m.valid = true;
            m.visible = ClipVisible(hudRoot, p);
            m.l = n.l, m.t = n.t, m.r = n.r, m.b = n.b;
            m.dl = dp.l, m.dt = dp.t, m.dr = dp.r, m.db = dp.b;
            hudpresets::ScaleAnchor(dp, snap.w, snap.h, m.px, m.py);
            m.unit = ms;
        }
    }
    struct Extra {
        int index;
        const char* path;
        const char* name;
    };
    const Extra extras[] = {{kAmmoRect, "_root.gunPipsContainer", "Ammo pips"},
                            {kPromptRect, "_root.splitterprompt", "Splitter prompt"},
                            {kComboRect, "_root.hudcombo", "Combo counter"},
                            {kMinimapRect, "_root.hudminimap", "Minimap"},
                            {kOverheatRect, "_root.hudGunOverheat", "Gun overheat meter"}};
    for (auto& x : extras) {
        MeasuredRect& m = snap.rects[x.index];
        m.name = x.name;
        hudpresets::Rect c;
        // The prompt: its text, not the far wider text field (PromptText). The combo counter: its glyphs at their rest
        // place (ComboAtRest), the content ApplyCombo docks; no glyphs (no combo yet): not measured.
        if (!(x.index == kPromptRect ? PromptText(hudRoot, c)
              : x.index == kComboRect ? ComboAtRest(hudRoot, false, c)
                                      : ClipBounds(hudRoot, x.path, c)))
            continue;
        hudpresets::Rect n = StageToBox(c, main, kStageW, kStageH);
        // Where the game puts it: its own content at the transform the game gave the clip (we only change _x / _y /
        // scale). The minimap: its drawn content taken back through our transform (MinimapDrawn gives where it is drawn).
        hudpresets::Rect local, d = c;
        const double* base = nullptr;  // x, y, xscale, yscale
        double pips[4] = {g_followers[0].baseX, g_followers[0].baseY, g_followers[0].baseSX, g_followers[0].baseSY};
        double prompt[4] = {g_prompt.baseX, g_prompt.baseY, g_prompt.baseSX, g_prompt.baseSY};
        double heat[4] = {g_followers[1].baseX, g_followers[1].baseY, g_followers[1].baseSX, g_followers[1].baseSY};
        if (x.index == kAmmoRect && g_followers[0].root == hudRoot) base = pips;
        if (x.index == kOverheatRect && g_followers[1].root == hudRoot) base = heat;
        if (x.index == kPromptRect && g_prompt.root == hudRoot) base = prompt;
        bool haveLocal = x.index == kPromptRect ? PromptTextLocal(hudRoot, local) : ClipBoundsIn(hudRoot, x.path, x.path, local);
        if (x.index == kComboRect) {  // the glyphs at rest at the game's transform (ComboAtRest)
            if (g_combo.root == hudRoot && ComboAtRest(hudRoot, true, d)) {
                hudpresets::Rect dp = StageToBox(d, main, kStageW, kStageH);
                m.dl = dp.l, m.dt = dp.t, m.dr = dp.r, m.db = dp.b;
            }
        }
        if (base && haveLocal)
            d = {base[0] + base[2] / 100 * local.l, base[1] + base[3] / 100 * local.t, base[0] + base[2] / 100 * local.r,
                 base[1] + base[3] / 100 * local.b};
        if (x.index == kMinimapRect && g_minimap.moved && g_minimap.root == hudRoot)
            d = minimapmove::Undo(g_minimap.applied, c);
        if (base) {  // these belong to the gear icon: where they are beside it at 16:9 (ApplyGearFollowers)
            Box gd;
            {
                std::lock_guard lock(g_boxMutex);
                gd = g_gearDefaultBox;
            }
            const double drift = gd.valid && gd.bufferWidth == main.bufferWidth ? GearDriftNow(main, gd) : 0;
            d.l += drift, d.r += drift;
        }
        if (base || x.index == kMinimapRect) {
            hudpresets::Rect dp = StageToBox(d, main, kStageW, kStageH);
            m.dl = dp.l, m.dt = dp.t, m.dr = dp.r, m.db = dp.b;
        }
        m.valid = true;
        m.visible = ClipVisible(hudRoot, x.path) && !(x.index == kPromptRect && hudhide::HideSplitterPrompt(HideState()));
        if (x.index == kComboRect) {  // faded out between combos (the alpha is on combo_mc)
            double a = 100;
            m.visible = m.visible && (!GetNumber(hudRoot, "_root.hudcombo.all.combo_mc._alpha", a) || a > 0);
        }
        m.l = n.l, m.t = n.t, m.r = n.r, m.b = n.b;
    }
    // Health and the gear icon are always there in gameplay: without them the HUD is not really up (hidden, the
    // first frames in the world). The last good measurement stays.
    snap.valid = snap.rects[0].valid && snap.rects[2].valid;
    if (!snap.valid) return;
    std::lock_guard lock(g_snapMutex);
    g_snap = snap;
}

hudpresets::Part PartOf(const MeasuredRect& m) {
    hudpresets::Part p;
    p.valid = m.valid;
    p.def = {m.dl, m.dt, m.dr, m.db};
    p.px = m.px;
    p.py = m.py;
    p.unit = m.unit;
    return p;
}

// Each HUD update: measure about once a second, and work the preset out again when the screen changed (resolution,
// window size) or the parts are measured for the first time since the game started.
// `now`: measure in this update (the HUD is held off screen until the layout is known: hudstartlogic.h). Returns true
// when a preset was applied.
bool UpdatePresets(void* hud, bool now) {
    uint64_t frame = framelimiter::Frame();
    if (!g_measureNow.exchange(false) && !now && frame - g_lastMeasure < 60) return false;
    g_lastMeasure = frame;
    Measure(hud);
    int w, h;
    {
        std::lock_guard lock(g_snapMutex);
        if (!g_snap.valid) return false;
        w = g_snap.w;
        h = g_snap.h;
    }
    int level = g_presetLevel;
    if (!hudstart::PresetPending(level, hudpresets::kCount, g_presetW, g_presetH, g_presetCorner, w, h, g_corner)) {
        if (g_presetMissing && level > hudpresets::kOriginal && level < hudpresets::kCount) {
            bool all = true;
            {
                std::lock_guard lock(g_snapMutex);
                for (int i = 0; i < hudpresets::kParts; ++i) all = all && (g_layout[i].controlId == 0 || g_snap.rects[i].valid);
            }
            if (all) {
                logger::Info("HUD: every part seen on {}x{} now: the layout preset is worked out again", w, h);
                settings::ApplyHudLayoutPreset();
            }
        }
        return false;  // the part fades in: nothing to hold off screen
    }
    logger::Info("HUD: layout preset {} to be worked out for {}x{}, HUD corner {}", Narrow(hudpresets::kNames[level]),
                 w, h, Narrow(hudpresets::kCornerNames[g_corner.load()]));
    settings::ApplyHudLayoutPreset();
    return true;
}

// ---- always show: keep the parts the game fades out when idle on screen (see the top of the file) ----
constexpr int kHealthControlId = 5000;  // HudHealthWrathControl (ui_core/HudHealth), as in g_layout
constexpr int kAlwaysPartOf[kAlwaysParts] = {hudhide::kHealthBars, hudhide::kPotions, hudhide::kGilt};  // AlwaysPart -> row
std::atomic<bool> g_alwaysGate{false};  // last HUD update: gameplay, HUD not hidden (always-show may act)
std::atomic<bool> g_showAll{false};     // hudtest showall: every HUD part forced on screen (ApplyShowAll)
bool AlwaysOn(int part) {
    int mode = g_mode[kAlwaysPartOf[part]].load(std::memory_order_relaxed);
    if (mode == hudhide::kHidden) return false;
    return g_showAll.load(std::memory_order_relaxed) || mode == hudhide::kAlways ||
           (part != kAlwaysGilt && g_fightBars.load(std::memory_order_relaxed));
}
uintptr_t g_barVtbl = 0;    // health bar controller vtable (kHealthBarCtor)
void* g_soulsUpdate = nullptr;  // HudSouls control update (slot 0x228 of the kHudSoulsCtor vtable)
SafetyHookInline g_gearUpdateHook;
std::atomic<int> g_gearForced{0};  // gear updates we added the "show" reason to (probe / log)

// The health / wrath bar controller, checked: its vtable, and its movie (+0x18) is the control's (+0x188).
uint8_t* HealthBar(void* hud) {
    if (!g_barVtbl) return nullptr;
    auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
    auto c = reinterpret_cast<uint8_t*>(findById(hud, kHealthControlId));
    if (!c) return nullptr;
    auto bar = *reinterpret_cast<uint8_t**>(c + 0x1D0);
    if (!bar || reinterpret_cast<uintptr_t>(Vtbl(bar)) != g_barVtbl) return nullptr;
    void* movie = *reinterpret_cast<void**>(c + 0x188);
    return movie && *reinterpret_cast<void**>(bar + 0x18) == movie ? bar : nullptr;
}

// The gilt counter's HudSouls control, checked by its update function. The live control is a subclass: the factory
// (0x140260DF0) runs the HudSouls constructor, then puts its own vtable (0x14144C140) over the constructor's
// (0x14144BCE8), so comparing the vtable itself never matched. Both share the update (slot 0x228) that runs the
// display timer, which is what always-show relies on.
uint8_t* SoulsControl(void* hud) {
    if (!g_soulsUpdate) return nullptr;
    auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
    auto c = reinterpret_cast<uint8_t*>(findById(hud, *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(hud) + kSoulsIdOffset)));
    return c && InImage(Vtbl(c)) && Vtbl(c)[0x228 / 8] == g_soulsUpdate ? c : nullptr;
}

// Before Hud::Update, after ApplyHideAll (the hide-UI flag is final for this frame).
void ApplyAlwaysShow(void* hud) {
    auto ui = g_uiManagerPtr ? reinterpret_cast<uint8_t*>(*g_uiManagerPtr) : nullptr;
    bool gate = ui && ui[0x08] == 0 && gamestate::InGameplay() && !framelimiter::Loading();
    g_alwaysGate.store(gate, std::memory_order_relaxed);
    if (!gate) return;
    if (AlwaysOn(kAlwaysHealth))
        if (uint8_t* bar = HealthBar(hud)) bar[0x4C] = 1;  // "changed": buildOn if off, 4.5 s timer restarted
    if (AlwaysOn(kAlwaysGilt))
        if (uint8_t* souls = SoulsControl(hud)) {
            auto& timer = *reinterpret_cast<float*>(souls + 0x1E4);
            if (!(timer >= 1.0f)) timer = 1.0f;  // display timer: the control keeps forceShow on while it runs
        }
    if ((g_showAll.load(std::memory_order_relaxed) || AlwaysOn(kAlwaysGilt)) && g_boatman.id) {  // the gem counter: same class, same timer
        auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
        auto gem = reinterpret_cast<uint8_t*>(findById(hud, g_boatman.id));
        if (gem && InImage(Vtbl(gem)) && Vtbl(gem)[0x228 / 8] == g_soulsUpdate) {
            auto& timer = *reinterpret_cast<float*>(gem + 0x1E4);
            if (!(timer >= 1.0f)) timer = 1.0f;
        }
    }
}

void __fastcall GearUpdateDetour(uint8_t* gear, float dt) {
    if (gear && AlwaysOn(kAlwaysPotions) &&
        g_alwaysGate.load(std::memory_order_relaxed)) {
        gear[0x1A4] = 1;  // a reason to stay shown; the game's own gates (hide UI, menus) still decide
        g_gearForced.fetch_add(1, std::memory_order_relaxed);
    }
    g_gearUpdateHook.call<void>(gear, dt);
}

uintptr_t LeaTarget(uintptr_t insn) {  // lea rax, [rip+disp32]
    return insn + 7 + *reinterpret_cast<const int32_t*>(insn + 3);
}

void InstallAlwaysShow() {
    if (uintptr_t a = memory::Resolve(patches::kHealthBarCtor)) g_barVtbl = LeaTarget(a);
    g_isInCombat = reinterpret_cast<IsInCombat_t>(memory::Resolve(patches::kIsInCombat));
    if (uintptr_t a = memory::Resolve(patches::kHudSoulsCtor)) g_soulsUpdate = reinterpret_cast<void**>(LeaTarget(a))[0x228 / 8];
    if (uintptr_t a = memory::Resolve(patches::kHudGearUpdate))
        hooks::Inline(g_gearUpdateHook, reinterpret_cast<void*>(a), reinterpret_cast<void*>(&GearUpdateDetour));
    logger::Info("HUD: always show: health bars {}, potions {}, gilt {}", g_barVtbl ? "ready" : "NOT available",
                 g_gearUpdateHook ? "ready" : "NOT available", g_soulsUpdate ? "ready" : "NOT available");
}

// Probe samples (hudalwaystest): taken after Hud::Update while asked for.
std::atomic<bool> g_alwaysSample{false};
std::mutex g_alwaysMutex;
AlwaysShowSample g_alwaysLast;

void SampleAlwaysShow(void* hud) {
    if (!g_alwaysSample.load(std::memory_order_relaxed)) return;
    AlwaysShowSample s;
    s.frame = framelimiter::Frame();
    s.gate = g_alwaysGate.load(std::memory_order_relaxed);
    s.gearForced = g_gearForced.load(std::memory_order_relaxed);
    auto read = [](void* root, const std::string& clip, AlwaysShowPart& p) {
        double a = 0, v = 0;
        if (!root || !gfx::GetNumber(root, (clip + "._alpha").c_str(), a) || !gfx::GetNumber(root, (clip + "._visible").c_str(), v))
            return;
        p.found = true;
        p.alpha = a;
        p.visible = v != 0;
    };
    // Health: the HudHealth movie's HealthControl_mc (its root timeline fades it); state = the controller's +0x53.
    read(RootForId(hud, kHealthControlId), "_root.HealthControl_mc", s.parts[kAlwaysHealth]);
    if (uint8_t* bar = HealthBar(hud)) s.parts[kAlwaysHealth].state = bar[0x53];
    // Potions: hudcanvas _root.gearmenu; state = the movie's gearStayAlive.
    void* main = MainHudRoot(hud);
    read(main, "_root.gearmenu", s.parts[kAlwaysPotions]);
    double n = 0;
    if (main && gfx::GetNumber(main, "_root.gearStayAlive", n)) s.parts[kAlwaysPotions].state = n != 0;
    if (main && gfx::GetNumber(main, "_root.forceGearHide", n)) s.parts[kAlwaysPotions].extra = n != 0;
    // Gilt: the HudSouls movie root; state = its currentState (DSConst), forceShow in `extra`.
    s.giltId = *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(hud) + kSoulsIdOffset);
    {
        auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
        void* c = findById(hud, s.giltId);
        s.giltVtbl = c && InImage(Vtbl(c)) ? reinterpret_cast<uintptr_t>(Vtbl(c)) - memory::ModuleBase() + 0x140000000 : 0;
    }
    if (uint8_t* souls = SoulsControl(hud)) {
        void* movie = *reinterpret_cast<void**>(souls + 0x188);
        void* root = movie && InImage(Vtbl(movie)) ? *reinterpret_cast<void**>(reinterpret_cast<uint8_t*>(movie) + 0x18) : nullptr;
        if (root && InImage(Vtbl(root))) {
            read(root, "_root", s.parts[kAlwaysGilt]);
            if (gfx::GetNumber(root, "_root.currentState", n)) s.parts[kAlwaysGilt].state = static_cast<int>(n);
            if (gfx::GetNumber(root, "_root.forceShow", n)) s.parts[kAlwaysGilt].extra = static_cast<int>(n != 0);
        }
    }
    std::lock_guard lock(g_alwaysMutex);
    g_alwaysLast = s;
}

// ---- hudtest showall: every HUD part on screen at once (screenshots of the layout) ----
// Health / potions / gilt / gem counters through always-show (AlwaysOn); the rest through the hudcanvas movie's own
// functions: a boss health bar at 75 %, the gun ammo pips (full) and overheat meter, the Soul Splitter prompt, a combo
// count; the button prompts clip kept visible. Taken back when it goes off (boss bar, pips, meter, prompt and combo
// hidden as the game hides them, the gem counter's allowToDisplay and the prompts clip as they were).
struct {
    bool on = false;
    void* root = nullptr;  // hudcanvas root it was switched on in
    double nextCombo = 0;  // re-shown about every 1.5 s (it fades out)
    double promptsVisible = 1, promptsAlpha = 100;
    double gemAllow = 1;
    bool haveGemAllow = false;
} g_showAllState;

void ApplyShowAll(void* hud) {
    bool want = g_showAll.load(std::memory_order_relaxed);
    void* root = MainHudRoot(hud);
    void* gemRoot = g_boatman.id ? RootForId(hud, g_boatman.id) : nullptr;
    if (!want) {
        if (!g_showAllState.on) return;
        g_showAllState.on = false;
        if (root && root == g_showAllState.root) {
            gfx::Call(root, "_root.hideBossHealth");
            gfx::Call(root, "_root.GunPips_Visible", {gfx::Value::Bool(false)});
            gfx::Call(root, "_root.GunOverheat_Amount", {gfx::Value::Number(0)});
            gfx::Call(root, "_root.GunOverheat_Show", {gfx::Value::Bool(false)});
            gfx::Call(root, "_root.SplitterPrompt_Hide");
            gfx::Call(root, "_root.hideComboDisplay");
            SetBool(root, "_root.cinemaHelper._visible", g_showAllState.promptsVisible != 0);
            SetNumber(root, "_root.cinemaHelper._alpha", g_showAllState.promptsAlpha);
        }
        if (gemRoot && g_showAllState.haveGemAllow) gfx::Call(gemRoot, "_root.setAllowToDisplay", {gfx::Value::Bool(g_showAllState.gemAllow != 0)});
        logger::Write("HUD: show all off");
        return;
    }
    if (!root) return;
    double now = GetTickCount64() / 1000.0;
    if (!g_showAllState.on || root != g_showAllState.root) {
        g_showAllState.on = true;
        g_showAllState.root = root;
        g_showAllState.nextCombo = 0;
        if (!gfx::GetNumber(root, "_root.cinemaHelper._visible", g_showAllState.promptsVisible)) g_showAllState.promptsVisible = 1;
        if (!gfx::GetNumber(root, "_root.cinemaHelper._alpha", g_showAllState.promptsAlpha)) g_showAllState.promptsAlpha = 100;
        g_showAllState.haveGemAllow = gemRoot && gfx::GetNumber(gemRoot, "_root.allowToDisplay", g_showAllState.gemAllow);
        gfx::Call(root, "_root.setBossHealth", {gfx::Value::Number(0.75)});
        gfx::Call(root, "_root.GunPips_Visible", {gfx::Value::Bool(true)});
        gfx::Call(root, "_root.GunPips_SetAmmo", {gfx::Value::Number(10)});
        gfx::Call(root, "_root.GunOverheat_Show", {gfx::Value::Bool(true)});
        gfx::Call(root, "_root.GunOverheat_Amount", {gfx::Value::Number(0.5)});
        gfx::Call(root, "_root.SplitterPrompt_Show");
        if (gemRoot) {
            gfx::Call(gemRoot, "_root.setAllowToDisplay", {gfx::Value::Bool(true)});
            gfx::Call(gemRoot, "_root.doForceShow");
        }
        logger::Info("HUD: show all on (gem counter {})", gemRoot ? "found" : "NOT found");
    }
    if (now >= g_showAllState.nextCombo) {
        g_showAllState.nextCombo = now + 1.5;
        gfx::Call(root, "_root.showComboDisplay");
        gfx::Call(root, "_root.setComboCount", {gfx::Value::Number(12)});
    }
    SetBool(root, "_root.cinemaHelper._visible", true);
    SetNumber(root, "_root.cinemaHelper._alpha", 100);
    SetBool(root, "_root.bosshealth._visible", true);
}

void InstallPathLogging() {
    if (uintptr_t a = memory::Resolve(patches::kGfxGetVariable))
        hooks::Inline(g_getVarHook, reinterpret_cast<void*>(a), reinterpret_cast<void*>(&GetVariableDetour));
    if (uintptr_t a = memory::Resolve(patches::kGfxInvoke))
        hooks::Inline(g_invokeHook, reinterpret_cast<void*>(a), reinterpret_cast<void*>(&InvokeDetour));
    logger::Write("HUD: logging Flash paths (diagnostic)");
}

std::atomic<void*> g_activeGearRoot{nullptr};

// The root is only good while the HUD keeps updating: menus that take over the screen (merchant, Vulgrim, ...)
// stop Hud::Update, and the gear display's movie can be released meanwhile (a gear change rebuilds it), which left a
// freed root here (crash in Invoke, DS2Fix 0.5 test build). So: no root unless the HUD updated in the last two
// frames, and its vtable still points into the exe (a freed block's first qword is a heap link, not a vtable).
bool LiveRoot(void* root) {
    __try {
        return InImage(Vtbl(root));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- Boss bar and wrath quick menu: kept hidden while hidden (hudhidelogic.h) ----
// _root.bosshealth: the movie's boss fade-in sets its _visible on, past the hide-UI flag and past BossHealth = Hidden's
// SetVisible(false). _root.wrathmenu (HudWrathMenu, vtable 0x1414306D8): the controller quick-select cross for wrath
// abilities; its update plays "on" / "off" on the clip when a slot is filled and Death fights (or just used one), and
// on mouse and keyboard it shows Tab / Esc / Space labels. Given back as the movie wants them when no reason is left.
struct HiddenClip {
    const char* path;
    void* root = nullptr;  // hudcanvas root it was hidden in
    bool hidden = false;
    std::string visible;   // path + "._visible", built once
};
HiddenClip g_bossClip{"_root.bosshealth"};
HiddenClip g_wrathClip{"_root.wrathmenu"};
HiddenClip g_potionsClip{"_root.gearmenu"};  // the potion slots: their fade-in sets _visible on (onGearInterval)
HiddenClip g_healthClip{"_root"};            // HealthBars = Hidden: the HudHealth movie's root
// Minimap = Hidden: the map picture and its ring. Hiding the HudMinimap widget (g_elements) only stops its marker
// pass; the picture is this hudcanvas clip, faded by its own timeline (alpha, never _visible).
HiddenClip g_minimapClip{"_root.hudminimap"};
bool g_wrathIdLogged = false;

void ApplyHiddenClip(void* root, HiddenClip& c, bool hide, bool visibleAfter) {
    if (root != c.root) c.hidden = false;  // new movie instance: nothing of ours on it
    c.root = root;
    if (c.visible.empty()) c.visible = std::string(c.path) + "._visible";
    if (hide) {
        SetBool(root, c.visible, false);
        if (!c.hidden) logger::Info("HUD: {} kept hidden", c.path);
        c.hidden = true;
    } else if (c.hidden) {
        SetBool(root, c.visible, visibleAfter);
        c.hidden = false;
        logger::Info("HUD: {} given back ({})", c.path, visibleAfter ? "shown" : "hidden");
    }
}

// The levels of the Soul Arbiter's Maze have no map: the minimap (picture and markers) is hidden there. Where Death is comes
// from the once-a-second snapshot, so it is looked at twice a second.
void UpdateNoMap() {
    static double next = 0;
    const double now = timing::Seconds();
    if (now < next) return;
    next = now + 0.5;
    const wherelogic::Snapshot w = devtools::WhereNow();
    if (!w.ok) return;
    bool none = false;
    if (w.mapArea == "Z2_MD5") {
        const wherelogic::Spot s = wherelogic::Locate(w.world, w.pos);
        none = s.region >= 0 && ::mazebook::NoMap(devplaces::kRegions[s.region].name);
    }
    if (none == g_noMap.load(std::memory_order_relaxed)) return;
    g_noMap.store(none);
    logger::Info("HUD: minimap {}", none ? "hidden (the maze's levels have no map)" : "back (out of the maze's levels)");
    for (auto& e : g_elements) {
        if (e.part != hudhide::kMinimap) continue;
        const bool was = e.hide;
        e.hide = PartHidden(e.part);
        if (was && !e.hide) e.reshow = true;
    }
}

// ShowWhen = Fights (hudhidelogic.h FightView). A fight: the game's own isInCombat (its countdown restarts with every hit
// given or taken), a registered boss, a lock-on, or an enemy that has just noticed or attacked Death (captions.cpp's AI hooks).
hudhide::FightView g_fightView;

bool InCombat(void* player) {
    __try {
        return g_isInCombat && g_isInCombat(player);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void SetFightHides(bool gear, bool map) {
    if (gear == g_noFightGear.load(std::memory_order_relaxed) && map == g_noFightMap.load(std::memory_order_relaxed)) return;
    g_noFightGear = gear, g_noFightMap = map;
    for (auto& e : g_elements) {
        if (e.part != hudhide::kMinimap && e.part != hudhide::kGearIcon) continue;
        const bool was = e.hide;
        e.hide = PartHidden(e.part);
        if (was && !e.hide) e.reshow = true;
    }
}

void UpdateFightView(bool inWorld, bool entered) {
    static void* watched = nullptr;
    static bool on = false, fight = false;
    static double nextSlow = 0;
    static hudhide::Signs s;
    void* player = inWorld && g_onlyFights.load(std::memory_order_relaxed) ? cheats::dev::Player() : nullptr;
    if (player != watched) captions::WatchThreats(watched = player);
    if (!player) {
        if (on) SetFightHides(false, false), g_fightBars = false;
        on = false;
        return;
    }
    const double now = timing::Seconds();
    if (entered || !on) g_fightView.Enter(now), nextSlow = 0, s = {};
    on = true;
    s.combat = InCombat(player);
    s.locked = enemyinfo::LockedTarget() != nullptr;
    s.threat = captions::LastThreat();
    s.aiming = gun::AimingNow();
    s.gear = gearscroll::InstantSelected() ? 100 : gearscroll::ActiveRadialSlot();
    if (now >= nextSlow) {
        nextSlow = now + 0.2;
        void* boss = nullptr;
        std::string name;
        s.boss = false;
        enemyinfo::RegisteredBoss(boss, s.boss, name);
        const int most = levelscaling::test::MaxHealth(player);
        const float health = levelscaling::test::Health(player);
        s.health = most > 0 && health >= 0 ? health / static_cast<float>(most) : -1.0f;
    }
    g_fightView.Update(s, now);
    // The layout is worked out from the parts as drawn: nothing goes away before that is done (hudstartlogic.h).
    if (g_holdUpdate) g_fightView.Enter(now);
    const bool f = g_fightView.Fight(now);
    if (f != fight || entered)
        logger::Info("HUD: {} (game's combat flag {}, boss {}, locked on {}, last threat {:.1f} s ago, health {:.0f} %)",
                     f ? "fight or arrival: shown" : "no fight: gear icon and minimap away", s.combat ? 1 : 0, s.boss ? 1 : 0, s.locked ? 1 : 0,
                     std::min(now - s.threat, 9999.0), s.health * 100);
    fight = f;
    SetFightHides(!g_fightView.Gear(now), !f);
    g_fightBars = g_fightView.Bars(now);
}

void ApplyHiddenClips(void* hud) {
    UpdateNoMap();
    void* root = MainHudRoot(hud);
    if (!root) return;
    if (!g_wrathIdLogged) {  // which control the Hud's HudWrathID names (for the notes; the clip path does the hiding)
        g_wrathIdLogged = true;
        auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
        int id = *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(hud) + 0x1E8);
        void* w = findById(hud, id);
        uintptr_t vt = w && InImage(Vtbl(w)) ? reinterpret_cast<uintptr_t>(Vtbl(w)) - memory::ModuleBase() + 0x140000000 : 0;
        logger::Info("HUD: HudWrathID {} -> control vtable {:#x}{}", id, vt, vt == 0x1414306D8 ? " (HudWrathMenu)" : "");
    }
    hudhide::State s = HideState();
    // The movie's fade state (DSConst: 0 = invisible), read only when a clip is given back.
    auto faded = [&](HiddenClip& c, bool hide, const char* stateVar) {
        double state = 0;
        if (!hide && c.hidden) gfx::GetNumber(root, stateVar, state);
        ApplyHiddenClip(root, c, hide, hudhide::FadedVisibleAfter(s, static_cast<int>(state)));
    };
    faded(g_bossClip, hudhide::HideBossBar(s), "_root.boss_state.currentState");
    faded(g_potionsClip, hudhide::HidePotions(s), "_root.currentGearState");
    ApplyHiddenClip(root, g_wrathClip, hudhide::HideWrathMenu(s), hudhide::WrathMenuVisibleAfter(s));
    ApplyHiddenClip(root, g_minimapClip, PartHidden(hudhide::kMinimap), true);
    if (void* health = RootForId(hud, kHealthControlId)) ApplyHiddenClip(health, g_healthClip, hudhide::HideHealth(s), true);
}

// The CPU probe's part profile (`parts=1`): each HUD update step timed on its own (diag::perf::PartScope).
#define HUD_STEP(call)                                   \
    do {                                                 \
        diag::perf::PartScope hudPart_("hud." #call);    \
        call;                                            \
    } while (0)

void __fastcall HudUpdateDetour(void* hud, float dt) {
    std::optional<diag::perf::CpuScope> perfScope(std::in_place, diag::perf::kOurHud);  // not the game's update itself
    g_hudFrame.store(framelimiter::Frame(), std::memory_order_relaxed);
    void* gearRoot;
    {
        diag::perf::PartScope part("hud.RootForId");
        gearRoot = RootForId(hud, 5017);
    }
    // The gameplay HUD's gear display exists only while a level is loaded: log each arrival, so tests (and
    // anyone reading the log) know when the player is in the world.
    bool firstUpdate = gearRoot && !g_activeGearRoot;
    if (firstUpdate) logger::Write("HUD: in world");
    if (!gearRoot) {  // left the world: the next gear box comes from the next level's control
        std::lock_guard lock(g_boxMutex);
        g_gearBox.valid = g_gearDefaultBox.valid = false;
        for (auto& e : g_layout) e.defBox.valid = e.drawnBox.valid = false;
        g_boatman.defBox.valid = g_boatman.drawnBox.valid = false;
    }
    g_activeGearRoot = gearRoot;
    HUD_STEP(UpdateFightView(gearRoot != nullptr, firstUpdate));
    HUD_STEP(PollToggle());
    HUD_STEP(ApplyHideAll());
    HUD_STEP(ApplyAlwaysShow(hud));
    perfScope.reset();
    g_hook.call<void>(hud, dt);
    perfScope.emplace(diag::perf::kOurHud);
    HUD_STEP(ApplyElements(hud));
    HUD_STEP(ApplyShowAll(hud));
    HUD_STEP(SampleAlwaysShow(hud));
    HUD_STEP(UpdateLayoutMovies(hud));
    HUD_STEP(ApplyLayout(hud));
    HUD_STEP(ApplyHealthFlip(hud));
    HUD_STEP(ApplySplitterPrompt(hud));
    HUD_STEP(ApplyGearFollowers(hud));
    HUD_STEP(ApplyHiddenClips(hud));
    HUD_STEP(ApplyCombo(hud));
    HUD_STEP(ApplyMinimap(hud));
    // The first frames in the world / on a new screen: measured every update while the HUD is held off screen, and
    // held until every part is drawn where its layout puts it (hudstartlogic.h).
    Box mainNow;
    {
        std::lock_guard lock(g_boxMutex);
        mainNow = g_mainBox;
    }
    int corner = g_corner;
    auto pendingNow = [&] {
        return mainNow.valid && hudstart::PresetPending(g_presetLevel, hudpresets::kCount, g_presetW, g_presetH,
                                                        g_presetCorner, mainNow.bufferWidth, mainNow.bufferHeight, corner);
    };
    hudstart::UpdateState st;
    st.firstUpdate = firstUpdate;
    static uint64_t enterFrame = 0;
    uint64_t frameNow = framelimiter::Frame();
    if (firstUpdate) enterFrame = frameNow;
    // Every update while the layout is not known: while a draw is held, and in the first second in the world (the HUD
    // may be hidden then: nothing drawn, nothing held). Not after the gate gave up: a part that is never drawn must
    // not make it measure every frame for good.
    bool fast = gearRoot && ((g_gate.on && !g_gate.gaveUp) ||
                             (frameNow - enterFrame < 60 && (firstUpdate || g_holdUpdate || pendingNow())));
    {
        diag::perf::PartScope part("hud.UpdatePresets");
        st.presetApplied = gearRoot && UpdatePresets(hud, fast);
    }
    st.presetPending = gearRoot && pendingNow();
    if (gearRoot)
        for (auto& e : g_layout) {
            if (e.controlId == 0 || !e.movie.load(std::memory_order_relaxed) || !e.active()) continue;
            std::lock_guard lock(g_boxMutex);
            if (!e.haveContent || e.drawnWithoutContent) st.contentMissing = true;
        }
    g_holdReasons |= (st.firstUpdate ? 1u : 0u) | (st.presetPending || st.presetApplied ? 2u : 0u) | (st.contentMissing ? 4u : 0u);
    g_holdUpdate = hudstart::HoldFor(st);
    g_layoutW = mainNow.valid ? mainNow.bufferWidth : 0;
    g_layoutH = mainNow.valid ? mainNow.bufferHeight : 0;
    HUD_STEP(ApplyDebugHide(hud));
    void* movie = g_mainMovie.load(std::memory_order_relaxed);
    for (const auto& l : g_updateListeners)
        if (l.fn) Call(l, hud, movie);
}

void** RipGlobal(uintptr_t insn) {  // mov rax, [rip+disp32]
    int32_t disp = *reinterpret_cast<const int32_t*>(insn + 3);
    return reinterpret_cast<void**>(insn + 7 + disp);
}
std::string LoadSettings() {
    g_hideAll = config::GetBool(kSection, L"HideAll", false);
    g_toggleKey = config::GetKey(kSection, L"ToggleKey", 'H');
    std::string summary, always;
    g_onlyFights = _wcsicmp(config::GetString(kSection, L"ShowWhen").c_str(), hudhide::kWhenNames[1]) == 0;
    if (g_onlyFights) summary = "only in fights";
    for (int i = 0; i < hudhide::kPartCount; ++i) {  // through the settings registry: it reads the older keys too
        const settings::Setting* row = settings::Find(kSection, hudhide::kParts[i].key);
        int m = row ? hudhide::ParseMode(settings::Read(*row).text, hudhide::kParts[i].canAlways) : -1;
        g_mode[i] = m < 0 ? hudhide::kAuto : m;
        std::string name = Narrow(hudhide::kParts[i].key);
        if (g_mode[i] == hudhide::kHidden) summary += (summary.empty() ? "hidden: " : ", ") + name;
        if (g_mode[i] == hudhide::kAlways) always += (always.empty() ? "" : ", ") + name;
    }
    for (auto& e : g_elements) {
        bool was = e.hide;
        e.hide = PartHidden(e.part);
        if (was && !e.hide) e.reshow = true;
    }
    if (!always.empty()) summary += (summary.empty() ? "" : "; ") + std::string("always shown: ") + always;
    std::string moved;
    int corner = std::max(0, hudpresets::CornerIndex(config::GetString(L"HUDLayout", L"HealthSide").c_str()));
    g_corner = corner;
    bool right = hudpresets::CornerRight(corner), bottom = hudpresets::CornerBottom(corner);
    for (int i = 0; i < hudpresets::kParts; ++i) {
        LayoutElem& e = g_layout[i];
        bool was = e.active();
        e.mirror = i == kGearPart ? hudpresets::CornerMirrorX(corner, i) : right && hudpresets::MirroredWithHealth(i);
        e.corner = bottom;
        e.docked = hudpresets::kLeader[i] >= 0 && g_layout[hudpresets::kLeader[i]].active();
        std::wstring k(e.key);
        e.dx = config::GetFloat(L"HUDLayout", (k + L"X").c_str(), 0.0f);
        e.dy = config::GetFloat(L"HUDLayout", (k + L"Y").c_str(), 0.0f);
        e.scale = std::clamp(config::GetFloat(L"HUDLayout", (k + L"Scale").c_str(), 100.0f), 10.0f, 400.0f);
        if (was && !e.active()) e.restore = true;
        if (e.active()) moved += (moved.empty() ? "" : ", ") + std::string(k.begin(), k.end());
    }
    bool anyActive = false;
    for (auto& e : g_layout) anyActive = anyActive || e.active();
    g_anyActive = anyActive;
    bool partsDefault = true;  // every part at the game's place: a missing Preset line is the default preset
    for (auto& e : g_layout) partsDefault = partsDefault && e.dx == 0 && e.dy == 0 && e.scale == 100;
    float mm[3] = {config::GetFloat(L"HUDLayout", L"MinimapX", 0.0f), config::GetFloat(L"HUDLayout", L"MinimapY", 0.0f),
                   config::GetFloat(L"HUDLayout", L"MinimapScale", 100.0f)};
    for (int i = 0; i < 3; ++i) g_minimapIni[i] = mm[i];
    partsDefault = partsDefault && mm[0] == 0 && mm[1] == 0 && mm[2] == 100;
    static bool first = true;
    const int before = g_presetLevel;
    g_presetLevel = hudpresets::LineLevel(config::GetString(L"HUDLayout", L"Preset").c_str(), partsDefault);
    const bool custom = g_presetLevel == hudpresets::kCustom;
    if (!custom) {
        g_minimapCarry = 0.0f;
    } else if (!first && minimapmove::InCorner(before)) {
        std::lock_guard lock(g_boxMutex);
        g_minimapCarry = g_mainBox.valid ? static_cast<float>(std::round(minimapmove::CornerShift(g_mainBox.bufferWidth,
                                                                                                g_mainBox.bufferHeight)))
                                         : 0.0f;
    }
    first = false;
    if (custom && !(mm[0] == 0 && mm[1] == 0 && mm[2] == 100)) moved += (moved.empty() ? "" : ", ") + std::string("Minimap");
    if (!moved.empty()) summary += (summary.empty() ? "" : "; ") + std::string("moved: ") + moved;
    if (corner != hudpresets::kTopLeft)
        summary += (summary.empty() ? "" : "; ") + std::string("HUD corner ") + Narrow(hudpresets::kCornerNames[corner]);
    return summary.empty() ? std::string("no changes") : summary;
}
}  // namespace

void* ActiveGearRoot() {
    void* root = g_activeGearRoot;
    if (!root || framelimiter::Frame() - g_hudFrame.load(std::memory_order_relaxed) > 2) return nullptr;
    return LiveRoot(root) ? root : nullptr;
}

void AddDrawListener(void (*fn)(void* root), std::source_location at) {
    if (!AddTo(g_drawListeners, fn, at)) logger::Write("HUD: draw listener list full, a listener was NOT added");
}

std::vector<MovieSeen> RecentMovies(int frames) {
    std::vector<MovieSeen> out;
    if (!g_movieDtorHook) return out;  // no way to know which ones are gone
    std::lock_guard lock(g_seenMutex);
    uint64_t now = framelimiter::Frame();
    for (const SeenMovie& m : g_seen)
        if (m.movie && now - m.frame <= static_cast<uint64_t>(frames))
            out.push_back({m.movie, *reinterpret_cast<void**>(static_cast<uint8_t*>(m.movie) + 0x18), m.l, m.t, m.w, m.h});
    return out;
}

unsigned MoviesForgotten() { return g_moviesForgotten.load(); }

bool DrawViewport(int& left, int& top, int& width, int& height, int& bufferWidth, int& bufferHeight) {
    const Viewport* v = g_drawViewport;
    if (!v || v->width <= 0 || v->height <= 0 || v->bufferWidth <= 0 || v->bufferHeight <= 0) return false;
    left = v->left, top = v->top, width = v->width, height = v->height;
    bufferWidth = v->bufferWidth, bufferHeight = v->bufferHeight;
    return true;
}

bool MenuHealth(MenuHealthSeen& out) {
    std::lock_guard lock(g_menuHealthMutex);
    out = g_menuHealth;
    return out.movie != nullptr;
}

bool ClipStageBounds(void* movie, const char* clip, double& l, double& t, double& r, double& b) {
    void* root = movie ? *reinterpret_cast<void**>(static_cast<uint8_t*>(movie) + 0x18) : nullptr;
    hudpresets::Rect c;
    if (!root || !ClipBounds(root, clip, c)) return false;
    l = c.l, t = c.t, r = c.r, b = c.b;
    return true;
}

void AddUpdateListener(void (*fn)(void* hud, void* movie), std::source_location at) {
    if (!AddTo(g_updateListeners, fn, at)) logger::Write("HUD: update listener list full, a listener was NOT added");
}

void Reload() { LoadSettings(); }

float TakeMinimapCorner() { return g_minimapCarry.exchange(0.0f); }

void SetShowAll(bool on) { g_showAll = on; }

std::atomic<bool> g_testNoProbeSkip{false};
void SetTestNoProbeSkip(bool on) { g_testNoProbeSkip.store(on); }
bool TestNoProbeSkip() { return g_testNoProbeSkip.load(std::memory_order_relaxed); }

bool PresetLayout(int level, float (*out)[3]) {
    Snapshot snap;
    {
        std::lock_guard lock(g_snapMutex);
        snap = g_snap;
    }
    if (!snap.valid) return false;
    std::string text;
    hudpresets::Part parts[hudpresets::kParts];
    hudpresets::Layout layouts[hudpresets::kParts];
    for (int i = 0; i < hudpresets::kParts; ++i) parts[i] = PartOf(snap.rects[i]);
    parts[kHealthPart].drift = DriftNow(snap.w, snap.h);
    // The other clips (where the game puts them), kept clear of too: combo counter with Health, pips and prompt
    // with Gear; the minimap where this preset has it.
    struct {
        int rect, lead;
    } const extraOf[] = {{kComboRect, kHealthPart}, {kPromptRect, kGearPart}, {kAmmoRect, kGearPart}, {kMinimapRect, -1},
                         {kOverheatRect, kGearPart}};
    hudpresets::Extra extras[std::size(extraOf)];
    int nExtras = 0;
    for (auto& x : extraOf) {
        const MeasuredRect& m = snap.rects[x.rect];
        if (!m.valid || m.dr <= m.dl || m.db <= m.dt) continue;
        hudpresets::Extra& e = extras[nExtras++];
        e = {true, {m.dl, m.dt, m.dr, m.db}, x.lead};
        if (x.rect == kMinimapRect) e.placed = true, e.at = MinimapDrawn(m, snap.w, snap.h, level, snap.w, snap.h);
    }
    int corner = std::max(0, hudpresets::CornerIndex(config::GetString(L"HUDLayout", L"HealthSide").c_str()));
    const MeasuredRect& bm = snap.rects[kBarsRect];
    hudpresets::Rect bars{bm.dl, bm.dt, bm.dr, bm.db};
    bool haveBars = bm.valid && bm.dr > bm.dl && bm.db > bm.dt;
    hudpresets::ComputeCorner(level, corner, parts, snap.w, snap.h, layouts, extras, nExtras, haveBars ? &bars : nullptr);
    for (int i = 0; i < hudpresets::kParts; ++i) {
        hudpresets::Layout l = layouts[i];
        if (!snap.rects[i].valid) l = {g_layout[i].dx, g_layout[i].dy, g_layout[i].scale};  // not measured: kept
        out[i][0] = static_cast<float>(l.x);
        out[i][1] = static_cast<float>(l.y);
        out[i][2] = static_cast<float>(l.scale);
        text += std::format("{}{} {:.0f},{:.0f} {:.0f}%{}", i ? ", " : "", kPartNames[i], l.x, l.y, l.scale,
                            snap.rects[i].valid ? "" : " (not measured: kept)");
    }
    bool missing = false;
    for (int i = 0; i < hudpresets::kParts; ++i) missing = missing || (g_layout[i].controlId != 0 && !snap.rects[i].valid);
    g_presetMissing = missing;
    g_presetW = snap.w;
    g_presetH = snap.h;
    g_presetCorner = corner;
    logger::Info("HUD: layout preset {} on {}x{}, HUD corner {}: {}",
                 level >= 0 && level <= hudpresets::kCount ? Narrow(hudpresets::kNames[level]) : std::string("?"), snap.w,
                 snap.h, Narrow(hudpresets::kCornerNames[corner]), text);
    return true;
}

double HealthDrift(int w, int h) { return DriftNow(w, h); }

bool Measured(MeasuredRect (&out)[kMeasuredRects], int& screenW, int& screenH, uint64_t& frame) {
    std::lock_guard lock(g_snapMutex);
    if (!g_snap.valid) return false;
    for (int i = 0; i < kMeasuredRects; ++i) out[i] = g_snap.rects[i];
    screenW = g_snap.w;
    screenH = g_snap.h;
    frame = g_snap.frame;
    return true;
}

void RequestMeasure() { g_measureNow = true; }

void SetDrawTrace(void (*fn)(const DrawTrace&)) { g_drawTrace = fn; }

bool HoldWanted() { return g_holdUpdate; }
bool SplitterPromptHidden() { return hudhide::HideSplitterPrompt(HideState()); }

void SetEditorOverride(int mode) {
    int old = g_editorHide.exchange(mode);
    if (old != mode)
        logger::Info("HUD: camera editor {}", mode < 0 ? "done, the HUD follows its settings again"
                                              : mode ? "hides the HUD" : "shows the HUD");
}

bool HiddenNow() { return g_weHid; }

void SetAlwaysShowSampling(bool on) { g_alwaysSample = on; }

bool AlwaysShowLast(AlwaysShowSample& out) {
    std::lock_guard lock(g_alwaysMutex);
    if (!g_alwaysLast.frame) return false;
    out = g_alwaysLast;
    return true;
}

// The Soul Splitter "Switch Forms (Hold)" prompt: the game calls SplitterPrompt_Show() on the main HUD movie
// (hudcanvas: _root.splitterprompt.gotoAndPlay("show")). [HUD] SplitterPrompt = Hidden drops that call; it is not the
// only way the prompt appears, so ApplySplitterPrompt also keeps the clip hidden every frame.
bool OnInvoke(void*, const char* path, const gfx::Value*, unsigned) {
    return PartHidden(hudhide::kSplitterPrompt) && std::strcmp(path, "SplitterPrompt_Show") == 0;
}

void Install() {
    std::string summary = LoadSettings();
    if (gfx::Install()) gfx::AddInvokeFilter(OnInvoke);
    if (config::GetBool(kSection, L"LogClipPaths", false)) InstallPathLogging();
    {
        std::string spec;
        for (wchar_t c : config::GetString(kSection, L"DebugHidePath")) spec += static_cast<char>(c);
        size_t pos = 0;
        while (pos < spec.size()) {
            size_t end = spec.find(',', pos);
            std::string item = spec.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
            pos = end == std::string::npos ? spec.size() : end + 1;
            while (!item.empty() && item.front() == ' ') item.erase(item.begin());
            size_t colon = item.find(':');
            if (colon == std::string::npos) continue;
            g_debugList.push_back({std::atoi(item.substr(0, colon).c_str()), item.substr(colon + 1)});
        }
        if (!g_debugList.empty()) logger::Info("HUD[debug]: {} hide candidates, F9 cycles", g_debugList.size());
    }

    uintptr_t at = memory::Resolve(patches::kHudUpdate);
    uintptr_t ref = memory::Resolve(patches::kUiManagerRef);
    if (!at || !ref) {
        logger::Write("HUD: NOT applied");
        return;
    }
    g_uiManagerPtr = RipGlobal(ref);
    if (uintptr_t vp = memory::Resolve(patches::kGfxSetViewport)) {
        hooks::Inline(g_viewportHook, reinterpret_cast<void*>(vp), reinterpret_cast<void*>(&SetViewportDetour));
        if (g_viewportHook) g_setViewport = vp;
    }
    if (uintptr_t dtor = memory::Resolve(patches::kGfxMovieDtor))
        hooks::Inline(g_movieDtorHook, reinterpret_cast<void*>(dtor), reinterpret_cast<void*>(&MovieDtorDetour));
    if (!g_movieDtorHook) logger::Write("HUD: movie destructor hook missing, the list of drawn movies stays empty");
    if (!g_setViewport) logger::Write("HUD: viewport hook missing, health/souls/top-right icon move inside their box only");
    hooks::Inline(g_hook, reinterpret_cast<void*>(at), reinterpret_cast<void*>(&HudUpdateDetour));
    if (!g_hook) {
        logger::Info("HUD: failed to hook {:#x}", at);
        return;
    }
    InstallAlwaysShow();
    logger::Info("HUD: hooked at {:#x}, {}, toggle key {:#x}, {}", at,
                 std::string(g_hideAll ? "whole HUD hidden" : "HUD shown"), g_toggleKey, summary);
}
}  // namespace fixes::hud
