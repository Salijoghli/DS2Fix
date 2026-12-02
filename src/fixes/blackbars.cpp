// Black bars (letterbox) when locked on and in cutscenes.
//
// The game has no option for them. They are not a HUD movie and not a narrower viewport: the gameplay camera
// (StateCamera, World +0x1D8) keeps two bar sets and draws them itself as two black rectangles over the finished
// 3D picture, in its overlay draw after the scene (addresses and layout in patches.h, kBarsDrawCinematic):
//   cinematic (+0x70)  switched on by in-engine scenes whose director has ShowBars (DSCinematic start 0x14030C7F4,
//                      off at the end 0x14030C92C) and by the scene camera of scripted animations whose desc has
//                      ShowCinematicBars (AnimCameraState: finishers, some interactions; on 0x140241FA0, off
//                      0x140242314). Size 1.0, slides in at 1.5 per second. The flag is also what the script function
//                      isPlayingCinematic reads (0x1401443B8), so DS2Fix never touches it.
//   lock-on (+0x84)    switched on when the lock-on camera starts (FocusCameraState / ForcedFocusCameraState,
//                      0x140215E10) and off when it ends (0x140216594). Size 0.4, slides in at 4-5 per second.
// Each frame StateCamera::Update moves each amount toward its flag; the draw computes the bar height from the viewport
// (blackbarslogic::BarHeight: a 2.35:1 crop, 16:9 on screens narrower than 1.7:1, none on ultrawide), keeps it in the
// set (+0x10) and draws the rectangles with alpha = amount. The camera's projection, FOV and viewport don't depend on
// the bars, so the picture under them is always fully rendered; scenes were framed for the crop, so with the bars off a
// shot can show a little more at the top and bottom than intended.
// The only other reader of a bar height is the lock-on camera's "target on screen" check (0x140290710, through the
// lock-on set's +0x10), which keeps targets out from under the bars.
//
// Removal: a mid hook on each of the two draw calls' set-up skips that call when its setting is on, and sets the kept
// bar height to 0, so that check uses the whole screen as it is now seen. Everything else (flags, amounts, timing,
// isPlayingCinematic, HUD hiding in scenes) stays the game's. Pre-rendered Bink videos have their bars in the video
// itself; they are left as they are.

#include "fixes/blackbars.h"

#include <windows.h>
#include <atomic>

#include <safetyhook.hpp>

#include "blackbarslogic.h"
#include "config.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::blackbars {
namespace {
using blackbarslogic::Kind;

constexpr int kSetOffset[2] = {0x70, 0x84};  // camera: cinematic / lock-on bar set
constexpr int kAmount = 0x4, kSize = 0x8, kHeight = 0x10;
constexpr int kViewW = 0x64, kViewH = 0x68;  // camera: viewport size (ints)
const wchar_t* const kKey[2] = {L"NoCutsceneBars", L"NoLockOnBars"};
const char* const kWhat[2] = {"cutscene", "lock-on"};

SafetyHookMid g_hook[2];
uintptr_t g_skipTo[2] = {};
std::atomic<bool> g_hide[2] = {false, false};
std::atomic<int> g_override{-1};
std::atomic<bool> g_logged[2] = {false, false};

// Probe state (written by the draw, read by test::Get on the game thread).
std::atomic<uintptr_t> g_cam{0};
std::atomic<uint64_t> g_draws{0};
std::atomic<uint32_t> g_drawn[2] = {0, 0}, g_hidden[2] = {0, 0};

bool HideNow(int kind) {
    int o = g_override.load(std::memory_order_relaxed);
    if (o >= 0) return o == 1;
    return blackbarslogic::Hide(static_cast<Kind>(kind), g_hide[0].load(std::memory_order_relaxed),
                                g_hide[1].load(std::memory_order_relaxed));
}

void OnDraw(SafetyHookContext& ctx, int kind) {
    uintptr_t cam = ctx.rsi;
    if (!cam) return;
    auto* set = reinterpret_cast<uint8_t*>(cam + kSetOffset[kind]);
    if (kind == 0) {
        g_cam.store(cam, std::memory_order_relaxed);
        g_draws.fetch_add(1, std::memory_order_relaxed);
    }
    bool shown = *reinterpret_cast<const float*>(set + kAmount) > 0.0001f;  // the game's own test
    bool hide = HideNow(kind);
    if (shown) (hide ? g_hidden[kind] : g_drawn[kind]).fetch_add(1, std::memory_order_relaxed);
    if (!hide) return;
    *reinterpret_cast<float*>(set + kHeight) = 0.f;  // no bar for the lock-on camera's on-screen check either
    ctx.rip = g_skipTo[kind];
    if (shown && !g_logged[kind].exchange(true))
        logger::Info("BlackBars: {} black bars hidden ([Camera] {} = 1); first time this session", kWhat[kind],
                     kind == 0 ? "NoCutsceneBars" : "NoLockOnBars");
}

void OnDrawCinematic(SafetyHookContext& ctx) { OnDraw(ctx, 0); }
void OnDrawFocus(SafetyHookContext& ctx) { OnDraw(ctx, 1); }

void LoadSettings() {
    for (int k = 0; k < 2; ++k) g_hide[k] = config::GetBool(L"Camera", kKey[k], false);
}

bool ReadSet(uintptr_t cam, int kind, test::Bars& b) {
    __try {
        const uint8_t* set = reinterpret_cast<const uint8_t*>(cam + kSetOffset[kind]);
        b.on = set[0] != 0;
        b.amount = *reinterpret_cast<const float*>(set + kAmount);
        b.size = *reinterpret_cast<const float*>(set + kSize);
        b.height = *reinterpret_cast<const float*>(set + kHeight);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadView(uintptr_t cam, int& w, int& h) {
    __try {
        w = *reinterpret_cast<const int*>(cam + kViewW);
        h = *reinterpret_cast<const int*>(cam + kViewH);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteFlag(uintptr_t cam, int kind, bool on) {
    __try {
        *reinterpret_cast<uint8_t*>(cam + kSetOffset[kind]) = on ? 1 : 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace

void Reload() {
    LoadSettings();
    logger::Info("BlackBars: lock-on bars {}, cutscene bars {}", g_hide[1].load() ? "hidden" : "as in the game",
                 g_hide[0].load() ? "hidden" : "as in the game");
}

void Install() {
    // Always hooked (pass-through while off) so the menus can switch it live.
    LoadSettings();
    const PatchSpec* spec[2] = {&patches::kBarsDrawCinematic, &patches::kBarsDrawFocus};
    void (*fn[2])(SafetyHookContext&) = {OnDrawCinematic, OnDrawFocus};
    int ok = 0;
    for (int k = 0; k < 2; ++k) {
        uintptr_t at = memory::Resolve(*spec[k]);
        if (!at) continue;
        g_skipTo[k] = at + spec[k]->skipOffset;
        g_hook[k] = safetyhook::create_mid(reinterpret_cast<void*>(at), fn[k]);
        if (g_hook[k]) ++ok;
    }
    if (ok < 2) {
        g_hook[0] = {};
        g_hook[1] = {};
        logger::Write("BlackBars: NOT applied (the camera's bar draw not found), black bars unchanged");
        return;
    }
    logger::Info("BlackBars: hooked the camera's bar draw; lock-on bars {}, cutscene bars {}",
                 g_hide[1].load() ? "hidden" : "as in the game", g_hide[0].load() ? "hidden" : "as in the game");
}

namespace test {
bool Get(State& out) {
    out = {};
    out.hooked = g_hook[0] && g_hook[1];
    out.camera = g_cam.load(std::memory_order_relaxed);
    out.draws = g_draws.load(std::memory_order_relaxed);
    for (int k = 0; k < 2; ++k) {
        out.bars[k].drawn = g_drawn[k].load(std::memory_order_relaxed);
        out.bars[k].hidden = g_hidden[k].load(std::memory_order_relaxed);
    }
    if (!out.camera || !ReadView(out.camera, out.w, out.h)) return false;
    for (int k = 0; k < 2; ++k)
        if (!ReadSet(out.camera, k, out.bars[k])) return false;
    return true;
}

void SetOverride(int mode) { g_override = mode < 0 ? -1 : (mode ? 1 : 0); }

bool SetFlag(int kind, bool on) {
    uintptr_t cam = g_cam.load(std::memory_order_relaxed);
    return cam && kind >= 0 && kind < 2 && WriteFlag(cam, kind, on);
}
}  // namespace test
}  // namespace fixes::blackbars
