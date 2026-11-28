// Graphics self-test (see gfxtest.h). Everything runs in a Present listener on the render thread, the thread the F2
// menu applies settings on too.
//
// Why a test inside the DLL: most graphics settings only show in the 3D picture, and checking ten of them by eye after
// every change is slow and unreliable. Here each value is switched on a still scene and the picture is compared
// against the baseline, together with what the module itself reports (value applied, its hook running, whether the
// game had the effect in this scene at all), so a setting that silently stopped working shows up as FAIL.
//
// Per value: apply (config override + the setting's apply(), exactly what the menu calls after writing the ini),
// wait ~0.7 s of gameplay, capture; restore the user's value, wait, capture again. The captures are compared with the
// baseline taken before the change. The world is never perfectly still (Death's idle animation, particles, foliage),
// so three baseline frames taken at the start give the noise floor every comparison has to clear.
//
// Not an image check, and said so in the report (STATE-ONLY): settings whose effect needs a moving camera or a far
// view (stable lights, draw distance) when nothing changed on screen, settings that need a restart (borderless,
// shadow resolution: tools/gfxtest.ps1 -ShadowSweep relaunches once per resolution), and the always-on timing fix.

#include "gfxtest.h"

#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "config.h"
#include "d3d9hook.h"
#include "gfxmetrics.h"
#include "log.h"
#include "settings.h"
#include "timing.h"
#include "fixes/borderless.h"
#include "fixes/drawdistance.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gametiming.h"
#include "fixes/lightfade.h"
#include "fixes/postfx.h"
#include "fixes/shadows.h"

namespace gfxtest {
namespace {
using namespace gfxmetrics;

constexpr double kStartGameplaySec = 6.0;  // in gameplay this long before starting (streaming, camera settling)
constexpr double kSettleSec = 0.7;         // after a change, before capturing
constexpr double kFpsSettleSec = 1.0;
constexpr double kFpsMeasureSec = 3.0;
constexpr double kTimeoutSec = 300.0;      // from the start of the run; aborts (settings restored) after this
constexpr int kMaxInterruptions = 5;
constexpr int kThumbWidth = 480;
constexpr int kCropSize = 512;

std::wstring g_dir, g_flag, g_outDir;
bool g_shadowsOnly = false;  // flag file says "shadows": only the shadow-map state (a -ShadowSweep launch)

// ---- settings

enum class Id { DrawDistance, StableLights, FilmGrain, Sharpen, DepthOfField, Bloom, ColorGrading, GodRays, HeatHaze, MaxFps };

struct Target {
    Id id;
    const wchar_t* section;
    const wchar_t* key;
    std::vector<float> values;  // values to try (those equal to the user's value are skipped)
    bool isBool;
};

const Target kTargets[] = {
    {Id::FilmGrain, L"PostFX", L"FilmGrain", {100, 0}, false},
    {Id::Sharpen, L"PostFX", L"Sharpen", {100, 0}, false},
    {Id::DepthOfField, L"PostFX", L"DepthOfField", {0, 2}, false},
    {Id::Bloom, L"PostFX", L"Bloom", {0, 3}, false},
    {Id::ColorGrading, L"PostFX", L"ColorGrading", {0, 1}, true},
    {Id::GodRays, L"PostFX", L"GodRays", {0, 1}, true},
    {Id::HeatHaze, L"PostFX", L"HeatHaze", {0, 1}, true},
    {Id::StableLights, L"Lighting", L"StableLights", {0, 1}, true},
    {Id::DrawDistance, L"Graphics", L"DrawDistance", {0.5f, 3.0f}, false},
    {Id::MaxFps, L"FrameLimiter", L"MaxFps", {30, 45, 0}, false},
};

const settings::Setting* Find(const wchar_t* section, const wchar_t* key) {
    for (auto& s : settings::All())
        if (_wcsicmp(s.section, section) == 0 && _wcsicmp(s.key, key) == 0) return &s;
    return nullptr;
}

std::string Narrow(const std::wstring& s) {
    std::string o;
    for (wchar_t c : s) o += c < 128 ? static_cast<char>(c) : '?';
    return o;
}

std::string Fmt(float v) {
    char b[32];
    std::snprintf(b, sizeof b, "%g", v);
    return b;
}

// The user's value as the module reads it (ini, or the registry default when the key is missing).
float Original(const Target& t) {
    const settings::Setting* s = Find(t.section, t.key);
    float def = s ? s->def : 0;
    return t.isBool ? (config::GetBool(t.section, t.key, def != 0) ? 1.0f : 0.0f) : config::GetFloat(t.section, t.key, def);
}

// SEH guard for calls into module code (apply functions, D3D). The callee may use C++ objects; this frame has none.
bool Guard(void (*fn)(void*), void* ctx) {
    __try {
        fn(ctx);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void CallApply(void* p) {
    if (auto s = static_cast<const settings::Setting*>(p); s && s->apply) s->apply();
}

std::vector<const settings::Setting*> g_touched;

bool Apply(const Target& t, float v) {
    const settings::Setting* s = Find(t.section, t.key);
    if (!s) return false;
    config::SetOverride(t.section, t.key, t.isBool ? (v != 0 ? L"1" : L"0") : std::to_wstring(v));
    if (std::find(g_touched.begin(), g_touched.end(), s) == g_touched.end()) g_touched.push_back(s);
    return Guard(CallApply, const_cast<settings::Setting*>(s));
}

// Back to the ini values: drop every override and let each touched module re-read.
bool RestoreAll() {
    config::ClearOverrides();
    bool ok = true;
    for (auto s : g_touched) ok &= Guard(CallApply, const_cast<settings::Setting*>(s));
    return ok;
}

// ---- capture

struct Capture {
    Image thumb, crop;
    std::string error;
    bool ok() const { return error.empty() && !thumb.empty(); }
};

struct CaptureCtx {
    IDirect3DDevice9* dev;
    Capture* out;
};

void DoCapture(void* p) {
    auto& c = *static_cast<CaptureCtx*>(p);
    IDirect3DDevice9* dev = c.dev;
    Capture& out = *c.out;
    IDirect3DSurface9* back = nullptr;
    IDirect3DSurface9* resolved = nullptr;
    IDirect3DSurface9* sys = nullptr;
    D3DSURFACE_DESC d{};
    auto release = [&] {
        if (sys) sys->Release();
        if (resolved) resolved->Release();
        if (back) back->Release();
    };
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || !back || FAILED(back->GetDesc(&d))) {
        out.error = "no back buffer";
        return release();
    }
    if (d.Format != D3DFMT_X8R8G8B8 && d.Format != D3DFMT_A8R8G8B8) {
        out.error = "back buffer format " + std::to_string(static_cast<int>(d.Format)) + " (expected 8-bit RGB)";
        return release();
    }
    IDirect3DSurface9* src = back;
    // GetRenderTargetData can't read a multisampled surface: resolve it into a plain render target first.
    if (d.MultiSampleType != D3DMULTISAMPLE_NONE) {
        if (FAILED(dev->CreateRenderTarget(d.Width, d.Height, d.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &resolved, nullptr)) ||
            FAILED(dev->StretchRect(back, nullptr, resolved, nullptr, D3DTEXF_NONE))) {
            out.error = "resolve of the multisampled back buffer";
            return release();
        }
        src = resolved;
    }
    if (FAILED(dev->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr)) ||
        FAILED(dev->GetRenderTargetData(src, sys))) {
        out.error = "GetRenderTargetData";
        return release();
    }
    D3DLOCKED_RECT r;
    if (FAILED(sys->LockRect(&r, nullptr, D3DLOCK_READONLY))) {
        out.error = "LockRect";
        return release();
    }
    auto bits = static_cast<const uint8_t*>(r.pBits);
    int w = static_cast<int>(d.Width), h = static_cast<int>(d.Height);
    out.thumb = DownscaleBgra(bits, r.Pitch, w, h, kThumbWidth);
    int cs = std::min({kCropSize, w, h});
    out.crop = CropBgra(bits, r.Pitch, w, h, (w - cs) / 2, (h - cs) / 2, cs, cs);
    sys->UnlockRect();
    release();
}

Capture Grab(IDirect3DDevice9* dev) {
    Capture c;
    CaptureCtx ctx{dev, &c};
    if (!Guard(DoCapture, &ctx)) c.error = "exception during capture";
    return c;
}

void SaveBmp(const Image& img, const std::string& name) {
    auto bytes = EncodeBmp(img);
    if (bytes.empty()) return;
    std::ofstream f(g_outDir + std::wstring(name.begin(), name.end()) + L".bmp", std::ios::binary);
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

// ---- module state snapshots

struct Snap {
    fixes::postfx::TestState pfx;
    fixes::lightfade::TestState lf;
    fixes::drawdistance::TestState dd;
};
Snap TakeSnap() { return {fixes::postfx::GetTestState(), fixes::lightfade::GetTestState(), fixes::drawdistance::GetTestState()}; }

bool Near(float a, float b, float eps = 0.001f) { return std::fabs(a - b) <= eps; }

struct StateResult {
    bool ok = true;       // the module applied the value and its hook ran
    bool inScene = true;  // the game had the effect in this scene (so a visible change is expected)
    std::string text;
};

// What the module reports while value v is applied, over the window s0 (just applied) -> s1 (capture).
StateResult CheckState(Id id, float v, const Snap& s0, const Snap& s1) {
    StateResult r;
    const auto& p = s1.pfx;
    char b[256];
    auto ran = [&](uint32_t before, uint32_t after, const char* what) {
        uint32_t n = after - before;
        if (n == 0) r.ok = false;
        std::snprintf(b, sizeof b, "%s hook ran %u x", what, n);
        return std::string(b);
    };
    switch (id) {
        case Id::FilmGrain:
            r.ok = Near(p.grain, v / 100);
            std::snprintf(b, sizeof b, "grain %.2f applied, drawn %u x", p.grain, p.grainDraws - s0.pfx.grainDraws);
            r.text = b;
            if (v > 0 && p.grainDraws == s0.pfx.grainDraws) r.ok = false;
            if (v == 0 && p.grainDraws != s0.pfx.grainDraws) r.ok = false;
            break;
        case Id::Sharpen:
            r.ok = Near(p.sharpen, v / 100);
            std::snprintf(b, sizeof b, "sharpen %.2f applied, ran %u x (%s)", p.sharpen, p.sharpenRuns - s0.pfx.sharpenRuns,
                          p.sharpenBeforeHud ? "before the HUD" : "at Present");
            r.text = b;
            if (v > 0 && p.sharpenRuns == s0.pfx.sharpenRuns) r.ok = false;
            if (v == 0 && p.sharpenRuns != s0.pfx.sharpenRuns) r.ok = false;
            break;
        case Id::DepthOfField:
            r.text = ran(s0.pfx.dofHits, p.dofHits, "DoF");
            r.ok &= Near(p.dof, v);
            r.inScene = p.lastGameMaxBlur > 0.001f;
            std::snprintf(b, sizeof b, ", x%.2f applied, game MaxBlur %.3f", p.dof, p.lastGameMaxBlur);
            r.text += b;
            break;
        case Id::Bloom:
            r.text = ran(s0.pfx.bloomHits, p.bloomHits, "bloom");
            r.ok &= Near(p.bloom, v);
            r.inScene = p.lastGameBloom > 0.001f;
            std::snprintf(b, sizeof b, ", x%.2f applied, game bloom scale %.3f", p.bloom, p.lastGameBloom);
            r.text += b;
            break;
        case Id::ColorGrading:
            r.text = ran(s0.pfx.clutHits, p.clutHits, "grading");
            r.ok &= p.clut == (v != 0);
            r.inScene = p.clutGameOn != s0.pfx.clutGameOn;
            std::snprintf(b, sizeof b, ", %s applied, game grading bit set %u x", p.clut ? "on" : "off", p.clutGameOn - s0.pfx.clutGameOn);
            r.text += b;
            break;
        case Id::GodRays:
            r.text = ran(s0.pfx.godRayHits, p.godRayHits, "god-ray");
            r.ok &= p.godRays == (v != 0);
            r.inScene = p.godRayGameOn != s0.pfx.godRayGameOn;
            std::snprintf(b, sizeof b, ", %s applied, game god-ray bit set %u x", p.godRays ? "on" : "off", p.godRayGameOn - s0.pfx.godRayGameOn);
            r.text += b;
            break;
        case Id::HeatHaze:
            r.text = ran(s0.pfx.hazeHits, p.hazeHits, "distortion");
            r.ok &= p.heatHaze == (v != 0);
            r.inScene = p.hazeGameOn != s0.pfx.hazeGameOn;
            std::snprintf(b, sizeof b, ", %s applied, game distortion bit set %u x", p.heatHaze ? "on" : "off", p.hazeGameOn - s0.pfx.hazeGameOn);
            r.text += b;
            break;
        case Id::StableLights: {
            uint32_t subs = s1.lf.submissions - s0.lf.submissions, faded = s1.lf.faded - s0.lf.faded;
            r.ok = s1.lf.hooked && s1.lf.enabled == (v != 0) && subs > 0;
            r.inScene = faded > 0;
            std::snprintf(b, sizeof b, "stable lights %s applied, %u light submissions, game faded %u of them", s1.lf.enabled ? "on" : "off",
                          subs, faded);
            r.text = b;
            break;
        }
        case Id::DrawDistance: {
            const auto& d = s1.dd;
            uint32_t cull = d.cullHits - s0.dd.cullHits, lod = d.lodHits - s0.dd.lodHits;
            r.ok = Near(d.scale, v) && (!d.fadeHooked || Near(d.fadeSeen, d.fadeBase * v, 0.01f)) && (!d.cullHooked || cull > 0) &&
                   d.fadeHooked && d.cullHooked;
            r.inScene = false;  // whether anything sits at the fade / cull edge is unknown: an image change is a bonus
            std::snprintf(b, sizeof b, "x%.2f applied, engine fade modifier %.3f (game %.2f), cull check ran %u x, character LOD %u x%s",
                          d.scale, d.fadeSeen, d.fadeBase, cull, lod, d.fadeHooked && d.cullHooked ? "" : " (a hook is missing)");
            r.text = b;
            break;
        }
        case Id::MaxFps:
            r.ok = Near(static_cast<float>(fixes::framelimiter::GameplayCap()), v < 15 && v > 0 ? 15 : v);
            std::snprintf(b, sizeof b, "cap in use %g", fixes::framelimiter::GameplayCap());
            r.text = b;
            break;
    }
    return r;
}

// Module state back at the user's values after a restore.
bool StateAtOriginal(Id id, float orig) {
    auto p = fixes::postfx::GetTestState();
    switch (id) {
        case Id::FilmGrain: return Near(p.grain, std::clamp(orig, 0.0f, 100.0f) / 100);
        case Id::Sharpen: return Near(p.sharpen, std::clamp(orig, 0.0f, 100.0f) / 100);
        case Id::DepthOfField: return Near(p.dof, std::clamp(orig, 0.0f, 2.0f));
        case Id::Bloom: return Near(p.bloom, std::clamp(orig, 0.0f, 3.0f));
        case Id::ColorGrading: return p.clut == (orig != 0);
        case Id::GodRays: return p.godRays == (orig != 0);
        case Id::HeatHaze: return p.heatHaze == (orig != 0);
        case Id::StableLights: return fixes::lightfade::GetTestState().enabled == (orig != 0);
        case Id::DrawDistance: return Near(fixes::drawdistance::GetTestState().scale, std::clamp(orig, 0.5f, 3.0f));
        case Id::MaxFps: {
            float want = orig <= 0 ? 0 : std::max(orig, 15.0f);
            return Near(static_cast<float>(fixes::framelimiter::GameplayCap()), want);
        }
    }
    return false;
}

// ---- report

std::vector<std::string> g_report;
int g_pass = 0, g_fail = 0, g_stateOnly = 0, g_warn = 0;

void Report(const char* status, const std::string& name, const std::string& text) {
    if (!std::strcmp(status, "PASS")) ++g_pass;
    else if (!std::strcmp(status, "FAIL")) ++g_fail;
    else if (!std::strcmp(status, "STATE-ONLY")) ++g_stateOnly;
    else if (!std::strcmp(status, "WARN")) ++g_warn;
    char head[96];
    std::snprintf(head, sizeof head, "%-10s %-28s ", status, name.c_str());
    g_report.push_back(head + text);
    logger::Info("GfxTest: {}", g_report.back());
}

void Note(const std::string& text) {
    g_report.push_back("           " + text);
    logger::Info("GfxTest: {}", text);
}

// ---- run state (render thread)

struct Case {
    const Target* t;
    float value, original;
    std::string name;  // "PostFX.Bloom = 0"
    std::string file;  // capture name
};

enum class Phase { WaitGameplay, Baseline, Cases, Finish, Done };
Phase g_phase = Phase::WaitGameplay;
timing::Sustain g_gameplay;
double g_lastPresent = 0, g_runStart = 0;
double g_waitLeft = 0;
bool g_interrupted = false;
int g_interruptions = 0;
int g_sub = 0;
size_t g_case = 0;
std::vector<Case> g_cases;
Capture g_base, g_value;
std::vector<Capture> g_baselines;
float g_noise = 0, g_hfNoise = 0;
Snap g_s0, g_s1;
std::vector<double> g_intervals;
FrameStats g_baseFps;
std::string g_abort;
FILETIME g_iniTime{};
ULONGLONG g_iniSize = 0;

bool IniStamp(FILETIME& t, ULONGLONG& size) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW((g_dir + L"DS2Fix.ini").c_str(), GetFileExInfoStandard, &a)) return false;
    t = a.ftLastWriteTime;
    size = (static_cast<ULONGLONG>(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
    return true;
}

void BuildCases() {
    int n = 1;
    for (auto& t : kTargets) {
        float orig = Original(t);
        for (float v : t.values) {
            if (Near(v, orig)) continue;  // the user's own value: nothing would change
            Case c{&t, v, orig, Narrow(t.section) + "." + Narrow(t.key) + " = " + Fmt(v), {}};
            char f[96];
            std::snprintf(f, sizeof f, "%02d_%s_%s", n++, Narrow(t.key).c_str(), Fmt(v).c_str());
            c.file = f;
            g_cases.push_back(std::move(c));
        }
    }
}

float HfChange(const Capture& a, const Capture& b) {
    float ha = HighFreq(a.crop), hb = HighFreq(b.crop);
    return ha > 0 ? hb / ha - 1.0f : 0.0f;
}

// Whether `cap` shows the change, and whether `rest` is back at the baseline. Fine-detail settings (grain, sharpen)
// are judged on the native-resolution crop, the rest on the whole frame (downscaled).
struct ImageResult {
    bool visible, restored;
    std::string text;
};

ImageResult CompareImages(Id id, const Capture& base, const Capture& cap, const Capture& rest) {
    ImageResult r{};
    Diff dv = Compare(base.thumb, cap.thumb), dr = Compare(base.thumb, rest.thumb);
    Stats sb = Measure(base.thumb), sv = Measure(cap.thumb);
    float hv = HfChange(base, cap), hr = HfChange(base, rest);
    char b[320];
    std::snprintf(b, sizeof b,
                  "image: diff %.2f (noise %.2f), %.1f%% px changed, luma %.1f -> %.1f, RGB %.0f/%.0f/%.0f -> %.0f/%.0f/%.0f, "
                  "detail %+.1f%% (noise %.1f%%); restored diff %.2f, detail %+.1f%%",
                  dv.meanAbs, g_noise, dv.changedPct, sb.luma, sv.luma, sb.r, sb.g, sb.b, sv.r, sv.g, sv.b, hv * 100,
                  g_hfNoise * 100, dr.meanAbs, hr * 100);
    r.text = b;
    if (id == Id::FilmGrain || id == Id::Sharpen) {
        float need = std::max(0.08f, g_hfNoise * 3);
        r.visible = std::fabs(hv) > need;
        r.restored = std::fabs(hr) <= std::max(0.05f, g_hfNoise * 2 + 0.03f) && Restored(dr.meanAbs, g_noise, 0.5f);
    } else {
        r.visible = Changed(dv.meanAbs, g_noise, 0.75f);
        r.restored = Restored(dr.meanAbs, g_noise, 0.5f);
    }
    return r;
}

void Evaluate(const Case& c, const Capture& rest) {
    Id id = c.t->id;
    StateResult st = CheckState(id, c.value, g_s0, g_s1);
    bool back = StateAtOriginal(id, c.original);
    if (!g_value.ok() || !rest.ok()) {
        Report("FAIL", c.name, "capture: " + (g_value.ok() ? rest.error : g_value.error) + "; state: " + st.text);
        return;
    }
    ImageResult im = CompareImages(id, g_base, g_value, rest);
    std::string text = im.text + "; state: " + st.text + (back ? "" : "; module NOT back at the user's value");
    SaveBmp(g_value.thumb, c.file);
    if (id == Id::FilmGrain || id == Id::Sharpen) SaveBmp(g_value.crop, c.file + "_crop");
    if (!im.restored) SaveBmp(rest.thumb, c.file + "_restored");

    const char* status;
    if (!st.ok || !back) status = "FAIL";
    else if (!im.restored) status = "FAIL", text += "; picture did not return to the baseline";
    else if (im.visible) status = "PASS";
    else if (id == Id::FilmGrain || id == Id::Sharpen) status = "FAIL", text += "; no visible change";
    else if (id == Id::StableLights || id == Id::DrawDistance) status = "STATE-ONLY", text += "; no visible change from a still camera";
    else if (!st.inScene) status = "STATE-ONLY", text += "; effect not in this scene";
    else status = "WARN", text += "; effect active in the scene but no visible change";
    Report(status, c.name, text);
}

void EvaluateFps(const Case& c) {
    FrameStats f = Frames(g_intervals);
    StateResult st = CheckState(Id::MaxFps, c.value, g_s0, g_s1);
    bool back = StateAtOriginal(Id::MaxFps, c.original);
    char b[256];
    std::snprintf(b, sizeof b, "frames: %d, mean %.1f fps (%.2f ms), min %.2f ms, max %.2f ms, 99th %.2f ms (baseline %.1f fps); state: %s%s",
                  f.frames, f.meanFps, f.meanMs, f.minMs, f.maxMs, f.p99Ms, g_baseFps.meanFps, st.text.c_str(),
                  back ? "" : "; cap NOT back at the user's value");
    if (!st.ok || !back || f.frames < 10) {
        Report("FAIL", c.name, b);
    } else if (c.value > 0) {
        if (HoldsCap(f.meanFps, c.value)) Report("PASS", c.name, b);
        else if (f.meanFps < c.value * 0.95 && g_baseFps.meanFps < c.value * 0.95)
            Report("STATE-ONLY", c.name, std::string(b) + "; the game runs below this cap anyway");
        else Report("FAIL", c.name, std::string(b) + "; mean fps not within 5% of the cap");
    } else {
        // Uncapped: the frame rate must be free to go above the caps tested before.
        if (f.meanFps > 50) Report("PASS", c.name, std::string(b) + "; runs above the tested caps");
        else Report("STATE-ONLY", c.name, std::string(b) + "; the game can't run much faster here (GPU or vsync)");
    }
}

// Restart-only and always-on parts: checked from their state once.
void StateChecks(IDirect3DDevice9* dev) {
    char b[320];
    {
        auto s = fixes::shadows::GetTestState();
        int expected = s.configured;
        if (expected > 0)
            while (expected > 256 && expected * 2 > s.maxTexture) expected /= 2;
        else
            expected = s.gameSize;
        bool ok = s.hooked && s.timesComputed > 0 && s.usedSize == expected;
        std::snprintf(b, sizeof b,
                      "setting %s; renderer set up shadow maps %d x, game picked %d, using %d (sun atlas %d, point lights %d), "
                      "max texture %d. Restart-only: tools/gfxtest.ps1 -ShadowSweep checks the other sizes",
                      s.configured ? std::to_string(s.configured).c_str() : "Game", s.timesComputed, s.gameSize, s.usedSize,
                      s.usedSize * 2, s.usedSize / 2, s.maxTexture);
        Report(ok ? "STATE-ONLY" : "FAIL", "Shadows.Resolution", b);
    }
    if (g_shadowsOnly) return;
    {
        bool want = config::GetBool(L"Borderless", L"Enabled", true);
        HWND w = fixes::borderless::Window();
        bool windowed = false, swapOk = false;
        IDirect3DSwapChain9* sc = nullptr;
        if (SUCCEEDED(dev->GetSwapChain(0, &sc)) && sc) {
            D3DPRESENT_PARAMETERS pp{};
            if (SUCCEEDED(sc->GetPresentParameters(&pp))) {
                swapOk = true;
                windowed = pp.Windowed != FALSE;
            }
            sc->Release();
        }
        bool ok;
        if (want) {
            RECT wr{}, mr{};
            LONG style = w ? GetWindowLongW(w, GWL_STYLE) : 0;
            if (w) GetWindowRect(w, &wr);
            MONITORINFO mi{sizeof mi};
            if (w && GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTOPRIMARY), &mi)) mr = mi.rcMonitor;
            bool covers = EqualRect(&wr, &mr) != FALSE;
            bool frameless = !(style & (WS_CAPTION | WS_THICKFRAME));
            ok = w && swapOk && windowed && covers && frameless;
            std::snprintf(b, sizeof b, "on: window %s, %s, %ldx%ld %s the monitor (%ldx%ld), D3D9 device %s. Restart-only, not toggled",
                          w ? "found" : "MISSING", frameless ? "no frame" : "HAS A FRAME", wr.right - wr.left, wr.bottom - wr.top,
                          covers ? "covering" : "NOT covering", mr.right - mr.left, mr.bottom - mr.top,
                          windowed ? "windowed" : "EXCLUSIVE FULLSCREEN");
        } else {
            ok = w == nullptr;
            std::snprintf(b, sizeof b, "off: no borderless window (%s), D3D9 device %s. Restart-only, not toggled", w ? "but one exists" : "ok",
                          windowed ? "windowed" : "fullscreen");
        }
        Report(ok ? "STATE-ONLY" : "FAIL", "Borderless.Enabled", b);
    }
    {
        auto t = fixes::gametiming::GetTestState();
        // Timer resolution: Sleep(1) takes ~1-2 ms at 1 ms resolution, ~15.6 ms at the Windows default.
        double t0 = timing::Seconds();
        for (int i = 0; i < 10; ++i) Sleep(1);
        double sleepMs = (timing::Seconds() - t0) * 100.0;
        bool ok = t.hooked && t.slices > 0 && sleepMs < 3.0;
        std::snprintf(b, sizeof b,
                      "always on: streaming slice hooked %s, %u slices so far (%u shortened), frame work %.2f ms; Sleep(1) = %.2f ms "
                      "(timer resolution %s)",
                      t.hooked ? "yes" : "NO", t.slices, t.shortened, t.workMs, sleepMs, sleepMs < 3.0 ? "1 ms" : "NOT 1 ms");
        Report(ok ? "STATE-ONLY" : "FAIL", "GameTiming (high fps)", b);
    }
}

void WriteReport() {
    std::string text = "DS2Fix graphics self-test\n";
    char b[256];
    std::snprintf(b, sizeof b, "Result: %s - %d PASS, %d STATE-ONLY, %d WARN, %d FAIL\n", g_fail ? "FAIL" : "PASS", g_pass, g_stateOnly,
                  g_warn, g_fail);
    text += b;
    text +=
        "PASS = the picture (or frame rate) changed as expected and came back; STATE-ONLY = only the module state could be\n"
        "checked (effect not visible from a still camera, not in this scene, or restart-only); WARN = state fine and the effect\n"
        "is in the scene, but no visible change. Captures: DS2Fix_gfxtest\\*.bmp (00_baseline = before any change).\n\n";
    for (auto& l : g_report) text += l + "\n";
    std::ofstream(g_dir + L"DS2Fix_gfxtest.txt", std::ios::binary) << text;
}

void Finish() {
    bool restored = RestoreAll();
    bool allBack = true;
    for (auto& t : kTargets)
        if (Find(t.section, t.key)) allBack &= StateAtOriginal(t.id, Original(t));
    FILETIME ft{};
    ULONGLONG size = 0;
    bool stamp = IniStamp(ft, size);
    bool iniSame = stamp && CompareFileTime(&ft, &g_iniTime) == 0 && size == g_iniSize;
    Report(restored && allBack && iniSame ? "PASS" : "FAIL", "Restore",
           std::string(allBack ? "every module back at the DS2Fix.ini values" : "a module is NOT back at its DS2Fix.ini value") +
               (restored ? "" : ", exception in a reload") + (iniSame ? ", DS2Fix.ini untouched" : ", DS2Fix.ini CHANGED during the test"));
    if (!g_abort.empty()) Report("FAIL", "Run", "aborted: " + g_abort);
    WriteReport();
    logger::Info("GfxTest: done - {} - {} PASS, {} STATE-ONLY, {} WARN, {} FAIL in {:.0f} s -> DS2Fix_gfxtest.txt", g_fail ? "FAIL" : "PASS",
                 g_pass, g_stateOnly, g_warn, g_fail, timing::Seconds() - g_runStart);
    g_phase = Phase::Done;
}

void Start() {
    g_runStart = timing::Seconds();
    DeleteFileW(g_flag.c_str());  // runs once, also if the game dies during the run
    CreateDirectoryW(g_outDir.c_str(), nullptr);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((g_outDir + L"*.bmp").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do DeleteFileW((g_outDir + fd.cFileName).c_str());
        while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    IniStamp(g_iniTime, g_iniSize);
    if (!g_shadowsOnly) BuildCases();
    logger::Info("GfxTest: start, {} value(s) to test{}", g_cases.size(), g_shadowsOnly ? " (shadow map state only)" : "");
}

// Gameplay time: waits only count while the player is in gameplay. A menu, pause or cutscene mid-case interrupts it.
bool Wait(double dt) {
    if (!fixes::gamestate::InGameplay()) {
        if (!g_interrupted) g_gameplay.Reset();
        g_interrupted = true;
        return false;
    }
    g_waitLeft -= dt;
    return g_waitLeft <= 0;
}

void Tick(IDirect3DDevice9* dev) {
    double now = timing::Seconds();
    double dt = g_lastPresent > 0 ? now - g_lastPresent : 0;
    g_lastPresent = now;

    if (g_phase == Phase::WaitGameplay) {
        if (g_gameplay.Update(fixes::gamestate::InGameplay(), now, 60, kStartGameplaySec)) {
            Start();
            g_phase = Phase::Baseline;
            g_sub = 0;
            g_waitLeft = 0;
            g_intervals.clear();
        }
        return;
    }
    if (g_phase == Phase::Done) return;
    if (g_phase != Phase::Finish && now - g_runStart > kTimeoutSec) {
        g_abort = "took longer than 300 s";
        g_phase = Phase::Finish;
    }

    // An interruption (menu, pause, cutscene): put the user's values back, wait for gameplay to settle again, take a
    // fresh baseline and redo the current case.
    if (g_interrupted && g_phase != Phase::Finish) {
        if (!fixes::gamestate::InGameplay()) {
            g_gameplay.Reset();
            return;
        }
        if (!g_gameplay.Update(true, now, 30, 2.0)) return;
        g_interrupted = false;
        if (++g_interruptions > kMaxInterruptions) {
            g_abort = "gameplay interrupted too often (menus, pause or cutscenes)";
            g_phase = Phase::Finish;
        } else {
            RestoreAll();
            Note("interrupted (not in gameplay: " + std::string(fixes::gamestate::Reason()) + "), case restarted");
            g_base = Grab(dev);
            g_sub = 0;
        }
        return;
    }

    switch (g_phase) {
        case Phase::Baseline:
            // Three frames 0.7 s apart: the noise floor. The frame rate is measured meanwhile, at the user's settings.
            if (fixes::gamestate::InGameplay() && dt > 0) g_intervals.push_back(dt);
            if (!Wait(dt)) return;
            g_baselines.push_back(Grab(dev));
            g_waitLeft = kSettleSec;
            if (!g_baselines.back().ok()) {
                g_abort = "back buffer capture: " + g_baselines.back().error;
                g_phase = Phase::Finish;
                return;
            }
            if (g_baselines.size() < 3) return;
            {
                auto& b = g_baselines;
                g_noise = std::max(Compare(b[0].thumb, b[1].thumb).meanAbs, Compare(b[1].thumb, b[2].thumb).meanAbs);
                g_hfNoise = std::max(std::fabs(HfChange(b[0], b[1])), std::fabs(HfChange(b[1], b[2])));
                g_base = b[2];
                g_baseFps = Frames(g_intervals);
                SaveBmp(g_base.thumb, "00_baseline");
                SaveBmp(g_base.crop, "00_baseline_crop");
                char t[200];
                std::snprintf(t, sizeof t, "baseline: %dx%d capture, noise floor diff %.2f, detail %.1f%%, %.1f fps at the user's settings",
                              g_base.thumb.w, g_base.thumb.h, g_noise, g_hfNoise * 100, g_baseFps.meanFps);
                Note(t);
                if (g_noise > 4.0f) Note("the scene is not still (noise floor > 4): image verdicts are unreliable");
            }
            StateChecks(dev);
            g_phase = g_cases.empty() ? Phase::Finish : Phase::Cases;
            g_case = 0;
            g_sub = 0;
            return;

        case Phase::Cases: {
            const Case& c = g_cases[g_case];
            bool fps = c.t->id == Id::MaxFps;
            switch (g_sub) {
                case 0:
                    g_s0 = TakeSnap();
                    if (!Apply(*c.t, c.value)) {
                        Report("FAIL", c.name, "exception while applying the value");
                        g_abort = "exception in " + c.name;
                        g_phase = Phase::Finish;
                        return;
                    }
                    g_waitLeft = fps ? kFpsSettleSec : kSettleSec;
                    g_intervals.clear();
                    g_sub = 1;
                    return;
                case 1:
                    if (!Wait(dt)) return;
                    if (fps) {
                        g_waitLeft = kFpsMeasureSec;
                        g_sub = 2;
                        return;
                    }
                    g_value = Grab(dev);
                    g_s1 = TakeSnap();
                    RestoreAll();
                    g_waitLeft = kSettleSec;
                    g_sub = 3;
                    return;
                case 2:  // frame rate under the cap
                    if (fixes::gamestate::InGameplay() && dt > 0) g_intervals.push_back(dt);
                    if (!Wait(dt)) return;
                    g_s1 = TakeSnap();
                    RestoreAll();
                    EvaluateFps(c);
                    g_waitLeft = kFpsSettleSec;
                    g_sub = 4;
                    return;
                case 3: {
                    if (!Wait(dt)) return;
                    Capture rest = Grab(dev);
                    Evaluate(c, rest);
                    if (rest.ok()) g_base = std::move(rest);  // the restored frame is the next case's baseline
                    g_sub = 5;
                    return;
                }
                case 4:  // settle after a frame-rate case before the next capture
                    if (!Wait(dt)) return;
                    g_base = Grab(dev);
                    g_sub = 5;
                    return;
                default:
                    g_sub = 0;
                    if (++g_case >= g_cases.size()) g_phase = Phase::Finish;
                    return;
            }
        }
        case Phase::Finish:
            Finish();
            return;
        default:
            return;
    }
}

void OnPresent(IDirect3DDevice9* dev) {
    if (dev && g_phase != Phase::Done) Tick(dev);
}
}  // namespace

void Install(const std::wstring& gameDir) {
    g_dir = gameDir;
    g_flag = gameDir + L"DS2Fix_gfxtest";
    if (GetFileAttributesW(g_flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;  // normal play: nothing registered
    g_outDir = gameDir + L"DS2Fix_gfxtest\\";
    char buf[64]{};
    if (FILE* f = _wfopen(g_flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    g_shadowsOnly = std::strstr(buf, "shadows") != nullptr;
    d3d9hook::AddListener(&OnPresent, nullptr);
    logger::Info("GfxTest: DS2Fix_gfxtest found, the graphics self-test runs once in gameplay{}",
                 g_shadowsOnly ? " (shadow map state only)" : "");
}
}  // namespace gfxtest
