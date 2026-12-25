#pragma once
// Vulkan start guard (src/fixes/renderer.cpp): when the next start leaves Vulkan for DirectX 9. Pure, unit tested.
//
// A small file next to the exe (kFile) is written right before DXVK is loaded and deleted once the game got going
// (Going) or is being closed. Still there at the next start = that start died on Vulkan: the game then runs on DirectX 9
// and the file says so (State::Off) until the player asks for Vulkan again, or DXVK, the graphics card or its driver is
// another one. A card or driver that can't do Vulkan (Why::NoGpu) is final: once the game is up on DirectX 9, that becomes
// the saved setting (SaveDirectX9) and the file goes. After a crash the setting stays, as Vulkan may still work.
#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>

namespace rendererlogic {

constexpr const wchar_t* kFile = L"DS2Fix_vulkan.txt";

// The start counts as done: the title / pause menu was shown, or this many frames over this many seconds.
constexpr unsigned long long kGoingFrames = 300;
constexpr double kGoingSeconds = 10;
inline bool Going(unsigned long long frames, double seconds, bool menuShown) {
    return menuShown || (frames >= kGoingFrames && seconds >= kGoingSeconds);
}

// A start that ended together with the Windows session (shutdown, sign-out, power cut) says nothing about Vulkan, unless
// it happens this many times in a row (a driver that takes Windows down with it).
constexpr int kUnclearMax = 2;

enum class State { None, Starting, Crashed, Off };
enum class Why { None, Crashed, Died, NoGpu };  // why Vulkan is off

struct Record {
    State state = State::None;
    Why why = Why::None;
    uint64_t pid = 0, created = 0;  // the process that wrote it, and when that process started
    uint64_t session = 0;           // the Windows sign-in it ran in
    uint64_t setup = 0;             // DXVK's dll, the graphics cards and their drivers (Hash)
    int unclear = 0;                // starts in a row that ended with the Windows session
    bool told = false;              // Off: the player saw the message
};

struct Now {
    uint64_t session = 0, setup = 0;
    bool writerRuns = false;  // the process that wrote the record still runs (the game started twice)
};

enum class Reason {
    Normal,         // nothing on record
    OtherInstance,  // another game is starting on Vulkan right now: leave its record alone
    SessionEnded,   // the last start ended with the Windows session: Vulkan once more
    NewSetup,       // it was off, but DXVK / the card / the driver changed: Vulkan once more
    Failed,         // the last start died: DirectX 9 from now on
    StillOff,       // DirectX 9 since an earlier start
};

struct Decision {
    bool vulkan = true;
    Reason reason = Reason::Normal;
    Record next;  // vulkan: its `unclear` goes into the Starting record; else the Off record to keep
};

inline Decision Decide(const Record& r, const Now& now) {
    Decision d;
    auto off = [&](Why why) {
        d.vulkan = false;
        d.reason = Reason::Failed;
        d.next.state = State::Off;
        d.next.why = why;
        d.next.setup = now.setup;
    };
    switch (r.state) {
        case State::None: break;
        case State::Crashed: off(Why::Crashed); break;
        case State::Starting:
            if (now.writerRuns) {
                d.reason = Reason::OtherInstance;
            } else if (r.session == now.session || r.unclear + 1 >= kUnclearMax) {
                off(Why::Died);
            } else {
                d.reason = Reason::SessionEnded;
                d.next.unclear = r.unclear + 1;
            }
            break;
        case State::Off:
            if (r.setup != now.setup) {
                d.reason = Reason::NewSetup;
            } else {
                d.vulkan = false;
                d.reason = Reason::StillOff;
                d.next = r;
            }
            break;
    }
    return d;
}

// FNV-1a, to tell one setup from another.
inline uint64_t Hash(std::string_view s, uint64_t h = 14695981039346656037ull) {
    for (unsigned char c : s) h = (h ^ c) * 1099511628211ull;
    return h;
}

// ---- the file: "key=value" lines; other lines are for the reader. Anything unreadable = State::None (Vulkan is tried).
inline const char* Name(State s) {
    switch (s) {
        case State::Starting: return "starting";
        case State::Crashed: return "crashed";
        case State::Off: return "off";
        default: return "none";
    }
}
inline const char* Name(Why w) {
    switch (w) {
        case Why::Crashed: return "crashed";
        case Why::Died: return "died";
        case Why::NoGpu: return "nogpu";
        default: return "none";
    }
}

inline std::string Write(const Record& r) {
    std::string s =
        r.state == State::Off
            ? "DS2Fix runs the game on DirectX 9 because Vulkan did not work on this PC. To try Vulkan again, delete this file\r\n"
              "(or choose Mod Settings > Graphics > Try Vulkan again) and restart the game.\r\n"
            : "The game is starting on Vulkan. DS2Fix deletes this file once the game runs.\r\n";
    auto line = [&](const char* key, const std::string& v) { s += std::string(key) + "=" + v + "\r\n"; };
    line("state", Name(r.state));
    line("why", Name(r.why));
    line("pid", std::to_string(r.pid));
    line("created", std::to_string(r.created));
    line("session", std::to_string(r.session));
    line("setup", std::to_string(r.setup));
    line("unclear", std::to_string(r.unclear));
    line("told", r.told ? "1" : "0");
    return s;
}

inline Record Parse(std::string_view text) {
    auto value = [&](std::string_view key) -> std::string_view {
        for (size_t at = 0; at < text.size();) {
            size_t end = text.find('\n', at);
            if (end == std::string_view::npos) end = text.size();
            std::string_view l = text.substr(at, end - at);
            if (!l.empty() && l.back() == '\r') l.remove_suffix(1);
            if (l.size() > key.size() && l.substr(0, key.size()) == key && l[key.size()] == '=') return l.substr(key.size() + 1);
            at = end + 1;
        }
        return {};
    };
    auto number = [&](std::string_view key) {
        std::string_view v = value(key);
        uint64_t n = 0;
        std::from_chars(v.data(), v.data() + v.size(), n);
        return n;
    };
    Record r;
    for (State s : {State::Starting, State::Crashed, State::Off})
        if (value("state") == Name(s)) r.state = s;
    if (r.state == State::None) return r;
    for (Why w : {Why::Crashed, Why::Died, Why::NoGpu})
        if (value("why") == Name(w)) r.why = w;
    r.pid = number("pid");
    r.created = number("created");
    r.session = number("session");
    r.setup = number("setup");
    r.unclear = number("unclear") > 100 ? 0 : static_cast<int>(number("unclear"));
    r.told = value("told") == "1";
    return r;
}

// Vulkan can't work here: [Graphics] Renderer = DirectX9 is saved.
inline bool SaveDirectX9(Why w) { return w == Why::NoGpu; }

// ---- texts
inline const char* WhyText(Why w) {
    switch (w) {
        case Why::Crashed: return "the game crashed while it started on Vulkan";
        case Why::Died: return "the game stopped while it started on Vulkan";
        case Why::NoGpu: return "the graphics card or its driver does not support what Vulkan (DXVK) needs";
        default: return "Vulkan did not start";
    }
}
inline const char* SavedToast() {
    return "DS2Fix: this graphics card or its driver doesn't support Vulkan,\nso the renderer is now set to DirectX 9.\n"
           "You can change it in Mod Settings > Graphics > Renderer.";
}
inline std::string Toast(Why w) {
    return std::string(w == Why::NoGpu ? "DS2Fix: Vulkan doesn't work with this graphics card or driver,\n"
                                       : "DS2Fix: the game didn't get going on Vulkan last time,\n") +
           "so the game runs on DirectX 9.\nTo try Vulkan again: Mod Settings > Graphics > Try Vulkan again.";
}
}  // namespace rendererlogic
