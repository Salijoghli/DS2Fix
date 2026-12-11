// Live camera editor check (see camedtest.h).
//
// Runs as a list of steps on the game thread's frame tick; each step returns how long to wait before the next one
// (or kPoll to run again next frame). Screenshots are taken on the Present thread after the overlay drew (menu's
// after-draw listener), so they show the panel as the player sees it.

#include "camedtest.h"

#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include "config.h"
#include "fixes/camera.h"
#include "fixes/appearancemenu.h"
#include "fixes/cursor.h"
#include "fixes/fov.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/itemhelp.h"
#include "gfxmetrics.h"
#include "input.h"
#include "log.h"
#include "menu/cameditor.h"
#include "menu/menu.h"
#include "menu/modpage.h"
#include "menu/native.h"
#include "projmath.h"
#include "settings.h"
#include "timing.h"

namespace camedtest {
namespace {
namespace cam = fixes::camera;
namespace ed = menu::cameditor;
using gfxmetrics::Image;

constexpr double kPoll = -1;
constexpr int kThumbWidth = 960;
constexpr int kBurstWidth = 480;     // every frame of a hand-off
constexpr int kBurstMax = 150;       // frames kept per hand-off
constexpr double kSettle = 1.2, kDistanceSettle = 2.0;

std::wstring g_dir, g_outDir;
double g_delay = 0;
bool g_fromMenu = true;
bool g_appear = true;  // also the hand-offs into "Appearance..." (appear=0: not)

// ---- capture (Present thread)
std::mutex g_capMx;
std::atomic<bool> g_capWant{false}, g_capDone{false};
std::string g_capName, g_capError;
Image g_capImage;
// Burst: every frame of a hand-off (menu row chosen -> editor open) as burst_<tag>_NNN.bmp.
std::atomic<bool> g_burst{false};
std::string g_burstTag;
int g_burstNo = 0;

struct CapCtx {
    IDirect3DDevice9* dev;
    Image* out;
    std::string* error;
    int width;
};

void DoCapture(void* p) {
    auto& c = *static_cast<CapCtx*>(p);
    IDirect3DSurface9 *back = nullptr, *resolved = nullptr, *sys = nullptr;
    D3DSURFACE_DESC d{};
    auto release = [&] {
        if (sys) sys->Release();
        if (resolved) resolved->Release();
        if (back) back->Release();
    };
    if (FAILED(c.dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || !back || FAILED(back->GetDesc(&d))) {
        *c.error = "no back buffer";
        return release();
    }
    if (d.Format != D3DFMT_X8R8G8B8 && d.Format != D3DFMT_A8R8G8B8) {
        *c.error = "back buffer format " + std::to_string(static_cast<int>(d.Format));
        return release();
    }
    IDirect3DSurface9* src = back;
    if (d.MultiSampleType != D3DMULTISAMPLE_NONE) {
        if (FAILED(c.dev->CreateRenderTarget(d.Width, d.Height, d.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &resolved, nullptr)) ||
            FAILED(c.dev->StretchRect(back, nullptr, resolved, nullptr, D3DTEXF_NONE))) {
            *c.error = "resolve";
            return release();
        }
        src = resolved;
    }
    if (FAILED(c.dev->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr)) ||
        FAILED(c.dev->GetRenderTargetData(src, sys))) {
        *c.error = "GetRenderTargetData";
        return release();
    }
    D3DLOCKED_RECT r;
    if (FAILED(sys->LockRect(&r, nullptr, D3DLOCK_READONLY))) {
        *c.error = "LockRect";
        return release();
    }
    *c.out = gfxmetrics::DownscaleBgra(static_cast<const uint8_t*>(r.pBits), r.Pitch, static_cast<int>(d.Width),
                                       static_cast<int>(d.Height), c.width);
    sys->UnlockRect();
    release();
}

bool Guard(void (*fn)(void*), void* p) {
    __try {
        fn(p);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void AfterDraw(IDirect3DDevice9* dev) {
    if (g_burst.load()) {
        std::lock_guard lock(g_capMx);
        if (g_burstNo < kBurstMax) {
            Image img;
            std::string err;
            CapCtx ctx{dev, &img, &err, kBurstWidth};
            if (Guard(DoCapture, &ctx) && err.empty()) {
                auto bytes = gfxmetrics::EncodeBmp(img);
                char n[64];
                std::snprintf(n, sizeof n, "_%03d.bmp", g_burstNo);
                std::string name = "burst_" + g_burstTag + n;
                std::ofstream f(g_outDir + std::wstring(name.begin(), name.end()), std::ios::binary);
                f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            }
            ++g_burstNo;
        }
    }
    if (!g_capWant.load()) return;
    std::lock_guard lock(g_capMx);
    g_capImage = Image{};
    g_capError.clear();
    CapCtx ctx{dev, &g_capImage, &g_capError, kThumbWidth};
    if (!Guard(DoCapture, &ctx)) g_capError = "exception during capture";
    if (g_capError.empty()) {
        auto bytes = gfxmetrics::EncodeBmp(g_capImage);
        std::ofstream f(g_outDir + std::wstring(g_capName.begin(), g_capName.end()) + L".bmp", std::ios::binary);
        f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    g_capWant = false;
    g_capDone = true;
}

void RequestShot(const std::string& name) {
    std::lock_guard lock(g_capMx);
    g_capName = name;
    g_capDone = false;
    g_capWant = true;
}

// ---- check state (game thread)
std::vector<std::function<double()>> g_steps;
size_t g_step = 0;
double g_next = 0, g_stepStart = 0;
bool g_started = false, g_done = false;
timing::Sustain g_steady;
std::vector<char> g_iniBefore;
float g_live0[ed::kRows] = {};  // live values before the editor opened
bool g_hud0 = false;
float g_fov0 = 0;               // rendered FOV in the editor before any change
cam::EditorProbe g_base;        // probe in the editor before any change
Image g_baseShot;
int g_shotNo = 0;
int g_fails = 0;
std::string g_failText, g_notes;

std::vector<char> ReadIni() {
    std::ifstream f(g_dir + L"DS2Fix.ini", std::ios::binary);
    return std::vector<char>(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

void ReadLive(float* v) {
    cam::Live l = cam::GetLive();
    v[0] = fixes::fov::Scale();
    v[1] = l.distance;
    v[2] = l.height;
    v[3] = l.side;
    v[4] = l.shake;
}

void Fail(const std::string& what) {
    ++g_fails;
    g_failText += "; " + what;
    logger::Info("CamEdTest:   FAIL {}", what);
}

void Check(bool ok, const std::string& what) {
    if (ok) logger::Info("CamEdTest:   ok   {}", what);
    else Fail(what);
}

void Note(const std::string& what) {
    g_notes += "; " + what;
    logger::Info("CamEdTest:   note {}", what);
}

std::string F(const char* fmt, double a = 0, double b = 0, double c = 0, double d = 0) {
    char buf[256];
    std::snprintf(buf, sizeof buf, fmt, a, b, c, d);
    return buf;
}

float Len(float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); }

float FocusDistance(const cam::EditorProbe& p) {
    if (!p.focusValid) return NAN;
    return Len(p.gamePos[0] - p.focus[0], p.gamePos[1] - p.focus[1], p.gamePos[2] - p.focus[2]);
}

void Finish(const char* verdict, const std::string& why) {
    if (ed::GetStatus().active) ed::TestClose(false);
    logger::Info("CamEdTest: RESULT {} {}", verdict, why);
    g_done = true;
}

// Wait for a screenshot, then compare it with the one taken when the editor opened.
void AddShot(const std::string& name, bool base) {
    char n[96];
    std::snprintf(n, sizeof n, "%02d_%s", g_shotNo++, name.c_str());
    std::string full = n;
    g_steps.push_back([full] {
        RequestShot(full);
        return 0.0;
    });
    g_steps.push_back([full, base] {
        if (!g_capDone.load()) return timing::Seconds() - g_stepStart > 3.0 ? 0.0 : kPoll;
        std::lock_guard lock(g_capMx);
        if (!g_capError.empty() || g_capImage.empty()) {
            Note("screenshot " + full + " failed: " + g_capError);
            return 0.0;
        }
        if (base) {
            g_baseShot = g_capImage;
            logger::Info("CamEdTest:   screenshot {}.bmp", full);
        } else {
            auto d = gfxmetrics::Compare(g_baseShot, g_capImage);
            logger::Info("CamEdTest:   screenshot {}.bmp: {:.1f}% of the picture changed against the opened view "
                         "(mean {:.1f})",
                         full, d.changedPct, d.meanAbs);
        }
        return 0.0;
    });
}

// The value the game uses for `row` now, checked against `value` (the editor's).
void CheckRow(int row, float value, float opened, bool atMin) {
    cam::EditorProbe p = cam::Probe();
    std::string name = std::string(ed::RowName(row)) + (atMin ? " at its minimum" : " at its maximum");
    Check(std::fabs(ed::GetStatus().values[row] - value) < 1e-4f,
          name + F(": the editor holds %.2f (target %.2f)", ed::GetStatus().values[row], value));
    if (p.frames <= g_base.frames) Fail(name + ": no gameplay camera matrix seen since the editor opened");
    switch (row) {
        case 0: {
            auto s = fixes::fov::GetState();
            float expect = std::clamp(projmath::ScaleFov(s.cameraDeg, value), 1.0f, 150.0f);
            Check(std::fabs(s.scale - value) < 1e-4f && std::fabs(s.renderedDeg - expect) < 0.1f,
                  name + F(": rendered FOV %.2f deg, expected %.2f (camera's own %.2f x%.2f)", s.renderedDeg, expect,
                           s.cameraDeg, value));
            Check(std::fabs(s.renderedDeg - g_fov0) > 0.5f,
                  name + F(": rendered FOV moved from %.2f to %.2f deg", g_fov0, s.renderedDeg));
            break;
        }
        case 1: {
            Check(std::fabs(p.maxApplied - p.maxGame * value) < 0.5f,
                  name + F(": on-foot max distance returned %.1f = game %.1f x%.2f", p.maxApplied, p.maxGame, value));
            float d0 = FocusDistance(g_base), d1 = FocusDistance(p);
            if (std::isnan(d0) || std::isnan(d1)) {
                Fail(name + ": no focus point seen (not the on-foot camera?)");
            } else if (atMin) {
                Check(d1 < d0 - 5.0f, name + F(": camera to Death %.0f, was %.0f", d1, d0));
            } else if (d1 > d0 + 5.0f) {
                Check(true, name + F(": camera to Death %.0f, was %.0f", d1, d0));
            } else {
                Note(name + F(": camera to Death %.0f, was %.0f (a wall behind the camera?)", d1, d0));
            }
            break;
        }
        case 2: {
            float dz = p.outPos[2] - p.gamePos[2];
            Check(std::fabs(p.curHeight - value) < 0.6f && std::fabs(dz - value) < 0.6f,
                  name + F(": rendered camera %+.1f above the game's (offset %+.1f, target %+.0f)", dz, p.curHeight,
                           value));
            break;
        }
        case 3: {
            float rl = std::sqrt(p.right[0] * p.right[0] + p.right[1] * p.right[1]);
            float along = rl > 1e-4f ? ((p.outPos[0] - p.gamePos[0]) * p.right[0] + (p.outPos[1] - p.gamePos[1]) * p.right[1]) / rl : NAN;
            Check(std::fabs(p.curSide - value) < 0.6f && std::fabs(along - value) < 0.6f,
                  name + F(": rendered camera %+.1f along the camera's right (offset %+.1f, target %+.0f)", along,
                           p.curSide, value));
            break;
        }
        case 4:
            Check(std::fabs(p.shake - value / 100.0f) < 1e-3f,
                  name + F(": the shake hook uses %.3f (expected %.3f; shows on a shake)", p.shake, value / 100.0f));
            break;
    }
    (void)opened;
}

void SendEsc() {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(VK_ESCAPE, MAPVK_VK_TO_VSC));
    in.ki.dwFlags = KEYEVENTF_SCANCODE;
    input::Send(in);
    in.ki.dwFlags |= KEYEVENTF_KEYUP;
    input::Send(in);
}

const settings::Setting* FindRow(const wchar_t* section, const wchar_t* key) {
    for (auto& s : settings::All())
        if (std::wcscmp(s.section, section) == 0 && std::wcscmp(s.key, key) == 0) return &s;
    return nullptr;
}
const settings::Setting* EditorRow() { return FindRow(L"Camera", L"Editor"); }
namespace am = fixes::appearancemenu;

// What a player's way back to gameplay leaves behind, compared between the Esc presses and direct closing.
struct Snap {
    std::string window;
    bool overlay = false, paused = false, gameplay = false, blocked = false, menu = false, page = false;
    int cursorCount = 0, cursorWants = 0;
    bool cursorShowing = false;
};
Snap TakeSnap() {
    Snap s;
    const char* w = fixes::gamestate::ActiveWindowName();
    s.window = w ? w : "";
    s.overlay = fixes::gamestate::OverlayWindowNow() != nullptr;
    s.paused = fixes::framelimiter::Paused();
    s.gameplay = fixes::gamestate::InGameplay();
    s.blocked = input::Blocked();
    s.menu = menu::IsOpen();
    s.page = menu::modpage::Shown();
    auto c = fixes::cursor::Read();
    s.cursorCount = c.count;
    s.cursorWants = c.gameWants;
    s.cursorShowing = c.showing;
    return s;
}
std::string Describe(const Snap& s) {
    char b[256];
    std::snprintf(b, sizeof b,
                  "window '%s', overlay %d, paused %d, gameplay %d, input blocked %d, F2 menu %d, page %d, cursor count %d "
                  "wants %d showing %d",
                  s.window.c_str(), s.overlay, s.paused, s.gameplay, s.blocked, s.menu, s.page, s.cursorCount,
                  s.cursorWants, s.cursorShowing);
    return b;
}
// Window names compared without case: the game names the inventory window 'CharacterMenu_Inventory' the first time and
// 'charactermenu_inventory' later in a session (run on 2026-12-11, Esc way first, then direct closing).
bool Same(const Snap& a, const Snap& b) {
    return _stricmp(a.window.c_str(), b.window.c_str()) == 0 && a.overlay == b.overlay && a.paused == b.paused && a.gameplay == b.gameplay &&
           a.blocked == b.blocked && a.menu == b.menu && a.page == b.page && a.cursorCount == b.cursorCount &&
           a.cursorWants == b.cursorWants && a.cursorShowing == b.cursorShowing;
}

// The Esc way's state (switch off), the reference; [0] the camera editor, [1] Appearance...
Snap g_snapOld[2];  // the editor / the inventory just opened
bool g_haveSnapOld[2] = {};
Snap g_snapIdleOld[2];  // after its cancel / the inventory closed again
menu::native::SelectionDraws g_draws0, g_drawsClosed;  // at the row; when Appearance... stopped closing the menus
bool g_closedSeen = false, g_closingSeen = false;
double g_handT0 = 0;
uint64_t g_handF0 = 0;
int g_handFrames = 0;

// One way from a menu to the open editor (or, `app`, to the inventory opened by "Appearance..."), frame by frame.
// `where`: "page" (the Mod Settings page, its row), "f2pause" (the F2 menu over the pause menu), "f2page" (the F2
// menu over the Mod Settings page). `direct`: direct closing (off = the Esc way, the reference). Every frame from the row's action until the editor /
// inventory is open is logged (pause list draws, how many visible) and captured (burst_<tag>_NNN.bmp). For
// Appearance... the pause list draws are counted until it stops closing the menus (then it opens the game menu with
// its key). `keepOpen`: the editor stays open for the value checks (else cancelled / the inventory closed, and checked).
void AddHandoff(const std::string& tag, const std::string& where, bool direct, bool keepOpen, bool app = false) {
    const int ti = app ? 1 : 0;
    const char* what = app ? "Appearance..." : "the editor";
    g_steps.push_back([tag, where, direct, app] {
        if (app) am::SetDirectClose(direct);
        else ed::SetDirectClose(direct);
        logger::Info("CamEdTest: hand-off '{}' ({}): from {} with {}", tag, app ? "Appearance..." : "Camera editor",
                     where, direct ? "direct closing (switch on)" : "Esc presses (switch off)");
        SendEsc();
        return 0.0;
    });
    g_steps.push_back([] {
        if (fixes::framelimiter::Paused()) return 1.0;
        if (timing::Seconds() - g_stepStart < 5.0) return kPoll;
        Fail("hand-off: the pause menu did not open");
        return 1e9;
    });
    if (where == "page" || where == "f2page") {
        g_steps.push_back([] {
            menu::native::TestChooseModRow();
            return 0.0;
        });
        g_steps.push_back([] {
            if (menu::modpage::Shown()) return 1.5;  // the page builds its rows
            if (timing::Seconds() - g_stepStart < 10.0) return kPoll;
            Fail("hand-off: the Mod Settings page did not open");
            return 1e9;
        });
    }
    if (where == "f2pause" || where == "f2page") {
        g_steps.push_back([] {
            menu::Open();
            return 1.0;
        });
        g_steps.push_back([] {
            Check(menu::IsOpen(), "hand-off: the F2 menu is open over the game's menu");
            return 0.0;
        });
    }
    g_steps.push_back([tag, app] {
        auto* row = app ? FindRow(L"Appearance", L"Catalog") : EditorRow();
        const char* name = app ? "Appearance..." : "Camera editor";
        if (!row || !row->apply) {
            Fail(std::string("the ") + name + " row is not in the settings");
            return 1e9;
        }
        Check(!row->enabled || row->enabled(), std::string("the ") + name + " row is enabled (a game is loaded)");
        {
            std::lock_guard lock(g_capMx);
            g_burstTag = tag;
            g_burstNo = 0;
        }
        g_burst = true;
        g_draws0 = menu::native::GetSelectionDraws();
        g_closedSeen = false;
        g_closingSeen = false;
        g_handT0 = timing::Seconds();
        g_handF0 = fixes::framelimiter::Frame();
        g_handFrames = 0;
        logger::Info("CamEdTest: {} row chosen ({}; page {}, F2 menu {}, paused {})", name, tag,
                     menu::modpage::Shown() ? 1 : 0, menu::IsOpen() ? 1 : 0, fixes::framelimiter::Paused() ? 1 : 0);
        row->apply();
        return 0.0;
    });
    g_steps.push_back([tag, app, what] {
        auto d = menu::native::GetSelectionDraws();
        const char* w = fixes::gamestate::ActiveWindowName();
        ++g_handFrames;
        bool done;
        const char* state;
        if (app) {
            auto os = am::GetOpenStatus();
            if (os.closing) g_closingSeen = true;
            if (!g_closedSeen && !os.closing && g_closingSeen) {
                g_closedSeen = true;
                g_drawsClosed = d;
            }
            done = fixes::itemhelp::InventoryOpen() && !os.busy;
            state = done ? "inventory" : os.closing ? "closing" : os.busy ? "game menu" : "-";
        } else {
            done = ed::GetStatus().active;
            state = done ? "open" : "closing";
        }
        logger::Info("CamEdTest:   {} frame {:3d} +{:.3f} s: pause list draws {} (visible {}), page {}, F2 {}, paused {}, "
                     "gameplay {}, window '{}', {} {}",
                     tag, static_cast<int>(fixes::framelimiter::Frame() - g_handF0), timing::Seconds() - g_handT0,
                     d.drawn - g_draws0.drawn, d.shown - g_draws0.shown, menu::modpage::Shown() ? 1 : 0,
                     menu::IsOpen() ? 1 : 0, fixes::framelimiter::Paused() ? 1 : 0,
                     fixes::gamestate::InGameplay() ? 1 : 0, w ? w : "", app ? "appearance" : "editor", state);
        if (done) return 0.0;
        if (timing::Seconds() - g_handT0 < 20.0) return kPoll;
        g_burst = false;
        Fail("hand-off " + tag + ": " + what + " did not open within 20 s");
        return 1e9;
    });
    g_steps.push_back([tag, where, direct, app, ti] {
        g_burst = false;
        auto d = menu::native::GetSelectionDraws();
        int escTaps, pageBacks, listBacks;
        if (app) {
            auto os = am::GetOpenStatus();
            escTaps = os.escTaps, pageBacks = os.pageBacks, listBacks = os.listBacks;
            if (!g_closedSeen) g_drawsClosed = d;
        } else {
            auto st = ed::GetStatus();
            escTaps = st.escTaps, pageBacks = st.pageBacks, listBacks = st.listBacks;
            g_drawsClosed = d;
        }
        uint32_t drawn = g_drawsClosed.drawn - g_draws0.drawn, shown = g_drawsClosed.shown - g_draws0.shown;
        int burst;
        {
            std::lock_guard lock(g_capMx);
            burst = g_burstNo;
        }
        logger::Info("CamEdTest: hand-off '{}' done in {:.2f} s, {} game frames, {} captured (burst_{}_NNN.bmp): pause list "
                     "drawn {} times, {} of them visible{} (all frames: {} / {}); {} Esc tap(s), {} page Back(s), {} list "
                     "Back(s)",
                     tag, timing::Seconds() - g_handT0, static_cast<int>(fixes::framelimiter::Frame() - g_handF0), burst,
                     tag, drawn, shown, app ? " while closing the menus" : "", d.drawn - g_draws0.drawn,
                     d.shown - g_draws0.shown, escTaps, pageBacks, listBacks);
        Snap now = TakeSnap();
        logger::Info("CamEdTest:   state with {} open: {}", app ? "the inventory" : "the editor", Describe(now));
        if (direct) {
            Check(shown == 0, tag + F(": no pause menu frame drawn between the row and gameplay (%.0f list draws, "
                                      "%.0f visible)", drawn, shown));
            if (app) {
                uint32_t allShown = d.shown - g_draws0.shown;
                Check(allShown == 0, tag + F(": no visible pause list frame up to the open inventory (%.0f)", allShown));
            }
            if (where != "f2pause")
                Check(drawn > 0, tag + ": the pause menu came back on the way and was hidden (not skipped unseen)");
            Check(escTaps == 0, tag + F(": no Esc key sent (%.0f)", escTaps));
            if (where == "page" || where == "f2page") Check(pageBacks >= 1, tag + ": the page closed by its own Back");
            Check(listBacks >= 1, tag + ": the pause menu closed by its own Back");
            if (g_haveSnapOld[ti])
                Check(Same(now, g_snapOld[ti]), tag + ": same state as after the Esc presses (" + Describe(g_snapOld[ti]) + ")");
        } else {
            if (shown > 0)
                logger::Info("CamEdTest:   ok   {}: the Esc presses show the pause menu ({} frames): the detector sees it",
                             tag, shown);
            else
                Note(tag + ": the Esc presses showed no pause menu frame (the detector may miss it)");
            g_snapOld[ti] = now;
            g_haveSnapOld[ti] = true;
        }
        if (app) {
            int slot = -1;
            Check(fixes::itemhelp::InventoryOpen() && am::OpenedInventory(), tag + ": the inventory opened by itself");
            Check(am::CatalogOn(), tag + ": the catalog is on");
            am::CatalogShown(slot);
            logger::Info("CamEdTest:   {}: catalog slot shown {}", tag, slot);
        } else {
            Check(fixes::gamestate::InGameplay() && !fixes::framelimiter::Paused(), tag + ": in gameplay, not paused");
            Check(input::Blocked(), tag + ": game input blocked while the editor is open");
        }
        Check(!menu::modpage::Shown() && !menu::IsOpen(), tag + ": no Mod Settings page, no F2 menu");
        return app ? 1.5 : 1.0;
    });
    if (keepOpen) return;
    g_steps.push_back([app] {
        if (app) SendEsc();  // closes the game menu (the player's Back)
        else ed::TestClose(false);
        return 0.0;
    });
    g_steps.push_back([tag, app] {
        bool busy = app ? fixes::itemhelp::InventoryOpen() || !fixes::gamestate::InGameplay() : ed::Busy();
        if (busy && timing::Seconds() - g_stepStart < 8.0) return kPoll;
        if (busy) {
            Fail(tag + (app ? ": the inventory did not close" : ": the editor did not close"));
            return 1e9;
        }
        return app ? 1.5 : 1.0;
    });
    g_steps.push_back([tag, direct, app, ti] {
        Snap now = TakeSnap();
        logger::Info("CamEdTest:   {} after {}: {}", tag, app ? "closing the inventory" : "cancel", Describe(now));
        Check(now.gameplay && !now.paused && !now.blocked, tag + ": afterwards the game has its input, in gameplay");
        if (app) Check(!am::CatalogOn(), tag + ": the catalog is off again");
        if (!direct) g_snapIdleOld[ti] = now;
        else if (g_haveSnapOld[ti]) Check(Same(now, g_snapIdleOld[ti]), tag + ": afterwards the same state as the Esc way's");
        return 0.0;
    });
}

void BuildSteps() {
    // 1. Open the editor the way the rows do.
    g_steps.push_back([] {
        g_iniBefore = ReadIni();
        ReadLive(g_live0);
        g_hud0 = fixes::hud::HiddenNow();
        logger::Info("CamEdTest: start: DS2Fix.ini {} bytes; live values FOV {:.2f}, distance {:.2f}, height {:+.0f}, "
                     "side {:+.0f}, shake {:.0f}%; HUD hidden by DS2Fix {}",
                     g_iniBefore.size(), g_live0[0], g_live0[1], g_live0[2], g_live0[3], g_live0[4],
                     g_hud0 ? 1 : 0);
        if (g_iniBefore.empty()) Note("DS2Fix.ini could not be read");
        return 0.0;
    });
    if (g_fromMenu) {
        // Esc presses first (the reference: the pause menu shows), then direct closing, which stays open.
        AddHandoff("esc_page", "page", false, false);
        AddHandoff("direct_page", "page", true, true);
    } else {
        g_steps.push_back([] {
            auto* row = EditorRow();
            if (!row || !row->apply) {
                Fail("the Camera editor row is not in the settings");
                return 1e9;
            }
            logger::Write("CamEdTest: Camera editor row chosen (from gameplay)");
            row->apply();
            return 0.0;
        });
        g_steps.push_back([] {
            if (ed::GetStatus().active) return 1.0;
            if (timing::Seconds() - g_stepStart < 20.0) return kPoll;
            Fail("the editor did not open within 20 s");
            return 1e9;  // Run() sees the failure and finishes
        });
    }
    g_steps.push_back([] {
        auto st = ed::GetStatus();
        bool same = true;
        for (int i = 0; i < ed::kRows; ++i) same &= st.opened[i] == g_live0[i] && st.values[i] == g_live0[i];
        Check(same, "the editor opened with the live values");
        Check(fixes::gamestate::InGameplay(), "back in gameplay (the pause menu was closed)");
        Check(input::Blocked(), "game input blocked while the editor is open");
        Check(st.hudHidden && fixes::hud::HiddenNow(), "HUD hidden while the editor is open");
        Check(st.drawn > 0, F("the panel was drawn (%.0f frames)", st.drawn));
        g_fov0 = fixes::fov::RenderedFov();
        g_base = cam::Probe();
        logger::Info("CamEdTest: opened view: rendered FOV {:.2f}, camera to Death {:.0f}, on-foot max distance {:.0f} "
                     "(game {:.0f})",
                     g_fov0, FocusDistance(g_base), g_base.maxApplied, g_base.maxGame);
        if (std::memcmp(g_base.gamePos, g_base.outPos, sizeof g_base.outPos) == 0 && (g_live0[2] != 0 || g_live0[3] != 0))
            Note("opened with a height / side offset but the rendered position equals the game's");
        return 0.0;
    });
    AddShot("opened", true);

    // 2. Each value to its ends with the editor's own steps, checked, then back.
    for (int row = 0; row < ed::kRows; ++row) {
        for (bool atMin : {true, false}) {
            g_steps.push_back([row, atMin] {
                float opened = ed::GetStatus().opened[row];
                float target = atMin ? ed::RowMin(row) : ed::RowMax(row);
                if (std::fabs(target - opened) < 1e-4f) {
                    logger::Info("CamEdTest: {} already at its {}, skipped", ed::RowName(row), atMin ? "minimum" : "maximum");
                    return 0.0;
                }
                int dir = target > opened ? 1 : -1;
                int n = 0;
                while (std::fabs(ed::GetStatus().values[row] - target) > 1e-4f && n < 400) {
                    ed::TestAdjust(row, dir, true);
                    ++n;
                }
                logger::Info("CamEdTest: {} -> {:.2f} ({} coarse steps from {:.2f})", ed::RowName(row), target, n, opened);
                return row == 1 ? kDistanceSettle : kSettle;
            });
            g_steps.push_back([row, atMin] {
                float opened = ed::GetStatus().opened[row];
                float target = atMin ? ed::RowMin(row) : ed::RowMax(row);
                if (std::fabs(target - opened) < 1e-4f) return 0.0;
                CheckRow(row, target, opened, atMin);
                return 0.0;
            });
            static const char* kShort[] = {"fov", "distance", "height", "side", "shake"};
            AddShot(std::string(kShort[row]) + (atMin ? "_min" : "_max"), false);
        }
        g_steps.push_back([row] {
            ed::TestSet(row, ed::GetStatus().opened[row]);
            return row == 1 ? kDistanceSettle : kSettle;
        });
    }

    // 3. Orbit preview and freeze.
    g_steps.push_back([] {
        ed::TestOrbit(35, 0);
        return 0.6;
    });
    g_steps.push_back([] {
        cam::EditorProbe p = cam::Probe();
        float a = std::atan2(p.back[0] * p.outBack[1] - p.back[1] * p.outBack[0], p.back[0] * p.outBack[0] + p.back[1] * p.outBack[1]) * 57.29578f;
        Check(std::fabs(a - 35.0f) < 2.0f && p.orbit, F("orbit: the rendered view turned %.1f deg around Death (35)", a));
        return 0.0;
    });
    AddShot("orbit_yaw35", false);
    g_steps.push_back([] {
        ed::TestOrbit(0, 25);
        return 0.6;
    });
    g_steps.push_back([] {
        cam::EditorProbe p = cam::Probe();
        float rise = p.outPos[2] - (p.gamePos[2] + p.curHeight);
        Check(rise > 5.0f, F("orbit: 25 deg up raises the rendered camera %.0f above the game's", rise));
        ed::TestOrbit(0, 0);
        return 0.6;
    });
    AddShot("orbit_up25", false);
    g_steps.push_back([] {
        ed::TestFreeze(true);
        return 1.0;
    });
    g_steps.push_back([] {
        Check(fixes::framelimiter::Frozen() && fixes::framelimiter::Paused(), "freeze: the world is paused (DS2Fix's pause count held)");
        g_base.platformUpdates = cam::Probe().platformUpdates;
        float opened = ed::GetStatus().opened[0];
        ed::TestSet(0, opened < 1.5f ? 2.0f : 1.0f);
        return 1.0;
    });
    g_steps.push_back([] {
        auto s = fixes::fov::GetState();
        float expect = std::clamp(projmath::ScaleFov(s.cameraDeg, ed::GetStatus().values[0]), 1.0f, 150.0f);
        Check(std::fabs(s.renderedDeg - expect) < 0.1f, F("freeze: the FOV still applies live (%.2f deg, expected %.2f)", s.renderedDeg, expect));
        unsigned u = cam::Probe().platformUpdates - g_base.platformUpdates;
        Note(u ? F("freeze: the camera's distance update still runs (%.0f updates in 1 s)", u)
               : std::string("freeze: the camera's distance update stops (distance applies when the world runs)"));
        return 0.0;
    });
    AddShot("frozen_fov", false);
    g_steps.push_back([] {
        ed::TestSet(0, ed::GetStatus().opened[0]);
        ed::TestFreeze(false);
        return 1.0;
    });
    g_steps.push_back([] {
        Check(!fixes::framelimiter::Frozen() && !fixes::framelimiter::Paused(), "freeze released (pause count given back)");
        auto now = ReadIni();
        Check(now == g_iniBefore, "DS2Fix.ini not written while editing");
        return 0.0;
    });

    // 4. Cancel and verify.
    g_steps.push_back([] {
        logger::Write("CamEdTest: cancel (as Esc)");
        ed::TestClose(false);
        return 1.5;
    });
    g_steps.push_back([] {
        if (ed::Busy() && timing::Seconds() - g_stepStart < 5.0) return kPoll;
        auto st = ed::GetStatus();
        Check(!st.active && !ed::Busy(), "the editor closed");
        float now[ed::kRows];
        ReadLive(now);
        bool same = true;
        for (int i = 0; i < ed::kRows; ++i) same &= now[i] == g_live0[i];
        Check(same, F("live values back to the opened ones exactly (FOV %.2f, distance %.2f, height %+.0f, side %+.0f)",
                      now[0], now[1], now[2], now[3]));
        Check(std::fabs(fixes::fov::RenderedFov() - g_fov0) < 0.05f,
              F("rendered FOV back (%.2f, opened %.2f)", fixes::fov::RenderedFov(), g_fov0));
        Check(!input::Blocked(), "game input no longer blocked");
        Check(!fixes::framelimiter::Frozen(), "no freeze held");
        Check(fixes::hud::HiddenNow() == g_hud0, "HUD back to its own setting");
        auto ini = ReadIni();
        Check(ini == g_iniBefore, F("DS2Fix.ini unchanged byte for byte (%.0f bytes)", static_cast<double>(ini.size())));
        return 0.0;
    });
    AddShot("cancelled", false);
    if (g_fromMenu) {
        // The F2 menu's row, over the pause menu and over the Mod Settings page.
        AddHandoff("direct_f2pause", "f2pause", true, false);
        AddHandoff("direct_f2page", "f2page", true, false);
    }
    if (g_fromMenu && g_appear) {
        // "Appearance..." the same ways (Esc presses first, the reference), each ending with the inventory closed.
        AddHandoff("app_esc_page", "page", false, false, true);
        AddHandoff("app_direct_page", "page", true, false, true);
        AddHandoff("app_direct_f2pause", "f2pause", true, false, true);
        AddHandoff("app_direct_f2page", "f2page", true, false, true);
    }
    g_steps.push_back([] {
        ed::SetDirectClose(true);
        am::SetDirectClose(true);
        return 0.0;
    });
}

void OnTick() {
    if (g_done) return;
    double now = timing::Seconds();
    if (!g_started) {
        if (!g_steady.Update(fixes::gamestate::InGameplay() && !cam::ScriptedCameraActive(), now, 30, 2.0 + g_delay))
            return;
        g_started = true;
        BuildSteps();
        g_next = now;
        g_stepStart = now;
    }
    if (fixes::framelimiter::Loading()) return Finish("SKIP", "a loading screen started" + g_failText);
    if (now < g_next) return;
    if (g_step >= g_steps.size()) {
        if (g_fails) return Finish("FAIL", std::to_string(g_fails) + " check(s) failed" + g_failText + g_notes);
        return Finish("PASS", "every value changed the live camera and Cancel restored it, DS2Fix.ini unchanged" + g_notes);
    }
    double wait = g_steps[g_step]();
    if (wait == kPoll) return;
    if (wait >= 1e8) return Finish("FAIL", std::to_string(g_fails) + " check(s) failed" + g_failText + g_notes);
    ++g_step;
    g_next = now + wait;
    g_stepStart = g_next;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_camedtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[64]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "delay=")) {
        double d = std::atof(s + 6);
        if (d >= 0 && d <= 1200) g_delay = d;
    }
    if (std::strstr(buf, "frommenu=0")) g_fromMenu = false;
    if (std::strstr(buf, "appear=0")) g_appear = false;
    g_dir = gameDir;
    g_outDir = gameDir + L"DS2Fix_camedtest_captures\\";
    CreateDirectoryW(g_outDir.c_str(), nullptr);
    menu::AddAfterDrawListener(&AfterDraw);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("CamEdTest: probe on ({}; delay {:.0f} s)", g_fromMenu ? "opened from the pause menu" : "opened from gameplay",
                 g_delay);
}
}  // namespace camedtest
