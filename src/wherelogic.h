#pragma once
// Where Death is, in the form the dev toolkit (src/fixes/devtools.h) takes to go back there: for problem reports
// (summary.txt "Where" block and a ready DS2Fix_devtest file in the zip) and the "Where:" lines of DS2Fix.log. Pure
// (devplaces tables only), unit tested in tests/test_where.cpp; the game side is in devtools.cpp (Snapshot).
//
// The level region: the region of the waypoint nearest Death in his world (3D; the region's own spawn / cell centre
// if the world has no waypoints), the same pick as the toolkit's loadpos. The game itself only keeps the map area
// (DSMapManager +0x50, e.g. Z1_OS), which is recorded next to it.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "devplaces_list.h"

namespace wherelogic {

// The dev toolkit's gear= keys and the item class each one gives.
struct Gear {
    const char* key;
    const char* cls;
};
inline constexpr Gear kGear[] = {
    {"deathgrip", "gear_ghosthook/death_ghosthook"},
    {"voidwalker", "gear_voidwalker/death_voidwalker"},
    {"redemption", "gear_gun/gear_gun"},
    {"interdiction", "gear_deadlords/gear_deadlords"},
    {"soulsplitter", "gear_splitter/playergearsplitter"},
};

struct Snapshot {
    bool ok = false;                     // a player was seen
    std::string world;                   // script name (World, Z2_World, ...)
    float pos[3] = {};
    std::string mapArea;                 // the game's map area (Z1_OS, Z2_MD3, ...), "" unknown
    int level = -1;                      // Death's level, -1 unknown
    std::vector<std::string> gear;       // kGear keys held
    bool gearKnown = false;              // the inventory could be read
    std::vector<std::string> equipped;   // "<slot>: <text>" lines
    double age = 0;                      // seconds since it was taken
    bool camOk = false;                  // the rendered camera below was read (problem reports only)
    float camPos[3] = {};
    float camYaw = 0, camPitch = 0;      // view yaw around world Z / pitch above the horizon, degrees
};

struct Spot {
    int region = -1;          // devplaces::kRegions index, -1 none in this world
    int waypoint = -1;        // nearest devplaces::kWaypoints index, -1 none
    double waypointDist = 0;
    int fastTravel = -1;      // nearest devplaces::kFastTravel index (by its spawn waypoint), -1 none
    double fastTravelDist = 0;
};

inline bool IEq(const char* a, const char* b) {
    for (; *a && *b; ++a, ++b) {
        char x = *a >= 'A' && *a <= 'Z' ? static_cast<char>(*a + 32) : *a;
        char y = *b >= 'A' && *b <= 'Z' ? static_cast<char>(*b + 32) : *b;
        if (x != y) return false;
    }
    return *a == *b;
}

inline double Dist(const float a[3], const float b[3]) {
    double dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

inline bool InWorld(int region, const std::string& world) {
    return IEq(devplaces::kWorlds[devplaces::kRegions[region].world].script, world.c_str());
}

// Where fast travel point `i` puts Death: its spawn waypoint in its region; null if not in the table. Looked up once.
inline const float* FastTravelPos(size_t i) {
    static const std::vector<const float*> kPos = [] {
        std::vector<const float*> v;
        for (auto& f : devplaces::kFastTravel) {
            const float* p = nullptr;
            for (auto& w : devplaces::kWaypoints)
                if (IEq(w.name, f.spawn) && IEq(devplaces::kRegions[w.region].name, f.region)) {
                    p = w.pos;
                    break;
                }
            v.push_back(p);
        }
        return v;
    }();
    return i < kPos.size() ? kPos[i] : nullptr;
}

inline Spot Locate(const std::string& world, const float p[3]) {
    Spot s;
    double best = 1e300;
    int i = 0;
    for (auto& w : devplaces::kWaypoints) {
        if (InWorld(w.region, world)) {
            double d = Dist(w.pos, p);
            if (d < best) best = d, s.waypoint = i;
        }
        ++i;
    }
    if (s.waypoint >= 0) {
        s.waypointDist = best;
        s.region = devplaces::kWaypoints[s.waypoint].region;
    } else {
        i = 0;
        for (auto& r : devplaces::kRegions) {
            if (r.hasPos && InWorld(i, world)) {
                double d = Dist(r.pos, p);
                if (d < best) best = d, s.region = i;
            }
            ++i;
        }
    }
    best = 1e300;
    i = 0;
    for (auto& f : devplaces::kFastTravel) {
        const float* fp = IEq(f.world, world.c_str()) ? FastTravelPos(static_cast<size_t>(i)) : nullptr;
        if (fp) {
            double d = Dist(fp, p);
            if (d < best) best = d, s.fastTravel = i, s.fastTravelDist = d;
        }
        ++i;
    }
    return s;
}

inline std::string Num(float v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.0f", v);
    return std::strcmp(b, "-0") == 0 ? "0" : b;
}
inline std::string Coords(const float p[3]) { return Num(p[0]) + "," + Num(p[1]) + "," + Num(p[2]); }

// "goto=<region>/<x>,<y>,<z>" ("" without a player or region).
inline std::string GotoCommand(const Snapshot& w, const Spot& s) {
    if (!w.ok || s.region < 0) return "";
    return std::string("goto=") + devplaces::kRegions[s.region].name + "/" + Coords(w.pos);
}

// What the "Where:" log line changes on.
inline std::string Key(const Snapshot& w, const Spot& s) {
    if (!w.ok) return "";
    return w.world + "|" + (s.region >= 0 ? devplaces::kRegions[s.region].name : "") + "|" + w.mapArea;
}

// One line for DS2Fix.log: "Where: World Z1_OS_01 (map Z1_OS) at 20100,-1100,13034, 50 from waypoint
// Z1_OS_01_Respawn_Wpt; goto=Z1_OS_01/20100,-1100,13034".
inline std::string LogLine(const Snapshot& w, const Spot& s) {
    if (!w.ok) return "Where: no player";
    std::string out = "Where: " + w.world + " " + (s.region >= 0 ? devplaces::kRegions[s.region].name : "(no known region)");
    if (!w.mapArea.empty()) out += " (map " + w.mapArea + ")";
    out += " at " + Coords(w.pos);
    if (w.level >= 0) out += ", level " + std::to_string(w.level);
    if (s.waypoint >= 0)
        out += ", " + Num(static_cast<float>(s.waypointDist)) + " from waypoint " + devplaces::kWaypoints[s.waypoint].name;
    if (std::string g = GotoCommand(w, s); !g.empty()) out += "; " + g;
    return out;
}

// "at x,y,z, yaw Y, pitch P (degrees)": where the camera stood and looked ("" unread). For spots where something
// shows only from one direction (shadows that vanish at some view angles, ...).
inline std::string CameraText(const Snapshot& w) {
    if (!w.camOk) return "";
    return "at " + Coords(w.camPos) + ", yaw " + Num(w.camYaw) + ", pitch " + Num(w.camPitch) + " (degrees)";
}

// The "Where" block of summary.txt (lines without a line break).
inline std::vector<std::string> Block(const Snapshot& w, const Spot& s) {
    std::vector<std::string> v;
    if (!w.ok) {
        v.push_back("  unknown (no save was loaded this run, or the toolkit isn't installed)");
        return v;
    }
    char age[64] = "";
    if (w.age >= 2) std::snprintf(age, sizeof age, " (as of %.0f s before the export)", w.age);
    v.push_back("  World:      " + w.world + age);
    v.push_back("  Region:     " + std::string(s.region >= 0 ? devplaces::kRegions[s.region].name : "(none known in this world)") +
                (w.mapArea.empty() ? "" : "   map area " + w.mapArea));
    v.push_back("  Position:   " + Coords(w.pos));
    if (w.camOk) v.push_back("  Camera:     " + CameraText(w));
    if (s.waypoint >= 0)
        v.push_back("  Waypoint:   " + std::string(devplaces::kWaypoints[s.waypoint].name) + " (" +
                    devplaces::kRegions[devplaces::kWaypoints[s.waypoint].region].name + "), " +
                    Num(static_cast<float>(s.waypointDist)) + " away");
    if (s.fastTravel >= 0)
        v.push_back("  Fast travel: " + std::string(devplaces::kFastTravel[s.fastTravel].icon) + " (" +
                    devplaces::kFastTravel[s.fastTravel].region + "), " + Num(static_cast<float>(s.fastTravelDist)) + " away");
    v.push_back("  Level:      " + (w.level >= 0 ? std::to_string(w.level) : std::string("?")));
    std::string gear;
    for (auto& g : w.gear) gear += (gear.empty() ? "" : ", ") + g;
    v.push_back("  Gear:       " + (w.gearKnown ? (gear.empty() ? std::string("none") : gear) : std::string("?")));
    for (auto& e : w.equipped) v.push_back("  " + e);
    if (std::string g = GotoCommand(w, s); !g.empty()) v.push_back("  Go there:   " + g + "   (dev toolkit; see DS2Fix_devtest)");
    return v;
}

// A DS2Fix_devtest flag file that recreates the spot: level, gear, then the travel (the last command, so Death ends
// up there). '#' lines are skipped by the toolkit; no ';' in them (the toolkit splits commands on it).
inline std::string DevtestFile(const Snapshot& w, const Spot& s) {
    std::string g = GotoCommand(w, s);
    if (g.empty()) return "";
    std::string out = "# DS2Fix dev toolkit: recreates the spot of a problem report (put next to Darksiders2.exe as\n"
                      "# DS2Fix_devtest, load any save, play a few seconds). It changes the loaded game, saves are\n"
                      "# redirected while it runs.\n";
    std::string line = LogLine(w, s);
    for (auto& c : line)
        if (c == ';') c = ',';
    out += "# " + line + "\n";
    out += "delay=3\n";
    if (w.level > 0) out += "level=" + std::to_string(w.level) + "\n";
    for (auto& k : w.gear) out += "gear=" + k + "\n";
    out += g + "\n";
    return out;
}

// Logs a "Where:" line once per change: true when `key` differs from the last one logged and has held for `settle`
// seconds (no flapping between two regions at a border). An empty key (no player) is never logged.
class ChangeTracker {
public:
    bool Update(const std::string& key, double now, double settle = 3.0) {
        if (key != pending_) {
            pending_ = key;
            since_ = now;
        }
        if (key.empty() || key == logged_ || now - since_ < settle) return false;
        logged_ = key;
        return true;
    }

private:
    std::string logged_, pending_;
    double since_ = 0;
};

// ---- the toolkit's travel (devtools.cpp goto / fasttravel / travel)

// Region / waypoint by name (no case), -1 if unknown. A waypoint name is looked up in its own region only.
inline int RegionByName(const char* name) {
    int i = 0;
    for (auto& r : devplaces::kRegions) {
        if (IEq(r.name, name)) return i;
        ++i;
    }
    return -1;
}
inline int WaypointIn(int region, const char* name) {
    int i = 0;
    for (auto& w : devplaces::kWaypoints) {
        if (w.region == region && IEq(w.name, name)) return i;
        ++i;
    }
    return -1;
}

// How a warpToMap call is going. The load shows as the loading screen: a level in another world runs the map loader,
// but a warp inside Death's world (another dungeon room, the same region again) only puts the loading screen up while
// the game is paused, so "a load was seen" must count both (2026-12-02: same-world gotos were reported as refused
// although Death arrived). If no load is seen, Death having moved far from where he stood counts as arrived too.
enum class TravelStep { Waiting, Loaded, MovedWithoutLoad, Refused };
constexpr double kTravelTimeout = 15.0;  // seconds without a load before the call counts as refused
constexpr double kTravelMoved = 1000.0;  // units Death must have moved to count as arrived without a load seen
inline TravelStep TravelProgress(bool loadSeen, double secs, double movedFromStart) {
    if (loadSeen) return TravelStep::Loaded;
    if (movedFromStart >= kTravelMoved) return TravelStep::MovedWithoutLoad;
    return secs > kTravelTimeout ? TravelStep::Refused : TravelStep::Waiting;
}

// What a goto aims at, and how far from it Death may arrive before the toolkit puts him there: a position given with
// the goto (a problem report's spot) always (only rounding is left), a waypoint (the game spawns him on it) beyond
// 300, a region's own spawn point (the game may pick another start) beyond 1500.
enum class TargetKind { Position, Waypoint, RegionSpawn };
inline double ArrivalSlack(TargetKind k) {
    return k == TargetKind::Position ? 5.0 : k == TargetKind::Waypoint ? 300.0 : 1500.0;
}

// Whether a toolkit command changes the game (and so must switch the save guard on first). Reads stay reads: flag /
// objective without "=value", quest, savepos (a file of ours), wait, saves (handled by itself), set (a DS2Fix setting
// in memory, not game state: no save carries it), boss=list. Anything unknown counts as a change.
inline bool DevChangesGame(const std::string& cmd, const std::string& arg) {
    static const char* kReads[] = {"quest", "savepos", "wait", "saves", "set", "hudget", "hudcall"};
    for (const char* r : kReads)
        if (IEq(cmd.c_str(), r)) return false;
    if (IEq(cmd.c_str(), "flag") || IEq(cmd.c_str(), "objective")) return arg.find('=') != std::string::npos;
    if (IEq(cmd.c_str(), "boss")) return !IEq(arg.c_str(), "list");
    return !cmd.empty();
}

// The dev toolkit's set=<Section>/<Key>[=<value>] argument: the ini section, the key and, after the first '=', the
// value (hasValue false = a read). Spaces around each part are dropped; the value may be empty and may hold '=' or '/'.
// False without a '/', with an empty section or key, or with a second '/' before the '='.
struct SetArg {
    std::string section, key, value;
    bool hasValue = false;
};
inline bool ParseSetArg(const std::string& arg, SetArg& out) {
    auto trim = [](const std::string& t) {
        size_t a = t.find_first_not_of(" \t\r\n"), b = t.find_last_not_of(" \t\r\n");
        return a == std::string::npos ? std::string() : t.substr(a, b - a + 1);
    };
    out = SetArg{};
    size_t eq = arg.find('=');
    std::string path = arg.substr(0, eq);
    size_t slash = path.find('/');
    if (slash == std::string::npos) return false;
    out.section = trim(path.substr(0, slash));
    out.key = trim(path.substr(slash + 1));
    if (eq != std::string::npos) {
        out.hasValue = true;
        out.value = trim(arg.substr(eq + 1));
    }
    return !out.section.empty() && !out.key.empty() && out.key.find('/') == std::string::npos;
}

// Where a goto to `region` should end: the waypoint `waypoint` (>= 0), else the region's spawn point when it has one
// (its position is the spawn waypoint's); false if neither (a region without a known spawn: no arrival check).
inline bool TravelTarget(int region, int waypoint, float out[3]) {
    if (waypoint >= 0) {
        std::memcpy(out, devplaces::kWaypoints[waypoint].pos, sizeof(float) * 3);
        return true;
    }
    if (region < 0) return false;
    auto& r = devplaces::kRegions[region];
    if (!r.hasPos || !r.spawn[0]) return false;
    std::memcpy(out, r.pos, sizeof(float) * 3);
    return true;
}

// The fallback when warpToMap refused a region: the world map's fast travel point of that world nearest the target
// (the game's own arguments, which it always accepts), then Death is put at the target. -1 if the world has none.
inline int FallbackFastTravel(int region, const float target[3]) {
    if (region < 0) return -1;
    return Locate(devplaces::kWorlds[devplaces::kRegions[region].world].script, target).fastTravel;
}

// walk=<x>,<y>,<z>[/<seconds>]: Death is moved there in a straight line, a small step every frame, so trigger regions
// on the way see him come in as when he walks (a single pos= jump into a region doesn't start its script). Where he is
// `elapsed` seconds into a walk of `seconds` from `from` to `to` (at `to` from the end on).
constexpr double kWalkSeconds = 1.5;
inline bool WalkArg(const std::string& arg, float to[3], double& seconds) {
    size_t slash = arg.find('/');
    seconds = kWalkSeconds;
    if (slash != std::string::npos) {
        seconds = std::atof(arg.c_str() + slash + 1);
        if (!(seconds > 0.05 && seconds <= 30)) return false;
    }
    std::string v = arg.substr(0, slash);
    return std::sscanf(v.c_str(), "%f,%f,%f", &to[0], &to[1], &to[2]) == 3;
}
inline void WalkPoint(const float from[3], const float to[3], double elapsed, double seconds, float out[3]) {
    double t = seconds > 0 ? std::clamp(elapsed / seconds, 0.0, 1.0) : 1.0;
    for (int i = 0; i < 3; ++i) out[i] = static_cast<float>(from[i] + (to[i] - from[i]) * t);
}

}  // namespace wherelogic
