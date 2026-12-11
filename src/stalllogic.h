#pragma once
// What the game waited on in a slow frame (diag/stall.cpp): a helper thread samples the main thread's stack a few
// times while a frame runs long, and each sample is named by the module and function it is in. Pure logic: the
// sampling trigger, the module roles, the naming of one sample and the tally of a frame's samples. Unit tested in
// tests/test_stall.cpp.
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include "softwarelogic.h"

namespace stalllogic {
// Sampling starts once a frame is this long: 3x the usual frame time, at least kMinTriggerMs (so a frame that just
// misses its v-sync isn't sampled) and at most kMaxTriggerMs (the long frame line's own floor is 50 ms).
constexpr double kMinTriggerMs = 25.0, kMaxTriggerMs = 45.0;
constexpr int kFastSamples = 32;        // the first samples of a frame, kFastIntervalMs apart
constexpr int kMaxSamples = 64;         // per frame (a frame running for seconds is the hang watchdog's)
constexpr double kFastIntervalMs = 4.0, kSlowIntervalMs = 20.0;
constexpr double kStallMs = 50.0;       // a sampled frame at least this long counts as a stall in the minute summary

inline double TriggerMs(double usualMs) {
    double t = usualMs > 0 ? usualMs * 3.0 : kMaxTriggerMs;
    return std::clamp(t, kMinTriggerMs, kMaxTriggerMs);
}
inline double IntervalMs(int samplesSoFar) { return samplesSoFar < kFastSamples ? kFastIntervalMs : kSlowIntervalMs; }

// Where a stack frame's address lies.
enum class Mod { Exe, Ours, System, GameDir, Other, Unknown };

// What a module is to a stalled frame (by file name, lower case).
enum class Role { None, Driver, ShaderCompiler, Overlay, Proxy, Direct3D };

inline std::string Lower(std::string_view s) {
    std::string r(s);
    for (auto& c : r) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return r;
}
inline bool Starts(std::string_view s, std::string_view p) { return s.substr(0, p.size()) == p; }
inline bool Has(std::string_view s, std::string_view p) { return s.find(p) != std::string_view::npos; }

// Overlays, injectors and shader compilers come from the problem report's table (softwarelogic::kModules, one list
// for both); the drivers' own user-mode parts are only named here (the module list doesn't mark them).
inline Role ModuleRole(std::string_view name, Mod kind, const char** product = nullptr) {
    std::string n = Lower(name);
    if (kind == Mod::Exe || kind == Mod::Ours) return Role::None;
    if (const softwarelogic::Known* k = softwarelogic::FindModule(n)) {
        if (product) *product = k->name;
        return k->kind == softwarelogic::Kind::Driver ? Role::ShaderCompiler
               : k->kind == softwarelogic::Kind::Overlay ? Role::Overlay
                                                         : Role::Proxy;
    }
    // Graphics drivers' user-mode parts.
    static constexpr std::string_view kDriver[] = {"nvd3dum", "nvwgf2um", "nvldumd", "nvoglv", "nvapi", "nvumdshim",
                                                   "nvgpu", "aticfx", "atiumd", "atidxx", "atiu9", "amdvlk", "amdxx",
                                                   "amdihk", "igd9", "igdumd", "igd10", "igd12", "igdusc", "igdgmm",
                                                   "igxelpicd", "ig9icd", "ig7icd", "ig75icd", "ig8icd"};
    for (auto k : kDriver)
        if (Starts(n, k)) return Role::Driver;
    // A Direct3D / DXGI proxy in the game folder (another mod, ReShade, DXVK).
    if (kind == Mod::GameDir && (n == "d3d9.dll" || n == "dxgi.dll" || n == "d3d11.dll" || n == "opengl32.dll"))
        return Role::Proxy;
    if (kind == Mod::System && (n == "d3d9.dll" || n == "d3d9on12.dll" || n == "dxgi.dll" || n == "d3d11.dll"))
        return Role::Direct3D;
    return Role::None;
}

// The kind of system call a thread sits in, from the ntdll stub its instruction pointer is in.
enum class Sys { None, Wait, LockWait, Sleep, Io, Yield };
inline Sys SysClass(std::string_view stub) {
    if (stub.empty()) return Sys::None;
    if (stub == "NtDelayExecution") return Sys::Sleep;
    if (stub == "NtYieldExecution") return Sys::Yield;
    if (stub == "NtWaitForAlertByThreadId" || stub == "NtWaitForKeyedEvent") return Sys::LockWait;
    if (Starts(stub, "NtWaitFor") || stub == "NtSignalAndWaitForSingleObject" || stub == "NtRemoveIoCompletion" ||
        stub == "NtRemoveIoCompletionEx" || Starts(stub, "NtUserMsgWaitFor"))
        return Sys::Wait;
    if (stub == "NtReadFile" || stub == "NtWriteFile" || stub == "NtCreateFile" || stub == "NtOpenFile" ||
        stub == "NtQueryAttributesFile" || stub == "NtQueryFullAttributesFile" || stub == "NtQueryInformationFile" ||
        Starts(stub, "NtQueryDirectoryFile") || stub == "NtFlushBuffersFile" || stub == "NtReadFileScatter" ||
        stub == "NtSetInformationFile" || stub == "NtDeviceIoControlFile" || stub == "NtFsControlFile")
        return Sys::Io;
    return Sys::None;
}
// "WaitForSingleObject" for "NtWaitForSingleObject" (the name players and developers know).
inline std::string SysName(std::string_view stub) {
    Sys c = SysClass(stub);
    if (c == Sys::Sleep) return "Sleep";
    if (c == Sys::Yield) return "SwitchToThread";
    if (c == Sys::LockWait) return "lock / condition wait";
    if (c == Sys::Io) {
        std::string_view s = stub.substr(2);  // without "Nt"
        return std::format("disk I/O ({})", s);
    }
    if (stub == "NtRemoveIoCompletion" || stub == "NtRemoveIoCompletionEx") return "I/O completion wait";
    if (stub == "NtSignalAndWaitForSingleObject") return "SignalObjectAndWait";
    if (Starts(stub, "NtUserMsgWaitFor")) return "MsgWaitForMultipleObjects";
    if (Starts(stub, "Nt")) return std::string(stub.substr(2));
    return std::string(stub);
}

// One stack frame of a sample: the instruction pointer first, then return addresses (innermost first).
struct Frame {
    std::string module;     // file name ("nvd3dumx.dll"), "" unknown
    Mod kind = Mod::Unknown;
    uint32_t func = 0;      // the function's start (RVA) where known, else the address's RVA
    std::string stub;       // frame 0 only: the ntdll system call stub it is in ("NtWaitForSingleObject"), "" none
};

inline std::string Where(const Frame& f) {
    if (f.kind == Mod::Exe) return std::format("exe+{:#x}", f.func);
    if (f.kind == Mod::Ours) return std::format("DS2Fix+{:#x}", f.func);
    if (f.module.empty()) return "?";
    return std::format("{}+{:#x}", f.module, f.func);
}

// The name of one sample. `wait` is set when the thread only waited on another thread of the game (an event, a lock):
// stall.cpp then names what the render thread did.
struct Named {
    std::string label;
    bool wait = false;
};
inline Named Classify(const std::vector<Frame>& frames, size_t maxFrames = 16) {
    Named r;
    if (frames.empty()) return {"?", false};
    size_t n = std::min(frames.size(), maxFrames);
    Sys sys = SysClass(frames[0].stub);
    bool waiting = sys == Sys::Wait || sys == Sys::LockWait || sys == Sys::Sleep || sys == Sys::Yield;
    // A driver, shader compiler, overlay or proxy on the stack (innermost first): that's who the game waited in.
    for (size_t i = 0; i < n; ++i) {
        const Frame& f = frames[i];
        const char* product = nullptr;
        Role role = ModuleRole(f.module, f.kind, &product);
        if (role == Role::None || role == Role::Direct3D) continue;
        // Overlays and injectors by their product name ("Steam overlay", "Overwolf", "ReShade").
        const char* what = role == Role::ShaderCompiler ? "shader compile"
                           : role == Role::Driver       ? "graphics driver"
                           : product                    ? product
                           : role == Role::Overlay      ? "overlay"
                                                        : "proxy DLL";
        r.label = std::format("{} ({}{})", f.module, what, waiting ? ", waiting" : "");
        return r;
    }
    // The caller: the first frame in the game, DS2Fix or another non-system module.
    const Frame* caller = nullptr;
    for (size_t i = 0; i < n && !caller; ++i)
        if (frames[i].kind == Mod::Exe || frames[i].kind == Mod::Ours || frames[i].kind == Mod::Other ||
            frames[i].kind == Mod::GameDir)
            caller = &frames[i];
    bool d3d = false;
    for (size_t i = 0; i < n; ++i)
        if (ModuleRole(frames[i].module, frames[i].kind) == Role::Direct3D) {
            d3d = true;
            if (caller && &frames[i] > caller) d3d = false;  // Direct3D called the game back: not inside it
            break;
        }
    std::string from = caller ? Where(*caller) : std::string("?");
    if (d3d) {
        r.label = std::format("d3d9.dll (Direct3D{})", waiting ? ", waiting" : "");
        return r;
    }
    if (sys != Sys::None) {
        r.label = std::format("{} in {}", SysName(frames[0].stub), from);
        // DS2Fix's import hooks (load time accounting) pass the game's own waits and reads through: name the game too.
        if (caller && caller->kind == Mod::Ours)
            for (size_t i = static_cast<size_t>(caller - frames.data()) + 1; i < n; ++i)
                if (frames[i].kind == Mod::Exe) {
                    r.label += " from " + Where(frames[i]);
                    break;
                }
        r.wait = sys == Sys::Wait || sys == Sys::LockWait;
        return r;
    }
    const Frame& top = frames[0];
    if (top.kind == Mod::Exe) return {std::format("game code exe+{:#x}", top.func), false};
    if (top.kind == Mod::Ours) return {std::format("DS2Fix code +{:#x}", top.func), false};
    if (top.kind == Mod::Other || top.kind == Mod::GameDir) return {Where(top), false};
    if (!top.module.empty()) return {std::format("{} from {}", top.module, from), false};
    return {std::format("? from {}", from), false};
}

// The samples of one frame (or a minute's stalls): label -> count, most first.
struct Tally {
    std::vector<std::pair<std::string, int>> items;
    int total = 0;
    void Add(const std::string& label, int n = 1) {
        total += n;
        for (auto& [l, c] : items)
            if (l == label) {
                c += n;
                return;
            }
        items.push_back({label, n});
    }
    std::vector<std::pair<std::string, int>> Sorted() const {
        auto v = items;
        std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        return v;
    }
    // "nvgpucomp64.dll (shader compile) 80%, Present 20%" (the top `maxItems`, then "other N%").
    std::string Text(size_t maxItems = 3) const {
        if (!total) return {};
        auto v = Sorted();
        std::string s;
        int shown = 0;
        for (size_t i = 0; i < v.size() && i < maxItems; ++i) {
            s += std::format("{}{} {}%", s.empty() ? "" : ", ", v[i].first, (v[i].second * 100 + total / 2) / total);
            shown += v[i].second;
        }
        if (shown < total) s += std::format(", other {}%", ((total - shown) * 100 + total / 2) / total);
        return s;
    }
    std::string Top() const {
        auto v = Sorted();
        return v.empty() ? std::string() : v.front().first;
    }
};

// The per-minute summary: "stalls: 6, mostly in ow-graphics-hook64.dll (overlay) (4)"; "" with none.
inline std::string MinuteText(const Tally& stalls) {
    if (!stalls.total) return {};
    auto v = stalls.Sorted();
    if (v[0].second == 1 && stalls.total > 1)  // each one somewhere else
        return std::format("stalls: {}, each in another place, e.g. {}; {}", stalls.total, v[0].first, v[1].first);
    std::string s = std::format("stalls: {}, mostly in {} ({})", stalls.total, v[0].first, v[0].second);
    if (v.size() > 1) s += std::format(", then {} ({})", v[1].first, v[1].second);
    return s;
}
}  // namespace stalllogic
