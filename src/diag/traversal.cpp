// Traversal log (see traversal.h; decisions in traversallogic.h).
#include "diag/traversal.h"
#include "diag/recent.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <format>
#include <mutex>

#include "fixes/camera.h"
#include "fixes/cheats.h"
#include "fixes/cutsceneskip.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
#include "fixes/keybinds.h"
#include "fixes/padbinds.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"
#include "traversallogic.h"

namespace diag::traversal {
namespace {
namespace tl = traversallog;
namespace pr = accessinput::padremap;
using HeadingOf_t = float(__fastcall*)(const float* dir);
using TargetPos_t = float*(__fastcall*)(const void* record, float* out);
using GetPos_t = float*(__fastcall*)(void*, float*);
using GetHeading_t = float(__fastcall*)(void*);
constexpr int kGetPosSlot = 0x70;       // WorldObject vtable
constexpr int kGetHeadingSlot = 0x268;  // Character vtable
constexpr int kRecordOff = 0x4A0;       // Death Grip gear: target record
constexpr int kCmdJump = 0x04, kCmdGearUse = 0x1B;  // keybinds::GameplayInput commands (as the swing probe)

HeadingOf_t g_headingOf = nullptr;
TargetPos_t g_targetPos = nullptr;
float g_hX = NAN, g_hY = NAN;  // the game's heading for +X / +Y (YawFromHeading)

std::mutex g_mx;  // the tracker: game thread, and the report's worker thread
tl::Tracker g_tracker;
double g_last = -1;
bool g_wasLoading = false;
// Gear / jump bindings (re-read every few seconds) and their press counts last frame.
int g_gearVk = 0, g_jumpVk = 0, g_gearPad = 17, g_jumpPad = 12;
double g_bindT = -100;
input::PressCount g_prevGear, g_prevJump;
// Cost: the listener's own time.
std::atomic<uint64_t> g_costFrames{0};
std::atomic<double> g_costSec{0};

bool Pos(void* obj, float out[3]) {
    float buf[4] = {};
    __try {
        float* p = reinterpret_cast<GetPos_t>((*reinterpret_cast<void***>(obj))[kGetPosSlot / 8])(obj, buf);
        if (!p) return false;
        out[0] = p[0], out[1] = p[1], out[2] = p[2];
        return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
float HeadingRaw(void* chr) {
    __try {
        return reinterpret_cast<GetHeading_t>((*reinterpret_cast<void***>(chr))[kGetHeadingSlot / 8])(chr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return NAN;
    }
}
float HeadingOf(float x, float y) {
    if (!g_headingOf) return NAN;
    float d[4] = {x, y, 0, 0};
    __try {
        return g_headingOf(d);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return NAN;
    }
}

// Pad button (pr::Button) -> input::PadPresses index.
int PadIndex(int b) {
    if (b == pr::LT) return 16;
    if (b == pr::RT) return 17;
    if (b < 0 || b >= pr::kCount) return -1;
    for (int i = 0; i < 16; ++i)
        if (pr::kBits[b] == (1u << i)) return i;
    return -1;
}
input::PressCount Sum(int vk, int pad) {
    input::PressCount k = input::KeyPresses(vk), p = input::PadPresses(pad);
    return {k.presses + p.presses, k.kept + p.kept};
}

struct LiveSampler : tl::Sampler {
    void* chr;
    explicit LiveSampler(void* c) : chr(c) {}
    bool Face(float& yaw) override {
        if (!std::isfinite(g_hX) || !std::isfinite(g_hY)) g_hX = HeadingOf(1, 0), g_hY = HeadingOf(0, 1);
        yaw = tl::YawFromHeading(HeadingRaw(chr), g_hX, g_hY);
        return std::isfinite(yaw);
    }
    bool Cam(float& yaw) override {
        float p[3], pitch = 0;
        if (!fixes::camera::RenderedCamera(p, yaw, pitch)) return false;
        yaw = tl::Wrap360(yaw);
        return std::isfinite(yaw);
    }
    bool Target(float pos[3]) override {
        void* gear = nullptr;
        int type = 0;
        bool valid = false;
        if (!g_targetPos || !fixes::gearscroll::DeathgripTarget(&gear, &type, &valid) || !gear || !type) return false;
        alignas(16) float buf[4] = {};  // the game stores it with movdqa (a misaligned buffer faults)
        __try {
            float* p = g_targetPos(static_cast<char*>(gear) + kRecordOff, buf);
            if (!p) return false;
            pos[0] = p[0], pos[1] = p[1], pos[2] = p[2];
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
        return std::isfinite(pos[0]) && std::isfinite(pos[1]) && std::isfinite(pos[2]);
    }
};

void Write(const std::vector<std::string>& lines) {
    for (const auto& l : lines) logger::Info("Traversal: {}", l);
}

void Tick(double now) {
    double dt = g_last > 0 ? std::min(now - g_last, 0.25) : 0;
    g_last = now;
    if (now - g_bindT > 5) {  // bindings can change in the options
        g_bindT = now;
        g_gearVk = fixes::keybinds::GameplayInput(kCmdGearUse);
        g_jumpVk = fixes::keybinds::GameplayInput(kCmdJump);
        g_gearPad = PadIndex(fixes::padbinds::GearButton());
        g_jumpPad = PadIndex(fixes::padbinds::Current().button[padbinds::Jump]);
    }
    input::PressCount gear = Sum(g_gearVk, g_gearPad), jump = Sum(g_jumpVk, g_jumpPad);
    tl::Input in;
    in.gear = static_cast<int>(gear.presses - g_prevGear.presses), in.gearKept = static_cast<int>(gear.kept - g_prevGear.kept);
    in.jump = static_cast<int>(jump.presses - g_prevJump.presses), in.jumpKept = static_cast<int>(jump.kept - g_prevJump.kept);
    g_prevGear = gear, g_prevJump = jump;

    std::vector<std::string> out;
    bool loading = fixes::framelimiter::Loading();
    if (loading) {
        if (!g_wasLoading) {
            std::lock_guard lock(g_mx);
            g_tracker.Break(now, out);
        }
        g_wasLoading = true;
        Write(out);
        return;
    }
    g_wasLoading = false;
    void* chr = fixes::gamestate::InGameplay() ? fixes::cheats::dev::Player() : nullptr;
    if (!chr) {
        std::lock_guard lock(g_mx);
        g_tracker.Pause();
        return;
    }
    char st[96];
    fixes::cutsceneskip::MoveStateNameOf(chr, st, sizeof st);
    recent::NoteMove(st);  // the report's last-30-s ring (recent.h)
    in.now = now, in.dt = dt, in.state = st;
    in.posOk = Pos(chr, in.pos);
    LiveSampler smp(chr);
    {
        std::lock_guard lock(g_mx);
        g_tracker.Frame(in, smp, out);
    }
    Write(out);
}

void OnTick() {
    double t0 = timing::Seconds();
    Tick(t0);
    g_costSec.store(g_costSec.load(std::memory_order_relaxed) + (timing::Seconds() - t0), std::memory_order_relaxed);
    g_costFrames.fetch_add(1, std::memory_order_relaxed);
}
}  // namespace

void Install() {
    if (!kEnabled) return;
    g_headingOf = reinterpret_cast<HeadingOf_t>(memory::Resolve(patches::kHeadingOfDir));
    g_targetPos = reinterpret_cast<TargetPos_t>(memory::Resolve(patches::kHookTargetPos));
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("Traversal: log on (Death Grip, wall runs, poles, ledges, falls; heading helper {}, hook target {})",
                 g_headingOf ? "found" : "MISSING", g_targetPos ? "found" : "MISSING");
}

std::vector<std::string> ReportLines() {
    if (!kEnabled) return {};
    std::lock_guard lock(g_mx);
    return g_tracker.Recent(timing::Seconds());
}

std::string CostText() {
    uint64_t n = g_costFrames.load();
    return n ? std::format("{:.1f} us per frame over {} frames", g_costSec.load() * 1e6 / static_cast<double>(n), n)
             : std::string("not run");
}
}  // namespace diag::traversal
