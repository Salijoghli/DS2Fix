// Turn Death in the inventory with the mouse (drag) or the right stick (a player wish).
//
// The inventory's 3D Death is the CharacterMenu's PaperDoll (see patches::kPaperDollUpdate): a View that draws Death's
// visual into a render target the inventory movie shows as the bitmap "!paperdoll-nopack" (shape 136 at depth 1 of
// _root.m_PageMC, the quad x 490..1002, y 100..612). The game has the turning built in: PaperDoll::update adds the
// active input map's right stick X (keyboard map: the mouse look axis) times the desc's turn speed to the doll's yaw
// (doll+0x1D4, in degrees) and puts the yaw on Death's root node each frame. On PC the CharacterMenu switches that
// input off when it opens (the platform mode is PC), so neither the stick nor the mouse turned Death; letting the game
// read its input again would turn him with every mouse movement (the mouse look axis) and zoom him with the right
// stick's up / down, which DS2Fix already uses to move through the grid (menuscroll). So DS2Fix changes the yaw itself,
// before the game's update applies it:
//   - Mouse: a left button press on the picture that is not on a clickable clip (the item panel and grid,
//     m_ItemSelection; the category list; the stats panel m_Stats; the header backdrop: AS2 hitTest with the shape
//     flag, visible clips only) and not while the item popup is open starts a drag; moving left / right turns Death
//     (dollrotatelogic.h: across the whole picture = one turn, drag right = his front turns right), release ends it.
//     The press itself still reaches the game (nothing clickable is under it). The wheel is left to the grid.
//   - Right stick left / right turns him at the desc's own turn speed (PaperDollDesc +0x58, the console's speed), only
//     while the game's own input stays off (if it were on, the game turns him itself).
// The game makes a new doll each time the inventory opens (createPaperDoll copies PaperDollInitialYaw), so Death faces
// front again then. Only while the inventory grid page is the active window (itemhelp::InventoryOpen) and the DS2Fix
// menu is closed.
//
// Log: one line per doll with the game's values (input on/off, yaw, zoom, the desc's camera distance / height range and
// speeds; the camera framing behind "horns cut at the top", docs/TODO.md), and the first drags.

#include "fixes/dollrotate.h"

#include <windows.h>
#include <xinput.h>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>
#include <safetyhook.hpp>

#include "dollrotatelogic.h"
#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "fixes/itemhelp.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::dollrotate {
namespace {
namespace dl = ::dollrotate;

constexpr int kInputOn = 0x1D0;  // byte: the update reads the input map
constexpr int kYaw = 0x1D4;      // float, radians
constexpr int kZoom = 0x1D8;     // float 0..1
constexpr int kDesc = 0x1E0;     // PaperDollDesc
constexpr int kDescStickSpeed = 0x58;

constexpr const char* kPage = "_root.m_PageMC";
constexpr const char* kPopupVisible = "_root.m_PageMC.m_ItemSelection.m_Inventory.m_SelectionPopup._visible";
// Clickable clips that can lie over the picture (their hit areas, not their boxes).
constexpr const char* kBlockers[] = {"_root.m_PageMC.m_ItemSelection", "_root.m_PageMC.m_CategoryList",
                                     "_root.m_PageMC.m_Stats", "_root.m_PageMC.ds2HeaderBg"};

SafetyHookInline g_updateHook;
std::atomic<bool> g_enabled{true};
std::atomic<DWORD> g_gameThread{0};

// Game thread only.
dl::Drag g_drag;
double g_pendingYaw = 0;   // from the drag, taken by the next doll update
void* g_loggedDoll = nullptr;
int g_dragLogs = 0;

template <class T>
T& Field(void* p, int off) {
    return *reinterpret_cast<T*>(static_cast<char*>(p) + off);
}

bool Active() { return g_enabled.load(std::memory_order_relaxed) && itemhelp::InventoryOpen() && !input::Blocked(); }

bool Visible(void* root, const char* clip) {
    double v = 0;
    return gfx::GetNumber(root, (std::string(clip) + "._visible").c_str(), v) && v != 0;
}

// The pointer (stage coordinates) is on a visible clickable clip.
bool OnClickable(void* root, double x, double y) {
    for (const char* clip : kBlockers) {
        if (!Visible(root, clip)) continue;
        gfx::Value args[3] = {gfx::Value::Number(x), gfx::Value::Number(y), gfx::Value::Bool(true)};
        gfx::Value res;
        bool hit = gfx::InvokeResult(root, (std::string(clip) + ".hitTest").c_str(), args, 3, res) &&
                   (res.type & 0x8F) == 2 && res.b;
        gfx::ReleaseValue(res);
        if (hit) return true;
    }
    return false;
}

void Draw(void* root) {
    if (!Active()) {
        g_drag.Reset();
        g_pendingYaw = 0;
        return;
    }
    if (root != itemhelp::InventoryRoot()) return;
    double px = 0, py = 0, sx = 100, sy = 100, mx = 0, my = 0;
    if (!gfx::GetNumber(root, "_root._xmouse", mx) || !gfx::GetNumber(root, "_root._ymouse", my) ||
        !gfx::GetNumber(root, "_root.m_PageMC._x", px) || !gfx::GetNumber(root, "_root.m_PageMC._y", py) ||
        !gfx::GetNumber(root, "_root.m_PageMC._xscale", sx) || !gfx::GetNumber(root, "_root.m_PageMC._yscale", sy))
        return;
    int button = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;  // the primary button
    bool down = input::KeyDown(button);
    double dx = g_drag.Step(down, mx, [&] {
        if (!dl::Inside(dl::PictureRect(px, py, sx, sy), mx, my)) return false;
        if (!Visible(root, kPage)) return false;
        double popup = 0;
        if (gfx::GetNumber(root, kPopupVisible, popup) && popup != 0) return false;
        bool clickable = OnClickable(root, mx, my);
        if (g_dragLogs < 6) {
            ++g_dragLogs;
            logger::Info("DollRotate: press on Death's picture at ({:.0f}, {:.0f}){}", mx, my,
                         clickable ? " on a clickable clip: no drag" : ": drag");
        }
        return !clickable;
    });
    if (dx != 0) g_pendingYaw += dl::DragYaw(dx, sx);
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
    static bool logged = false;
    if (!SafeDraw(root) && !logged) {
        logged = true;
        logger::Write("DollRotate: exception reading the inventory movie; dragging Death may not work");
    }
}

void OnTick() { g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed); }

void LogDoll(void* doll) {
    float* desc = Field<float*>(doll, kDesc);
    if (desc)
        logger::Info("DollRotate: inventory doll {}: game input {}, yaw {:.3f}, zoom {:.3f}; desc camera distance {:.3f}.."
                     "{:.3f}, height {:.3f}..{:.3f}, stick speed {:.3f} turn / {:.3f} zoom",
                     doll, Field<uint8_t>(doll, kInputOn) ? "on" : "off", Field<float>(doll, kYaw),
                     Field<float>(doll, kZoom), desc[0x48 / 4], desc[0x4C / 4], desc[0x50 / 4], desc[0x54 / 4],
                     desc[0x58 / 4], desc[0x5C / 4]);
    else
        logger::Info("DollRotate: inventory doll {} without a desc", doll);
}

// Before the game's update: DS2Fix's turn this frame. SEH: the doll is the game's, read at fixed offsets.
void Turn(void* doll, float dt) {
    __try {
        if (doll != g_loggedDoll) {
            g_loggedDoll = doll;
            g_drag.Reset();
            g_pendingYaw = 0;
            LogDoll(doll);
        }
        if (!Active()) {
            g_pendingYaw = 0;
            return;
        }
        double add = g_pendingYaw;
        g_pendingYaw = 0;
        if (!Field<uint8_t>(doll, kInputOn) && input::IsGameActive()) {
            XINPUT_STATE st = {};
            if (input::ReadPad(0, &st) == ERROR_SUCCESS) {
                float* desc = Field<float*>(doll, kDesc);
                double speed = desc ? desc[kDescStickSpeed / 4] : 0;
                add += dl::StickYaw(st.Gamepad.sThumbRX, speed, dt);
            }
        }
        if (add != 0) Field<float>(doll, kYaw) = static_cast<float>(dl::WrapDegrees(Field<float>(doll, kYaw) + add));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_pendingYaw = 0;
    }
}

void __fastcall UpdateDetour(void* doll, float dt) {
    if (doll && GetCurrentThreadId() == g_gameThread.load(std::memory_order_relaxed)) Turn(doll, dt);
    g_updateHook.call<void>(doll, dt);
}

bool BytesAt(uintptr_t at, const char* bytes, size_t n) { return std::memcmp(reinterpret_cast<const void*>(at), bytes, n) == 0; }
}  // namespace

bool Enabled() { return g_enabled.load(std::memory_order_relaxed); }
void SetEnabled(bool on) { g_enabled.store(on, std::memory_order_relaxed); }

void Install() {
    uintptr_t fn = memory::Resolve(patches::kPaperDollUpdate);
    // The instructions the offsets above come from (see patches.h).
    bool layout = fn && BytesAt(fn + patches::kDollUpdateFlagCmp, "\x44\x38\xAF\xD0\x01\x00\x00", 7) &&
                  BytesAt(fn + patches::kDollUpdateYawLea, "\x48\x8D\xB7\xD4\x01\x00\x00", 7) &&
                  BytesAt(fn + patches::kDollUpdateDescLoad, "\x48\x8B\x87\xE0\x01\x00\x00", 7) &&
                  BytesAt(fn + patches::kDollUpdateSpeedMul, "\xF3\x0F\x59\x70\x58", 5);
    if (!layout) {
        logger::Write("DollRotate: the inventory doll's update not found as expected; Death can't be turned");
        return;
    }
    if (!gfx::Install()) {
        logger::Write("DollRotate: Scaleform hooks missing; Death can't be turned with the mouse");
        return;
    }
    g_updateHook = safetyhook::create_inline(reinterpret_cast<void*>(fn), reinterpret_cast<void*>(&UpdateDetour));
    if (!g_updateHook) {
        logger::Write("DollRotate: hook on the inventory doll's update failed; Death can't be turned");
        return;
    }
    framelimiter::AddTickListener(OnTick);
    hud::AddDrawListener(OnDraw);
    logger::Info("DollRotate: installed (drag Death in the inventory with the left button, or the right stick)");
}
}  // namespace fixes::dollrotate
