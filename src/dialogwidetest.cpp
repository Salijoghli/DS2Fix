// Pause menu and Yes / No popup on screens wider than 16:9: test probe (see dialogwidetest.h).
#include "dialogwidetest.h"

#include <windows.h>
#include <xinput.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "dialogwidelogic.h"
#include "fixes/borderless.h"
#include "fixes/dialogwide.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/resolution.h"
#include "fixes/shadows.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "minimaplogic.h"
#include "popuplogic.h"
#include "probedelay.h"
#include "timing.h"

namespace dialogwidetest {
namespace {
namespace gs = fixes::gamestate;
namespace dw = dialogwide;

struct Size {
    int w = 0, h = 0;
};
enum class Step { Start, Open, Pause, Row, Choose, Popup, No, Back, QuitRow, Quit, Close, Resize, Done };
Step g_step = Step::Start;
std::vector<Size> g_sizes;
size_t g_at = 0;
double g_tapAt = 0, g_delay = 5, g_stepAt = 0, g_played = 0, g_last = 0, g_releaseAt = -1, g_backFor = 0, g_shotAt = 0;
int g_rowTaps = 0;
bool g_shot = false, g_tapped = false, g_failed = false, g_wide = false;
std::string g_notes;

void Pad(WORD buttons, SHORT ly, double now) {
    XINPUT_GAMEPAD g{};
    g.wButtons = buttons;
    g.sThumbLY = ly;
    input::SetFakePad(&g);
    g_releaseAt = now + 0.13;
}
void Go(Step s, double now) {
    g_step = s;
    g_stepAt = now;
    g_shot = g_tapped = false;
}
void Note(bool ok, const std::string& what) {
    if (!ok) g_failed = true;
    g_notes += (g_notes.empty() ? "" : "; ") + what + (ok ? "" : " FAILED");
}
void Finish(const char* why = nullptr) {
    XINPUT_GAMEPAD g{};
    input::SetFakePad(&g);
    g_step = Step::Done;
    logger::Info("DialogWideTest: RESULT {} {}", g_failed ? "FAIL" : why ? "SKIP" : "PASS",
                 why && !g_failed ? why : g_notes);
}

double Num(void* root, const char* path) {
    double v = 0;
    return gfx::GetNumber(root, path, v) ? v : -1;
}

// The Yes / No box sized to its question (popuplogic.h): the rows and the frame's bottom edge read back.
bool JudgeFit(void* movie, const char* name) {
    void* root = *reinterpret_cast<void**>(static_cast<uint8_t*>(movie) + 0x18);
    std::string title;
    gfx::GetString(root, "_root.m_PageMC.m_TitleText.text", title);
    const double text = Num(root, "_root.m_PageMC.m_MessageText.textHeight");
    const auto want = popuplogic::Fit(text, popuplogic::Rows(Num(root, "_root.g_SelectionMode")));
    const double yes = Num(root, "_root.m_PageMC.m_Button1._y"), no = Num(root, "_root.m_PageMC.m_Button2._y");
    const double bottom = Num(root, "_root.m_PageMC.ds2fixFrameLow._y");
    const bool ok = text > 0 && want.yes < popuplogic::kYesY && std::fabs(yes - want.yes) < 1 &&
                    std::fabs(no - want.no) < 1 && std::fabs(bottom - want.bottom) < 1 &&
                    Num(root, "_root.m_PageMC.ds2fixFrameLow._visible") == 1;
    logger::Info("DialogWideTest: {} box '{}': question {:.0f} high, Yes at {:.0f}, No at {:.0f}, frame to {:.0f} (wanted {:.0f}, "
                 "{:.0f}, {:.0f}; the game's {:.0f}, {:.0f}, {:.0f}): {}",
                 name, title, text, yes, no, bottom, want.yes, want.no, want.bottom, popuplogic::kYesY, popuplogic::kNoY,
                 popuplogic::kFrameBottom, ok ? "ok" : "FAILED");
    return ok;
}

// Reads the dialog on screen back; false if the wanted one isn't drawn (yet).
bool Judge(const char* name, bool popup) {
    const auto& s = fixes::dialogwide::Last();
    if (!s.movie || s.popup != popup || s.frame + 1 < fixes::framelimiter::Frame()) return false;
    double l, t, r, b;
    if (!fixes::hud::ClipStageBounds(s.movie, popup ? "_root.m_PageMC.m_Button1" : "_root.m_PageMC.m_Renderer1", l, t, r, b))
        return false;
    const double k = std::min(s.used.w / dw::kStageW, s.used.h / dw::kStageH);
    const double mid = s.used.l + (s.used.w - dw::kStageW * k) / 2 + (l + r) / 2 * k;
    const double off = (mid - s.bufferW / 2.0) / k;  // stage units; the rows' own middle is ~3 right of the stage's
    const bool wide = dw::Wide(s.bufferW, s.bufferH), centred = std::fabs(off) < 12;
    bool box, shade;
    double sl = 0, st = 0, sr = 0, sb = 0;
    if (wide) {
        g_wide = true;
        const double room = dw::SideRoom(s.bufferW, s.bufferH);
        box = s.used.l == 0 && s.used.t == 0 && s.used.w == s.bufferW && s.used.h >= s.bufferH - 1;
        shade = s.shaded &&
                fixes::hud::ClipStageBounds(s.movie, popup ? "_root.m_PageMC" : "_root.m_PageMC.ds2fixShade", sl, st, sr, sb) &&
                sl <= -room && sr >= dw::kStageW + room;
    } else {
        box = s.used.l == s.game.l && s.used.t == s.game.t && s.used.w == s.game.w && s.used.h == s.game.h;
        shade = !s.shaded;
    }
    const bool fit = !popup || JudgeFit(s.movie, name);
    const bool ok = centred && box && shade && fit;
    logger::Info("DialogWideTest: {}x{} {}: the game's viewport {},{} {}x{} (now {}x{}), used {},{} {}x{}; middle {:+.1f} stage "
                 "units from the screen's; shade {}: {}",
                 s.bufferW, s.bufferH, name, s.first.l, s.first.t, s.first.w, s.first.h, s.game.w, s.game.h, s.used.l, s.used.t,
                 s.used.w, s.used.h, off, wide ? std::format("{:.0f}..{:.0f}", sl, sr) : std::string("the game's own"),
                 ok ? "ok" : "FAILED");
    Note(ok, std::format("{}x{} {}", s.bufferW, s.bufferH, name));
    return true;
}

// One dialog: judged and shot once it has settled, then on to `next`.
void Look(const char* name, bool popup, Step next, double now) {
    const double t = now - g_stepAt;
    if (t < 1.3) return;
    if (!g_shot) {
        if (!Judge(name, popup)) {
            if (t < 5) return;
            Note(false, std::format("{} not shown (window {})", name, gs::ActiveWindowName() ? gs::ActiveWindowName() : "?"));
            return Go(Step::Close, now);
        }
        const Size z = g_at < g_sizes.size() ? g_sizes[g_at] : Size{};
        logger::Info("DialogWideTest: SHOT dialog_{}x{}_{}", z.w, z.h, name);
        g_shot = true;
        g_shotAt = now;
        return;
    }
    if (now - g_shotAt > 0.8) Go(next, now);
}

// The potion slots keep the distance from the health bars they have at the start size (the HUD layout preset docks them
// there; the game leaves them in the middle 16:9 area). In HUD units, as drawn.
void JudgePotions() {
    static double want = NAN;
    fixes::hud::MeasuredRect m[fixes::hud::kMeasuredRects];
    int w = 0, h = 0;
    uint64_t f = 0;
    if (!fixes::hud::Measured(m, w, h, f)) return;
    if (!std::isnan(want) && !dw::Wide(w, h)) return;  // narrower than 16:9: the game's own distances
    const fixes::hud::MeasuredRect *health = nullptr, *potions = nullptr;
    for (const auto& r : m) {
        if (std::string_view(r.name) == "Health") health = &r;
        if (std::string_view(r.name) == "Potions") potions = &r;
    }
    static double pipsWant = NAN;  // the gun's ammo pips and the gear icon the same way
    const fixes::hud::MeasuredRect *gear = nullptr, *pips = nullptr;
    for (const auto& r : m) {
        if (std::string_view(r.name) == "Gear") gear = &r;
        if (std::string_view(r.name) == "Ammo pips") pips = &r;
    }
    if (gear && pips && gear->valid && pips->valid && h > 0) {
        // To the icon art's centre as drawn (its content's edge moves with the ink).
        const double k = gear->dr > gear->dl ? (gear->r - gear->l) / (gear->dr - gear->dl) : 1;
        // ... and to the pips' middle: they glow, 8 units wider on each side, when they come back.
        const double d = (gear->l + (gear->artC - gear->dl) * k - (pips->l + pips->r) / 2) * 720 / h;
        logger::Info("DialogWideTest: {}x{} gear {:.1f}..{:.1f} (game's {:.1f}..{:.1f}, art {:.1f}), ammo {:.1f}..{:.1f} (game's "
                     "{:.1f}..{:.1f}), frame {}",
                     w, h, gear->l, gear->r, gear->dl, gear->dr, gear->artC, pips->l, pips->r, pips->dl, pips->dr, f);
        if (std::isnan(pipsWant)) pipsWant = d;
        else Note(std::fabs(d - pipsWant) < 3, std::format("ammo {:.0f} from the gear icon (want {:.0f})", d, pipsWant));
    } else Note(false, "ammo pips not measured");
    if (!health || !potions || !health->valid || !potions->valid || !(h > 0)) return Note(false, "potion slots not measured");
    const double gap = (potions->l - health->l) * 720 / h;
    if (std::isnan(want)) {
        want = gap;
        return;
    }
    Note(std::fabs(gap - want) < 8, std::format("potions {:.0f} from the bars (want {:.0f})", gap, want));
}

void FitSizes() {
    HWND wnd = fixes::borderless::Window();
    MONITORINFO mi{sizeof mi};
    RECT rc{};
    if (wnd && GetMonitorInfoW(MonitorFromWindow(wnd, MONITOR_DEFAULTTONEAREST), &mi)) rc = mi.rcMonitor;
    for (Size& z : g_sizes) {
        auto f = minimaplogic::FitToMonitor(z.w, z.h, rc.right - rc.left, rc.bottom - rc.top);
        z = {f.w, f.h};
    }
}

void OnTick() {
    if (g_step == Step::Done) return;
    const double now = timing::Seconds(), dt = g_last > 0 ? now - g_last : 0;
    g_last = now;
    if (g_releaseAt >= 0) {
        if (now < g_releaseAt) return;
        XINPUT_GAMEPAD g{};
        input::SetFakePad(&g);
        g_releaseAt = -1;
    }
    const bool play = gs::InGameplay() && !fixes::framelimiter::Loading();
    switch (g_step) {
        case Step::Start: {
            if (play) g_played += dt;
            if (g_played < g_delay || !play) return;
            FitSizes();
            int w = 0, h = 0;
            uint64_t f = 0;
            fixes::hud::MeasuredRect m[fixes::hud::kMeasuredRects];
            if (!fixes::hud::Measured(m, w, h, f)) return;
            g_sizes.insert(g_sizes.begin(), Size{w, h});
            logger::Info("DialogWideTest: start size {}x{}, then {} more", w, h, g_sizes.size() - 1);
            JudgePotions();
            return Go(Step::Open, now);
        }
        case Step::Open:
            if (!play) return;
            Pad(XINPUT_GAMEPAD_START, 0, now);
            return Go(Step::Pause, now);
        case Step::Pause: return Look("pause", false, Step::Row, now);
        case Step::Row:  // Resume -> Restart from checkpoint
            Pad(0, -32000, now);
            return Go(Step::Choose, now);
        case Step::Choose:
            if (now - g_stepAt < 0.5) return;
            Pad(XINPUT_GAMEPAD_A, 0, now);
            return Go(Step::Popup, now);
        case Step::Popup: return Look("popup", true, Step::No, now);
        case Step::No:
            Pad(XINPUT_GAMEPAD_B, 0, now);
            return Go(Step::Back, now);
        case Step::Back:  // the game's own Quit question too, at the start size and the first other one
            g_rowTaps = 0;
            return Look("back", false, g_at < 2 ? Step::QuitRow : Step::Close, now);
        case Step::QuitRow: {  // down to the last row, Quit Game; its question is only ever answered with B (No)
            if (now - g_stepAt < 0.5) return;
            const auto& s = fixes::dialogwide::Last();
            if (!s.movie || s.popup) return Note(false, "no pause menu for the Quit row"), Go(Step::Close, now);
            void* root = *reinterpret_cast<void**>(static_cast<uint8_t*>(s.movie) + 0x18);
            const double row = Num(root, "_root.m_PageMC.m_List.selectedIndex");
            const double count = Num(root, "_root.g_ButtonDataProvider.length");
            g_stepAt = now;
            if (count > 1 && row == count - 1) {
                Pad(XINPUT_GAMEPAD_A, 0, now);
                return Go(Step::Quit, now);
            }
            if (++g_rowTaps > 12) return Note(false, "the Quit row was not reached"), Go(Step::Close, now);
            return Pad(0, -32000, now);
        }
        case Step::Quit: return Look("quit", true, Step::Close, now);
        case Step::Close:
            if (play) g_backFor += dt;
            else g_backFor = 0;
            // HudStartTest watches the HUD for 2.5 s after a menu: a resolution change in that time spoils its verdict.
            if (g_backFor > 3) {
                g_backFor = 0;
                if (++g_at > g_sizes.size()) return Finish();
                const Size z = g_at < g_sizes.size() ? g_sizes[g_at] : g_sizes[0];  // last: the start size back
                const bool ok = fixes::resolution::ProbeSetResolution(z.w, z.h);
                logger::Info("DialogWideTest: live change to {}x{} {}", z.w, z.h, ok ? "asked for" : "NOT possible");
                if (g_at == g_sizes.size()) return Finish(g_wide ? nullptr : "no size wider than 16:9 was tested");
                return Go(Step::Resize, now);
            }
            if (now - g_stepAt > 12) return Note(false, "the menu didn't close"), Finish();
            if (!play && (!g_tapped || now - g_tapAt > 2)) {  // twice from the question: to the pause menu, then out
                if (!g_tapped) g_stepAt = now;
                g_tapped = true;
                g_tapAt = now;
                Pad(XINPUT_GAMEPAD_B, 0, now);
            }
            return;
        case Step::Resize:
            if (now - g_stepAt < 3 || !play) return;
            {
                std::string text;
                const bool ok = fixes::resolution::PicturesFit(g_sizes[g_at].h, text);
                Note(ok, std::format("{}x{}: {}", g_sizes[g_at].w, g_sizes[g_at].h, text));
                static uint32_t before = 0;  // still lights (shadows.cpp): marked again after this size's device reset
                const auto l = fixes::shadows::GetStillLights();
                Note(l.hooked && l.redraws > before && !l.pending, std::format("still lights {} ({} resets)", l.lights, l.resets));
                before = l.redraws;
                JudgePotions();
            }
            return Go(Step::Open, now);
        case Step::Done: return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_dialogwidetest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (!probedelay::Read("DialogWideTest", buf, g_delay)) return;
    const char* s = std::strstr(buf, "sizes=");
    for (const char* p = s ? s + 6 : "2560x1080,3840x1080,1920x1200"; *p;) {
        Size z;
        if (std::sscanf(p, "%dx%d", &z.w, &z.h) == 2 && z.w >= 640 && z.h >= 400) g_sizes.push_back(z);
        p += std::strcspn(p, ",\r\n");
        if (*p != ',') break;
        ++p;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("DialogWideTest: probe on: delay {:.0f} s, {} size(s)", g_delay, g_sizes.size());
}
}  // namespace dialogwidetest
