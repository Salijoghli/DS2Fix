#pragma once
// Traversal log (diag/traversal.cpp, docs/development.md "Traversal log"): the decisions, pure and unit tested
// (tests/test_traversallog.cpp). Fed once per gameplay frame with Death's move state name, position, the frame time and
// the gear / jump presses that arrived; writes one compact line per traversal state change (Death Grip hooks, zips,
// ceiling grabs and jumps, Grab Air hits and misses, wall runs, poles, ledges, falls, kill regions), grouped into chains
// (a chain ends after kChainGap seconds out of every traversal / air state) with a summary line per chain.
// Marks: "BACKWARDS" (horizontal velocity against the last zip's direction for kBackTime in a swing state), "after hook"
// (a wall run starting within kAfterHook seconds of a hook state). Rate limits: kChainDetail full lines per chain (then
// only the notable ones; the chain's path in the summary keeps the rest), kPerMinute lines a minute in all.
// The last kReportSeconds of lines are kept for the problem report's summary.txt.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace traversallog {

constexpr double kChainGap = 1.5;      // seconds out of every traversal / air state that end a chain
constexpr double kAfterHook = 1.0;     // a wall run this soon after a hook state is marked "after hook"
constexpr int kChainDetail = 48;       // full lines per chain; after that only notable ones
constexpr int kPerMinute = 200;        // lines a minute at most (chain summaries always pass)
constexpr double kReportSeconds = 120; // the report's "Traversal (last 2 min)" block
constexpr size_t kKeepLines = 400;     // lines kept for the report at most
constexpr size_t kKeepChains = 3;      // chain summary lines the report keeps also when older than kReportSeconds
constexpr float kBackSpeed = 150.0f;   // units/s of horizontal speed before a direction counts
constexpr float kBackDot = -0.5f;      // velocity . zip direction below this (more than 120 degrees off) = backwards
constexpr double kBackTime = 0.08;     // ... for this long (and two frames at least)
constexpr size_t kPathChars = 240;     // the chain path in the summary line

// ---- state names
enum Flag : unsigned {
    kHook = 1u << 0,      // a Death Grip state (GhostHook*, BeamNub*)
    kZip = 1u << 1,       // GhostHook - Zip
    kNubGrab = 1u << 2,   // a hook caught: Traversal BeamNub Grab Ceiling / Grab From WallRunV
    kCeilJump = 1u << 3,  // Traversal BeamNub - CeilingJump
    kGrabAir = 1u << 4,   // GhostHook - Grab / Grab Air (the press, before the zip)
    kMiss = 1u << 5,      // GhostHook - Grab Air Miss
    kWallV = 1u << 6,     // vertical wall run (WallRunV...)
    kWallH = 1u << 7,     // horizontal wall run (WallRunL / R / H)
    kPole = 1u << 8,      // PoleClimb...
    kLedge = 1u << 9,     // Ledge...
    kFall = 1u << 10,     // Fall, Traversal Fall, Ghosthook - Fall
    kKill = 1u << 11,     // KillRegion - ... (fell out of the level: death and respawn)
    kWallHook = 1u << 12, // Grab From WallRun (a wall hook: ends in a wall run by design)
    kJump = 1u << 13,     // any other Jump state (in the air)
    kTraversal = 1u << 14,// a "Traversal ..." state not named above
};
constexpr unsigned kWall = kWallV | kWallH;
constexpr unsigned kStartsChain = kHook | kWall | kPole | kLedge | kKill | kTraversal;
constexpr unsigned kBusy = kStartsChain | kFall | kJump;  // a chain doesn't end in these

inline bool Has(std::string_view s, std::string_view p) { return s.find(p) != std::string_view::npos; }
inline bool Starts(std::string_view s, std::string_view p) { return s.substr(0, p.size()) == p; }

inline unsigned Classify(std::string_view s) {
    unsigned f = 0;
    bool ghost = Starts(s, "GhostHook") || Starts(s, "Ghosthook");
    bool nub = Has(s, "BeamNub");
    if (ghost || nub) f |= kHook;
    if (ghost && Has(s, "- Zip")) f |= kZip;
    if (ghost && Has(s, "Grab Air Miss")) f |= kMiss;
    else if (ghost && Has(s, "- Grab")) f |= kGrabAir;
    if (nub && (Has(s, "Grab Ceiling") || Has(s, "BeamNub Grab"))) f |= kNubGrab;
    if (nub && Has(s, "Grab From WallRun")) f |= kWallHook;
    if (nub && Has(s, "CeilingJump")) f |= kCeilJump;
    if (!nub && Has(s, "WallRun")) f |= Has(s, "WallRunV") ? kWallV : kWallH;
    if (Has(s, "Pole")) f |= kPole;
    if (Has(s, "Ledge")) f |= kLedge;
    if (Starts(s, "KillRegion")) f |= kKill;
    else if (Has(s, "Fall") && !nub) f |= kFall;
    if (!f && Has(s, "Jump")) f |= kJump;
    if (!f && Starts(s, "Traversal")) f |= kTraversal;
    return f;
}

// Short name for the chain path ("" = leave out: a kill region's respawn / recover steps).
inline std::string Abbrev(std::string_view s) {
    unsigned f = Classify(s);
    if (f & kKill) return Has(s, "Death") || !Has(s, "Re") ? "KILL" : "";
    if (f & kMiss) return "MISS";
    if (f & kZip) return "Z";
    if (f & kWallHook) return "GW";
    if (Has(s, "ZipSwitch")) return "ZS";
    if (f & kNubGrab) return "GC";
    if (f & kCeilJump) return "CJ";
    if (f & kGrabAir) return Has(s, "Air") ? "GA" : "G";
    if (f & kWallV) return "WV";
    if (f & kWallH) return "WH";
    if (f & kPole) return "P";
    if (f & kLedge) return "L";
    if (f & kFall) return "F";
    if (f & kHook) return "H";
    if (Has(s, "Jump")) return "J";
    if (Has(s, "Land")) return "Land";
    if (Has(s, "Idle") || Has(s, "Move")) return "Idle";
    return std::string(s.substr(0, 12));
}

// ---- angles (yaw: degrees around world Z, 0 = +X, 90 = +Y, as the camera's)
inline float Wrap360(float a) {
    a = std::fmod(a, 360.0f);
    return a < 0 ? a + 360.0f : a;
}
inline float AngleDiff(float a, float b) {  // a - b in -180..180
    float d = std::fmod(a - b, 360.0f);
    if (d > 180.0f) d -= 360.0f;
    if (d < -180.0f) d += 360.0f;
    return d;
}
inline float YawOf(float x, float y) { return Wrap360(std::atan2(y, x) * 57.29578f); }
// The character's heading (its own units: degrees, other zero and maybe other sense) as a yaw, from the headings the
// game gives for +X (hX) and +Y (hY).
inline float YawFromHeading(float h, float hX, float hY) {
    float d = AngleDiff(hX, hY);  // +-90
    if (std::fabs(d) < 1.0f) return NAN;
    return Wrap360(90.0f + AngleDiff(h, hY) * (-90.0f / d));
}

// ---- frames per second over the last second
struct FpsWindow {
    std::deque<float> dts;
    double sum = 0;
    void Add(float dt) {
        if (dt <= 0) return;
        dts.push_back(dt), sum += dt;
        while (dts.size() > 1 && (sum - dts.front() >= 1.0 || dts.size() > 1000)) sum -= dts.front(), dts.pop_front();
    }
    bool Full() const { return sum >= 0.95; }
    float Fps() const { return sum > 0 ? static_cast<float>(dts.size() / sum) : 0.0f; }
    void Clear() { dts.clear(), sum = 0; }
};

// ---- backwards: horizontal velocity against the last zip's direction
struct Reversal {
    float ref[2] = {};
    bool haveRef = false, flagged = false;
    double backT = 0;
    int frames = 0;
    // Sets the swing direction (horizontal); ignored when it is too short to have one (a hook straight overhead).
    void SetRef(float dx, float dy) {
        float l = std::hypot(dx, dy);
        if (l < 50.0f) return;
        ref[0] = dx / l, ref[1] = dy / l, haveRef = true;
    }
    void Clear() { haveRef = flagged = false, backT = 0, frames = 0; }
    void NewState() { flagged = false, backT = 0, frames = 0; }
    // One frame: velocity (units/s), the game's step (s), and whether this state is one where moving against the swing
    // means something. True once per state when it turns backwards.
    bool Update(float vx, float vy, double dt, bool check) {
        if (!haveRef || !check || flagged) return backT = 0, frames = 0, false;
        float sp = std::hypot(vx, vy);
        if (sp < kBackSpeed || (vx * ref[0] + vy * ref[1]) / sp >= kBackDot) return backT = 0, frames = 0, false;
        backT += dt, ++frames;
        if (backT >= kBackTime && frames >= 2) return flagged = true;
        return false;
    }
    float RefYaw() const { return YawOf(ref[0], ref[1]); }
};

// ---- rate limit: lines per minute
struct RateCap {
    double windowStart = -1;
    int used = 0, dropped = 0;
    // A line at `now`: true = write it. `left` gets the lines dropped in the window that just ended (0 if none).
    bool Take(double now, int& left, bool always = false) {
        left = 0;
        if (windowStart < 0 || now - windowStart >= 60.0) {
            left = dropped;
            windowStart = now, used = 0, dropped = 0;
        }
        if (always || used < kPerMinute) return ++used, true;
        ++dropped;
        return false;
    }
};

// ---- per frame
struct Input {
    double now = 0;           // seconds, monotonic
    double dt = 0;            // this frame (time since the last one)
    const char* state = "";
    float pos[3] = {};
    bool posOk = false;
    int gear = 0, gearKept = 0, jump = 0, jumpKept = 0;  // presses that arrived this frame / of them kept by the latch
};
// What is read only for a line (heading, camera, Death Grip target): the caller's live reads, a fake in tests.
struct Sampler {
    virtual ~Sampler() = default;
    virtual bool Face(float& yaw) = 0;
    virtual bool Cam(float& yaw) = 0;
    virtual bool Target(float pos[3]) = 0;  // the Death Grip target, false if none
};

struct Chain {
    int id = 0;
    double t = 0, quiet = 0;
    int hooks = 0, zips = 0, misses = 0, falls = 0, kills = 0, walls = 0, wallsAfterHook = 0, poles = 0, ledges = 0,
        backwards = 0, zipsBack = 0, gear = 0, gearKept = 0, jump = 0, jumpKept = 0, lines = 0, leftOut = 0;
    float lowFps = 0, longestMs = 0;
    std::string path, lastAbbrev;
};

inline std::string Summary(const Chain& c, const char* how) {
    std::string s = std::format("#{} {} after {:.1f} s: hooks {} (zips {}), misses {}, falls {}, kills {}, wall runs {}", c.id, how,
                        c.t, c.hooks, c.zips, c.misses, c.falls, c.kills, c.walls);
    if (c.wallsAfterHook) s += std::format(" ({} after hook)", c.wallsAfterHook);
    s += std::format(", poles {}", c.poles);
    if (c.ledges) s += std::format(", ledges {}", c.ledges);
    s += std::format(", BACKWARDS {}", c.backwards);
    if (c.zipsBack) s += std::format(", zips back {}", c.zipsBack);
    s += std::format("; presses gear {} ({} kept) jump {} ({} kept); fps lowest ", c.gear, c.gearKept,
             c.jump, c.jumpKept);
    s += c.lowFps > 0 ? std::format("{:.0f}", c.lowFps) : std::string("?");
    s += std::format(", longest frame {:.0f} ms; path {}; {} lines", c.longestMs, c.path, c.lines);
    if (c.leftOut) s += std::format(" ({} left out)", c.leftOut);
    return s;
}

class Tracker {
public:
    struct Kept {
        double t;
        std::string text;
    };

    // One gameplay frame. Lines to log go to `out` (without the "Traversal: " prefix).
    void Frame(const Input& in, Sampler& smp, std::vector<std::string>& out) {
        fps_.Add(static_cast<float>(in.dt));
        frame_++;
        if (in.gear) lastGear_ = frame_, lastGearKept_ = in.gearKept > 0;
        if (in.jump) lastJump_ = frame_, lastJumpKept_ = in.jumpKept > 0;
        const double step = std::min(in.dt, 0.1);  // the engine clamps its dt to 0.1 s
        float v[3] = {};
        bool vOk = in.posOk && prevOk_ && step > 0;
        if (vOk)
            for (int i = 0; i < 3; ++i) v[i] = static_cast<float>((in.pos[i] - prev_[i]) / step);
        if (in.posOk) std::memcpy(prev_, in.pos, sizeof prev_), prevOk_ = true;
        else prevOk_ = false;

        const bool changed = std::strcmp(in.state, state_.c_str()) != 0;
        const unsigned f = Classify(in.state), pf = flags_;
        if (open_) {
            chain_.t += in.dt;
            chain_.gear += in.gear, chain_.gearKept += in.gearKept, chain_.jump += in.jump, chain_.jumpKept += in.jumpKept;
            chain_.longestMs = std::max(chain_.longestMs, static_cast<float>(in.dt * 1000));
            if (fps_.Full()) chain_.lowFps = chain_.lowFps > 0 ? std::min(chain_.lowFps, fps_.Fps()) : fps_.Fps();
        }
        if (f & kHook) lastHookT_ = in.now;

        if (changed) {
            std::string from = state_;
            state_ = in.state, flags_ = f;
            back_.NewState();
            if (!open_ && (f & kStartsChain)) Start();
            if (open_) OnChange(in, smp, f, pf, from, v, vOk, out);
        }
        if (!open_) return;
        // Backwards: in a swing state (hook / air), not on walls, poles, ledges or in a kill region.
        bool check = (f & (kHook | kFall | kJump | kMiss)) && !(f & (kWall | kPole | kLedge | kKill | kNubGrab));
        if (vOk && back_.Update(v[0], v[1], step, check)) {
            ++chain_.backwards;
            Emit(in, Line(in, smp, f, v, vOk, std::string(), std::format("BACKWARDS (moving {:.0f}, swing {:.0f})",
                                                                   YawOf(v[0], v[1]), back_.RefYaw())),
                 out);
        }
        chain_.quiet = (f & kBusy) ? 0 : chain_.quiet + in.dt;
        if (chain_.quiet >= kChainGap) Close(in.now, "ended", out);
    }

    // Not in gameplay (menus, pause, cinematics): the chain waits; the next frame's velocity starts fresh.
    void Pause() { prevOk_ = false; }
    // A level load / no player: the open chain ends.
    void Break(double now, std::vector<std::string>& out) {
        prevOk_ = false;
        state_.clear(), flags_ = 0;
        if (open_) Close(now, "cut by a load", out);
    }

    // The report: lines of the last kReportSeconds (oldest first, "-<age> s  <line>"), the open chain's state last.
    std::vector<std::string> Recent(double now) const {
        std::vector<std::string> r;
        for (const auto& k : summaries_)  // the last chains, also when they are older than the window
            if (now - k.t > kReportSeconds) r.push_back(std::format("-{:5.0f} s  ", now - k.t) + k.text);
        for (const auto& k : kept_)
            if (now - k.t <= kReportSeconds) r.push_back(std::format("-{:5.1f} s  ", now - k.t) + k.text);
        if (open_) r.push_back("now      chain " + Summary(chain_, "still going"));
        return r;
    }
    bool Open() const { return open_; }
    const Chain& Current() const { return chain_; }
    int Chains() const { return chains_; }

private:
    void Start() {
        open_ = true;
        chain_ = Chain{};
        chain_.id = ++chains_;
        back_.Clear();
        if (fps_.Full()) chain_.lowFps = fps_.Fps();
        // The press that started it may have come a frame or two before (a Grab follows the gear press).
        if (lastGear_ && frame_ - lastGear_ <= 2) ++chain_.gear, chain_.gearKept += lastGearKept_;
        if (lastJump_ && frame_ - lastJump_ <= 2) ++chain_.jump, chain_.jumpKept += lastJumpKept_;
    }
    void Close(double now, const char* how, std::vector<std::string>& out) {
        open_ = false;
        int left = 0;
        rate_.Take(now, left, true);
        Flush(now, left, out);
        Push(now, "chain " + Summary(chain_, how), out);
        summaries_.push_back(kept_.back());
        if (summaries_.size() > kKeepChains) summaries_.pop_front();
        back_.Clear();
    }
    void OnChange(const Input& in, Sampler& smp, unsigned f, unsigned pf, const std::string& from, const float v[3],
                  bool vOk, std::vector<std::string>& out) {
        std::string note;
        bool notable = chain_.lines == 0;
        auto entered = [&](unsigned bit) { return (f & bit) && !(pf & bit); };
        if (f & kZip) ++chain_.zips;
        if (f & kNubGrab) ++chain_.hooks;
        if (f & kMiss) ++chain_.misses, notable = true;
        if (entered(kFall)) ++chain_.falls, notable = true;
        if (entered(kKill)) ++chain_.kills, notable = true;
        if (entered(kPole)) ++chain_.poles;
        if (entered(kLedge)) ++chain_.ledges;
        if ((pf & kWall) && !(f & kWall)) note = std::format("wall run ended after {:.2f} s", in.now - wallT_), notable = true;
        if (entered(kWall)) {
            ++chain_.walls, notable = true, wallT_ = in.now;
            if ((pf & kHook) || in.now - lastHookT_ <= kAfterHook) {
                ++chain_.wallsAfterHook;
                note = (pf & kWallHook) ? "after hook (wall hook)" : std::format("after hook ({:.2f} s)", in.now - lastHookT_);
            }
        }
        if (f & kZip) {  // the swing direction: toward the hook; a zip against the last one is marked
            float t[3];
            if (in.posOk && smp.Target(t)) {
                Reversal before = back_;
                back_.SetRef(t[0] - in.pos[0], t[1] - in.pos[1]);
                if (before.haveRef && back_.haveRef &&
                    before.ref[0] * back_.ref[0] + before.ref[1] * back_.ref[1] < kBackDot) {
                    ++chain_.zipsBack, notable = true;
                    note = std::format("zip back (toward {:.0f}, the last zip {:.0f})", back_.RefYaw(), before.RefYaw());
                }
            }
        }
        std::string a = Abbrev(in.state);
        if (!a.empty() && a != chain_.lastAbbrev) {
            if (chain_.path.size() < kPathChars) chain_.path += (chain_.path.empty() ? "" : " ") + a;
            else if (chain_.path.back() != '.') chain_.path += " ...";
            chain_.lastAbbrev = a;
        }
        if (!notable && chain_.lines >= kChainDetail) {
            ++chain_.leftOut;
            return;
        }
        Emit(in, Line(in, smp, f, v, vOk, chain_.lines == 0 ? from : std::string(), note), out);
    }
    void Emit(const Input& in, const std::string& text, std::vector<std::string>& out) {
        int left = 0;
        bool ok = rate_.Take(in.now, left);
        Flush(in.now, left, out);
        if (!ok) {
            ++chain_.leftOut;
            return;
        }
        ++chain_.lines;
        Push(in.now, text, out);
    }
    void Flush(double now, int left, std::vector<std::string>& out) {
        if (left) Push(now, std::format("{} lines left out in the last minute (over {})", left, kPerMinute), out);
    }
    void Push(double now, std::string text, std::vector<std::string>& out) {
        kept_.push_back({now, text});
        while (!kept_.empty() && (kept_.size() > kKeepLines || now - kept_.front().t > kReportSeconds)) kept_.pop_front();
        out.push_back(std::move(text));
    }
    std::string Line(const Input& in, Sampler& smp, unsigned f, const float v[3], bool vOk, const std::string& from,
                     const std::string& note) {
        std::string s = std::format("#{} +{:.3f} '{}'", chain_.id, chain_.t, in.state);
        if (!from.empty()) s += " from '" + from + "'";
        if (in.posOk) s += std::format(" at ({:.0f}, {:.0f}, {:.0f})", in.pos[0], in.pos[1], in.pos[2]);
        float hs = std::hypot(v[0], v[1]);
        if (vOk) s += hs >= 1.0f ? std::format(" vel {:.0f} u/s yaw {:.0f} up {:.0f}", hs, YawOf(v[0], v[1]), v[2])
                                 : std::format(" vel 0 up {:.0f}", v[2]);
        float face = 0, cam = 0;
        bool faceOk = smp.Face(face);
        if (faceOk) s += std::format(" face {:.0f}", face);
        if (smp.Cam(cam)) s += std::format(" cam {:.0f}", cam);
        float t[3];
        if ((f & kHook) && !(f & kMiss) && in.posOk && smp.Target(t)) {
            float dx = t[0] - in.pos[0], dy = t[1] - in.pos[1], dz = t[2] - in.pos[2];
            s += std::format(" nub ({:.0f}, {:.0f}, {:.0f}) dist {:.0f}", t[0], t[1], t[2], std::sqrt(dx * dx + dy * dy + dz * dz));
            if (faceOk && std::hypot(dx, dy) >= 1.0f) s += std::format(" off {:.0f}", AngleDiff(YawOf(dx, dy), face));
        }
        s += std::format(" | dt {:.1f} ms", in.dt * 1000);
        s += fps_.Full() ? std::format(" {:.0f} fps", fps_.Fps()) : std::string(" fps ?");
        auto press = [&](const char* name, uint64_t at, bool kept) {
            if (!at || frame_ - at > 2) return;
            s += std::format(" {}", name);
            if (frame_ != at) s += std::format(" -{}f", static_cast<int>(frame_ - at));
            if (kept) s += " kept";
        };
        press("gear", lastGear_, lastGearKept_);
        press("jump", lastJump_, lastJumpKept_);
        if (!note.empty()) s += " | " + note;
        return s;
    }

    FpsWindow fps_;
    Reversal back_;
    RateCap rate_;
    Chain chain_;
    std::deque<Kept> kept_, summaries_;
    std::string state_;
    unsigned flags_ = 0;
    bool open_ = false, prevOk_ = false;
    float prev_[3] = {};
    double lastHookT_ = -1e9, wallT_ = 0;
    uint64_t frame_ = 0, lastGear_ = 0, lastJump_ = 0;
    bool lastGearKept_ = false, lastJumpKept_ = false;
    int chains_ = 0;
};

}  // namespace traversallog
