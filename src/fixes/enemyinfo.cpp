// Boss name and level ([HUD] BossName / BossLevel; decisions in enemyinfologic.h).
//
// What the game does: an enemy's name, level and health are shown only by the lock-on reticle (HUD control
// HudFocusTargetID, Hud+0x214, movie reticule_focus: mcCharInfo.txtName / txtLevel / mcHealthbar), while locked on. A
// boss is the HUD's registered boss (script registerBoss, 0x14057D998: bit 10 of [boss+0xCE4], and the boss manager
// singleton keeps it at +0x70, read by getBoss 0x1401436B4); locked on to it, the game uses the boss reticle
// (Hud+0x218, reticule_focusboss: no text), and its health bar (hudcanvas _root.bosshealth, bottom centre) has no name
// either. So a boss's name shows nowhere. Regular enemies are left as the game has them.
//
// BossName = Top: a text field DS2Fix adds to the HUD movie (hudcanvas _root.ds2EnemyName, plus a black copy under it
// as a shadow; centred, in the HUD's own font, see the label section) shows the boss's name at the top centre of the
// screen while its health bar is on screen (_root.bosshealth visible), in gameplay only. The description's name is a
// text key ("$Creature.TheSwarm.Name"), looked up in the player's language. With a HUD layout that puts the bars at the
// top (the boss bar's bounds reach the label's place), the name goes right under the bar instead.
// The level goes after the name ("Name  Lv 12") while locked on to the boss (Game: the boss reticle on screen), also
// while the boss is within LookDegrees of the middle of the screen (Looking: the angle between the camera's forward
// axis, from the active camera's matrix, and the line to the boss at three heights), or never (Never).
#include "fixes/enemyinfo.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <format>
#include <mutex>
#include <string>

#include "config.h"
#include "enemyinfologic.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "gfx.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::enemyinfo {
namespace {
using ::enemyinfo::LevelMode;
using ::enemyinfo::NameMode;

constexpr int kHudFocusId = 0x214;      // Hud: HudFocusTargetID (regular enemies' lock-on reticle)
constexpr int kFocusTarget = 0x1C8;     // reticle: the locked-on target (kept while hidden, see ReticleOn)
constexpr int kHudBossFocusId = 0x218;  // Hud: HudBossFocusTargetID (the boss's lock-on reticle)
constexpr int kBossManagerBoss = 0x70;  // boss manager: the registered boss (referenced by the manager)
constexpr int kWorld = 0x58;            // WorldObject: World* (0 once out of the world)
constexpr int kStats = 0x3D0;           // Character: float* stats (+0 health)
constexpr int kDescName = 0x1F8;        // description: name handle
constexpr int kFocusUpdateSlot = 0x228;
constexpr int kCamera = 0x1D8, kCameraMatrix = 0xE0;  // World: GameCamera*; camera: its final matrix
constexpr int kGetPosSlot = 0x70, kGetLevelSlot = 0x250, kFindByIdSlot = 0x238;
constexpr const char* kLabel = "_root.ds2EnemyName";
constexpr const char* kShadow = "_root.ds2EnemyNameShadow";
constexpr const char* kBossBar = "_root.bosshealth";
// hudcanvas stage 1280 x 720: a 760-wide box centred at the top.
constexpr double kX = 260, kW = 760, kH = ::enemyinfo::kLabelHeight, kShadowOff = 2;
constexpr double kLabelDepth = 15901, kShadowDepth = 15900;

using GetPlayer_t = void*(__fastcall*)(void*);
using ObjFn_t = void*(__fastcall*)(void*);
using CStr_t = const char*(__fastcall*)(const void*);
using GetPos_t = float*(__fastcall*)(void*, float*);
using VInt_t = int(__fastcall*)(void*);
using FindById_t = void*(__fastcall*)(void*, int);
using Localize_t = bool(__fastcall*)(const char*, void**);  // (key with '$', Entry** out); Entry+8 = text

ObjFn_t g_getDesc = nullptr;
CStr_t g_cstr = nullptr;
Localize_t g_localize = nullptr;
void** g_worldPtr = nullptr;        // global holding the World singleton (0x141EEC2C0)
void** g_bossManagerPtr = nullptr;  // global holding the boss manager (0x141EEC368; null until a boss registered)
uintptr_t g_focusUpdate = 0;        // the reticle classes' update (vtable slot 0x228, 0x14020A9D8)
bool g_installed = false;
bool g_camLogged = false;

std::atomic<int> g_nameMode{0}, g_levelMode{0};
std::atomic<float> g_lookDeg{::enemyinfo::kDefaultLookDegrees};
std::atomic<bool> g_probe{false};

// Game thread only (HUD update listener).
void* g_labelRoot = nullptr;  // movie root the label was made in
bool g_labelShown = false;
std::string g_labelText;
double g_labelY = -1;
double g_labelCheckAt = 0;

std::mutex g_statusMutex;
Status g_status;

template <class T>
T VFunc(void* obj, int offset) {
    return reinterpret_cast<T>((*reinterpret_cast<void***>(obj))[offset / 8]);
}

bool InImage(uintptr_t p) {
    static const uintptr_t base = memory::ModuleBase();
    static const uintptr_t size = [] {
        auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
        return static_cast<uintptr_t>(reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew)->OptionalHeader.SizeOfImage);
    }();
    return p >= base && p < base + size;
}

// ---- guarded game access (no C++ objects with destructors in these: SEH)

// The registered boss (pointer only, used within this HUD update; the manager holds the reference), or nullptr.
void* ReadBoss() {
    if (!g_bossManagerPtr) return nullptr;
    __try {
        auto* mgr = static_cast<char*>(*g_bossManagerPtr);
        return mgr ? *reinterpret_cast<void**>(mgr + kBossManagerBoss) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// Health > 0 and still in a world.
bool ReadAlive(void* obj) {
    __try {
        if (!*reinterpret_cast<void**>(static_cast<char*>(obj) + kWorld)) return false;
        float* s = *reinterpret_cast<float**>(static_cast<char*>(obj) + kStats);
        return s && s[0] > 0.f;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadPos(void* obj, float out[3]) {
    __try {
        float p[4] = {};
        float* r = VFunc<GetPos_t>(obj, kGetPosSlot)(obj, p);
        if (!r) return false;
        out[0] = r[0], out[1] = r[1], out[2] = r[2];
        return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int ReadLevel(void* obj) {
    __try {
        return VFunc<VInt_t>(obj, kGetLevelSlot)(obj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// The name as the game has it (description +0x1F8 through the game's name-to-text call), in the player's language.
const char* ReadName(void* obj) {
    if (!g_getDesc || !g_cstr) return nullptr;
    __try {
        auto* desc = static_cast<char*>(g_getDesc(obj));
        if (!desc) return nullptr;
        const char* s = g_cstr(desc + kDescName);
        if (s && s[0] == '$' && g_localize) {  // a text key ("$Creature.TheSwarm.Name")
            void* entry = nullptr;
            if (g_localize(s, &entry) && entry) {
                const char* t = *reinterpret_cast<const char* const*>(static_cast<char*>(entry) + 8);
                if (t && t[0]) s = t;
            }
        }
        return s && s[0] ? s : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// A lock-on reticle control by its Hud id offset (nullptr if not there or not that class: the base class or the
// subclass the HUD makes, both with the same update).
uint8_t* FocusControl(void* hud, int idOffset) {
    if (!hud || !g_focusUpdate) return nullptr;
    __try {
        int id = *reinterpret_cast<int*>(static_cast<char*>(hud) + idOffset);
        auto* c = static_cast<uint8_t*>(VFunc<FindById_t>(hud, kFindByIdSlot)(hud, id));
        return c && (*reinterpret_cast<uintptr_t**>(c))[kFocusUpdateSlot / 8] == g_focusUpdate ? c : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

struct ReticleState {
    bool visible = false;  // UIElement +0xF8 bit 0
    float opacity = 0;     // UIElement +0x50
};
ReticleState ReadReticle(uint8_t* focus) {
    ReticleState r;
    __try {
        r.visible = (*reinterpret_cast<uint32_t*>(focus + 0xF8) & 1) != 0;
        r.opacity = *reinterpret_cast<float*>(focus + 0x50);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return r;
}

// The active camera's final matrix: [World+0x1D8]+0xE0, what World vtbl 0xF8 GetCameraMatrix copies (read directly, so
// camera.cpp's per-frame hook on that call isn't run an extra time). World = the game's World singleton (pointer at
// 0x141EEC2C0, the `mov rcx, [rip+X]` at +6 of getPlayer); a character's +0x58 is NOT it (run28: that object's +0x1D8
// led to a zero matrix, angle 180 every frame).
bool ReadCameraMatrix(float m[16]) {
    if (!g_worldPtr) return false;
    __try {
        auto* world = static_cast<char*>(*g_worldPtr);
        if (!world) return false;
        auto* cam = *reinterpret_cast<char**>(world + kCamera);
        if (!cam) return false;
        std::memcpy(m, cam + kCameraMatrix, 16 * sizeof(float));
        for (int i = 0; i < 16; ++i)
            if (!std::isfinite(m[i])) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- the boss bar (hudcanvas _root.bosshealth)

bool ObjNumber(const gfx::Value& obj, const char* name, double& out) {
    using GetMember_t = bool(__fastcall*)(void*, void*, const char*, gfx::Value*, bool);
    gfx::Value v;
    bool ok = VFunc<GetMember_t>(obj.objif, 0x20)(obj.objif, obj.p, name, &v, (obj.type & 0x8F) == 10) && v.Num(out);
    gfx::ReleaseValue(v);
    return ok;
}

// The bar is on screen (visible, not faded out) and where (getBounds in _root's units).
bool BossBar(void* root, double& top, double& bottom) {
    double vis = 0, alpha = 0;
    if (!gfx::GetNumber(root, (std::string(kBossBar) + "._visible").c_str(), vis) || vis == 0) return false;
    if (gfx::GetNumber(root, (std::string(kBossBar) + "._alpha").c_str(), alpha) && alpha < 1) return false;
    gfx::Value space, b;
    top = bottom = -1;
    if (gfx::GetValue(root, "_root", space)) {
        if (gfx::InvokeResult(root, (std::string(kBossBar) + ".getBounds").c_str(), &space, 1, b) && (b.type & 0x8F) >= 8 &&
            b.objif) {
            double t = 0, bt = 0;
            if (ObjNumber(b, "yMin", t) && ObjNumber(b, "yMax", bt) && bt > t) top = t, bottom = bt;
        }
        gfx::ReleaseValue(b);
    }
    gfx::ReleaseValue(space);
    return true;
}

// ---- the label (hudcanvas text fields)
//
// A text field made with createTextField has a default TextFormat whose font the HUD movie doesn't have: Scaleform
// then draws a box for every letter (seen in game with HTML <font face="$MenuFontLarge">: boxes, at the field's left
// edge). The label gets its own TextFormat instead (_root.ds2EnemyFmt: the field's own, with font, size, colour and
// centring set), plain text, embedded fonts. The font is the first of kFonts that passes a glyph check: with a real
// font "MMMMMMMM" lays out much wider than "iiiiiiii"; missing glyphs are all the same box.

constexpr const char* kFonts[] = {"$MenuFontMedium", "Ascender Serif", "$MenuFontLarge", "Ascender Sans"};
constexpr const char* kFmt = "_root.ds2EnemyFmt";
constexpr double kFontSize = 24;
std::string g_font;       // font the label uses ("" = none passed the glyph check)
double g_glyphRatio = 0;  // textWidth("MMMMMMMM") / textWidth("iiiiiiii") of the font picked (or of the last tried)

bool MakeField(void* root, const char* path, double depth, double x, double y) {
    const char* name = path + 6;  // after "_root."
    gfx::Value a[6] = {gfx::Value::String(name), gfx::Value::Number(depth), gfx::Value::Number(x),
                       gfx::Value::Number(y),    gfx::Value::Number(kW),    gfx::Value::Number(kH)};
    gfx::Invoke(root, "_root.createTextField", a, 6);
    std::string f = path;
    double probe = 0;
    if (!gfx::GetNumber(root, (f + "._x").c_str(), probe)) return false;
    gfx::SetValue(root, (f + ".selectable").c_str(), gfx::Value::Bool(false));
    gfx::SetValue(root, (f + ".multiline").c_str(), gfx::Value::Bool(false));
    gfx::SetValue(root, (f + ".wordWrap").c_str(), gfx::Value::Bool(false));
    gfx::SetValue(root, (f + ".html").c_str(), gfx::Value::Bool(false));
    gfx::SetValue(root, (f + ".embedFonts").c_str(), gfx::Value::Bool(true));
    gfx::SetString(root, (f + ".text").c_str(), "");
    gfx::SetValue(root, (f + "._visible").c_str(), gfx::Value::Bool(false));
    return true;
}

// Gives the field the format _root.ds2EnemyFmt with this font and colour (for text set from now on).
bool ApplyFormat(void* root, const std::string& f, const char* font, double color) {
    gfx::SetString(root, (std::string(kFmt) + ".font").c_str(), font);
    gfx::SetNumber(root, (std::string(kFmt) + ".color").c_str(), color);
    gfx::Value fmt;
    if (!gfx::GetValue(root, kFmt, fmt) || (fmt.type & 0x8F) < 8) {
        gfx::ReleaseValue(fmt);
        return false;
    }
    bool ok = gfx::Invoke(root, (f + ".setNewTextFormat").c_str(), &fmt, 1);
    gfx::ReleaseValue(fmt);
    return ok;
}

double TextWidth(void* root, const std::string& f, const char* text) {
    gfx::SetString(root, (f + ".text").c_str(), text);
    double w = 0;
    gfx::GetNumber(root, (f + ".textWidth").c_str(), w);
    return w;
}

// Makes the format object from the label's own and picks the font (glyph check). False if no format object.
bool SetUpFormat(void* root) {
    std::string f = kLabel;
    gfx::Value fmt;
    bool ok = gfx::InvokeResult(root, (f + ".getTextFormat").c_str(), nullptr, 0, fmt) && (fmt.type & 0x8F) >= 8 &&
              gfx::SetValue(root, kFmt, fmt);
    gfx::ReleaseValue(fmt);
    if (!ok) return false;
    gfx::SetNumber(root, (std::string(kFmt) + ".size").c_str(), kFontSize);
    gfx::SetString(root, (std::string(kFmt) + ".align").c_str(), "center");
    gfx::SetValue(root, (std::string(kFmt) + ".bold").c_str(), gfx::Value::Bool(false));
    g_font.clear();
    for (const char* font : kFonts) {
        if (!ApplyFormat(root, f, font, 0xFFFFFF)) continue;
        double wi = TextWidth(root, f, "iiiiiiii"), wm = TextWidth(root, f, "MMMMMMMM");
        g_glyphRatio = wi > 0 ? wm / wi : 0;
        logger::Info("EnemyInfo: font {}: width of MMMMMMMM {:.1f}, of iiiiiiii {:.1f}", font, wm, wi);
        if (::enemyinfo::GlyphsDrawn(wm, wi)) {
            g_font = font;
            break;
        }
    }
    gfx::SetString(root, (f + ".text").c_str(), "");
    if (g_font.empty()) {
        logger::Info("EnemyInfo: no font of the HUD movie draws the label's letters; the label stays hidden");
        return true;
    }
    ApplyFormat(root, std::string(kShadow), g_font.c_str(), 0x000000);
    ApplyFormat(root, f, g_font.c_str(), 0xFFFFFF);
    return true;
}

bool LabelExists(void* root) {
    double x = 0;
    return gfx::GetNumber(root, (std::string(kLabel) + "._x").c_str(), x);
}

bool EnsureLabel(void* root) {
    if (root == g_labelRoot && LabelExists(root)) return !g_font.empty();
    g_labelRoot = nullptr;
    g_labelShown = false;
    g_labelText.clear();
    g_labelY = -1;
    if (!MakeField(root, kShadow, kShadowDepth, kX + kShadowOff, ::enemyinfo::kLabelTop + kShadowOff) ||
        !MakeField(root, kLabel, kLabelDepth, kX, ::enemyinfo::kLabelTop) || !SetUpFormat(root)) {
        static int logged = 0;
        if (logged++ < 3) logger::Info("EnemyInfo: could not add the name label to the HUD movie");
        return false;
    }
    g_labelRoot = root;
    logger::Info("EnemyInfo: name label added to the HUD movie (font {})", g_font.empty() ? "none" : g_font);
    return !g_font.empty();
}

void HideLabel() {
    if (!g_labelRoot || !g_labelShown) return;
    if (LabelExists(g_labelRoot)) {
        gfx::SetValue(g_labelRoot, (std::string(kLabel) + "._visible").c_str(), gfx::Value::Bool(false));
        gfx::SetValue(g_labelRoot, (std::string(kShadow) + "._visible").c_str(), gfx::Value::Bool(false));
    }
    g_labelShown = false;
}

void ShowLabel(void* root, const std::string& text, double y) {
    double now = timing::Seconds();
    bool check = root != g_labelRoot || !g_labelShown || now >= g_labelCheckAt;
    if (check) {
        g_labelCheckAt = now + 1.0;
        if (!EnsureLabel(root)) {
            HideLabel();
            return;
        }
    }
    if (text != g_labelText) {
        gfx::SetString(root, (std::string(kLabel) + ".text").c_str(), text.c_str());
        gfx::SetString(root, (std::string(kShadow) + ".text").c_str(), text.c_str());
        g_labelText = text;
    }
    if (y != g_labelY) {
        gfx::SetNumber(root, (std::string(kLabel) + "._y").c_str(), y);
        gfx::SetNumber(root, (std::string(kShadow) + "._y").c_str(), y + kShadowOff);
        g_labelY = y;
    }
    if (!g_labelShown) {
        gfx::SetValue(root, (std::string(kLabel) + "._visible").c_str(), gfx::Value::Bool(true));
        gfx::SetValue(root, (std::string(kShadow) + "._visible").c_str(), gfx::Value::Bool(true));
        g_labelShown = true;
    }
}

// ---- per frame

void Publish(const Status& s) {
    std::lock_guard lk(g_statusMutex);
    g_status = s;
}

std::atomic<void*> g_lockedNow{nullptr};  // lock-on target as of the last HUD update (LockedTarget)

void* ReadPtr(const void* base, int off) {
    __try {
        return *reinterpret_cast<void* const*>(static_cast<const char*>(base) + off);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void OnHudUpdate(void* hud, void* movie) {
    // Regular lock-on target, for gearscroll (lock-on wheel): the reticle's target while the reticle is on screen.
    {
        uint8_t* focus = FocusControl(hud, kHudFocusId);
        void* target = focus ? ReadPtr(focus, kFocusTarget) : nullptr;
        ReticleState rs = target ? ReadReticle(focus) : ReticleState{};
        g_lockedNow.store(target && ::enemyinfo::ReticleOn(rs.visible, rs.opacity) ? target : nullptr,
                          std::memory_order_relaxed);
    }
    auto nameMode = static_cast<NameMode>(g_nameMode.load(std::memory_order_relaxed));
    auto levelMode = static_cast<LevelMode>(g_levelMode.load(std::memory_order_relaxed));
    bool probe = g_probe.load(std::memory_order_relaxed);
    void* root = movie ? *reinterpret_cast<void**>(static_cast<char*>(movie) + 0x18) : nullptr;
    if (root != g_labelRoot && g_labelRoot) {  // another HUD movie: the old label went with the old one
        g_labelRoot = nullptr;
        g_labelShown = false;
        g_labelText.clear();
        g_labelY = -1;
    }
    if (nameMode != NameMode::Top) {
        HideLabel();
        if (probe) {
            Status st;
            st.frame = framelimiter::Frame();
            st.installed = g_installed;
            st.nameMode = static_cast<int>(nameMode);
            st.levelMode = static_cast<int>(levelMode);
            Publish(st);
        }
        return;
    }

    Status st;
    st.frame = framelimiter::Frame();
    st.installed = g_installed;
    st.nameMode = static_cast<int>(nameMode);
    st.levelMode = static_cast<int>(levelMode);

    void* boss = ReadBoss();
    st.bossRegistered = boss != nullptr;
    st.bossAlive = boss && ReadAlive(boss);
    const char* name = st.bossAlive ? ReadName(boss) : nullptr;
    double barTop = -1, barBottom = -1;
    st.bossBar = root && BossBar(root, barTop, barBottom);
    st.barTop = barTop;
    st.barBottom = barBottom;

    if (uint8_t* focus = FocusControl(hud, kHudBossFocusId)) {
        ReticleState rs = ReadReticle(focus);
        st.reticleVisible = rs.visible;
        st.reticleOpacity = rs.opacity;
        st.locked = name && ::enemyinfo::ReticleOn(rs.visible, rs.opacity);
    }
    if (name) {
        st.name = name;
        st.level = ReadLevel(boss);
        float m[16] = {}, cam[3] = {}, fwd[3] = {}, ep[3] = {};
        bool haveM = ReadCameraMatrix(m);
        st.cameraOk = haveM && ::enemyinfo::CameraFromMatrix(m, cam, fwd);
        bool haveE = ReadPos(boss, ep);
        if (st.cameraOk && haveE) {
            float best = 180;
            for (float h : {0.f, 120.f, 240.f}) {
                float p[3] = {ep[0], ep[1], ep[2] + h};
                best = std::min(best, ::enemyinfo::AngleFromView(cam, fwd, p));
            }
            st.angle = best;
        }
        if (!g_camLogged && (probe || !st.cameraOk)) {  // once: the raw numbers the angle comes from
            g_camLogged = true;
            logger::Info("EnemyInfo: camera matrix {} [{:.2f} {:.2f} {:.2f} {:.2f} | {:.2f} {:.2f} {:.2f} {:.2f} | {:.2f} "
                         "{:.2f} {:.2f} {:.2f} | {:.1f} {:.1f} {:.1f} {:.2f}] -> cam ({:.1f}, {:.1f}, {:.1f}) fwd ({:.3f}, "
                         "{:.3f}, {:.3f}); boss {} ({:.1f}, {:.1f}, {:.1f}); angle {:.1f}",
                         haveM ? (st.cameraOk ? "ok" : "no unit axis") : "not read", m[0], m[1], m[2], m[3], m[4], m[5],
                         m[6], m[7], m[8], m[9], m[10], m[11], m[12], m[13], m[14], m[15], cam[0], cam[1], cam[2], fwd[0],
                         fwd[1], fwd[2], haveE ? "at" : "not read", ep[0], ep[1], ep[2], st.angle);
        }
        st.looking = ::enemyinfo::Looking(st.angle, g_lookDeg.load(std::memory_order_relaxed));
        st.showLevel = ::enemyinfo::ShowLevel(levelMode, st.locked, st.looking);
    }
    bool inGameplay = gamestate::InGameplay() && !framelimiter::Loading();
    st.labelWanted = root && ::enemyinfo::ShowLabel(nameMode, inGameplay, hud::HiddenNow(), name != nullptr, st.bossBar);
    st.labelY = ::enemyinfo::LabelY(barTop >= 0, barTop, barBottom);
    if (st.labelWanted) ShowLabel(root, ::enemyinfo::LabelText(st.name, st.level, st.showLevel), st.labelY);
    else HideLabel();

    st.font = g_font;
    st.glyphRatio = g_glyphRatio;
    if (probe && root && g_labelRoot == root && LabelExists(root)) {
        st.labelFound = true;
        double v = 0;
        gfx::GetNumber(root, (std::string(kLabel) + "._visible").c_str(), v);
        st.labelVisible = v != 0;
        gfx::GetString(root, (std::string(kLabel) + ".text").c_str(), st.labelText);
        gfx::GetNumber(root, (std::string(kLabel) + ".textWidth").c_str(), st.labelWidth);
        gfx::GetNumber(root, (std::string(kLabel) + "._y").c_str(), st.labelReadY);
    }
    Publish(st);
}
}  // namespace

void Reload() {
    int n = static_cast<int>(::enemyinfo::ParseName(config::GetString(L"HUD", L"BossName").c_str()));
    int l = static_cast<int>(::enemyinfo::ParseLevel(config::GetString(L"HUD", L"BossLevel").c_str()));
    int on = g_nameMode.exchange(n), ol = g_levelMode.exchange(l);
    if (on != n || ol != l)
        logger::Info("EnemyInfo: boss name {}, level {}", n ? "at the top" : "game (none)",
                     l == 0 ? "game (locked on)" : l == 1 ? "looking or locked on" : "never");
}

void SetLookDegrees(float deg) {
    if (!(deg >= ::enemyinfo::kMinLookDegrees)) deg = ::enemyinfo::kMinLookDegrees;
    if (deg > ::enemyinfo::kMaxLookDegrees) deg = ::enemyinfo::kMaxLookDegrees;
    g_lookDeg = deg;
}
float LookDegrees() { return g_lookDeg.load(std::memory_order_relaxed); }

void* LockedTarget() { return g_lockedNow.load(std::memory_order_relaxed); }

bool Last(Status& out) {
    std::lock_guard lk(g_statusMutex);
    if (g_status.frame == 0) return false;
    out = g_status;
    return true;
}

void SetProbe(bool on) { g_probe = on; }

void Install() {
    auto call = [](uintptr_t insn) -> uintptr_t {  // target of an E8 call, 0 if it isn't one
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    auto movRip = [](uintptr_t insn, uint8_t modrm) -> void** {  // `mov reg, [rip+X]` (48 8B modrm) -> &X
        auto* b = reinterpret_cast<const uint8_t*>(insn);
        return insn && b[0] == 0x48 && b[1] == 0x8B && b[2] == modrm ? reinterpret_cast<void**>(memory::RelTarget(insn, 3, 7))
                                                                      : nullptr;
    };
    if (uintptr_t gp = memory::Resolve(patches::kGetPlayer)) g_worldPtr = movRip(gp + 6, 0x0D);
    g_bossManagerPtr = movRip(memory::Resolve(patches::kBossManagerRef), 0x0D);
    if (uintptr_t site = memory::Resolve(patches::kSacrificeDescCall)) g_getDesc = reinterpret_cast<ObjFn_t>(call(site));
    if (uintptr_t site = memory::Resolve(patches::kSacrificeCStrCall)) g_cstr = reinterpret_cast<CStr_t>(call(site));
    g_localize = reinterpret_cast<Localize_t>(memory::Resolve(patches::kLocalize));
    if (uintptr_t lea = memory::Resolve(patches::kFocusTargetCtor)) {
        auto* b = reinterpret_cast<const uint8_t*>(lea);
        if (b[0] == 0x48 && b[1] == 0x8D && b[2] == 0x05) {
            uintptr_t vt = memory::RelTarget(lea, 3, 7);
            uintptr_t upd = InImage(vt) ? reinterpret_cast<const uintptr_t*>(vt)[kFocusUpdateSlot / 8] : 0;
            if (InImage(upd)) g_focusUpdate = upd;
        }
    }
    g_installed = g_bossManagerPtr && g_getDesc && g_cstr && g_worldPtr && g_focusUpdate;
    if (!g_bossManagerPtr || !g_getDesc || !g_cstr) {
        logger::Info("EnemyInfo: NOT installed (boss manager {}, desc {}, name {})", g_bossManagerPtr != nullptr,
                     g_getDesc != nullptr, g_cstr != nullptr);
        return;
    }
    if (!g_worldPtr) logger::Info("EnemyInfo: World not found; the level never shows for looking at the boss");
    if (!g_focusUpdate) logger::Info("EnemyInfo: lock-on reticle class not found; lock-on on the boss is not known");
    hud::AddUpdateListener(&OnHudUpdate);
    Reload();
    logger::Info("EnemyInfo: installed (boss manager, World {}, reticle {}, localize {})", g_worldPtr != nullptr,
                 g_focusUpdate != 0, g_localize != nullptr);
}
}  // namespace fixes::enemyinfo
