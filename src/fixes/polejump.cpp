// Pole jump help (docs/development.md "Pole jump help"; decision in src/polejumplogic.h, unit tested).
//
// The game (Steam v1.0 exe): on a pole (vertical pillar / chain, Traversal PoleClimb) the only jump off is
// `--(OnPoleClimb)-(JumpBack)`: DirectionalStickConditional direction 5 (the controller's stick quadrant at its input
// state +0x110 == 3, the stick's camera-relative direction behind Death, i.e. away from the pole; stick past 0.75) +
// Jump. The pole update (patches::kPoleStick, 0x140653230) reads the raw stick from the character's copy of the state
// (+0xA00 x, +0xA04 y) in the same frame: vertical over 0.5 starts a climb, sideways over 0.9 a move around the pole
// (and sets the side jumps' byte +0x105); with the camera along the chain "away from the pole" is stick up, so stick
// away + Jump climbs. Jump with the stick at rest matches no transition.
//
// DS2Fix, two hooks:
//   - the player controller's update right after its input map built this frame's controller state (patches::
//     kPoleInputBuilt, 0x1402D43DE; state at [rbp-0x70], the camera basis the stick was turned into a world direction
//     with at [rbp-0x90] (right) / [rbp-0x80] (forward), Death [rsi+0x10], his facing at +0x510, the previous state
//     [rsi+0x40]): polejumplogic::Step. With B on, a Jump press with the stick at rest writes a full stick pointing
//     behind Death (x * right + y * forward = -facing) and quadrant 3 into the state for as long as Jump is held
//     (at most 0.25 s), so the game's own JumpBack fires. With the stick at rest the game skips its camera basis (the
//     dead zone branch at 0x1402D3F4E jumps past it and sets quadrant 4 = none), so the fed stick is turned with the
//     rendered camera's horizontal axes (camera::RenderedAxes).
//   - the pole update right after it loaded the stick (patches::kPoleStick, 0x140653317; xmm1 = x, xmm11 = y,
//     rbx = character): in a frame Step marked (a Jump press at most 0.25 s old, quadrant 3), y reads as 0 (no climb);
//     x too only for B's fed stick. A real sideways stick keeps x: it leans (|x| > 0.9) and the lean's own Jump move,
//     the wall run off a pole beside a wall, wins (v0.7.2 zeroed x as well and that wall run never came).
// "On a pole" = the pole update ran for the player in the previous frame. Keyboard and controller alike (both fill
// the same controller state). F2 Dev > Testing: "Pole jump: stick away + Jump jumps" (A), "Pole jump: Jump alone
// jumps off" (B); on by default, not saved, dropped once confirmed.
#include "fixes/polejump.h"

#include <windows.h>
#include <atomic>
#include <cstdint>

#include <safetyhook.hpp>

#include "fixes/camera.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "polejumplogic.h"
#include "timing.h"

namespace fixes::polejump {
namespace {
namespace pj = polejumplogic;

constexpr int kLocalState = -0x70;  // controller state being built: [rbp-0x70]
constexpr int kCamRight = -0x90;    // [rsp+0x70]: the camera's horizontal right axis (unit), times stick x
constexpr int kCamFwd = -0x80;      // the horizontal axis stick y is turned with (unit); only with the stick off rest
constexpr int kStickX = 0x0, kStickY = 0x4;      // dead-zoned move stick
constexpr int kRawX = 0x8, kRawY = 0xC;          // the map's move stick
constexpr int kStickLen = 0x14;                  // its length, clamped to 1
constexpr int kJumpDown = 0x82;
constexpr int kQuadrant = 0x110;
constexpr int kFacing = 0x510;  // character: facing vector (the controller's heading reference)

SafetyHookMid g_inputHook, g_poleHook;
std::atomic<bool> g_blockOn{true}, g_feedOn{true};
std::atomic<int> g_leadMs{static_cast<int>(polejumplogic::kLead * 1000)};
std::atomic<unsigned> g_presses{0}, g_feeds{0}, g_blocks{0};

// Game thread.
pj::State g_state;
uint64_t g_frame = 0;         // controller updates
uint64_t g_poleFrame = 0;     // g_frame when the pole update last ran for the player
uint64_t g_blockFrame = 0;    // g_frame Step asked to block the climb in
bool g_blockSide = false;     // ... and the sideways stick (B's fed stick)
uintptr_t g_death = 0;
unsigned g_logged = 0;
unsigned g_checked = 0;

template <class T>
bool Read(uintptr_t a, T& out) {
    __try {
        out = *reinterpret_cast<const T*>(a);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadVec(uintptr_t a, float v[3]) { return Read(a, v[0]) && Read(a + 4, v[1]) && Read(a + 8, v[2]); }

void OnInputBuilt(safetyhook::Context& ctx) {
    ++g_frame;
    uintptr_t death = 0, prev = 0;
    if (!Read(ctx.rsi + 0x10, death) || !Read(ctx.rsi + 0x40, prev)) return;
    g_death = death;
    auto* st = reinterpret_cast<uint8_t*>(ctx.rbp + kLocalState);
    pj::In in;
    in.onPole = death && g_poleFrame && g_poleFrame + 1 >= g_frame;
    in.jumpDown = st[kJumpDown] != 0;
    uint8_t pd = 0;
    in.jumpPrevDown = prev && Read(prev + kJumpDown, pd) && pd != 0;
    in.stickX = *reinterpret_cast<float*>(st + kStickX);
    in.stickY = *reinterpret_cast<float*>(st + kStickY);
    in.quadrant = *reinterpret_cast<int*>(st + kQuadrant);
    in.now = timing::Seconds();
    in.helpA = g_blockOn.load(std::memory_order_relaxed);
    in.helpB = g_feedOn.load(std::memory_order_relaxed);
    in.lead = g_leadMs.load(std::memory_order_relaxed) / 1000.0;
    pj::Out o = pj::Step(g_state, in);
    if (o.press) ++g_presses;
    // The game builds its camera basis only for a stick off rest; the fed stick uses the rendered camera's axes:
    // stick x along its horizontal right, stick y along its horizontal back (y = -1 = forward, as the keyboard's W).
    float right[3], back[3];
    bool basis = false;
    {
        float r[3], f[3];
        if (camera::RenderedAxes(r, f)) {
            basis = pj::Horizontal(r, right) && pj::Horizontal(f, back);
            for (float& v : back) v = -v;
        }
    }
    if (o.press && !o.feed && basis && g_checked < 3) {  // the game's own basis this frame, to compare (log)
        float gr[3], gf[3];
        if (ReadVec(ctx.rbp + kCamRight, gr) && ReadVec(ctx.rbp + kCamFwd, gf) && !pj::AtRest(in.stickX, in.stickY)) {
            ++g_checked;
            logger::Info("PoleJump: camera basis: game right ({:.2f}, {:.2f}) y-axis ({:.2f}, {:.2f}); rendered right "
                         "({:.2f}, {:.2f}) back ({:.2f}, {:.2f})", gr[0], gr[1], gf[0], gf[1], right[0], right[1],
                         back[0], back[1]);
        }
    }
    if (o.feed) {
        float facing[3], x = 0, y = 0;
        bool ok = basis && ReadVec(death + kFacing, facing) && pj::AwayStick(facing, right, back, x, y);
        if (ok) {
            *reinterpret_cast<float*>(st + kStickX) = x;
            *reinterpret_cast<float*>(st + kStickY) = y;
            *reinterpret_cast<float*>(st + kRawX) = x;
            *reinterpret_cast<float*>(st + kRawY) = y;
            *reinterpret_cast<float*>(st + kStickLen) = 1.f;
            *reinterpret_cast<int*>(st + kQuadrant) = pj::kAway;
            if (o.press) {
                ++g_feeds;
                if (g_logged++ < 40)
                    logger::Info("PoleJump: Jump with the stick at rest: away stick fed ({:.2f}, {:.2f}), facing "
                                 "({:.2f}, {:.2f}, {:.2f})", x, y, facing[0], facing[1], facing[2]);
            }
        } else {
            if (g_logged++ < 40)
                logger::Info("PoleJump: Jump with the stick at rest: no away stick (camera axes {})", basis ? "ok" : "not seen");
            o.blockClimb = false;
            g_state.feeding = false;
        }
    } else if (o.press && g_logged++ < 40) {
        logger::Info("PoleJump: Jump on the pole: stick ({:.2f}, {:.2f}) quadrant {}, off rest {:.0f} ms{}", in.stickX,
                     in.stickY, in.quadrant, pj::AtRest(in.stickX, in.stickY) ? 0.0 : (in.now - g_state.offAt) * 1000,
                     o.blockClimb ? ": climb blocked (away)" : "");
    }
    if (o.blockClimb) {
        g_blockFrame = g_frame;
        g_blockSide = o.blockSide;
    }
}

// xmm1 = stick x, xmm11 = stick y (just loaded from the character's +0xA00 / +0xA04), rbx = character.
void OnPoleStick(safetyhook::Context& ctx) {
    if (ctx.rbx != g_death || !g_death) return;
    g_poleFrame = g_frame;
    if (g_blockFrame != g_frame || !g_frame) return;
    if (g_blockSide) ctx.xmm1.f32[0] = 0.f;
    ctx.xmm11.f32[0] = 0.f;
    ++g_blocks;
}
}  // namespace

bool BlockEnabled() { return g_blockOn.load(); }
void SetBlockEnabled(bool on) {
    g_logged = 0;  // a switch change (dev polejump=) logs the next presses again
    if (g_blockOn.exchange(on) != on) logger::Info("PoleJump: stick away + Jump {} (F2 Dev)", on ? "jumps (help)" : "as in the game");
}
bool FeedEnabled() { return g_feedOn.load(); }
void SetFeedEnabled(bool on) {
    if (g_feedOn.exchange(on) != on) logger::Info("PoleJump: Jump alone {} (F2 Dev)", on ? "jumps off (help)" : "as in the game");
}
int LeadMs() { return g_leadMs.load(); }
void SetLeadMs(int ms) { g_leadMs.store(ms); }
unsigned Presses() { return g_presses.load(); }
unsigned Feeds() { return g_feeds.load(); }
unsigned Blocks() { return g_blocks.load(); }

void Install() {
    uintptr_t in = memory::Resolve(patches::kPoleInputBuilt);
    uintptr_t pole = memory::Resolve(patches::kPoleStick);
    if (in && pole) {
        g_inputHook = safetyhook::create_mid(reinterpret_cast<void*>(in), &OnInputBuilt);
        if (g_inputHook) g_poleHook = safetyhook::create_mid(reinterpret_cast<void*>(pole), &OnPoleStick);
    }
    if (g_inputHook && g_poleHook)
        logger::Write("PoleJump: pole jump help installed (Jump alone / stick away + Jump jump off poles)");
    else
        logger::Info("PoleJump: NOT installed (controller state {}, pole update {})", static_cast<bool>(g_inputHook),
                     static_cast<bool>(g_poleHook));
}
}  // namespace fixes::polejump
