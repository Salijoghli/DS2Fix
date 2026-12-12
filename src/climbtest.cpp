// Climbing / moving frame-rate measurement probe (see climbtest.h).
#include "climbtest.h"

#include <windows.h>
#include <xinput.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "fixes/climb.h"
#include "fixes/devtools.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/camera.h"
#include "fixes/cheats.h"
#include "input.h"
#include "log.h"
#include "timing.h"

namespace climbtest {
namespace {
using GetPos_t = float*(__fastcall*)(void*, float* out);

constexpr int kStateCharacter = 0x18;  // move state: its character
constexpr int kStateBlocked = 0x54;    // move state: the move was refused (stuck)
constexpr int kStateStuck = 0xF4;      // move state: the stuck counter (> 10 blocks the direction)
constexpr int kGetPosSlot = 0x70 / 8;

struct Spot {
    std::string region;
    float pos[3] = {}, face[3] = {};
    double secs = 0;
};
struct PhaseDef {
    double cap = 60;
    bool fix = true;
};
std::vector<Spot> g_spots, g_runs;
std::vector<PhaseDef> g_phases;
double g_delay = 5, g_step = 1.5;

// ---- listeners (game thread)
uint64_t g_climbUpdateFrame = 0, g_climbUpdates = 0, g_climbBlocked = 0;
int g_climbStuckMax = 0;
uint64_t g_moveChecks = 0, g_moveBlocked = 0;
int g_moveStuckMax = 0;
std::map<uintptr_t, uint64_t> g_moveStates;  // vtable RVA -> checks
void* g_character = nullptr;
uintptr_t g_base = 0;

void OnClimbUpdate(void* state, float, bool blocked) {
    ++g_climbUpdates;
    if (blocked) ++g_climbBlocked;
    g_climbUpdateFrame = fixes::framelimiter::Frame();
    __try {
        g_character = *reinterpret_cast<void**>(static_cast<uint8_t*>(state) + kStateCharacter);
        g_climbStuckMax = std::max(g_climbStuckMax, *reinterpret_cast<int*>(static_cast<uint8_t*>(state) + kStateStuck));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void OnMoveCheck(void* state, float) {
    ++g_moveChecks;
    uintptr_t vt = 0;
    __try {
        auto* s = static_cast<uint8_t*>(state);
        if (void* ch = *reinterpret_cast<void**>(s + kStateCharacter)) g_character = ch;
        if (s[kStateBlocked]) ++g_moveBlocked;
        g_moveStuckMax = std::max(g_moveStuckMax, *reinterpret_cast<int*>(s + kStateStuck));
        vt = *reinterpret_cast<uintptr_t*>(s) - g_base;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (vt) ++g_moveStates[vt];
}

bool Pos(float out[3]) {
    void* obj = g_character ? g_character : fixes::cheats::dev::Player();
    if (!obj) return false;
    float buf[4] = {};
    __try {
        float* p = reinterpret_cast<GetPos_t>((*reinterpret_cast<void***>(obj))[kGetPosSlot])(obj, buf);
        if (!p) return false;
        out[0] = p[0], out[1] = p[1], out[2] = p[2];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Climbing() { return g_climbUpdateFrame != 0 && g_climbUpdateFrame + 1 >= fixes::framelimiter::Frame(); }

// ---- the virtual pad (DS2Fix_padtest): a connected pad's neutral stick would hide keyboard moves, so all input
// goes through it. The stick is camera-relative: a world direction is turned into stick axes from the rendered camera.
XINPUT_GAMEPAD g_pad{};
void Pad(float lx, float ly, bool a) {
    g_pad = XINPUT_GAMEPAD{};
    g_pad.sThumbLX = static_cast<SHORT>(std::clamp(lx, -1.f, 1.f) * 32767);
    g_pad.sThumbLY = static_cast<SHORT>(std::clamp(ly, -1.f, 1.f) * 32767);
    g_pad.wButtons = a ? XINPUT_GAMEPAD_A : 0;
    input::SetFakePad(&g_pad);
}
void ReleaseAll() { Pad(0, 0, false); }
bool Pos(float out[3]);
// Stick toward a world point (horizontal), from the camera's forward (camera -> Death) and its right (F x up).
void PadToward(const float target[3], bool a) {
    float d[3], cam[3], yaw = 0, pitch = 0;
    if (!Pos(d) || !fixes::camera::RenderedCamera(cam, yaw, pitch)) return Pad(0, 1, a);
    float fx = d[0] - cam[0], fy = d[1] - cam[1], fl = std::sqrt(fx * fx + fy * fy);
    float tx = target[0] - d[0], ty = target[1] - d[1], tl = std::sqrt(tx * tx + ty * ty);
    if (fl < 1 || tl < 1) return Pad(0, 1, a);
    fx /= fl, fy /= fl, tx /= tl, ty /= tl;
    float f = tx * fx + ty * fy, r = tx * fy - ty * fx;
    Pad(r, f, a);
}

std::string F3(const float p[3]) {
    char b[64];
    std::snprintf(b, sizeof b, "%.0f,%.0f,%.0f", p[0], p[1], p[2]);
    return b;
}

// ---- probe
enum class Step { Delay, Find, Phase, Done };
Step g_stepNow = Step::Delay;
double g_last = 0, g_played = 0;
std::string g_lastRegion;

// Getting on the wall (sub machine): travel / place, face, Forward + Jump, wait for the climb.
struct Attach {
    enum { Idle, Travel, Settle, Try, Ok, Failed } st = Idle;
    double t = 0, climbFor = 0;
    float face[3] = {};
    void Start(const Spot& s) {
        std::memcpy(face, s.face, sizeof face);
        char b[160];
        if (!s.region.empty() && s.region != g_lastRegion) {
            std::snprintf(b, sizeof b, "goto=%s/%.1f,%.1f,%.1f", s.region.c_str(), s.pos[0], s.pos[1], s.pos[2]);
            g_lastRegion = s.region;
        } else {
            std::snprintf(b, sizeof b, "pos=%.1f,%.1f,%.1f", s.pos[0], s.pos[1], s.pos[2]);
        }
        ReleaseAll();
        fixes::devtools::Queue(b);
        std::snprintf(b, sizeof b, "face=%.1f,%.1f,%.1f", s.face[0], s.face[1], s.face[2]);
        fixes::devtools::Queue(b);
        st = Travel;
        t = 0, climbFor = 0;
    }
    void Tick(double dt) {
        t += dt;
        switch (st) {
            case Travel:
                if (fixes::devtools::Pending() == 0 && fixes::devtools::Busy().empty()) st = Settle, t = 0;
                break;
            case Settle:
                if (t >= 0.5) st = Try, t = 0;
                break;
            case Try:
                PadToward(face, (t >= 0.15 && t < 0.35) || (t >= 0.75 && t < 0.95));
                climbFor = Climbing() ? climbFor + dt : 0;
                if (climbFor >= 0.3) {
                    ReleaseAll();
                    st = Ok;
                } else if (t >= 3.0) {
                    ReleaseAll();
                    st = Failed;
                }
                break;
            default:
                break;
        }
    }
};
Attach g_attach;
size_t g_spot = 0;
const Spot* g_wall = nullptr;

// Measurement of one segment.
struct Seg {
    double t = 0, path = 0, climbTime = 0, dtSum = 0;
    uint64_t frames = 0, climbFrames = 0, exits = 0;
    float start[3] = {}, end[3] = {};
    bool haveStart = false;
};
Seg g_seg;
float g_prev[3] = {};
bool g_prevValid = false, g_prevClimb = false;

void SegStart() {
    g_seg = Seg{};
    g_climbBlocked = 0, g_climbStuckMax = 0, g_climbUpdates = 0;
    g_moveChecks = 0, g_moveBlocked = 0, g_moveStuckMax = 0;
    g_moveStates.clear();
    g_prevValid = false;
    g_prevClimb = Climbing();
}
void SegTick(double dt, bool climbOnly) {
    Seg& s = g_seg;
    s.t += dt;
    ++s.frames;
    s.dtSum += dt;
    bool c = Climbing();
    float p[3];
    bool have = Pos(p);
    if (have) {
        if (!s.haveStart) std::memcpy(s.start, p, sizeof p), s.haveStart = true;
        std::memcpy(s.end, p, sizeof p);
    }
    if (c) ++s.climbFrames, s.climbTime += dt;
    if (!c && g_prevClimb) ++s.exits;
    if (have && g_prevValid && (c || !climbOnly)) {
        float dx = p[0] - g_prev[0], dy = p[1] - g_prev[1], dz = p[2] - g_prev[2];
        float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (d < 500) s.path += d;
    }
    g_prevClimb = c;
    g_prevValid = have;
    if (have) std::memcpy(g_prev, p, sizeof p);
}

std::string PhaseName(size_t i) {
    const PhaseDef& p = g_phases[i];
    char b[64];
    std::snprintf(b, sizeof b, "%s fix %s", p.cap <= 0 ? "uncapped" : (std::to_string(static_cast<int>(p.cap)) + " fps").c_str(),
                  p.fix ? "on" : "off");
    return b;
}

// Phase script: climb segments then move runs.
enum class Sub { Attach, Settle, Seg, Run, RunSettle };
Sub g_sub = Sub::Attach;
size_t g_phase = 0;
int g_segIdx = 0;  // 0 up, 1 right, 2 left, 3 down, 4 up+jump
size_t g_run = 0;
float g_runFace[3] = {};
bool g_reattached = false;
double g_subT = 0;
const char* const kSegName[] = {"up", "right", "left", "down", "up+jump"};
std::vector<std::string> g_summary;
std::string g_phaseSum;

void Finish(const char* verdict, const std::string& why) {
    ReleaseAll();
    fixes::framelimiter::SetTestGameplayCap(-1);
    fixes::climb::SetTestEnabled(true);
    logger::Info("ClimbTest: RESULT {} {}", verdict, why);
    g_stepNow = Step::Done;
}

void StartPhase() {
    const PhaseDef& p = g_phases[g_phase];
    fixes::framelimiter::SetTestGameplayCap(p.cap);
    fixes::climb::SetClimbFix(p.fix);
    fixes::climb::SetMoveFix(p.fix);
    logger::Info("ClimbTest: phase {}: {}", g_phase + 1, PhaseName(g_phase));
    g_phaseSum = PhaseName(g_phase) + ":";
    g_segIdx = 0, g_run = 0;
    if (g_wall) {
        g_attach.Start(*g_wall);
        g_sub = Sub::Attach;
    } else {
        g_sub = Sub::RunSettle, g_subT = -1;
    }
}

void NextPhase() {
    g_summary.push_back(g_phaseSum);
    if (++g_phase >= g_phases.size()) {
        std::string all;
        for (auto& s : g_summary) all += (all.empty() ? "" : " | ") + s;
        return Finish("DONE", all);
    }
    StartPhase();
}

void StartRun() {
    if (g_run >= g_runs.size()) return NextPhase();
    // Relative to the wall spot when there is one (offsets: +y toward the wall, +x to its right, +z up), else absolute.
    Spot r = g_runs[g_run];
    if (g_wall) {
        float fx = g_wall->face[0] - g_wall->pos[0], fy = g_wall->face[1] - g_wall->pos[1];
        float len = std::sqrt(fx * fx + fy * fy);
        if (len < 1e-3f) fx = 0, fy = 1, len = 1;
        fx /= len, fy /= len;
        for (float* v : {r.pos, r.face}) {
            float ox = v[0], oy = v[1];
            v[0] = g_wall->pos[0] + ox * fy + oy * fx;
            v[1] = g_wall->pos[1] - ox * fx + oy * fy;
            v[2] += g_wall->pos[2];
        }
    }
    ReleaseAll();
    std::memcpy(g_runFace, r.face, sizeof g_runFace);
    char b[160];
    std::snprintf(b, sizeof b, "pos=%.1f,%.1f,%.1f", r.pos[0], r.pos[1], r.pos[2]);
    fixes::devtools::Queue(b);
    std::snprintf(b, sizeof b, "face=%.1f,%.1f,%.1f", r.face[0], r.face[1], r.face[2]);
    fixes::devtools::Queue(b);
    g_sub = Sub::RunSettle, g_subT = 0;
}

void EndSegLog() {
    const Seg& s = g_seg;
    double speed = s.climbTime > 0 ? s.path / s.climbTime : 0;
    double fps = s.dtSum > 0 ? s.frames / s.dtSum : 0;
    float d[3] = {s.end[0] - s.start[0], s.end[1] - s.start[1], s.end[2] - s.start[2]};
    logger::Info("ClimbTest: {} {}: {:.0f} u/s climbing over {:.2f} s of {:.2f} s ({:.0f} fps), moved {:.0f},{:.0f},{:.0f} "
                 "(from {}), left the climb {}x, climb updates {}, refused {}, stuck max {}",
                 PhaseName(g_phase), kSegName[g_segIdx], speed, s.climbTime, s.t, fps, d[0], d[1], d[2], F3(s.start),
                 s.exits, g_climbUpdates, g_climbBlocked, g_climbStuckMax);
    char b[96];
    std::snprintf(b, sizeof b, " %s %.0f u/s r%llu%s", kSegName[g_segIdx], speed,
                  static_cast<unsigned long long>(g_climbBlocked), s.exits ? " off" : "");
    g_phaseSum += b;
}

void EndRunLog() {
    const Seg& s = g_seg;
    double fps = s.dtSum > 0 ? s.frames / s.dtSum : 0;
    double speed = s.t > 0 ? s.path / s.t : 0;
    float d[3] = {s.end[0] - s.start[0], s.end[1] - s.start[1], s.end[2] - s.start[2]};
    std::string states;
    for (auto& [vt, n] : g_moveStates) {
        char b[48];
        std::snprintf(b, sizeof b, "%s%#llx:%llu", states.empty() ? "" : " ", static_cast<unsigned long long>(vt),
                      static_cast<unsigned long long>(n));
        states += b;
    }
    logger::Info("ClimbTest: {} run {}: {:.0f} u/s path over {:.2f} s ({:.0f} fps), moved {:.0f},{:.0f},{:.0f} (from {} to "
                 "{}), climbing {:.2f} s; move checks {} (vtables {}), refused {}, stuck max {}",
                 PhaseName(g_phase), g_run + 1, speed, s.t, fps, d[0], d[1], d[2], F3(s.start), F3(s.end), s.climbTime,
                 g_moveChecks, states, g_moveBlocked, g_moveStuckMax);
    char b[96];
    std::snprintf(b, sizeof b, " run%zu %.0f u/s dz %.0f r%llu s%d", g_run + 1, speed, d[2],
                  static_cast<unsigned long long>(g_moveBlocked), g_moveStuckMax);
    g_phaseSum += b;
}

void PhaseTick(double dt) {
    switch (g_sub) {
        case Sub::Attach:
            g_attach.Tick(dt);
            if (g_attach.st == Attach::Ok) {
                g_sub = Sub::Settle, g_subT = 0;
            } else if (g_attach.st == Attach::Failed) {
                logger::Info("ClimbTest: {}: couldn't get on the wall (segment {})", PhaseName(g_phase), kSegName[g_segIdx]);
                g_phaseSum += std::string(" ") + kSegName[g_segIdx] + " no-attach";
                if (++g_segIdx > 4) StartRun();
                else g_reattached = false, g_attach.Start(*g_wall);
            }
            break;
        case Sub::Settle:
            g_subT += dt;
            if (g_subT >= 0.5) {
                g_sub = Sub::Seg;
                SegStart();
            }
            break;
        case Sub::Seg: {
            if (g_seg.t == 0 && !Climbing() && !g_reattached) {  // fell off in the last segment: back on the wall
                g_reattached = true;
                g_attach.Start(*g_wall);
                g_sub = Sub::Attach;
                break;
            }
            static const float kStick[5][2] = {{0, 1}, {1, 0}, {-1, 0}, {0, -1}, {0, 1}};
            Pad(kStick[g_segIdx][0], kStick[g_segIdx][1], g_segIdx == 4 && g_seg.t >= 0.2 && g_seg.t < 0.4);
            SegTick(dt, true);
            if (g_seg.t >= (g_segIdx == 4 ? 1.5 : g_step)) {
                ReleaseAll();
                EndSegLog();
                g_reattached = false;
                if (++g_segIdx > 4) {
                    StartRun();
                } else {
                    g_sub = Sub::Settle, g_subT = 0.3;  // 0.2 s pause between segments
                }
            }
            break;
        }
        case Sub::RunSettle:
            if (g_subT < 0) return StartRun();
            if (fixes::devtools::Pending() == 0 && fixes::devtools::Busy().empty()) g_subT += dt;
            if (g_subT >= 0.6) {
                g_sub = Sub::Run;
                SegStart();
            }
            break;
        case Sub::Run:
            PadToward(g_runFace, false);
            SegTick(dt, false);
            if (g_seg.t >= g_runs[g_run].secs) {
                ReleaseAll();
                EndRunLog();
                ++g_run;
                StartRun();
            }
            break;
    }
}

void OnTick() {
    if (g_stepNow == Step::Done) return;
    double now = timing::Seconds();
    double dt = g_last > 0 ? std::min(now - g_last, 0.25) : 0;
    g_last = now;
    bool gameplay = fixes::gamestate::InGameplay() && !fixes::framelimiter::Loading();
    if (!gameplay) {
        g_prevValid = false;
        return;
    }
    g_played += dt;
    switch (g_stepNow) {
        case Step::Delay:
            if (g_played >= g_delay && fixes::devtools::Pending() == 0 && fixes::devtools::Busy().empty() &&
                !fixes::devtools::ProbeRunning()) {
                logger::Info("ClimbTest: start (virtual pad); {} spots, {} runs, {} phases", g_spots.size(), g_runs.size(),
                             g_phases.size());
                ReleaseAll();
                if (g_spots.empty()) {
                    g_stepNow = Step::Phase;
                    g_phase = 0;
                    StartPhase();
                    break;
                }
                g_stepNow = Step::Find;
                g_spot = 0;
                g_attach.Start(g_spots[0]);
            }
            break;
        case Step::Find:
            g_attach.Tick(dt);
            if (g_attach.st == Attach::Ok) {
                float p[3] = {};
                Pos(p);
                const Spot& s = g_spots[g_spot];
                logger::Info("ClimbTest: spot {} climbs ({}{}{} facing {}); Death on the wall at {}", g_spot + 1, s.region,
                             s.region.empty() ? "" : " ", F3(s.pos), F3(s.face), F3(p));
                g_wall = &g_spots[g_spot];
                g_stepNow = Step::Phase;
                g_phase = 0;
                StartPhase();
            } else if (g_attach.st == Attach::Failed) {
                float p[3] = {};
                bool have = Pos(p);
                logger::Info("ClimbTest: spot {} ({} facing {}): no climb (Death at {})", g_spot + 1,
                             F3(g_spots[g_spot].pos), F3(g_spots[g_spot].face), have ? F3(p) : std::string("?"));
                if (++g_spot >= g_spots.size()) {
                    if (g_runs.empty()) return Finish("SKIP", "no spot got Death climbing");
                    logger::Info("ClimbTest: no wall; move runs only");
                    g_stepNow = Step::Phase;
                    g_phase = 0;
                    StartPhase();
                } else {
                    g_attach.Start(g_spots[g_spot]);
                }
            }
            break;
        case Step::Phase:
            PhaseTick(dt);
            break;
        case Step::Done:
            break;
    }
}

bool Parse3(const std::string& s, float out[3]) {
    return std::sscanf(s.c_str(), "%f,%f,%f", &out[0], &out[1], &out[2]) == 3;
}

std::vector<std::string> Split(const std::string& s, char c) {
    std::vector<std::string> out;
    std::string cur;
    std::istringstream in(s);
    while (std::getline(in, cur, c)) out.push_back(cur);
    return out;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_climbtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    std::string text;
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        char buf[4096];
        size_t n = std::fread(buf, 1, sizeof buf, f);
        text.assign(buf, n);
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    for (std::string line : Split(text, '\n')) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        while (!line.empty() && line.front() == ' ') line.erase(0, 1);
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "delay") g_delay = std::clamp(std::atof(v.c_str()), 0.0, 1200.0);
        else if (k == "step") g_step = std::clamp(std::atof(v.c_str()), 0.3, 30.0);
        else if (k == "phases") {
            for (auto& p : Split(v, ',')) {
                PhaseDef d;
                d.cap = std::atof(p.c_str());
                auto c = p.find(':');
                d.fix = c == std::string::npos || std::atoi(p.c_str() + c + 1) != 0;
                g_phases.push_back(d);
            }
        } else if (k == "spot" || k == "mrun") {
            auto parts = Split(v, '|');
            Spot s;
            size_t i = 0;
            if (k == "spot" && parts.size() == 3) s.region = parts[i++];
            if (parts.size() < i + 2 || !Parse3(parts[i], s.pos) || !Parse3(parts[i + 1], s.face)) {
                logger::Info("ClimbTest: bad line \"{}\"", line);
                continue;
            }
            if (k == "mrun") {
                s.secs = parts.size() > i + 2 ? std::clamp(std::atof(parts[i + 2].c_str()), 0.5, 20.0) : 2.0;
                g_runs.push_back(s);
            } else {
                g_spots.push_back(s);
            }
        }
    }
    if (g_phases.empty()) g_phases = {{144, false}, {144, true}, {60, false}, {60, true}};
    fixes::climb::SetUpdateListener(&OnClimbUpdate);
    fixes::climb::SetMoveListener(&OnMoveCheck);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("ClimbTest: probe on ({} spots, {} move runs, {} phases, {:.1f} s per climb direction)", g_spots.size(),
                 g_runs.size(), g_phases.size(), g_step);
}
}  // namespace climbtest
