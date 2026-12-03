// Boss name ([HUD] BossName; decisions in enemyinfologic.h).
//
// What the game does: an enemy's name, level and health are shown only by the lock-on reticle (HUD control
// HudFocusTargetID, Hud+0x214, movie reticule_focus: mcCharInfo.txtName / txtLevel / mcHealthbar), while locked on. A
// boss is the HUD's registered boss (script registerBoss, 0x14057D998: bit 10 of [boss+0xCE4], and the boss manager
// singleton keeps it at +0x70, read by getBoss 0x1401436B4); locked on to it, the game uses the boss reticle
// (Hud+0x218, reticule_focusboss: no text), and its health bar (hudcanvas _root.bosshealth, bottom centre) has no name
// either. So a boss's name shows nowhere. Regular enemies are left as the game has them.
//
// BossName = Top: a text field DS2Fix adds to the HUD movie (hudcanvas _root.ds2EnemyName) shows the boss's name at the
// top centre of the screen while its health bar is on screen (_root.bosshealth visible), in gameplay only, styled like
// the reticle's txtName (font, colour, centred, no filters; size matched to how big the reticle's name looks on
// screen, a bit larger). The description's name is a text key ("$Creature.TheSwarm.Name"), looked up in the player's
// language. It sits on the top HUD row: centred on the health part's centre line (top corners) or the gear icon's
// (bottom corners), as the HUD layout (preset, Custom, corner) last placed them (hud::Measured), and scaled with that
// part's [HUDLayout] Scale; if that overlaps the health bars, potions, gear icon, minimap or the boss bar (at the top
// in the bottom corners), it moves down right under it (enemyinfologic.h PlaceLabel). The reticle's own clip can't be used: it is a symbol of another movie (reticule_focus), and a movie
// can only attach its own library's symbols.
//
// Also: LockedTarget() for gearscroll (the regular lock-on reticle's target while that reticle is on screen).
#include "fixes/enemyinfo.h"

#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstring>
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
using ::enemyinfo::NameMode;

constexpr int kHudFocusId = 0x214;      // Hud: HudFocusTargetID (regular enemies' lock-on reticle)
constexpr int kFocusTarget = 0x1C8;     // reticle: the locked-on target (kept while hidden, see ReticleOn)
constexpr int kBossManagerBoss = 0x70;  // boss manager: the registered boss (referenced by the manager)
constexpr int kWorld = 0x58;            // WorldObject: World* (0 once out of the world)
constexpr int kStats = 0x3D0;           // Character: float* stats (+0 health)
constexpr int kDescName = 0x1F8;        // description: name handle
constexpr int kFocusUpdateSlot = 0x228;
constexpr int kFindByIdSlot = 0x238;
constexpr const char* kLabel = "_root.ds2EnemyName";
constexpr const char* kBossBar = "_root.bosshealth";
// hudcanvas stage 1280 x 720: a 760-wide box centred at the top.
constexpr double kX = 260, kW = 760, kH = ::enemyinfo::kLabelHeight;
constexpr double kLabelDepth = 15901;

using ObjFn_t = void*(__fastcall*)(void*);
using CStr_t = const char*(__fastcall*)(const void*);
using FindById_t = void*(__fastcall*)(void*, int);
using Localize_t = bool(__fastcall*)(const char*, void**);  // (key with '$', Entry** out); Entry+8 = text

ObjFn_t g_getDesc = nullptr;
CStr_t g_cstr = nullptr;
Localize_t g_localize = nullptr;
void** g_bossManagerPtr = nullptr;  // global holding the boss manager (0x141EEC368; null until made)
uintptr_t g_focusUpdate = 0;        // the reticle classes' update (vtable slot 0x228, 0x14020A9D8)
bool g_installed = false;

std::atomic<int> g_nameMode{0};
std::atomic<bool> g_probe{false};
std::atomic<void*> g_lockedNow{nullptr};  // lock-on target as of the last HUD update (LockedTarget)

// Game thread only (HUD update listener).
void* g_labelRoot = nullptr;  // movie root the label was made in
bool g_labelShown = false;
std::string g_labelText;
double g_labelY = -1;
double g_labelScale = -1;
::enemyinfo::PxRect g_lastGear;  // the gear icon's last place while drawn (game thread)
int g_lastGearW = 0, g_lastGearH = 0;
double g_labelCx = -1;
std::atomic<bool> g_alignToRow{false};  // F2 Dev > Testing "Boss name: on the HUD row" (off = plain top centre)  // the label's placed centre x (stage units)
double g_textWidth = 0;  // the label's textWidth for its text (field units, scale 1)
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

void* ReadPtr(const void* base, int off) {
    __try {
        return *reinterpret_cast<void* const*>(static_cast<const char*>(base) + off);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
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

// The reticle control is on screen: UIElement +0xF8 bit 0 (visible) and +0x50 (opacity).
bool ReticleShown(uint8_t* focus) {
    __try {
        return ::enemyinfo::ReticleOn((*reinterpret_cast<uint32_t*>(focus + 0xF8) & 1) != 0,
                                      *reinterpret_cast<float*>(focus + 0x50));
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
bool BossBar(void* root, ::enemyinfo::StageRect& r, bool& haveRect) {
    double vis = 0, alpha = 0;
    if (!gfx::GetNumber(root, (std::string(kBossBar) + "._visible").c_str(), vis) || vis == 0) return false;
    if (gfx::GetNumber(root, (std::string(kBossBar) + "._alpha").c_str(), alpha) && alpha < 1) return false;
    gfx::Value space, b;
    haveRect = false;
    if (gfx::GetValue(root, "_root", space)) {
        if (gfx::InvokeResult(root, (std::string(kBossBar) + ".getBounds").c_str(), &space, 1, b) && (b.type & 0x8F) >= 8 &&
            b.objif) {
            double l = 0, t = 0, rr = 0, bt = 0;
            if (ObjNumber(b, "xMin", l) && ObjNumber(b, "yMin", t) && ObjNumber(b, "xMax", rr) && ObjNumber(b, "yMax", bt) &&
                bt > t && rr > l) {
                r = {l, t, rr, bt};
                haveRect = true;
            }
        }
        gfx::ReleaseValue(b);
    }
    gfx::ReleaseValue(space);
    return true;
}

// ---- the label (hudcanvas text field)
//
// A text field made with createTextField has a default TextFormat whose font the HUD movie doesn't have: Scaleform
// then draws a box for every letter. The label gets its own TextFormat (_root.ds2EnemyFmt: the field's own, set to the
// reticle name's font, colour and centring, size kNameSize), plain text, embedded fonts. Glyph check: with a font the
// movie has, "MMMMMMMM" lays out much wider than "iiiiiiii"; missing glyphs are all the same box. If the reticle's font
// fails it, the label stays hidden (logged).

constexpr const char* kFmt = "_root.ds2EnemyFmt";
std::string g_font;       // font the label uses ("" = it failed the glyph check)
double g_glyphRatio = 0;  // textWidth("MMMMMMMM") / textWidth("iiiiiiii")

bool MakeField(void* root) {
    gfx::Value a[6] = {gfx::Value::String(kLabel + 6), gfx::Value::Number(kLabelDepth),
                       gfx::Value::Number(kX),         gfx::Value::Number(::enemyinfo::kLabelTop),
                       gfx::Value::Number(kW),         gfx::Value::Number(kH)};
    gfx::Invoke(root, "_root.createTextField", a, 6);
    std::string f = kLabel;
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

double TextWidth(void* root, const std::string& f, const char* text) {
    gfx::SetString(root, (f + ".text").c_str(), text);
    double w = 0;
    gfx::GetNumber(root, (f + ".textWidth").c_str(), w);
    return w;
}

// The reticle name's format on the label, then the glyph check. False if no format object.
bool SetUpFormat(void* root) {
    std::string f = kLabel, fmtPath = kFmt;
    gfx::Value fmt;
    bool ok = gfx::InvokeResult(root, (f + ".getTextFormat").c_str(), nullptr, 0, fmt) && (fmt.type & 0x8F) >= 8 &&
              gfx::SetValue(root, kFmt, fmt);
    gfx::ReleaseValue(fmt);
    if (!ok) return false;
    gfx::SetString(root, (fmtPath + ".font").c_str(), ::enemyinfo::kReticleFont);
    gfx::SetNumber(root, (fmtPath + ".size").c_str(), ::enemyinfo::kNameSize);
    gfx::SetNumber(root, (fmtPath + ".color").c_str(), ::enemyinfo::kReticleNameColor);
    gfx::SetString(root, (fmtPath + ".align").c_str(), "center");
    gfx::SetValue(root, (fmtPath + ".bold").c_str(), gfx::Value::Bool(false));
    gfx::SetValue(root, (fmtPath + ".italic").c_str(), gfx::Value::Bool(false));
    gfx::SetNumber(root, (fmtPath + ".letterSpacing").c_str(), 0);
    gfx::SetValue(root, (fmtPath + ".kerning").c_str(), gfx::Value::Bool(true));
    if (!gfx::GetValue(root, kFmt, fmt) || (fmt.type & 0x8F) < 8) {
        gfx::ReleaseValue(fmt);
        return false;
    }
    gfx::Invoke(root, (f + ".setNewTextFormat").c_str(), &fmt, 1);
    gfx::ReleaseValue(fmt);
    double wi = TextWidth(root, f, "iiiiiiii"), wm = TextWidth(root, f, "MMMMMMMM");
    gfx::SetString(root, (f + ".text").c_str(), "");
    g_glyphRatio = wi > 0 ? wm / wi : 0;
    g_font = ::enemyinfo::GlyphsDrawn(wm, wi) ? ::enemyinfo::kReticleFont : "";
    logger::Info("EnemyInfo: font {}: width of MMMMMMMM {:.1f}, of iiiiiiii {:.1f}{}", ::enemyinfo::kReticleFont, wm, wi,
                 g_font.empty() ? ": letters not drawn, the boss name stays hidden" : "");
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
    g_labelScale = -1;
    g_labelCx = -1;
    if (!MakeField(root) || !SetUpFormat(root)) {
        static int logged = 0;
        if (logged++ < 3) logger::Info("EnemyInfo: could not add the boss name to the HUD movie");
        return false;
    }
    g_labelRoot = root;
    logger::Info("EnemyInfo: boss name label added to the HUD movie");
    return !g_font.empty();
}

void HideLabel() {
    if (!g_labelRoot || !g_labelShown) return;
    if (LabelExists(g_labelRoot))
        gfx::SetValue(g_labelRoot, (std::string(kLabel) + "._visible").c_str(), gfx::Value::Bool(false));
    g_labelShown = false;
}

// Text first (its width decides the placement), then PlaceAndShow.
bool SetLabelText(void* root, const std::string& text) {
    double now = timing::Seconds();
    bool check = root != g_labelRoot || !g_labelShown || now >= g_labelCheckAt;
    if (check) {
        g_labelCheckAt = now + 1.0;
        if (!EnsureLabel(root)) {
            HideLabel();
            return false;
        }
    }
    if (text != g_labelText) {
        gfx::SetString(root, (std::string(kLabel) + ".text").c_str(), text.c_str());
        g_labelText = text;
        g_textWidth = 0;
        gfx::GetNumber(root, (std::string(kLabel) + ".textWidth").c_str(), g_textWidth);
    }
    return true;
}

void PlaceAndShow(void* root, const ::enemyinfo::Placement& p) {
    std::string f = kLabel;
    if (p.scale != g_labelScale || p.cx != g_labelCx) {
        gfx::SetNumber(root, (f + "._xscale").c_str(), p.scale * 100);
        gfx::SetNumber(root, (f + "._yscale").c_str(), p.scale * 100);
        gfx::SetNumber(root, (f + "._x").c_str(), p.cx - kW * p.scale / 2);  // centred on p.cx
        g_labelScale = p.scale;
        g_labelCx = p.cx;
    }
    if (p.y != g_labelY) {
        gfx::SetNumber(root, (f + "._y").c_str(), p.y);
        g_labelY = p.y;
    }
    if (!g_labelShown) {
        gfx::SetValue(root, (std::string(kLabel) + "._visible").c_str(), gfx::Value::Bool(true));
        g_labelShown = true;
    }
}

// ---- per frame

void Publish(const Status& s) {
    std::lock_guard lk(g_statusMutex);
    g_status = s;
}

void OnHudUpdate(void* hud, void* movie) {
    // Regular lock-on target, for gearscroll (lock-on wheel): the reticle's target while the reticle is on screen.
    {
        uint8_t* focus = FocusControl(hud, kHudFocusId);
        void* target = focus ? ReadPtr(focus, kFocusTarget) : nullptr;
        g_lockedNow.store(target && ReticleShown(focus) ? target : nullptr, std::memory_order_relaxed);
    }

    auto nameMode = static_cast<NameMode>(g_nameMode.load(std::memory_order_relaxed));
    bool probe = g_probe.load(std::memory_order_relaxed);
    void* root = movie ? *reinterpret_cast<void**>(static_cast<char*>(movie) + 0x18) : nullptr;
    if (root != g_labelRoot && g_labelRoot) {  // another HUD movie: the old label went with the old one
        g_labelRoot = nullptr;
        g_labelShown = false;
        g_labelText.clear();
        g_labelY = -1;
        g_labelScale = -1;
        g_labelCx = -1;
    }
    Status st;
    st.frame = framelimiter::Frame();
    st.installed = g_installed;
    st.nameMode = static_cast<int>(nameMode);
    if (nameMode != NameMode::Top) {
        HideLabel();
        if (probe) Publish(st);
        return;
    }

    void* boss = ReadBoss();
    st.bossRegistered = boss != nullptr;
    st.bossAlive = boss && ReadAlive(boss);
    const char* name = st.bossAlive ? ReadName(boss) : nullptr;
    if (name) st.name = name;
    ::enemyinfo::StageRect bar;
    bool haveBar = false;
    st.bossBar = root && BossBar(root, bar, haveBar);
    st.barTop = haveBar ? bar.t : -1;
    st.barBottom = haveBar ? bar.b : -1;
    bool inGameplay = gamestate::InGameplay() && !framelimiter::Loading();
    st.labelWanted = root && ::enemyinfo::ShowLabel(nameMode, inGameplay, hud::HiddenNow(), name != nullptr, st.bossBar);
    if (st.labelWanted && SetLabelText(root, st.name)) {
        // Line up with the top HUD row as the HUD layout (preset / Custom / corner) last placed it (hud::Measured, on
        // screen, about once a second), and keep clear of the parts that could be in the way.
        hud::MeasuredRect mr[hud::kMeasuredRects];
        int sw = 0, sh = 0;
        uint64_t frame = 0;
        ::enemyinfo::PxRect health, gear, bars, avoid[8];
        double healthScale = 100, gearScale = 100;
        int n = 0;
        if (hud::Measured(mr, sw, sh, frame)) {
            auto px = [](const hud::MeasuredRect& r) {
                ::enemyinfo::PxRect q;
                q.valid = r.valid && r.r > r.l && r.b > r.t;
                q.l = r.l, q.t = r.t, q.r = r.r, q.b = r.b;
                return q;
            };
            health = px(mr[0]);  // hudpresets::kPartKeys order: Health, Potions, ActiveGear, BossHealth, ...
            bars = px(mr[hud::kBarsRect]);
            gear = px(mr[2]);
            // The gear icon isn't drawn without gear (run35: the name sat 60 px off the gap's middle): its last place
            // on this screen size stands in.
            if (gear.valid && mr[2].visible) {
                g_lastGear = gear;
                g_lastGearW = sw, g_lastGearH = sh;
            } else if (g_lastGear.valid && g_lastGearW == sw && g_lastGearH == sh) {
                gear = g_lastGear;
                st.gearLastKnown = true;
            } else {
                gear.valid = false;
            }
            healthScale = mr[0].scale;
            gearScale = mr[2].scale;
            for (int i : {0, 1, 2, hud::kMinimapRect}) avoid[n++] = px(mr[i]);
            for (int i : {hud::kAmmoRect, hud::kPromptRect, hud::kOverheatRect})
                if (mr[i].visible) avoid[n++] = px(mr[i]);
        }
        // The user wants the name back at the plain top centre (2026-12-03: "bring back where it was"): no lining up
        // with the health / gear row, no preset scale; it still keeps clear of the HUD parts and the boss bar.
        const bool alignToRow = g_alignToRow.load(std::memory_order_relaxed);
        ::enemyinfo::PxRect none;
        ::enemyinfo::Placement pl = ::enemyinfo::PlaceLabel(sw, sh, alignToRow ? health : none, healthScale,
                                                            alignToRow ? gear : none, gearScale, avoid, n,
                                                            haveBar ? &bar : nullptr, g_textWidth, &bars);
        st.labelY = pl.y;
        st.labelScale = pl.scale;
        st.alignCentre = pl.centre;
        st.aligned = ::enemyinfo::AlignedName(pl.aligned);
        st.moved = pl.moved;
        st.labelCx = pl.cx;
        st.gapL = pl.gapL, st.gapR = pl.gapR;
        PlaceAndShow(root, pl);
    } else {
        HideLabel();
    }

    st.font = g_font;
    st.glyphRatio = g_glyphRatio;
    if (probe && root && g_labelRoot == root && LabelExists(root)) {
        std::string f = kLabel;
        st.labelFound = true;
        double v = 0;
        gfx::GetNumber(root, (f + "._visible").c_str(), v);
        st.labelVisible = v != 0;
        gfx::GetString(root, (f + ".text").c_str(), st.labelText);
        gfx::GetNumber(root, (f + ".textWidth").c_str(), st.labelWidth);
        gfx::GetNumber(root, (f + "._y").c_str(), st.labelReadY);
        gfx::GetNumber(root, (f + "._yscale").c_str(), st.labelReadScale);
        gfx::GetNumber(root, (f + "._x").c_str(), st.labelReadX);
        // Where the text itself is: TextField.getLineMetrics(0).x is the line's left edge inside the field (it is what
        // the centring did), .width its width; both in field units, scaled by _xscale. Fallback: the box's middle.
        double sc = st.labelReadScale / 100;
        st.labelReadCx = st.labelReadX + kW * sc / 2;
        gfx::Value line0 = gfx::Value::Number(0), lm;
        if (gfx::InvokeResult(root, (f + ".getLineMetrics").c_str(), &line0, 1, lm) && (lm.type & 0x8F) >= 8 && lm.objif) {
            double lx = 0, lw = 0;
            if (ObjNumber(lm, "x", lx) && ObjNumber(lm, "width", lw) && lw > 0) {
                st.labelReadCx = st.labelReadX + (lx + lw / 2) * sc;
                st.lineMetrics = true;
            }
        }
        gfx::ReleaseValue(lm);
        gfx::Value fmt;  // the format the text has now (read back: what the player sees)
        if (gfx::InvokeResult(root, (f + ".getTextFormat").c_str(), nullptr, 0, fmt) && (fmt.type & 0x8F) >= 8 &&
            gfx::SetValue(root, "_root.ds2EnemyFmtNow", fmt)) {
            gfx::GetString(root, "_root.ds2EnemyFmtNow.font", st.fmtFont);
            gfx::GetNumber(root, "_root.ds2EnemyFmtNow.size", st.fmtSize);
            gfx::GetNumber(root, "_root.ds2EnemyFmtNow.color", st.fmtColor);
        }
        gfx::ReleaseValue(fmt);
    }
    Publish(st);
}
}  // namespace

bool AlignToRow() { return g_alignToRow.load(); }
void SetAlignToRow(bool on) { g_alignToRow = on; }

void Reload() {
    int n = static_cast<int>(::enemyinfo::ParseName(config::GetString(L"HUD", L"BossName").c_str()));
    if (g_nameMode.exchange(n) != n) logger::Info("EnemyInfo: boss name {}", n ? "at the top" : "game (none)");
}

void* LockedTarget() { return g_lockedNow.load(std::memory_order_relaxed); }

bool Last(Status& out) {
    std::lock_guard lk(g_statusMutex);
    if (g_status.frame == 0) return false;
    out = g_status;
    return true;
}

bool RegisteredBoss(void*& boss, bool& alive, std::string& name) {
    boss = ReadBoss();
    alive = boss && ReadAlive(boss);
    const char* n = alive ? ReadName(boss) : nullptr;
    name = n ? n : "";
    return boss != nullptr;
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
    g_installed = g_bossManagerPtr && g_getDesc && g_cstr;
    if (!g_focusUpdate) logger::Info("EnemyInfo: lock-on reticle class not found; LockedTarget stays empty");
    if (!g_installed)
        logger::Info("EnemyInfo: boss name NOT available (boss manager {}, desc {}, name {})", g_bossManagerPtr != nullptr,
                     g_getDesc != nullptr, g_cstr != nullptr);
    hud::AddUpdateListener(&OnHudUpdate);  // also for LockedTarget
    Reload();
    logger::Info("EnemyInfo: installed (boss name {}, reticle {}, localize {})", g_installed, g_focusUpdate != 0,
                 g_localize != nullptr);
}
}  // namespace fixes::enemyinfo
