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
// hudcanvas movie (1280x720 stage) and are still moved with _x/_y/_xscale/_yscale.

#include "fixes/hud.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <format>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "config.h"
#include "gfx.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::hud {
namespace {
constexpr const wchar_t* kSection = L"HUD";

struct Element {
    const wchar_t* key;  // ini key
    const char* name;
    int idOffset;        // offset of the widget ID in the Hud object
    bool hide = false;
    bool reshow = false;  // was hidden, now shown again: SetVisible(true) once
};
std::atomic<bool> g_hideSplitter{false};  // [HUD] HideSplitterPrompt
Element g_elements[] = {
    {L"HideMinimap", "minimap", 0x210},
    {L"HideButtonPrompts", "button prompts", 0x20C},
    {L"HideBossHealth", "boss health", 0x1EC},
    {L"HideComboCounter", "combo counter", 0x1DC},
    {L"HideSouls", "souls counter", 0x1D0},
    {L"HideReticle", "target reticle", 0x21C},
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

bool GameHasFocus() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

void PollToggle() {
    if (!g_toggleKey) return;
    bool down = (GetAsyncKeyState(g_toggleKey) & 0x8000) && GameHasFocus();
    if (down && !g_keyWasDown) {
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
    if (g_hideAll) {
        ui[0x08] = 1;
        g_weHid = true;
    } else if (g_weHid) {
        ui[0x08] = gameWants ? 1 : 0;  // hand the flag back to the game
        g_weHid = false;
    }
}

void ApplyElements(void* hud) {
    auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
    for (auto& e : g_elements) {
        if (!e.hide && !e.reshow) continue;
        int id = *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(hud) + e.idOffset);
        void* w = findById(hud, id);
        if (!w) continue;
        if (e.reshow) {
            reinterpret_cast<SetVisible_t>(Vtbl(w)[0x68 / 8])(w, true);
            e.reshow = false;
            continue;
        }
        if (reinterpret_cast<IsVisible_t>(Vtbl(w)[0x70 / 8])(w))
            reinterpret_cast<SetVisible_t>(Vtbl(w)[0x68 / 8])(w, false);
    }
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
    bool down = (GetAsyncKeyState(VK_F9) & 0x8000) != 0;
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
    bool active() const { return dx != 0 || dy != 0 || scale != 100; }
};
LayoutElem g_layout[] = {
    {L"Health", 5000, "_root"},
    {L"Potions", 0, "_root.gearmenu"},
    {L"ActiveGear", 5017, "_root"},
    // Minimap is not movable: its markers are drawn by the engine at a fixed position and would not follow.
    {L"BossHealth", 0, "_root.bosshealth"},
    {L"ButtonPrompts", 0, "_root.cinemaHelper"},
    {L"SplitterPrompt", 0, "_root.splitterprompt"},  // "Switch Forms (Hold)" while split by Soul Splitter
    {L"Souls", 5005, "_root"},
};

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

void __fastcall SetViewportDetour(void* movie, const Viewport* vp) {
    if (movie && vp && vp->bufferWidth > 0 && vp->bufferHeight > 0 && vp->bufferHeight < 32768) {
        if (movie == g_mainMovie.load(std::memory_order_relaxed) && movie != g_loggedMainMovie) {
            g_loggedMainMovie = movie;
            LogViewport("main HUD movie", *vp);
        }
        for (auto& e : g_layout) {
            if (e.controlId == 0 || movie != e.movie.load(std::memory_order_relaxed)) continue;
            if (e.loggedMovie != movie) {
                e.loggedMovie = movie;
                LogViewport(Narrow(e.key).c_str(), *vp);
            }
            if (!e.active()) break;
            // HUD units: 1 unit = 1 pixel at 720p. The box scales from its top-left corner, like _xscale on _root did.
            Viewport v = *vp;
            double k = vp->bufferHeight / 720.0;
            double s = e.scale / 100.0;
            v.width = std::max(1, static_cast<int32_t>(std::lround(vp->width * s)));
            v.height = std::max(1, static_cast<int32_t>(std::lround(vp->height * s)));
            // Keep at least one pixel of the box on screen.
            v.left = std::clamp(static_cast<int32_t>(std::lround(vp->left + e.dx * k)), 1 - v.width, vp->bufferWidth - 1);
            v.top = std::clamp(static_cast<int32_t>(std::lround(vp->top + e.dy * k)), 1 - v.height, vp->bufferHeight - 1);
            g_viewportHook.call<void>(movie, &v);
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
    }
}

void ApplyLayout(void* hud) {
    for (auto& e : g_layout) {
        if (e.controlId != 0 && g_setViewport) {  // moved through its viewport (SetViewportDetour)
            e.restore = false;
            continue;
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
        if (!e.active()) continue;
        void* root = RootForId(hud, e.controlId);
        if (!root) continue;
        std::string p(e.path);
        if (root != e.cachedRoot) {  // new movie instance (level load): read the clip's original transform
            if (!GetNumber(root, p + "._x", e.baseX) || !GetNumber(root, p + "._y", e.baseY)) continue;
            GetNumber(root, p + "._xscale", e.baseSX);
            GetNumber(root, p + "._yscale", e.baseSY);
            e.cachedRoot = root;
            std::wstring k(e.key);
            logger::Info("HUD: {} original x {:.1f} y {:.1f} scale {:.1f}/{:.1f}", std::string(k.begin(), k.end()), e.baseX,
                         e.baseY, e.baseSX, e.baseSY);
        }
        SetNumber(root, p + "._x", e.baseX + e.dx);
        SetNumber(root, p + "._y", e.baseY + e.dy);
        SetNumber(root, p + "._xscale", e.baseSX * e.scale / 100.0);
        SetNumber(root, p + "._yscale", e.baseSY * e.scale / 100.0);
    }
}

void InstallPathLogging() {
    if (uintptr_t a = memory::Resolve(patches::kGfxGetVariable))
        g_getVarHook = safetyhook::create_inline(reinterpret_cast<void*>(a), reinterpret_cast<void*>(&GetVariableDetour));
    if (uintptr_t a = memory::Resolve(patches::kGfxInvoke))
        g_invokeHook = safetyhook::create_inline(reinterpret_cast<void*>(a), reinterpret_cast<void*>(&InvokeDetour));
    logger::Write("HUD: logging Flash paths (diagnostic)");
}

std::atomic<void*> g_activeGearRoot{nullptr};

void __fastcall HudUpdateDetour(void* hud, float dt) {
    void* gearRoot = RootForId(hud, 5017);
    // The gameplay HUD's gear display exists only while a level is loaded: log each arrival, so tests (and
    // anyone reading the log) know when the player is in the world.
    if (gearRoot && !g_activeGearRoot) logger::Write("HUD: in world");
    g_activeGearRoot = gearRoot;
    PollToggle();
    ApplyHideAll();
    g_hook.call<void>(hud, dt);
    ApplyElements(hud);
    UpdateLayoutMovies(hud);
    ApplyLayout(hud);
    ApplyDebugHide(hud);
}

void** RipGlobal(uintptr_t insn) {  // mov rax, [rip+disp32]
    int32_t disp = *reinterpret_cast<const int32_t*>(insn + 3);
    return reinterpret_cast<void**>(insn + 7 + disp);
}
std::string LoadSettings() {
    g_hideAll = config::GetBool(kSection, L"HideAll", false);
    g_hideSplitter = config::GetBool(kSection, L"HideSplitterPrompt", false);
    g_toggleKey = config::GetKey(kSection, L"ToggleKey", 'H');
    std::string summary;
    for (auto& e : g_elements) {
        bool was = e.hide;
        e.hide = config::GetBool(kSection, e.key, false);
        if (was && !e.hide) e.reshow = true;
        if (e.hide) summary += (summary.empty() ? "hidden: " : ", ") + std::string(e.name);
    }
    std::string moved;
    for (auto& e : g_layout) {
        bool was = e.active();
        std::wstring k(e.key);
        e.dx = config::GetFloat(L"HUDLayout", (k + L"X").c_str(), 0.0f);
        e.dy = config::GetFloat(L"HUDLayout", (k + L"Y").c_str(), 0.0f);
        e.scale = std::clamp(config::GetFloat(L"HUDLayout", (k + L"Scale").c_str(), 100.0f), 10.0f, 400.0f);
        if (was && !e.active()) e.restore = true;
        if (e.active()) moved += (moved.empty() ? "" : ", ") + std::string(k.begin(), k.end());
    }
    if (!moved.empty()) summary += (summary.empty() ? "" : "; ") + std::string("moved: ") + moved;
    return summary.empty() ? std::string("no changes") : summary;
}
}  // namespace

void* ActiveGearRoot() { return g_activeGearRoot; }

void Reload() { LoadSettings(); }

// The Soul Splitter "Switch Forms (Hold)" prompt: the game shows it by calling SplitterPrompt_Show() on the main
// HUD movie (hudcanvas: _root.splitterprompt.gotoAndPlay("show")). [HUD] HideSplitterPrompt drops that call.
bool OnInvoke(void*, const char* path, const gfx::Value*, unsigned) {
    return g_hideSplitter && std::strcmp(path, "SplitterPrompt_Show") == 0;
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
        g_viewportHook = safetyhook::create_inline(reinterpret_cast<void*>(vp), reinterpret_cast<void*>(&SetViewportDetour));
        if (g_viewportHook) g_setViewport = vp;
    }
    if (!g_setViewport) logger::Write("HUD: viewport hook missing, health/souls/top-right icon move inside their box only");
    g_hook = safetyhook::create_inline(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&HudUpdateDetour));
    if (!g_hook) {
        logger::Info("HUD: failed to hook {:#x}", at);
        return;
    }
    logger::Info("HUD: hooked at {:#x}, {}, toggle key {:#x}, {}", at,
                 std::string(g_hideAll ? "whole HUD hidden" : "HUD shown"), g_toggleKey, summary);
}
}  // namespace fixes::hud
