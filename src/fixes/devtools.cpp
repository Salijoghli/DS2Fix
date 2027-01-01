// Dev toolkit (see devtools.h for the commands). Development / testing only.
//
// Game paths used (addresses in patches.h unless noted):
//   Travel: the global script object TeleportHelper's warpToMap(world, region, spawn point, load region, loading
//     screen window) (binding 0x1402535F4), what the world map's fast travel (MapMenu script) calls with a map icon's
//     FastTravelWorld / Region / SpawnPoint / LoadRegion and "ui_core/loadingscreen": it checks the world, tells its
//     onPreWarpToMap listeners, posts the map load (GameHelper.warpToMap 0x14014246C) and shows the loading screen
//     with the HUD as the UI transition. The spawn point is a waypoint object of the region (the map icons name
//     "Start" or respawn waypoints). DS2Fix calls it like the movies call script functions: an ExternalInterface "A"
//     call (target, function, args...; strings pass for Name parameters), made on the HUD movie during the HUD update
//     (gfx::CallGameOn). The arrival autosave the game makes is redirected by the save guard.
//   Position: WorldObject vtable +0x68 setPosition(this, const Vector3*) (script Actor.setPosition / MainPlayer.
//     setPosition, what the Arbiter portal plinths use to move Death), +0x70 getPosition.
//   Scenes: World::findObjectByName (kFindObjectByName) on the cinematic object, its CinematicComponent and
//     CinematicComponent::play(component, cinematic, null listener) (kCineModuleInput's calls), as a CinematicModule's
//     Play input does; without the module nothing fires its outputs (the level script's follow-up doesn't run).
//   Events: WorldObject::executeEvent (kExecuteEvent), as foundry.cpp. Save flags: kGetSaveFlag / kSetSaveFlag with
//     Death's world name (World +0x10). Quests, items, level, XP, health, god mode: cheats::dev.
//   Bosses (boss=): the table devplaces::kBosses (how the level scripts start each fight, tools/devplaces.py); the start
//     is Death walked into the trigger region (walk=), executeEvent on the object, or the region's load; the
//     fallback is the level script's next external call through WorldObject::visScriptCall (kVisScriptCall, made on
//     Death, as a VisScriptCallModule / a script's visScriptCall does). Done when the boss manager has a new live boss
//     (enemyinfo::RegisteredBoss, the HUD's boss bar).
// Places and scenes: src/devplaces_list.h (tools/devplaces.py from media/worlds.bin).
#include "fixes/devtools.h"
#include "fixes/drawdiff.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <format>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "bosslogic.h"
#include "diag/diag.h"
#include "d3d9hook.h"
#include "devplaces_list.h"
#include "fixes/appearance.h"
#include "fixes/arena.h"
#include "fixes/bloodless.h"
#include "fixes/leveldefer.h"
#include "fixes/lightfade.h"
#include "fixes/levelscaling.h"
#include "scriptvm.h"
#include "fixes/randomizer.h"
#include "fixes/warhunt.h"
#include "fixes/respackage.h"
#include "fixes/rolleyball.h"
#include "fixes/camera.h"
#include "fixes/captions.h"
#include "fixes/cheats.h"
#include "fixes/climb.h"
#include "fixes/cutsceneskip.h"
#include "fixes/dust.h"
#include "fixes/enemyinfo.h"
#include "fixes/foundry.h"
#include "fixes/framelimiter.h"
#include "fixes/gearscroll.h"
#include "fixes/gnomad.h"
#include "fixes/gun.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/itemhelp.h"
#include "fixes/keybinds.h"
#include "fixes/loadtimes.h"
#include "fixes/menustuck.h"
#include "fixes/ngplus.h"
#include "fixes/polejump.h"
#include "fixes/postfx.h"
#include "fixes/animwindow.h"
#include "fixes/dollrotate.h"
#include "fixes/possessedframe.h"
#include "fixes/envvolume.h"
#include "fixes/remains.h"
#include "fixes/resolution.h"
#include "fixes/cutweapons.h"
#include "fixes/sacrifice.h"
#include "fixes/possessedarmor.h"
#include "fixes/shadows.h"
#include "fixes/savebackup.h"
#include "fixes/worldmap.h"
#include "fixes/transition.h"
#include "fixes/tpslash.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "menu/menu.h"
#include "patches.h"
#include "settings.h"
#include "timing.h"

namespace fixes::devtools {
namespace {
using Name = uint64_t;
using NameCtor_t = void*(__fastcall*)(Name*, const char*, bool);
using NameDtor_t = void(__fastcall*)(Name*);
using NameStr_t = const char*(__fastcall*)(const Name*);
using FindObject_t = void*(__fastcall*)(void* world, const Name*);
using ExecEvent_t = bool(__fastcall*)(void* obj, const Name*);
using GetFlag_t = Name*(__fastcall*)(void*, Name* out, const Name* world, const Name* level, const Name* flag);
using SetFlag_t = void(__fastcall*)(void*, const Name* world, const Name* level, const Name* flag, const Name* value,
                                    bool ngp);
using GetPos_t = float*(__fastcall*)(void*, float*);
using SetPos_t = void(__fastcall*)(void*, const float*);
using GetCineComp_t = void**(__fastcall*)(void* obj, void** handleOut);
using CinePlay_t = void*(__fastcall*)(void* component, void* cinematic, void* listener);
using VisCall_t = void(__fastcall*)(void* obj, const Name* script, const Name* call);

constexpr int kWorldOffset = 0x58;  // WorldObject: World*
constexpr int kWorldName = 0x10;    // World: Name
constexpr int kSetPosSlot = 0x68;
constexpr int kGetPosSlot = 0x70;
constexpr int kCompOwner = 0x10;      // CinematicComponent: owner object
constexpr int kCompCinematic = 0x20;  // CinematicComponent: DSCinematic

NameCtor_t g_nameCtor = nullptr;
NameDtor_t g_nameDtor = nullptr;
NameStr_t g_nameStr = nullptr;
FindObject_t g_find = nullptr;
ExecEvent_t g_exec = nullptr;
GetFlag_t g_getFlag = nullptr;
SetFlag_t g_setFlag = nullptr;
GetCineComp_t g_cineComp = nullptr;
CinePlay_t g_cinePlay = nullptr;
VisCall_t g_visCall = nullptr;

std::wstring g_dir;
std::mutex g_m;
std::deque<std::string> g_queue;
std::deque<std::string> g_recent;
std::deque<std::pair<uint64_t, std::string>> g_notes;  // the toolkit's lines with serials (test channel: NotesSince)
uint64_t g_noteSerial = 0;
std::string g_busy;
std::string g_whereWorld;
float g_wherePos[3] = {};
bool g_whereOk = false;
std::atomic<bool> g_loadSeen{false};
std::atomic<uint32_t> g_failCount{0};
std::atomic<bool> g_ready{false};

// Where (game thread writes, any thread reads under g_whereLock: an SRW lock, so the crash handler can try it)
SRWLOCK g_whereLock = SRWLOCK_INIT;
wherelogic::Snapshot g_whereSnap;  // last snapshot with a player
double g_whereAt = 0;              // timing::Seconds() of it
std::string g_whereLine;
double g_whereNext = 0, g_gearNext = 0;
std::vector<std::string> g_gearHeld;
std::atomic<bool> g_whereNow{false};  // log the Where line at the next snapshot (after a travel), changed or not
bool g_gearKnown = false;
wherelogic::ChangeTracker g_whereTracker;

// Probe (DS2Fix_devtest)
bool g_probe = false;
double g_probeDelay = 3;
int g_probeTotal = 0, g_probeFailed = 0;
bool g_probeReported = false;
// "listen=1" in DS2Fix_devtest: commands written into DS2Fix_devcmd during the session are run (tools/session/dev.py).
bool g_listen = false;
double g_listenNext = 0;
int g_listenBatch = 0;      // commands of the file batch still to report ("done" line once the queue is empty)
unsigned g_listenFails = 0;  // FailCount() when the batch was queued
double g_played = 0, g_lastHud = 0;

// The command being run when it takes more than one step.
enum class Phase { Idle, Wait, TravelStart, TravelArrive, Walk, BossWait, Scene };
struct Run {
    Phase phase = Phase::Idle;
    std::string what;
    double start = 0, waitLeft = 0, arrivedAt = 0;
    bool place = false;
    float target[3] = {};
    wherelogic::TargetKind kind = wherelogic::TargetKind::Waypoint;  // what the target is (wherelogic::ArrivalSlack)
    bool fromOk = false;    // where Death stood when the call was made
    float from[3] = {};
    int region = -1;        // goto's region (kRegions index), -1 for fasttravel / travel
    bool fallback = false;  // this is the fast travel fallback after warpToMap refused the region
    std::string after;  // queued at the front once this finishes (scene after its region's travel)
    double walkSecs = 0;  // walk: its length; from / target = its ends
    std::string scene;    // Scene: the cinematic object, played by the next game tick (OnTick)
    int walkSteps = 0;
    // BossWait: kBosses index, scenes skipped, gameplay seconds since the start / since the external call
    int boss = -1;
    bool bossSkip = false, bossCalled = false, bossSceneSeen = false;
    double bossPlayed = 0, bossCallPlayed = 0, bossThere = 0;
    bool bossSpawned = false, bossWoken = false;  // done by the toolkit itself
    void* bossPackage = nullptr;                  // the request for his resource package
    double bossPackageAt = 0;
    unsigned bossSkipSerial = 0;
};
Run g_run;
void* g_bossObj = nullptr;  // the newest monster of the wanted boss's class since the command started (a reference is held)
std::string g_bossClass;
bool g_bossSpawnNow = false;  // BossSpawnNow
void* g_bossBefore = nullptr;  // the live boss registered when the last boss command started (it doesn't count)

// ---- small text helpers

std::string Trim(std::string s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
bool IEq(const std::string& a, const char* b) { return _stricmp(a.c_str(), b) == 0; }
std::string Lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
// A movie's SWF file name (its _root._url), "" if unreadable.
std::string MovieUrl(void* root) {
    if (!root) return "";
    std::string u;
    if (!gfx::GetString(root, "_root._url", u)) return "";
    size_t slash = u.find_last_of("/\\");
    return slash == std::string::npos ? u : u.substr(slash + 1);
}
std::vector<std::string> Split(const std::string& s, char sep) {
    std::vector<std::string> out;
    size_t p = 0;
    for (;;) {
        size_t q = s.find(sep, p);
        out.push_back(Trim(s.substr(p, q == std::string::npos ? std::string::npos : q - p)));
        if (q == std::string::npos) break;
        p = q + 1;
    }
    return out;
}
bool ParseVec(const std::string& s, float out[3]) {
    auto parts = Split(s, ',');
    if (parts.size() != 3) return false;
    for (int i = 0; i < 3; ++i) {
        char* end = nullptr;
        out[i] = std::strtof(parts[i].c_str(), &end);
        if (!end || end == parts[i].c_str() || !std::isfinite(out[i])) return false;
    }
    return true;
}
std::string Vec(const float p[3]) {
    char b[96];
    std::snprintf(b, sizeof b, "(%.0f, %.0f, %.0f)", p[0], p[1], p[2]);
    return b;
}

void Note(const std::string& line, bool failed = false) {
    logger::Info("Dev: {}", line);
    if (g_probe && failed) ++g_probeFailed;
    if (failed) g_failCount.fetch_add(1);
    std::lock_guard lk(g_m);
    g_recent.push_back(line);
    while (g_recent.size() > 12) g_recent.pop_front();
    g_notes.push_back({++g_noteSerial, line});
    while (g_notes.size() > 200) g_notes.pop_front();
}
void Fail(const std::string& line) { Note(line + " FAILED", true); }

void Guard(const std::string& why) {
    if (!savebackup::DevGuard()) savebackup::SetDevGuard(true, ("dev: " + why).c_str());
}

// ---- guarded game calls (SEH; no C++ objects inside)

void* WorldOf(void* obj) {
    __try {
        return obj ? *reinterpret_cast<void**>(static_cast<char*>(obj) + kWorldOffset) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

const char* WorldNameOf(void* world) {
    __try {
        auto* n = reinterpret_cast<const Name*>(static_cast<char*>(world) + kWorldName);
        return *n ? g_nameStr(n) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool GetPos(void* obj, float* out) {
    __try {
        auto fn = *reinterpret_cast<GetPos_t*>(*reinterpret_cast<char**>(obj) + kGetPosSlot);
        fn(obj, out);
        return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Turns a character toward the direction dir (x, y); the heading read back, NAN if not set (face=).
using HeadingOf_t = float(__fastcall*)(const float* dir);
float SetHeadingToward(void* chr, const float* dir, HeadingOf_t headingOf) {
    using SetHeading_t = void(__fastcall*)(void*, float);
    using GetHeading_t = float(__fastcall*)(void*);
    if (!headingOf) return NAN;
    __try {
        void** vt = *reinterpret_cast<void***>(chr);
        reinterpret_cast<SetHeading_t>(vt[0x270 / 8])(chr, headingOf(dir));  // Character vtable
        return reinterpret_cast<GetHeading_t>(vt[0x268 / 8])(chr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return NAN;
    }
}

bool SetPosRaw(void* obj, const float* in) {
    __try {
        auto fn = *reinterpret_cast<SetPos_t*>(*reinterpret_cast<char**>(obj) + kSetPosSlot);
        fn(obj, in);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* FindRaw(void* world, const char* name) {
    Name n[2] = {};
    void* obj = nullptr;
    __try {
        g_nameCtor(n, name, false);
        obj = g_find(world, n);
        g_nameDtor(n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        obj = nullptr;
    }
    return obj;
}

int FireRaw(void* obj, const char* event) {  // 1 / 0 = the game's result, -1 = failed
    Name n[2] = {};
    int r = -1;
    __try {
        g_nameCtor(n, event, false);
        r = g_exec(obj, n) ? 1 : 0;
        g_nameDtor(n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        r = -1;
    }
    return r;
}

// The flag's value into out ("" = never set); false if the call failed.
bool ReadFlagRaw(void* world, const char* level, const char* flag, char* out, size_t cap) {
    Name l[2] = {}, f[2] = {}, v[2] = {};
    __try {
        g_nameCtor(l, level, false);
        g_nameCtor(f, flag, false);
        g_getFlag(nullptr, v, reinterpret_cast<const Name*>(static_cast<char*>(world) + kWorldName), l, f);
        const char* s = v[0] ? g_nameStr(v) : "";
        strncpy_s(out, cap, s ? s : "", _TRUNCATE);
        g_nameDtor(v);
        g_nameDtor(f);
        g_nameDtor(l);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SetFlagRaw(void* world, const char* level, const char* flag, const char* value) {
    Name l[2] = {}, f[2] = {}, v[2] = {};
    __try {
        g_nameCtor(l, level, false);
        g_nameCtor(f, flag, false);
        g_nameCtor(v, value, false);
        g_setFlag(nullptr, reinterpret_cast<const Name*>(static_cast<char*>(world) + kWorldName), l, f, v, false);
        g_nameDtor(v);
        g_nameDtor(f);
        g_nameDtor(l);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The same with the world given by name ("Global", "z3_world", ...): flags of another world, before travelling there.
bool ReadFlagNamed(const char* worldName, const char* level, const char* flag, char* out, size_t cap) {
    Name w[2] = {}, l[2] = {}, f[2] = {}, v[2] = {};
    __try {
        g_nameCtor(w, worldName, false);
        g_nameCtor(l, level, false);
        g_nameCtor(f, flag, false);
        g_getFlag(nullptr, v, w, l, f);
        const char* s = v[0] ? g_nameStr(v) : "";
        strncpy_s(out, cap, s ? s : "", _TRUNCATE);
        g_nameDtor(v);
        g_nameDtor(f);
        g_nameDtor(l);
        g_nameDtor(w);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SetFlagNamed(const char* worldName, const char* level, const char* flag, const char* value) {
    Name w[2] = {}, l[2] = {}, f[2] = {}, v[2] = {};
    __try {
        g_nameCtor(w, worldName, false);
        g_nameCtor(l, level, false);
        g_nameCtor(f, flag, false);
        g_nameCtor(v, value, false);
        g_setFlag(nullptr, w, l, f, v, false);
        g_nameDtor(v);
        g_nameDtor(f);
        g_nameDtor(l);
        g_nameDtor(w);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// WorldObject::visScriptCall(obj, script, call): the level script `script` of obj's world runs its external call.
bool VisScriptCallRaw(void* obj, const char* script, const char* call) {
    Name a[2] = {}, b[2] = {};
    __try {
        g_nameCtor(a, script, false);
        g_nameCtor(b, call, false);
        g_visCall(obj, a, b);
        g_nameDtor(b);
        g_nameDtor(a);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void ReleaseHandle(void* p) {  // the game's intrusive ref count at +8
    if (!p) return;
    auto* rc = reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8);
    if (_InterlockedDecrement(rc) == 0) {
        *reinterpret_cast<uint32_t*>(static_cast<char*>(p) + 8) = 0xDEADDEAD;
        (*reinterpret_cast<void(__fastcall***)(void*, int)>(p))[0](p, 1);
    }
}

// 3 = started, 2 = component found but the game didn't start it, 1 = object has no playable CinematicComponent,
// -1 = failed.
int PlaySceneRaw(void* obj) {
    __try {
        void* handle = nullptr;
        void** got = g_cineComp(obj, &handle);
        void* comp = got ? *got : nullptr;
        int r = 1;
        if (comp && *reinterpret_cast<void**>(static_cast<char*>(comp) + kCompOwner)) {
            void* cine = *reinterpret_cast<void**>(static_cast<char*>(comp) + kCompCinematic);
            r = cine && g_cinePlay(comp, cine, nullptr) ? 3 : 2;
        }
        ReleaseHandle(handle);
        return r;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// ---- game state

int g_tpVk = '6';  // test only: the tpcast key
void* Player() { return cheats::dev::Player(); }

void* PlayerWorld() { return WorldOf(Player()); }

std::string WorldName(void* world) {
    const char* s = world ? WorldNameOf(world) : nullptr;
    return s ? s : "";
}

bool SetPlayerPos(const float p[3], std::string& result) {
    void* pl = Player();
    if (!pl) {
        result = "no player";
        return false;
    }
    float before[4] = {};
    GetPos(pl, before);
    alignas(16) float in[4] = {p[0], p[1], p[2], 0.f};
    if (!SetPosRaw(pl, in)) {
        result = "setPosition failed";
        return false;
    }
    float after[4] = {};
    GetPos(pl, after);
    float d = std::hypot(after[0] - p[0], after[1] - p[1], after[2] - p[2]);
    result = "from " + Vec(before) + " to " + Vec(after) + (d > 50 ? " (NOT where asked: the game moved him back?)" : "");
    return d <= 50;
}

// ---- tables

const devplaces::Region* FindRegion(const std::string& name) {
    int i = wherelogic::RegionByName(name.c_str());
    return i >= 0 ? &devplaces::kRegions[i] : nullptr;
}
int RegionIndex(const devplaces::Region* r) { return static_cast<int>(r - devplaces::kRegions); }
const devplaces::Scene* FindScene(const std::string& name) {
    for (auto& s : devplaces::kScenes)
        if (IEq(name, s.name)) return &s;
    return nullptr;
}
// The waypoint of world `world` (script name) nearest (x, y[, z]); null if none.
const devplaces::Waypoint* NearestWaypoint(const std::string& world, const float* p, bool use3d) {
    const devplaces::Waypoint* best = nullptr;
    double bestD = 1e30;
    for (auto& w : devplaces::kWaypoints) {
        auto& r = devplaces::kRegions[w.region];
        if (!IEq(world, devplaces::kWorlds[r.world].script)) continue;
        double dx = w.pos[0] - p[0], dy = w.pos[1] - p[1], dz = use3d ? w.pos[2] - p[2] : 0;
        double d = dx * dx + dy * dy + dz * dz;
        if (d < bestD) bestD = d, best = &w;
    }
    return best;
}

// ---- positions file

std::wstring PositionsPath() { return g_dir + L"DS2Fix_devpositions.txt"; }
struct SavedPos {
    std::string name, world;
    float p[3];
};
std::vector<SavedPos> LoadPositions() {
    std::vector<SavedPos> out;
    std::ifstream f(PositionsPath());
    std::string line;
    while (std::getline(f, line)) {
        auto parts = Split(line, '|');
        if (parts.size() != 5 || parts[0].empty()) continue;
        SavedPos s{parts[0], parts[1], {}};
        for (int i = 0; i < 3; ++i) s.p[i] = std::strtof(parts[2 + i].c_str(), nullptr);
        out.push_back(s);
    }
    return out;
}
bool StorePositions(const std::vector<SavedPos>& all) {
    std::ofstream f(PositionsPath(), std::ios::trunc);
    for (auto& s : all) {
        char b[64];
        std::snprintf(b, sizeof b, "|%.1f|%.1f|%.1f", s.p[0], s.p[1], s.p[2]);
        f << s.name << "|" << s.world << b << "\n";
    }
    return static_cast<bool>(f);
}

// ---- running commands (game thread, during the HUD update)

bool ScriptCall(void* movie, const std::vector<std::string>& parts) {
    gfx::Value a[12];
    unsigned n = 0;
    for (auto& p : parts) {
        if (n == 12) break;
        bool num = p.size() > 1 && p[0] == '#';
        a[n++] = p == "#true" || p == "#false" ? gfx::Value::Bool(p == "#true")
                 : num                         ? gfx::Value::Number(std::atof(p.c_str() + 1))
                                               : gfx::Value::String(p.c_str());
    }
    return gfx::CallGameOn(movie, "A", a, n);
}

void StartTravel(void* movie, const char* world, const char* region, const char* spawn, const char* load,
                 const std::string& label, const float* place,
                 wherelogic::TargetKind kind = wherelogic::TargetKind::Waypoint, int regionIndex = -1,
                 bool fallback = false) {
    Guard("travel");
    float from[4] = {};
    void* pl = Player();
    bool fromOk = pl && GetPos(pl, from);
    std::vector<std::string> args = {"TeleportHelper", "warpToMap", world, region, spawn, load,
                                     "ui_core/loadingscreen"};
    g_loadSeen = false;
    if (!ScriptCall(movie, args)) {
        Fail("travel to " + label + ": no ExternalInterface call seen yet to borrow");
        return;
    }
    Note("travel to " + label + ": TeleportHelper.warpToMap(\"" + world + "\", \"" + region + "\", \"" + spawn +
         "\", \"" + load + "\", \"ui_core/loadingscreen\") called");
    g_run.phase = Phase::TravelStart;
    g_run.what = label;
    g_run.start = timing::Seconds();
    g_run.place = place != nullptr;
    if (place) std::copy(place, place + 3, g_run.target);
    g_run.kind = kind;
    g_run.fromOk = fromOk;
    std::copy(from, from + 3, g_run.from);
    g_run.region = regionIndex;
    g_run.fallback = fallback;
}

void GotoRegion(void* movie, const devplaces::Region& r, const std::string& waypoint, const float* place) {
    const char* world = devplaces::kWorlds[r.world].script;
    const char* spawn = r.spawn[0] ? r.spawn : "Start";
    std::string label = std::string(r.name);
    int ri = RegionIndex(&r), wi = -1;
    if (!waypoint.empty()) {
        wi = wherelogic::WaypointIn(ri, waypoint.c_str());
        if (wi < 0) return Fail("goto " + label + "/" + waypoint + ": no waypoint of that name in " + label);
        spawn = devplaces::kWaypoints[wi].name;
        label += "/" + std::string(spawn);
    }
    // Checked on arrival; moved there if the game put him elsewhere (the region's own spawn with more slack).
    float target[3];
    const float* placeAt = place;
    auto kind = place ? wherelogic::TargetKind::Position
                : wi >= 0 ? wherelogic::TargetKind::Waypoint
                          : wherelogic::TargetKind::RegionSpawn;
    if (!placeAt && wherelogic::TravelTarget(ri, wi, target)) placeAt = target;
    StartTravel(movie, world, r.name, spawn, r.load, label, placeAt, kind, ri);
}

void Execute(void* movie, const std::string& line);

bool StartScene(const std::string& name, bool mayTravel, void* movie) {
    void* world = PlayerWorld();
    if (!world) return Fail("scene " + name + ": no player"), false;
    void* obj = FindRaw(world, name.c_str());
    if (!obj) {
        auto* s = FindScene(name);
        if (mayTravel && s) {
            auto& r = devplaces::kRegions[s->region];
            Note("scene " + name + ": not in " + WorldName(world) + " now; travelling to its region " + r.name + " first");
            GotoRegion(movie, r, "", nullptr);
            if (g_run.phase != Phase::Idle) g_run.after = "scene!=" + name;
            return true;
        }
        return Fail("scene " + name + ": no object of that name in " + WorldName(world)), false;
    }
    Guard("scene");
    // Played at the start of the next game tick (OnTick), not here: this runs inside the Hud control's update, in the
    // UI manager's loop over the HUD controls. A story scene can unload the HUD's controls at once (the CS03 portal
    // video does), and the loop then went on to update the unloaded health / potion controls, whose game code reads
    // their null parts (crashes 2026-12-13 / 12-14 at exe+0x25980F and exe+0x1598E8). The level scripts start scenes
    // from the world tick, outside that loop.
    g_run.phase = Phase::Scene;
    g_run.what = "scene " + name;
    g_run.scene = name;
    g_run.start = timing::Seconds();
    return true;
}

void FinishRun(const std::string& result, bool failed);

// The game tick's half of scene= (see StartScene).
void PlayPendingScene() {
    const std::string name = g_run.scene;
    void* world = PlayerWorld();
    void* obj = world ? FindRaw(world, name.c_str()) : nullptr;
    if (!obj) return FinishRun("scene " + name + ": the object is gone before the game tick", true);
    int r = PlaySceneRaw(obj);
    auto* s = FindScene(name);
    char extra[160] = "";
    if (s) std::snprintf(extra, sizeof extra, " (%.1f s, level script %s)", s->length, s->script[0] ? s->script : "-");
    if (r == 3) FinishRun("played scene " + name + extra + "; the level script's follow-up of its module does not run", false);
    else FinishRun("play scene " + name + (r == 2 ? ": the game did not start it" : r == 1 ? ": no CinematicComponent" : ": call failed"), true);
}

// ---- bosses (boss=<name>, see devtools.h)

std::string Value(const char* v) { return v[0] ? v : "(unset)"; }

// Sets the boss's flags (gates and defeat flags) to the values that let the fight start, logging each change. Before
// the travel (beforeTravel) under the boss world's name; after it again in Death's world, so whatever the level's load
// read is logged.
void WriteBossFlags(int bi, const std::string& label, bool beforeTravel) {
    auto& b = devplaces::kBosses[bi];
    std::string current = WorldName(PlayerWorld());
    for (int fi : bosslogic::Flags(bi)) {
        auto& f = devplaces::kBossFlags[fi];
        std::string world = bosslogic::FlagWorld(f, b, current);
        std::string path = world + "/" + (f.level[0] ? f.level : "(no level)") + "/" + f.flag;
        char before[64] = "", after[64] = "";
        if (!ReadFlagNamed(world.c_str(), f.level, f.flag, before, sizeof before)) {
            Fail(label + ": read flag " + path);
            continue;
        }
        if (wherelogic::IEq(before, f.value)) {
            Note(label + ": flag " + path + " = " + Value(before) + (beforeTravel ? " (already)" : " (as set)"));
            continue;
        }
        if (!SetFlagNamed(world.c_str(), f.level, f.flag, f.value)) {
            Fail(label + ": set flag " + path);
            continue;
        }
        ReadFlagNamed(world.c_str(), f.level, f.flag, after, sizeof after);
        Note(label + ": flag " + path + ": " + Value(before) + " -> " + Value(after) +
             (beforeTravel ? "" : " (after arriving: the level's load read the old value)"));
    }
}

void LogBossObjectives(int bi, const std::string& label) {
    static const char* kNames[] = {"locked", "active", "completed"};
    for (int oi : bosslogic::Objectives(bi)) {
        auto& o = devplaces::kBossObjectives[oi];
        int st = cheats::dev::Objective(o.quest, o.objective, -1);
        std::string now = st == -1 ? "quest not found" : st == -2 ? "objective not found"
                        : st >= 0 && st <= 2 ? kNames[st] : std::to_string(st);
        std::string want = o.status < 0 ? "its default status" : o.status <= 2 ? kNames[o.status] : std::to_string(o.status);
        Note(label + ": the start checks objective " + o.quest + "/" + o.objective + (o.equal ? " is " : " is not ") +
             want + "; now " + now + " (not changed)");
    }
}

std::string BossStart(const devplaces::Boss& b) {
    std::string k = b.kind;
    std::string s = k == "trigger" ? std::string("Death walks into the trigger ") + b.object
                  : k == "event"   ? std::string("event ") + b.object + "/" + b.event
                  : k == "load"    ? std::string("the region's load spawns it")
                                   : std::string("the external call");
    if (b.callScript[0]) s += std::string("; fallback call ") + b.callScript + "/" + b.callName;
    return s;
}

void BossCall(const devplaces::Boss& b, const std::string& label) {
    void* pl = Player();
    void* world = PlayerWorld();
    if (!pl || !world || !g_visCall) return Fail(label + ": call " + b.callScript + "/" + b.callName + ": " +
                                                 (g_visCall ? "no player" : "visScriptCall not found"));
    bool found = FindRaw(world, b.callScript) != nullptr;
    if (!VisScriptCallRaw(pl, b.callScript, b.callName)) return Fail(label + ": visScriptCall failed");
    Note(label + ": visScriptCall(" + b.callScript + ", " + b.callName + ") made" +
         (found ? "" : " (that level script isn't in " + WorldName(world) + " now: nothing to run)"));
}

// stage 0: boss=, flags and travel; 1: boss! after the travel, flags again and the start (a trigger: a walk into it);
// 2: boss!! after that walk, the wait.
void HoldBoss(void* obj) {
    if (obj) levelscaling::test::AddRef(obj);
    if (void* old = std::exchange(g_bossObj, obj)) levelscaling::test::Release(old);
}
void OnSpawn(const char* cls, void* monster) {
    if (monster && !g_bossClass.empty() && g_bossClass == cls) HoldBoss(monster);
}

void StartBoss(void* movie, const std::string& arg, int stage) {
    if (IEq(arg, "list")) {
        for (auto& l : bosslogic::ListLines()) Note("boss " + l);
        return;
    }
    bool skip = false, ambiguous = false;
    std::string name = bosslogic::ParseArg(arg, skip);
    int bi = bosslogic::Find(name, &ambiguous);
    if (bi < 0) return Fail("boss " + name + (ambiguous ? ": several bosses match (boss=list)" : ": unknown (boss=list)"));
    auto& b = devplaces::kBosses[bi];
    std::string label = std::string("boss ") + b.key;
    Guard("boss");
    if (stage == 0) {
        void* boss = nullptr;
        bool alive = false;
        std::string bossName;
        enemyinfo::RegisteredBoss(boss, alive, bossName);
        g_bossBefore = alive ? boss : nullptr;
        HoldBoss(nullptr);
        g_bossClass = Lower(b.cls);
        g_bossSpawnNow = false;
        Note(label + ": " + b.label + " (" + b.cls + "); start: " + BossStart(b));
        LogBossObjectives(bi, label);
        WriteBossFlags(bi, label, true);
        Note(label + ": travelling to " + devplaces::kRegions[b.region].name + ", Death waits at " + Vec(b.spot));
        GotoRegion(movie, devplaces::kRegions[b.region], "", b.spot);
        if (g_run.phase != Phase::Idle) g_run.after = "boss!=" + std::string(b.key) + (skip ? "/skip" : "");
        return;
    }
    std::string kind = b.kind;
    void* world = PlayerWorld();
    std::string again = std::string(b.key) + (skip ? "/skip" : "");
    if (stage == 1) {
        WriteBossFlags(bi, label, false);
        if (kind == "trigger") {
            // As walk= does: small steps, so the trigger region sees Death come in (a setPosition jump into it doesn't
            // fire it).
            if (world && !FindRaw(world, b.object)) Note(label + ": trigger " + b.object + " not in " + WorldName(world) + " now");
            Note(label + ": walking Death into the trigger " + b.object + " at " + Vec(b.at));
            Execute(movie, "walk=" + std::to_string(b.at[0]) + "," + std::to_string(b.at[1]) + "," + std::to_string(b.at[2]));
            if (g_run.phase != Phase::Walk) return Fail(label + ": the walk into the trigger didn't start");
            g_run.after = "boss!!=" + again;
            return;
        }
    }
    if (kind == "trigger") {
        // stage 2: the walk is done
    } else if (kind == "event") {
        void* obj = world ? FindRaw(world, b.object) : nullptr;
        int r = obj ? FireRaw(obj, b.event) : -1;
        if (!obj) Note(label + ": no object " + b.object + " in " + WorldName(world) + " now; event not fired");
        else Note(label + ": executeEvent(" + b.object + ", " + b.event + ") -> " + (r < 0 ? "failed" : r ? "true" : "false"));
    } else if (kind == "load") {
        Note(label + ": waiting for the region's level script to spawn it");
    }
    g_run.phase = Phase::BossWait;
    g_run.what = label;
    g_run.start = timing::Seconds();
    g_run.boss = bi;
    g_run.bossSkip = skip;
    g_run.bossPlayed = g_run.bossCallPlayed = 0;
    g_run.bossCalled = kind == "call";
    g_run.bossSceneSeen = false;
    g_run.bossSkipSerial = 0;
    if (g_run.bossCalled) BossCall(b, label);
}

int ObjectiveState(const std::string& s) {
    if (IEq(s, "locked") || s == "0") return 0;
    if (IEq(s, "active") || s == "1") return 1;
    if (IEq(s, "done") || s == "2") return 2;
    if (IEq(s, "complete")) return 3;
    return -9;
}

// set=<Section>/<Key>[=<value>]: a DS2Fix setting, through the settings registry like F2 / Mod Settings (its apply runs,
// so the module reacts at once), in memory only (settings::WriteMemory): DS2Fix.ini is never written, the value is gone
// at the next start. Not game state, so it doesn't arm the save guard. Without "=value" it reads the setting; an
// Action setting (a button) is run.
void SetSetting(const std::string& arg) {
    wherelogic::SetArg a;
    if (!wherelogic::ParseSetArg(arg, a)) return Fail("set " + arg + ": needs <Section>/<Key>[=<value>]");
    std::wstring section(a.section.begin(), a.section.end()), key(a.key.begin(), a.key.end());
    const settings::Setting* s = settings::Find(section.c_str(), key.c_str());
    std::string name = "[" + a.section + "] " + a.key;
    if (!s) return Fail("set " + name + ": no such setting (see DS2Fix.ini)");
    name = "[" + settings::Narrow(s->section) + "] " + settings::Narrow(s->key);  // the registry's spelling
    if (s->kind == settings::Kind::Action) {  // a button (Reset controller buttons, ...): set=<Section>/<Key> runs it
        if (s->apply) s->apply();
        return Note("set " + name + ": action run");
    }
    std::string before = settings::Format(*s, settings::Read(*s));
    if (!a.hasValue) return Note("set " + name + " = " + before);
    settings::Value v;
    std::string err;
    bool clamped = false;
    if (!settings::Parse(*s, std::wstring(a.value.begin(), a.value.end()), v, err, &clamped))
        return Fail("set " + name + "=" + a.value + ": " + err);
    bool restart = settings::WriteMemory(*s, v);
    std::string now = settings::Format(*s, settings::Read(*s));
    Note("set " + name + ": " + before + " -> " + now + (clamped ? " (clamped to its range)" : "") +
         " (this session only, DS2Fix.ini unchanged)" + (restart ? "; takes effect after a restart" : ""));
}

void Execute(void* movie, const std::string& raw) {
    std::string line = Trim(raw);
    if (line.empty() || line[0] == '#' || line[0] == ';') return;
    size_t eq = line.find('=');
    std::string cmd = Trim(line.substr(0, eq)), arg = eq == std::string::npos ? "" : Trim(line.substr(eq + 1));
    std::transform(cmd.begin(), cmd.end(), cmd.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    // Every command that changes the game switches the save guard on first (god mode and the rest too, not only the
    // ones that call Guard themselves), so no save made afterwards replaces the real one.
    if (wherelogic::DevChangesGame(cmd, arg)) Guard(cmd);

    if (cmd == "goto") {
        auto parts = Split(arg, '/');
        auto* r = FindRegion(parts[0]);
        if (!r) return Fail("goto " + arg + ": unknown region");
        float p[3];
        if (parts.size() > 1 && ParseVec(parts[1], p)) return GotoRegion(movie, *r, "", p);
        return GotoRegion(movie, *r, parts.size() > 1 ? parts[1] : "", nullptr);
    }
    if (cmd == "fasttravel") {
        for (auto& f : devplaces::kFastTravel)
            if (IEq(arg, f.icon)) return StartTravel(movie, f.world, f.region, f.spawn, f.load, std::string("fast travel ") + f.icon, nullptr);
        return Fail("fasttravel " + arg + ": unknown map icon");
    }
    if (cmd == "travel") {
        auto p = Split(arg, '/');
        if (p.size() < 3) return Fail("travel " + arg + ": needs world/region/spawn[/loadregion]");
        if (p.size() < 4) p.push_back("");
        return StartTravel(movie, p[0].c_str(), p[1].c_str(), p[2].c_str(), p[3].c_str(), arg, nullptr);
    }
    if (cmd == "pos") {
        float p[3];
        if (!ParseVec(arg, p)) return Fail("pos " + arg + ": needs x,y,z");
        Guard("position");
        std::string r;
        bool ok = SetPlayerPos(p, r);
        return ok ? Note("moved Death " + r) : Fail("move Death to " + Vec(p) + ": " + r);
    }
    if (cmd == "face") {  // test only: face=<x>,<y>,<z>: turn Death toward that point (Character setHeading)
        float to[3], at[4] = {};
        void* pl = Player();
        if (!ParseVec(arg, to)) return Fail("face " + arg + ": needs x,y,z");
        if (!pl || !GetPos(pl, at)) return Fail("face " + arg + ": no player");
        alignas(16) float dir[4] = {to[0] - at[0], to[1] - at[1], 0, 0};
        static auto headingOf = reinterpret_cast<HeadingOf_t>(memory::Resolve(patches::kHeadingOfDir));
        float h = SetHeadingToward(pl, dir, headingOf);
        if (!std::isfinite(h)) return Fail("face " + arg + ": heading not set");
        Guard("heading");
        return Note(std::format("Death faces {} (heading {:.1f}, distance {:.0f})", Vec(to), h,
                                std::sqrt(dir[0] * dir[0] + dir[1] * dir[1])));
    }
    if (cmd == "walk") {
        float to[3];
        double secs = 0;
        if (!wherelogic::WalkArg(arg, to, secs)) return Fail("walk " + arg + ": needs x,y,z[/seconds 0.05..30]");
        void* pl = Player();
        float from[4] = {};
        if (!pl || !GetPos(pl, from)) return Fail("walk " + arg + ": no player");
        Guard("position");
        g_run.phase = Phase::Walk;
        g_run.what = "walk to " + Vec(to);
        g_run.start = timing::Seconds();
        g_run.walkSecs = secs;
        g_run.walkSteps = 0;
        std::copy(from, from + 3, g_run.from);
        std::copy(to, to + 3, g_run.target);
        return;
    }
    if (cmd == "mapcursor") {
        float c[3] = {};
        if (!worldmap::ViewCenter(c[0], c[1])) return Fail("mapcursor: no world map seen yet");
        std::string world = WorldName(PlayerWorld());
        auto* w = world.empty() ? nullptr : NearestWaypoint(world, c, false);
        if (!w) return Fail("mapcursor: no known waypoint in world " + world);
        char b[160];
        std::snprintf(b, sizeof b, "map cursor (%.0f, %.0f): nearest waypoint %s in %s, %.0f units away", c[0], c[1],
                      w->name, devplaces::kRegions[w->region].name,
                      std::hypot(w->pos[0] - c[0], w->pos[1] - c[1]));
        Note(b);
        return GotoRegion(movie, devplaces::kRegions[w->region], w->name, nullptr);
    }
    if (cmd == "savepos") {
        if (arg.empty() || arg.find('|') != std::string::npos) return Fail("savepos: needs a name without '|'");
        std::string world;
        float p[3];
        {
            std::lock_guard lk(g_m);
            if (!g_whereOk) return Fail("savepos " + arg + ": no player position");
            world = g_whereWorld;
            std::copy(g_wherePos, g_wherePos + 3, p);
        }
        auto all = LoadPositions();
        all.erase(std::remove_if(all.begin(), all.end(), [&](const SavedPos& s) { return IEq(arg, s.name.c_str()); }),
                  all.end());
        all.push_back({arg, world, {p[0], p[1], p[2]}});
        return StorePositions(all) ? Note("saved position " + arg + ": " + world + " " + Vec(p))
                                   : Fail("save position " + arg + " to DS2Fix_devpositions.txt");
    }
    if (cmd == "loadpos" || cmd == "placepos") {
        for (auto& s : LoadPositions()) {
            if (!IEq(arg, s.name.c_str())) continue;
            if (cmd == "placepos") {
                if (!IEq(WorldName(PlayerWorld()), s.world.c_str()))
                    return Fail("placepos " + arg + ": saved in world " + s.world + ", Death is elsewhere (use loadpos)");
                Guard("position");
                std::string r;
                return SetPlayerPos(s.p, r) ? Note("placed Death at " + arg + " " + r) : Fail("place at " + arg + ": " + r);
            }
            auto* w = NearestWaypoint(s.world, s.p, true);
            if (!w) return Fail("loadpos " + arg + ": no known waypoint in world " + s.world);
            Note("loadpos " + arg + ": travelling to " + devplaces::kRegions[w->region].name + "/" + w->name +
                 ", then Death goes to " + Vec(s.p));
            return GotoRegion(movie, devplaces::kRegions[w->region], w->name, s.p);
        }
        return Fail(cmd + " " + arg + ": no saved position of that name");
    }
    if (cmd == "boss" || cmd == "boss!" || cmd == "boss!!") return StartBoss(movie, arg, static_cast<int>(cmd.size()) - 4);
    if (cmd == "scene" || cmd == "scene!") {
        StartScene(arg, cmd == "scene", movie);
        return;
    }
    if (cmd == "event") {
        auto p = Split(arg, '/');
        if (p.size() != 2) return Fail("event " + arg + ": needs object/event");
        void* world = PlayerWorld();
        void* obj = world ? FindRaw(world, p[0].c_str()) : nullptr;
        if (!obj) return Fail("event " + arg + ": no object " + p[0] + " in " + WorldName(world));
        Guard("event");
        int r = FireRaw(obj, p[1].c_str());
        return r < 0 ? Fail("executeEvent " + arg) : Note("executeEvent(" + p[0] + ", " + p[1] + ") -> " + (r ? "true" : "false"));
    }
    if (cmd == "hunt") return Note(warhunt::ComeNow());  // test only
    if (cmd == "ngprun") {  // test only: enemies that spawn from now on as in run N; 0 = the save's own
        ngplus::ForceRun(std::atoi(arg.c_str()));
        return Note("ngprun " + arg + ": step " + std::to_string(ngplus::Step()));
    }
    if (cmd == "spawnat") {  // test only: spawnat=<spawn point>: its own enemy now
        void* world = PlayerWorld();
        void* sp = world ? FindRaw(world, arg.c_str()) : nullptr;
        if (!sp) return Fail("spawnat " + arg + ": no such object in " + WorldName(world));
        return randomizer::SpawnNow(sp) ? Note("spawnat " + arg + ": spawned") : Fail("spawnat " + arg + ": nothing came");
    }
    if (cmd == "objpos") {  // test only: objpos=<object>/<x>,<y>,<z>: the game's setPosition on an object of Death's world
        auto p = Split(arg, '/');
        auto c = p.size() == 2 ? Split(p[1], ',') : std::vector<std::string>{};
        if (c.size() != 3) return Fail("objpos " + arg + ": needs object/x,y,z");
        void* world = PlayerWorld();
        void* obj = world ? FindRaw(world, p[0].c_str()) : nullptr;
        if (!obj) return Fail("objpos " + arg + ": no object " + p[0]);
        Guard("objpos");
        const float to[4] = {static_cast<float>(std::atof(c[0].c_str())), static_cast<float>(std::atof(c[1].c_str())),
                             static_cast<float>(std::atof(c[2].c_str())), 0.f};
        rolleyball::Seen ball;
        if (rolleyball::TestBall(obj, &ball))  // a push ball: its physics body too, in its next update
            return rolleyball::TestMove(obj, to) ? Note("objpos " + arg + " (push ball, with its body)") : Fail("objpos " + arg);
        return SetPosRaw(obj, to) ? Note("objpos " + arg + " done") : Fail("objpos " + arg + ": setPosition failed");
    }
    if (cmd == "flag") {
        size_t veq = arg.find('=');
        std::string path = Trim(arg.substr(0, veq)), value = veq == std::string::npos ? "" : Trim(arg.substr(veq + 1));
        auto p = Split(path, '/');
        if (p.size() != 2) return Fail("flag " + arg + ": needs level/flag[=value]");
        void* world = PlayerWorld();
        if (!world) return Fail("flag " + arg + ": no player");
        char before[64] = "", after[64] = "";
        if (!ReadFlagRaw(world, p[0].c_str(), p[1].c_str(), before, sizeof before)) return Fail("read flag " + path);
        if (veq == std::string::npos)
            return Note("flag " + path + " in " + WorldName(world) + " = " + (before[0] ? before : "(unset)"));
        Guard("flag");
        if (!SetFlagRaw(world, p[0].c_str(), p[1].c_str(), value.c_str())) return Fail("set flag " + path);
        ReadFlagRaw(world, p[0].c_str(), p[1].c_str(), after, sizeof after);
        return Note("flag " + path + ": " + (before[0] ? before : "(unset)") + " -> " + (after[0] ? after : "(unset)"));
    }
    if (cmd == "objective") {
        size_t veq = arg.find('=');
        std::string path = Trim(arg.substr(0, veq)), value = veq == std::string::npos ? "" : Trim(arg.substr(veq + 1));
        auto p = Split(path, '/');
        if (p.size() != 2) return Fail("objective " + arg + ": needs quest/objective[=state]");
        int before = cheats::dev::Objective(p[0].c_str(), p[1].c_str(), -1);
        static const char* kNames[] = {"locked", "active", "completed"};
        auto text = [](int s) {
            return s == -1 ? std::string("quest not found") : s == -2 ? std::string("objective not found")
                 : s >= 0 && s <= 2 ? std::string(kNames[s]) : std::to_string(s);
        };
        if (veq == std::string::npos || before < 0) {
            if (before < 0) return Fail("objective " + path + ": " + text(before));
            return Note("objective " + path + " is " + text(before));
        }
        int st = ObjectiveState(value);
        if (st < 0) return Fail("objective " + arg + ": state must be locked, active, done or complete");
        Guard("objective");
        int now = cheats::dev::Objective(p[0].c_str(), p[1].c_str(), st);
        return Note("objective " + path + ": " + text(before) + " -> " + text(now));
    }
    if (cmd == "quest") {
        int st = cheats::dev::QuestStatus(arg.c_str());
        return st < 0 ? Fail("quest " + arg + ": not found (not started?)") : Note("quest " + arg + " status " + std::to_string(st));
    }
    if (cmd == "give" || cmd == "gear") {
        std::vector<std::string> items;
        int count = 1;
        if (cmd == "give") {
            size_t star = arg.find('*');
            items.push_back(Trim(arg.substr(0, star)));
            if (star != std::string::npos) count = std::clamp(std::atoi(arg.c_str() + star + 1), 1, 99);
        } else {
            for (auto& g : wherelogic::kGear)
                if (IEq(arg, "all") || IEq(arg, g.key)) items.push_back(g.cls);
            if (items.empty()) return Fail("gear " + arg + ": deathgrip, voidwalker, redemption, interdiction, soulsplitter or all");
        }
        Guard("give");
        for (auto& it : items) {
            int n = cheats::dev::GiveItem(it.c_str(), count);
            if (n < 0) Fail("give " + it + ": no player / inventory");
            else if (n == 0) Fail("give " + it + ": not an item class (or addItem failed)");
            else Note("gave " + std::to_string(n) + " x " + it);
        }
        return;
    }
    if (cmd == "equip") {  // test only: equip=<item class> (given first if not held)
        Guard("equip");
        int r = cheats::dev::EquipItem(arg.c_str());
        return r < 0 ? Fail("equip " + arg + ": no player / inventory")
                     : r == 0 ? Fail("equip " + arg + ": not an item class (or equipExclusive failed)")
                              : Note("equipped " + arg);
    }
    if (cmd == "possess" || cmd == "itemdump") {  // test only: possess=<slot 0-5>: the worn piece made possessed (the game's own call)
        void* item = appearance::WornItem(std::atoi(arg.c_str()));
        if (!item) return Fail(cmd + " " + arg + ": nothing worn in that slot (0 shoulders, 1 chest, 2 gloves, 3 boots, 4, 5 weapons)");
        if (cmd == "itemdump") return Note(sacrifice::Describe(item));
        Guard("possess");
        std::string before = sacrifice::Describe(item);
        int r = sacrifice::PossessItem(item);
        Note("possess " + arg + " before: " + before);
        return r == 1 ? Note("possessed: " + sacrifice::Describe(item)) : Fail(std::string("possess: ") + (r ? "fault" : "the game refused"));
    }
    if (cmd == "posslevel") {  // test only: posslevel=<slot>/<level>: the worn possessed piece's level (its cap stays)
        auto p = Split(arg, '/');
        void* item = appearance::WornItem(std::atoi(p[0].c_str()));
        int level = 0, cap = 0, xp = 0;
        if (p.size() < 2 || !sacrifice::PossessedLevel(item, level, cap, xp)) return Fail("posslevel " + arg + ": needs slot/level, a possessed piece");
        sacrifice::SetPossessedLevel(item, std::atoi(p[1].c_str()), cap);
        return Note(sacrifice::Describe(item));
    }
    if (cmd == "posschance") {  // test only: posschance=<percent or -1>: the chance of possessed armor in play
        possessedarmor::SetTestChance(std::atoi(arg.c_str()));
        return Note("possessed armor chance " + arg);
    }
    if (cmd == "loot") {  // test only: loot=<table>/<level>/<rolls>/<armor chance or -1>[/give]: rolls a loot table, lists what came
        auto p = Split(arg, '/');
        if (p.size() < 4) return Fail("loot " + arg + ": needs table/level/rolls/chance[/give]");
        possessedarmor::SetTestChance(std::atoi(p[3].c_str()));
        int items = 0, possessed = 0, commonArmor = 0, commonWeapons = 0;
        std::string names;
        for (int i = 0; i < std::clamp(std::atoi(p[2].c_str()), 1, 500); ++i)
            for (void* it : cutweapons::Roll(p[0].c_str(), std::atoi(p[1].c_str()))) {
                ++items;
                bool isP = sacrifice::IsPossessed(it);
                possessed += isP;
                if (cutweapons::RarityOf(it) == 0) {  // Common and not possessed (Demonheart: none left)
                    std::string cls = cutweapons::ClassOf(it);
                    if (cls.starts_with("armor/")) ++commonArmor;
                    else if (cls.starts_with("weapons/")) ++commonWeapons;
                }
                if (names.size() < 1500 && (isP || p.size() > 4))
                    names += "; " + cutweapons::NameOf(it) + " (" + cutweapons::ClassOf(it) + ", rarity " + std::to_string(cutweapons::RarityOf(it)) + ")";
                if (p.size() > 4) cutweapons::Give(it);
                else cutweapons::Release(it);
            }
        possessedarmor::SetTestChance(-1);
        return Note("loot " + arg + ": " + std::to_string(items) + " items, " + std::to_string(possessed) + " possessed; Common left: " + std::to_string(commonArmor) + " armor, " + std::to_string(commonWeapons) + " weapons" + names + " | " + possessedarmor::Counts());
    }
    if (cmd == "level") {
        int want = std::atoi(arg.c_str()), from = cheats::dev::Level();
        Guard("level");
        int now = cheats::dev::LevelUpTo(want);
        return now < 0 ? Fail("level " + arg + ": no player / level up not available")
                       : Note("level " + std::to_string(from) + " -> " + std::to_string(now) + (now < want ? " (the cap for this playthrough)" : ""));
    }
    if (cmd == "xp") {
        Guard("xp");
        int from = cheats::dev::Level();
        return cheats::dev::AddXp(std::atoi(arg.c_str())) ? Note("added " + arg + " XP (level " + std::to_string(from) + " -> " + std::to_string(cheats::dev::Level()) + ")")
                                                          : Fail("add " + arg + " XP");
    }
    if (cmd == "heal") return cheats::dev::Heal() ? Note("health and wrath to full") : Fail("heal");
    if (cmd == "god") {
        bool on = arg != "0" && !IEq(arg, "off");
        cheats::dev::SetGod(on);
        return Note(std::string("god mode ") + (on ? "on" : "off") + " (dev toolkit)");
    }
    if (cmd == "script") {
        size_t dot = arg.find('.'), open = arg.find('('), close = arg.rfind(')');
        if (dot == std::string::npos || dot > open) return Fail("script " + arg + ": needs Object.function(args)");
        std::vector<std::string> parts = {Trim(arg.substr(0, dot)), Trim(arg.substr(dot + 1, open == std::string::npos ? std::string::npos : open - dot - 1))};
        if (open != std::string::npos && close != std::string::npos && close > open + 1)
            for (auto& a : Split(arg.substr(open + 1, close - open - 1), ',')) {
                std::string v = a;
                if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
                parts.push_back(v);
            }
        Guard("script");
        return ScriptCall(movie, parts) ? Note("script " + arg + " called") : Fail("script " + arg + ": no ExternalInterface call seen yet");
    }
    if (cmd == "shop") {
        Guard("shop");
        std::string why;
        return Fail("shop: not in this build");
    }
    if (cmd == "wait") {
        g_run.phase = Phase::Wait;
        g_run.what = "wait " + arg;
        g_run.waitLeft = std::clamp(std::atof(arg.c_str()), 0.0, 3600.0);
        return;
    }
    if (cmd == "set") return SetSetting(arg);
    if (cmd == "movies") {  // every movie drawn in the last frames: its SWF (_root._url) and viewport
        std::string all;
        for (const auto& m : hud::RecentMovies(30)) {
            std::string url = MovieUrl(m.root);
            all += std::format("{}{} {},{} {}x{}", all.empty() ? "" : "; ", url.empty() ? "?" : url, m.l, m.t, m.w, m.h);
        }
        return Note("movies: " + (all.empty() ? std::string("none") : all) +
                    std::format(" ({} destroyed ones dropped from the list so far)", hud::MoviesForgotten()));
    }
    if (cmd == "res") {  // res=<w>x<h>: the Video Resolution, live, as the options screen's slider (not saved)
        // res=<w>x<h>,later=<s> (test only): applied s seconds after the usual settle time
        int w = 0, h = 0;
        double later = 0;
        if (std::sscanf(arg.c_str(), "%dx%d,later=%lf", &w, &h, &later) < 2 || w < 640 || h < 480 || w > 8192 || h > 4320)
            return Fail("res " + arg + ": needs <width>x<height>");
        return resolution::ProbeSetResolution(w, h, later) ? Note("res " + arg + " asked for (not saved)")
                                                    : Fail("res " + arg + ": no live resolution hook");
    }
    if (cmd == "report") {  // report=prompt: Mod Settings' Export problem report (the note prompt, then the export)
        diag::ExportPrompt();
        return Note(std::string("report: ") + (menu::AskingLine() ? "note prompt open" : "no prompt (export busy?)"));
    }
    if (cmd == "possframe") {  // the F2 Testing switch "Inventory: possessed frames in red"
        possessedframe::SetEnabled(arg != "0");
        return Note(std::string("possframe ") + (possessedframe::Enabled() ? "on" : "off"));
    }
    if (cmd == "possct") {  // possct=<rm>,<gm>,<bm>[,<ro>,<go>,<bo>]: the possessed frame's transform, live
        double v[6] = {};
        int n = 0;
        for (size_t p = 0; n < 6 && p < arg.size();) {
            size_t e = arg.find(',', p);
            v[n++] = std::atof(arg.substr(p, e == std::string::npos ? std::string::npos : e - p).c_str());
            if (e == std::string::npos) break;
            p = e + 1;
        }
        return Note(possessedframe::SetDevFrameCt(v, n));
    }
    if (cmd == "transfix") {  // test only: the hold of the menu transition call off / on
        transition::SetEnabled(arg != "0");
        auto c = transition::Stats();
        return Note(std::format("transfix {} (calls {}, missing {}, held {}, stuck {})", transition::Enabled() ? "on" : "off",
                                c.calls, c.missing, c.held, c.stuck));
    }
    if (cmd == "transearly") {  // test only: the menu transition call comes too early, as on a very fast load (#17)
        transition::SetTestEarly(arg == "1");
        return Note("transearly " + arg);
    }
    if (cmd == "rndwhole") {  // test only: rndwhole=<0|1|2>[/<class>]
        size_t bar = arg.find('/');
        return Note(randomizer::SetTestWhole(std::atoi(arg.c_str()), bar == std::string::npos ? "" : arg.substr(bar + 1)));
    }
    if (cmd == "pkgload") {  // test only: pkgload=<package>[,<package>...]: the game loads them in the background
        std::vector<int> ids;
        std::string out;
        for (size_t at = 0; at <= arg.size();) {
            size_t comma = std::min(arg.find(',', at), arg.size());
            std::string one = Trim(arg.substr(at, comma - at));
            int id = respackage::Id(one);
            out += " " + one + "=" + std::to_string(id);
            if (id >= 0) ids.push_back(id);
            at = comma + 1;
        }
        return Note("pkgload" + out + (respackage::Load(ids) ? std::format(": asked for, request {}", respackage::LastRequest())
                                                                   : std::string(": nothing asked for")));
    }
    if (cmd == "classload") return Note(arg.empty() ? randomizer::TestTypes() : randomizer::TestLoadClass(arg));
    if (cmd == "lightwatch") {  // test only: lights that popped since the last lightwatch=1 (#67)
        return Note("lightwatch " + lightfade::TestWatch(arg == "1"));
    }
    if (cmd == "safecap") {  // test only: loading / paused cap override (fps, 0 = none, -1 = the shipped caps)
        framelimiter::SetTestSafeCap(std::atof(arg.c_str()));
        return Note("safecap " + arg);
    }
    if (cmd == "polejump") {  // polejump=<A><B>[/<lead ms>]: the F2 Testing switches "Pole jump: ..." (e.g. 11, 10, 01, 00)
        std::string ab = arg.substr(0, arg.find('/'));
        if (ab.size() != 2) return Fail("polejump " + arg + ": needs two digits <stick away + Jump><Jump alone>[/<lead ms>]");
        if (ab.size() < arg.size()) polejump::SetLeadMs(std::atoi(arg.c_str() + ab.size() + 1));
        polejump::SetBlockEnabled(ab[0] != '0');
        polejump::SetFeedEnabled(ab[1] != '0');
        return Note(std::format("polejump block {} feed {} lead {} ms (presses {}, feeds {}, blocked frames {})",
                                polejump::BlockEnabled() ? "on" : "off", polejump::FeedEnabled() ? "on" : "off",
                                polejump::LeadMs(), polejump::Presses(), polejump::Feeds(), polejump::Blocks()));
    }
    if (cmd == "animwindow") {  // always on (game test 2026-12-13); dev switch for comparisons
        animwindow::SetEnabled(arg != "0");
        return Note(std::format("animwindow {} (stepped over {}, taken {})", animwindow::Enabled() ? "on" : "off",
                                animwindow::Crossed(), animwindow::Applied()));
    }
    if (cmd == "climbsim") {  // test only: climbsim=<fps> (0 = off): the climb / move stuck checks as they weigh at that frame rate
        climb::SetTestSimFps(static_cast<float>(std::atof(arg.c_str())));
        return Note("climbsim " + arg + " fps");
    }
    if (cmd == "sw") {  // test only: sw=<name>=<0|1>, F2 Testing switches without a command of their own
        size_t eq = arg.find('=');
        std::string name = Lower(Trim(arg.substr(0, eq)));
        bool on = eq == std::string::npos || Trim(arg.substr(eq + 1)) != "0";
        if (name == "enemywins") gearscroll::SetEnemyWins(on);
        else if (name == "splitgrip") gearscroll::SetSplitGrip(on);
        else if (name == "aimscale") gun::SetAimTargetScaleFix(on);
        else if (name == "bonepass") remains::SetEnabled(on);
        else if (name == "arena") arena::SetTestEnabled(on);
        else if (name == "bloodless") bloodless::SetTestEnabled(on);
        else if (name == "levelhold") leveldefer::SetTestEnabled(on);
        else if (name == "menustuck") menustuck::SetTestEnabled(on);
        else if (name == "scenestuck") cutsceneskip::SetTestStuckScene(on);
        else if (name == "rays") postfx::SetTestRaysFix(on);
        else if (name == "rsview") d3d9hook::SetTestViewportFix(on);
        else if (name == "heartstone") foundry::SetTestEnabled(on);
        else if (name == "keysave") keybinds::SetTestSaveEnabled(on);
        else if (name == "gnomad") gnomad::SetTestEnabled(on);
        else if (name == "gearrefresh") gearscroll::SetGearRefresh(on);
        else if (name == "ballfort") rolleyball::SetDrenchfortFix(on);
        else if (name == "ballhelm") rolleyball::SetShadowHelmFix(on);
        else if (name == "ballforge") rolleyball::SetAbyssalForgeFix(on);
        else if (name == "splitstill") gearscroll::SetSplitStill(on);
        else if (name == "nounder") gearscroll::SetClearUnder(on);
        else if (name == "captionlog") captions::SetLogEvents(on);
        else if (name == "shortpresses") ::input::SetShortPresses(on);
        else if (name == "climbfix") climb::SetClimbFix(on);
        else if (name == "movefix") climb::SetMoveFix(on);
        else if (name == "dust") dust::SetEnabled(on);
        else if (name == "liftride") camera::SetLiftRide(on);
        else if (name == "railoffset") camera::SetRailNoOffset(on);
        else if (name == "splitcam") camera::SetSplitKeep(on);
        else if (name == "constructaim") camera::SetConstructGameAim(on);
        else if (name == "tpslash") tpslash::SetEnabled(on);
        else if (name == "endguard") cutsceneskip::SetEndGuard(on);
        else if (name == "gamekeys") cutsceneskip::SetGameKeys(on);
        else if (name == "videokeys") cutsceneskip::SetVideoTestMode(on ? 0 : 1);
        else if (name == "cutvanilla") cutsceneskip::SetVideoTestMode(on ? 2 : 0);
        else if (name == "sacwarn") sacrifice::SetWarnLegendary(on);
        else if (name == "possframe") possessedframe::SetEnabled(on);
        else if (name == "headroom") dollrotate::SetHeadroom(on);
        else if (name == "cubeless") envvolume::SetCubelessEnabled(on);
        else if (name == "volbox") envvolume::SetBoxEnabled(on);
        else if (name == "volflat") envvolume::SetUncutEnabled(on);
        else if (name == "portalclip") shadows::SetTestPortalClip(on);
        else if (name == "occluders") shadows::SetTestOccluders(on);
        else return Fail("sw " + arg + ": arena, bloodless, menustuck, scenestuck, rays, heartstone, keysave, gnomad, levelhold, gearrefresh, ballfort, ballhelm, ballforge, bonepass, enemywins, splitgrip, nounder, aimscale, splitstill, captionlog, shortpresses, climbfix, movefix, "
                         "dust, liftride, railoffset, splitcam, tpslash, endguard, gamekeys, videokeys, cutvanilla, sacwarn, possframe, headroom, "
                         "cubeless, volbox, volflat, portalclip or occluders");
        return Note(std::format("sw {} {}", name, on ? "on" : "off"));
    }
    if (cmd == "tpcast") {  // test only: tpcast=<dz>[,<vk>]: Death dz higher now and the key (default '6') down
        auto p = Split(arg, ',');
        float dz = p.empty() ? 0.f : static_cast<float>(std::atof(p[0].c_str()));
        int vk = p.size() > 1 ? static_cast<int>(std::strtol(p[1].c_str(), nullptr, 0)) : '6';
        void* pl = Player();
        float at[4] = {};
        if (!pl || !GetPos(pl, at)) return Fail("tpcast: no player");
        float to[3] = {at[0], at[1], at[2] + dz};
        std::string r;
        if (dz != 0.f && !SetPlayerPos(to, r)) return Fail("tpcast: " + r);
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = static_cast<WORD>(vk);
        std::string mark = tpslash::TestMark();
        float wrath = -1.f;
        int wmax = -1;
        cheats::dev::Wrath(wrath, wmax);
        bool sent = ::input::Send(in);
        g_tpVk = vk;
        return Note(std::format("tpcast dz {:+.0f}: Death {} {}, key {:#x} down {}; {}; wrath {:.0f} / {}", dz, Vec(at), r, vk,
                                sent ? "sent" : "NOT sent", mark, wrath, wmax));
    }
    if (cmd == "tpup") {  // test only: the tpcast key up
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = static_cast<WORD>(g_tpVk);
        in.ki.dwFlags = KEYEVENTF_KEYUP;
        return ::input::Send(in) ? Note("tpup") : Fail("tpup: not sent");
    }
    if (cmd == "tpland") {  // test only: where the last dash went
        float wrath = -1.f;
        int wmax = -1;
        cheats::dev::Wrath(wrath, wmax);
        return Note(std::format("tpland: {}; wrath {:.0f}", tpslash::TestLand(), wrath));
    }
    if (cmd == "camoff") {  // test only: the camera offset applied now (rail cameras)
        float h = 0, sd = 0;
        bool rail = false;
        camera::TestOffsetNow(h, sd, rail);
        return Note(std::format("camoff: height {:+.1f} side {:+.1f} rail camera {} (switch {})", h, sd, rail ? "yes" : "no",
                                camera::RailNoOffset() ? "on" : "off"));
    }
    if (cmd == "winhitch") {  // test only: winhitch=<ms>: a long frame just before the hook release window (0 = off)
        animwindow::SetTestHitch(std::atoi(arg.c_str()));
        return Note(std::format("winhitch {} ms (hitches so far {}, stepped over {}, taken {})", std::atoi(arg.c_str()),
                                animwindow::TestHitches(), animwindow::Crossed(), animwindow::Applied()));
    }
    if (cmd == "endguard") {  // test only: the Esc / Start guard's count of kept presses / releases
        return Note(std::format("endguard {} (kept {})", cutsceneskip::EndGuard() ? "on" : "off", cutsceneskip::EndGuardKept()));
    }
    if (cmd == "cutlate") {  // test only: skips without the delay run / hold (the late scripted walk comes back)
        cutsceneskip::SetTestLateSkip(arg != "0");
        return Note("cutlate " + arg);
    }
    if (cmd == "selgear") {  // test only: selgear=<radial slot 0-3> with the game's own setter
        bool ok = gearscroll::TestSelectGear(std::atoi(arg.c_str()));
        std::string now = std::format(" (active radial slot now {})", gearscroll::ActiveRadialSlot());
        return ok ? Note("selgear " + arg + now) : Fail("selgear " + arg + ": refused" + now);
    }
    if (cmd == "skill") {  // test only: skill=<class or name>[,<hotkey 0-7>]: learn a skill and put it on a hotkey
        auto p = Split(arg, ',');
        std::string cls = p.empty() ? "" : Trim(p[0]);
        if (cls.empty()) return Fail("skill: needs a skill class, e.g. skill=teleport_slash,3");
        if (cls.find('/') == std::string::npos) cls = "death/skill_" + cls;
        int hotkey = p.size() > 1 ? std::atoi(p[1].c_str()) : 3;
        Guard("skill");
        std::string r = cheats::dev::LearnSkill(cls.c_str(), hotkey);
        return r.rfind("FAIL", 0) == 0 ? Fail("skill " + arg + ": " + r) : Note("skill: " + r);
    }
    if (cmd == "skills") {  // test only: skills[=<class or name>]: ability hotkeys, keys, a skill held, wrath, gear
        std::string cls = Trim(arg);
        if (!cls.empty() && cls.find('/') == std::string::npos) cls = "death/skill_" + cls;
        std::string keys;
        for (int k = 0; k < 8; ++k) keys += std::format("{}{:#x}", k ? " " : "", keybinds::GameplayInput(0x2C + k));
        char gear[512];
        gearscroll::GearSummary(gear, sizeof gear);
        return Note(std::format("skills: {} | ability keys (VK, hotkey 0-7): {} | focus key {:#x} | active gear radial slot {} "
                                "| gear: {}",
                                cheats::dev::SkillReport(cls.c_str()), keys, keybinds::GameplayInput(7),
                                gearscroll::ActiveRadialSlot(), gear));
    }
    if (cmd == "envvolume") {  // always on (camera sweep test 2026-12-13); dev switch for comparisons
        envvolume::SetEnabled(arg != "0");
        return Note(std::format("envvolume {} (draws changed so far {})", envvolume::Enabled() ? "on" : "off",
                                envvolume::Applied()));
    }
    if (cmd == "drawdiff") {  // test only: drawdiff=<lines>[,<min primitives>]: big draws gained / lost per frame
        auto p = Split(arg, ',');
        return Note(drawdiff::Arm(std::atoi(p[0].c_str()), p.size() > 1 ? std::atoi(p[1].c_str()) : 0));
    }
    if (cmd == "objin") return Note(shadows::SetTestObjectsIn(Trim(arg)));  // test only: zone objects forced into view
    if (cmd == "visin") return Note(shadows::SetTestVisualsIn(Trim(arg)));  // test only: visuals forced into view
    if (cmd == "envlog") {  // test only: envlog=<n>: log the ambient volumes drawn when the set changes (n lines)
        envvolume::SetLogVolumes(std::atoi(arg.c_str()));
        shadows::SetZoneLog(std::atoi(arg.c_str()));
        return Note("envlog " + arg);
    }
    if (cmd == "moviecall") {  // moviecall=<swf>|<path>(<arg>, ...): a function of a drawn movie
        size_t bar = arg.find('|');
        if (bar == std::string::npos) return Fail("moviecall " + arg + ": needs <movie>|<path>(...)");
        std::string which = Trim(arg.substr(0, bar)), call = Trim(arg.substr(bar + 1));
        void* root = nullptr;
        for (const auto& m : hud::RecentMovies(30))
            if (Lower(MovieUrl(m.root)).find(Lower(which)) != std::string::npos) root = m.root;
        if (!root) return Fail("moviecall " + arg + ": no such movie drawn now");
        size_t open = call.find('('), close = call.rfind(')');
        std::string path = Trim(call.substr(0, open));
        std::vector<std::string> texts;
        if (open != std::string::npos && close != std::string::npos && close > open + 1)
            for (auto& a : Split(call.substr(open + 1, close - open - 1), ',')) texts.push_back(Trim(a));
        std::vector<gfx::Value> args;
        for (auto& t : texts) {
            char* end = nullptr;
            double n = std::strtod(t.c_str(), &end);
            args.push_back(!t.empty() && end && *end == 0 ? gfx::Value::Number(n) : gfx::Value::String(t.c_str()));
        }
        return gfx::Invoke(root, path.c_str(), args.data(), static_cast<unsigned>(args.size()))
                   ? Note("moviecall " + arg + " called")
                   : Fail("moviecall " + arg + ": no such function");
    }
    if (cmd == "movieget" || cmd == "movieset") {  // <part of the SWF url>|<path>[=<number>]
        size_t bar = arg.find('|');
        if (bar == std::string::npos) return Fail(cmd + " " + arg + ": needs <movie>|<path>");
        std::string which = Trim(arg.substr(0, bar)), path = Trim(arg.substr(bar + 1));
        void* root = nullptr;
        for (const auto& m : hud::RecentMovies(30))
            if (Lower(MovieUrl(m.root)).find(Lower(which)) != std::string::npos) root = m.root;
        if (!root) return Fail(cmd + " " + arg + ": no such movie drawn now");
        if (cmd == "movieget") {
            double n = 0;
            std::string str;
            if (gfx::GetNumber(root, path.c_str(), n)) return Note("movieget " + arg + " = " + std::to_string(n));
            if (gfx::GetString(root, path.c_str(), str)) return Note("movieget " + arg + " = \"" + str + "\"");
            return Fail("movieget " + arg + ": no value");
        }
        size_t eq = path.rfind('=');
        if (eq == std::string::npos) return Fail("movieset " + arg + ": needs <path>=<number>");
        double v = std::atof(path.substr(eq + 1).c_str());
        std::string p = Trim(path.substr(0, eq));
        return gfx::SetNumber(root, p.c_str(), v) ? Note("movieset " + which + "|" + p + " = " + std::to_string(v))
                                                  : Fail("movieset " + arg + ": not set");
    }
    if (cmd == "hudget" || cmd == "hudcall") {  // the hudcanvas movie (tests: force a clip on, read it back)
        void* root = movie ? *reinterpret_cast<void**>(static_cast<uint8_t*>(movie) + 0x18) : nullptr;
        if (!root) return Fail(cmd + " " + arg + ": no HUD movie");
        if (cmd == "hudget") {
            double n = 0;
            if (!gfx::GetNumber(root, arg.c_str(), n)) return Fail("hudget " + arg + ": not a number");
            return Note("hudget " + arg + " = " + std::to_string(n));
        }
        // hudcall=<path>(<arg>, ...): numbers as numbers, the rest as strings ("..." quotes dropped).
        size_t open = arg.find('('), close = arg.rfind(')');
        std::string path = Trim(arg.substr(0, open));
        std::vector<std::string> texts;
        if (open != std::string::npos && close != std::string::npos && close > open + 1)
            for (auto& a : Split(arg.substr(open + 1, close - open - 1), ',')) {
                std::string t = Trim(a);
                if (t.size() >= 2 && t.front() == '"' && t.back() == '"') t = t.substr(1, t.size() - 2);
                texts.push_back(t);
            }
        std::vector<gfx::Value> args;
        for (auto& t : texts) {
            char* end = nullptr;
            double n = std::strtod(t.c_str(), &end);
            args.push_back(!t.empty() && end && *end == 0 ? gfx::Value::Number(n) : gfx::Value::String(t.c_str()));
        }
        return gfx::Invoke(root, path.c_str(), args.data(), static_cast<unsigned>(args.size()))
                   ? Note("hudcall " + arg + " called")
                   : Fail("hudcall " + arg + ": the movie has no such function");
    }
    if (cmd == "saves") {
        if (IEq(arg, "allow")) {
            savebackup::SetDevGuard(false, "dev: saves=allow");
            return Note("save guard OFF: the game saves to the real slot again");
        }
        if (IEq(arg, "block")) {
            Guard("saves=block");
            return Note("save guard on");
        }
        return Fail("saves " + arg + ": allow or block");
    }
    Fail("unknown command: " + line);
}

void FinishRun(const std::string& result, bool failed) {
    if (g_run.phase == Phase::TravelArrive) g_whereNow = true;  // where he ended up, in the log right after
    if (failed) Fail(result);
    else if (!result.empty()) Note(result);
    std::string after = g_run.after;
    g_run = Run{};
    std::lock_guard lk(g_m);  // one lock: Idle() never sees the gap between the end and the follow-up queued
    g_busy.clear();
    if (!after.empty() && !failed) g_queue.push_front(after);
}

// F2 Dev tab clicks don't queue: a click ends the running action, drops anything queued and runs its own (g_m).
bool g_nowReq = false;
std::string g_now;

void Step(void* movie, double dt) {
    bool nowReq = false;
    std::string nowCmd;
    {
        std::lock_guard lk(g_m);
        if (g_nowReq) {
            nowReq = true;
            nowCmd = std::move(g_now);
            g_nowReq = false;
            g_now.clear();
            g_queue.clear();
        }
    }
    if (nowReq) {
        if (g_run.phase != Phase::Idle) {
            g_run.after.clear();
            FinishRun(g_run.what + ": stopped (" + (nowCmd.empty() ? std::string("F2 Stop") : "F2: " + nowCmd) + ")",
                      false);
        }
        if (!nowCmd.empty()) {
            std::lock_guard lk(g_m);
            g_queue.push_back(nowCmd);
        }
    }
    double now = timing::Seconds();
    bool gameplay = gamestate::InGameplay();
    switch (g_run.phase) {
        case Phase::Wait:
            if (gameplay) g_run.waitLeft -= dt;
            if (g_run.waitLeft <= 0) FinishRun("", false);
            return;
        case Phase::TravelStart: {
            // The HUD stops updating during the load; the tick listener notes the loading screen.
            float p[4] = {};
            void* pl = Player();
            double moved = g_run.fromOk && pl && GetPos(pl, p)
                               ? std::hypot(p[0] - g_run.from[0], p[1] - g_run.from[1], p[2] - g_run.from[2])
                               : 0.0;
            switch (wherelogic::TravelProgress(g_loadSeen, now - g_run.start, moved)) {
                case wherelogic::TravelStep::Waiting:
                    return;
                case wherelogic::TravelStep::Loaded:
                case wherelogic::TravelStep::MovedWithoutLoad:
                    g_run.phase = Phase::TravelArrive;
                    g_run.arrivedAt = 0;
                    return;
                case wherelogic::TravelStep::Refused:
                    break;
            }
            // Refused: for a region, the nearest fast travel point of its world (arguments the game accepts), then
            // Death is put at the target.
            int ft = g_run.fallback || !g_run.place ? -1 : wherelogic::FallbackFastTravel(g_run.region, g_run.target);
            std::string what = g_run.what;
            if (ft < 0) {
                FinishRun("travel to " + what + ": no level load started within 15 s (warpToMap refused it: unknown "
                          "world, region or spawn point?)", true);
                return;
            }
            auto& f = devplaces::kFastTravel[ft];
            Note("travel to " + what + ": no level load within 15 s; trying the fast travel point " + f.icon + " (" +
                 f.region + ") and placing Death at the target");
            float target[3];
            std::copy(g_run.target, g_run.target + 3, target);
            std::string after = g_run.after;
            int region = g_run.region;
            auto kind = g_run.kind == wherelogic::TargetKind::RegionSpawn ? wherelogic::TargetKind::Waypoint : g_run.kind;
            StartTravel(movie, f.world, f.region, f.spawn, f.load, what + " via " + f.icon, target, kind, region, true);
            g_run.after = after;
            return;
        }
        case Phase::TravelArrive: {
            if (framelimiter::Loading() || loadtimes::Active() || !gameplay) return;
            if (g_run.arrivedAt == 0) g_run.arrivedAt = now;
            if (now - g_run.arrivedAt < 1.0) return;  // let the spawn settle
            void* pl = Player();
            float p[4] = {};
            if (!pl || !GetPos(pl, p)) return FinishRun("travel to " + g_run.what + ": no player after the load", true);
            std::string world = WorldName(WorldOf(pl));
            if (g_run.place) {
                float d = std::hypot(p[0] - g_run.target[0], p[1] - g_run.target[1], p[2] - g_run.target[2]);
                if (d > wherelogic::ArrivalSlack(g_run.kind)) {
                    std::string r;
                    bool ok = SetPlayerPos(g_run.target, r);
                    return FinishRun("travelled to " + g_run.what + " (" + world + "); arrived " + std::to_string(static_cast<int>(d)) +
                                         " units from the target, moved Death " + r, !ok);
                }
            }
            return FinishRun("travelled to " + g_run.what + " (" + world + "), Death at " + Vec(p), false);
        }
        case Phase::Walk: {
            // A small step every HUD update (setPosition), so a trigger region on the way sees Death come in.
            if (!gameplay) return;
            double elapsed = now - g_run.start;
            float p[3];
            wherelogic::WalkPoint(g_run.from, g_run.target, elapsed, g_run.walkSecs, p);
            void* pl = Player();
            alignas(16) float in[4] = {p[0], p[1], p[2], 0.f};
            if (!pl || !SetPosRaw(pl, in)) return FinishRun(g_run.what + ": setPosition failed", true);
            ++g_run.walkSteps;
            if (elapsed < g_run.walkSecs) return;
            float at[4] = {};
            GetPos(pl, at);
            return FinishRun("walked Death from " + Vec(g_run.from) + " to " + Vec(at) + " in " +
                                 std::to_string(g_run.walkSteps) + " steps",
                             false);
        }
        case Phase::BossWait: {
            auto& b = devplaces::kBosses[g_run.boss];
            if (gameplay) {
                g_run.bossPlayed += dt;
                if (g_run.bossCalled) g_run.bossCallPlayed += dt;
            } else if (!g_run.bossSceneSeen) {
                g_run.bossSceneSeen = true;
                Note(g_run.what + ": out of gameplay now (" + std::string(gamestate::Reason()) + "): the start ran");
            }
            if (g_run.bossSkip) {
                auto c = cutsceneskip::Now();
                if (c.active && c.serial != g_run.bossSkipSerial) {
                    g_run.bossSkipSerial = c.serial;
                    cutsceneskip::RequestSkip();
                    Note(g_run.what + ": skipping scene " + (c.name[0] ? c.name : "(unnamed)"));
                }
            }
            void* boss = nullptr;
            bool alive = false;
            std::string name;
            enemyinfo::RegisteredBoss(boss, alive, name);
            const bool there = g_bossObj && levelscaling::test::Health(g_bossObj) > 0;
            // The level script brought nobody (a save past this fight): his spawn point, itself.
            if (!there && !g_run.bossSpawned && (g_run.bossPlayed > bosslogic::SpawnWait(b) || g_bossSpawnNow)) {
                // His model and animations first: made without them, Gnashor's skull was at the world's zero point after 0.3 s.
                if (!g_run.bossPackage) {
                    const int id = respackage::Available() ? respackage::Id(g_bossClass.substr(0, g_bossClass.find('/'))) : -1;
                    g_run.bossPackage = id >= 0 && respackage::Load({id}) ? respackage::LastRequest() : &g_run;  // &g_run: none to wait for
                    g_run.bossPackageAt = now;
                }
                if (g_run.bossPackage != &g_run && !respackage::Done(g_run.bossPackage) && now - g_run.bossPackageAt < 15) return;
                g_run.bossSpawned = true;
                void* world = PlayerWorld();
                void* sp = world ? FindRaw(world, b.spawn) : nullptr;
                Note(g_run.what + ": spawn point " + b.spawn + (!sp ? " isn't loaded" : randomizer::SpawnNow(sp) ? " asked: he is there" : " asked: nobody came"));
            }
            if (there && gameplay) g_run.bossThere += dt;
            if (there && !g_run.bossWoken && g_run.bossThere > bosslogic::kWakeWait && !(alive && boss != g_bossBefore)) {
                g_run.bossWoken = true;
                Note(g_run.what + ": he stands there; setBehaviorCombat -> " + std::to_string(scriptvm::Call0(g_bossObj, "setBehaviorCombat", nullptr)));
            }
            bosslogic::Progress pr;
            pr.bossNew = alive && boss != g_bossBefore;
            pr.played = g_run.bossPlayed;
            pr.total = now - g_run.start;
            pr.hasCall = b.callScript[0] != 0;
            pr.called = g_run.bossCalled;
            pr.playedSinceCall = g_run.bossCallPlayed;
            char t[160];
            switch (bosslogic::Next(b, pr)) {
                case bosslogic::Step::Wait:
                    return;
                case bosslogic::Step::Call:
                    std::snprintf(t, sizeof t, ": no boss after %.0f s of gameplay; calling the level script's next step",
                                  pr.played);
                    Note(g_run.what + t);
                    g_run.bossCalled = true;
                    BossCall(b, g_run.what);
                    return;
                case bosslogic::Step::Done: {
                    float bp[4] = {}, pp[4] = {};
                    void* pl = Player();
                    double d = pl && GetPos(boss, bp) && GetPos(pl, pp) ? std::hypot(bp[0] - pp[0], bp[1] - pp[1], bp[2] - pp[2]) : -1;
                    // Fight means fight: a trigger start whose scene would have taken Death into the arena (skipped,
                    // or the start chain cut short) can leave him outside it. Put him by the boss's spawn point,
                    // 600 units towards the trigger.
                    if (std::string(b.kind) == "trigger" && d > 3000) {
                        float dx = b.at[0] - b.boss[0], dy = b.at[1] - b.boss[1];
                        float n = std::hypot(dx, dy);
                        if (n < 1) dx = 1, dy = 0, n = 1;
                        float to[3] = {b.boss[0] + dx / n * 600, b.boss[1] + dy / n * 600, b.boss[2] + 100};
                        std::string moved;
                        bool ok = SetPlayerPos(to, moved);
                        Note(g_run.what + ": Death " + std::to_string(static_cast<int>(d)) + " units from the boss: moved " +
                             moved + (ok ? "" : " FAILED"));
                        if (ok && GetPos(pl, pp)) d = std::hypot(bp[0] - pp[0], bp[1] - pp[1], bp[2] - pp[2]);
                    }
                    std::snprintf(t, sizeof t, " (%s, %.0f s after the start, %.0f s of it gameplay%s; Death %.0f units from it)",
                                  b.key, pr.total, pr.played, g_run.bossCalled && std::string(b.kind) != "call" ? ", after the call" : "", d);
                    return FinishRun("boss registered: " + (name.empty() ? std::string("(no name)") : name) + t, false);
                }
                case bosslogic::Step::Fail:
                    std::snprintf(t, sizeof t, ": no boss registered (%.0f s, %.0f s of gameplay%s)", pr.total, pr.played,
                                  g_run.bossCalled ? ", external call made" : ", no external call to try");
                    return FinishRun(g_run.what + t, true);
            }
            return;
        }
        case Phase::Scene:  // the game tick plays it
            if (now - g_run.start > 10) FinishRun(g_run.what + ": no game tick within 10 s", true);
            return;
        case Phase::Idle:
            break;
    }
    std::string next;
    {
        std::lock_guard lk(g_m);
        if (g_queue.empty()) return;
        next = g_queue.front();
        g_queue.pop_front();
        g_busy = next;
    }
    Execute(movie, next);
    std::lock_guard lk(g_m);
    if (g_run.phase == Phase::Idle) g_busy.clear();
}

// ---- listeners

// UI-only commands (they read or call Scaleform movies; no game state, no HUD movie needed) also run while the gameplay
// HUD doesn't update (a menu, the pause menu, a conversation): a DS2Fix_devcmd file of only those is run from the frame
// tick once the HUD has not updated for a second. Anything else waits for the HUD as before.
bool UiOnly(const std::string& c) {
    std::string name = c.substr(0, c.find('='));
    for (const char* u : {"movies", "movieget", "movieset", "moviecall", "possframe", "possct", "res"})
        if (IEq(Trim(name), u)) return true;
    return false;
}
void PollUiCommands(double now);

void OnTick() {
    // Level loads (map loader) and loading screens: a warp inside Death's world shows only the latter.
    if (framelimiter::Loading() || loadtimes::Active()) g_loadSeen = true;
    if (g_run.phase == Phase::Scene) PlayPendingScene();
    PollUiCommands(timing::Seconds());
}

// The game's map area (DSMapManager +0x50 Name, see collectibles.cpp) into out; "" if no map was drawn yet.
void MapAreaRaw(char* out, size_t cap) {
    out[0] = 0;
    void* map = worldmap::MapObject();
    if (!map) return;
    __try {
        auto* n = reinterpret_cast<const Name*>(static_cast<char*>(map) + 0x50);
        const char* s = *n ? g_nameStr(n) : nullptr;
        if (s) strncpy_s(out, cap, s, _TRUNCATE);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
    }
}

// Where Death is (see devtools.h), during every HUD update; the snapshot once a second.
void OnWhere(void* /*hud*/, void* /*movie*/) {
    void* pl = Player();
    float p[4] = {};
    bool ok = pl && GetPos(pl, p);
    std::string world = ok ? WorldName(WorldOf(pl)) : "";
    {
        std::lock_guard lk(g_m);
        g_whereOk = ok;
        g_whereWorld = world;
        std::copy(p, p + 3, g_wherePos);
    }
    double now = timing::Seconds();
    if (!ok || world.empty()) return;
    bool force = g_whereNow.load() && !framelimiter::Loading() && !loadtimes::Active();
    if (!force && now < g_whereNext) return;
    if (force) g_whereNow = false;
    g_whereNext = now + 1.0;
    wherelogic::Snapshot w;
    w.ok = true;
    w.world = world;
    std::copy(p, p + 3, w.pos);
    char area[64];
    MapAreaRaw(area, sizeof area);
    w.mapArea = area;
    w.level = cheats::dev::Level();
    if (now >= g_gearNext) {  // a few inventory lookups: every 5 s is plenty
        g_gearNext = now + 5.0;
        g_gearHeld.clear();
        g_gearKnown = true;
        for (auto& g : wherelogic::kGear) {
            int n = cheats::dev::Holds(g.cls);
            if (n < 0) g_gearKnown = false;
            else if (n > 0) g_gearHeld.push_back(g.key);
        }
    }
    w.gear = g_gearHeld;
    w.gearKnown = g_gearKnown;
    static const struct { const char* slot; const char* (*status)(); } kSlots[] = {
        {"Primary", appearance::StatusPrimary}, {"Secondary", appearance::StatusSecondary},
        {"Shoulders", appearance::StatusShoulders}, {"Chest", appearance::StatusChest},
        {"Gloves", appearance::StatusGloves}, {"Boots", appearance::StatusBoots},
    };
    for (auto& sl : kSlots)
        if (const char* t = sl.status(); t && t[0]) w.equipped.push_back(std::string(sl.slot) + ": " + t);
    auto spot = wherelogic::Locate(w.world, w.pos);
    std::string line = wherelogic::LogLine(w, spot);
    bool changed = g_whereTracker.Update(wherelogic::Key(w, spot), now);
    AcquireSRWLockExclusive(&g_whereLock);
    g_whereSnap = std::move(w);
    g_whereAt = now;
    g_whereLine = line;
    ReleaseSRWLockExclusive(&g_whereLock);
    if (changed || force) logger::Info("{}", line);
}

std::vector<std::string> ProbeCommands(const std::wstring& flag, double* delay, bool* listen = nullptr);

// listen=1: a DS2Fix_devcmd file (one command per line or ';'-separated) is read twice a second, deleted and its
// commands queued; once they have all run, "Dev: DS2Fix_devcmd done" (dev.py waits for that line).
void PollCommandFile(double now) {
    if (!g_listen || now < g_listenNext) return;
    g_listenNext = now + 0.5;
    if (g_listenBatch > 0) {
        bool idle;
        {
            std::lock_guard lk(g_m);
            idle = g_queue.empty() && g_run.phase == Phase::Idle;
        }
        if (idle) {
            logger::Info("Dev: DS2Fix_devcmd done ({} command(s), {} failure(s))", g_listenBatch,
                         g_failCount.load() - g_listenFails);
            g_listenBatch = 0;
        }
        return;
    }
    std::wstring file = g_dir + L"DS2Fix_devcmd";
    if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    std::vector<std::string> cmds = ProbeCommands(file, nullptr);
    DeleteFileW(file.c_str());
    g_listenFails = g_failCount.load();
    int queued = 0;
    for (auto& c : cmds) queued += Queue(c) ? 1 : 0;
    g_listenBatch = queued > 0 ? queued : 0;
    logger::Info("Dev: DS2Fix_devcmd: {} of {} command(s) queued", queued, cmds.size());
    if (!queued) logger::Info("Dev: DS2Fix_devcmd done (0 command(s), 0 failure(s))");
}

double g_uiNext = 0;
void PollUiCommands(double now) {
    if (!g_listen || now < g_uiNext || now - g_lastHud < 1.0) return;
    if (g_listenBatch > 0 && now - g_lastHud > 2.0 && g_run.phase == Phase::Idle) {  // its last command opened a window: the HUD
        logger::Info("Dev: DS2Fix_devcmd done ({} command(s), 0 failure(s)); the HUD stopped meanwhile", g_listenBatch);
        g_listenBatch = 0;  // update that reports it doesn't come
    }
    if (g_listenBatch > 0) return;
    g_uiNext = now + 0.5;
    std::wstring file = g_dir + L"DS2Fix_devcmd";
    if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    std::vector<std::string> cmds = ProbeCommands(file, nullptr);
    for (auto& c : cmds)
        if (!UiOnly(c)) return;  // needs the gameplay HUD: the HUD update's poll takes it
    DeleteFileW(file.c_str());
    unsigned fails = g_failCount.load();
    for (auto& c : cmds) Execute(nullptr, c);
    logger::Info("Dev: DS2Fix_devcmd done ({} command(s), {} failure(s))", cmds.size(), g_failCount.load() - fails);
}

void OnHudUpdate(void* /*hud*/, void* movie) {
    double now = timing::Seconds();
    double dt = g_lastHud > 0 ? std::min(now - g_lastHud, 0.25) : 0;
    g_lastHud = now;
    PollCommandFile(now);
    {
        std::lock_guard lk(g_m);
        if (g_queue.empty() && !g_nowReq && g_run.phase == Phase::Idle && !g_probe) return;
    }
    if (!movie) return;
    if (gamestate::InGameplay()) g_played += dt;
    if (g_probe && g_played < g_probeDelay) return;
    Step(movie, dt);
    if (g_probe && !g_probeReported && g_run.phase == Phase::Idle) {
        std::lock_guard lk(g_m);
        if (g_queue.empty()) {
            g_probeReported = true;
            logger::Info("DevTest: RESULT {} ({} command(s), {} failure(s))", g_probeFailed ? "FAIL" : "PASS",
                         g_probeTotal, g_probeFailed);
        }
    }
}

// The commands of a DS2Fix_devtest file (delay=, if any, into *delay).
std::vector<std::string> ProbeCommands(const std::wstring& flag, double* delay, bool* listen) {
    std::ifstream f(flag);
    std::string line;
    std::vector<std::string> cmds;
    while (std::getline(f, line)) {
        if (line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);  // saved with a byte order mark
        for (auto& part : Split(line, ';')) {
            if (part.empty()) continue;
            if (part.rfind("delay=", 0) == 0) {
                if (delay) *delay = std::clamp(std::atof(part.c_str() + 6), 0.0, 3600.0);
                continue;
            }
            if (part == "listen=1") {
                if (listen) *listen = true;
                continue;
            }
            if (part == "bosscases=1") {
                // A few bosses one after the other (scenes skipped, god mode), each until "boss registered", then back
                // to where Death started.
                for (const char* c : {"god=1", "savepos=bosscases_start", "boss=archon/skip", "boss=gharn/skip",
                                      "boss=wailinghost/skip", "boss=bheithir/skip", "loadpos=bosscases_start"})
                    cmds.push_back(c);
                continue;
            }
            if (part == "travelcases=1") {
                // Every kind of travel: another world, a dungeon room in the same world (the case once reported as
                // refused: only the loading screen shows), the same region again, a waypoint, and back.
                for (const char* c : {"goto=Z3_LD_Rm12", "goto=Z3_LD_Rm14", "goto=Z3_LD_Rm14",
                                      "goto=Z3_LD_Rm12/Z3_LD_Rm12_KillRegion_Spwn_12", "goto=Z1_Twn_Rm01"})
                    cmds.push_back(c);
                continue;
            }
            cmds.push_back(part);
        }
    }
    return cmds;
}

// A command list that changes the game (the session is a dev session from the start then).
bool ChangesGame(const std::vector<std::string>& cmds) {
    for (auto& c : cmds) {
        size_t eq = c.find('=');
        std::string name = Trim(c.substr(0, eq)), arg = eq == std::string::npos ? "" : Trim(c.substr(eq + 1));
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        if (wherelogic::DevChangesGame(name, arg)) return true;
    }
    return false;
}

void ReadProbe() {
    std::wstring flag = g_dir + L"DS2Fix_devtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    std::vector<std::string> cmds = ProbeCommands(flag, &g_probeDelay, &g_listen);
    DeleteFileW(flag.c_str());
    // On at launch, before the game's Continue autosave (which would otherwise rotate a real backup and write the real
    // slot): InstallEarly switched it on from DllMain already; this also hooks the Steam write once Steam is up.
    if (ChangesGame(cmds)) savebackup::SetDevGuard(true, "dev: DS2Fix_devtest at launch");
    g_probe = true;
    g_probeTotal = static_cast<int>(cmds.size());
    {
        std::lock_guard lk(g_m);
        for (auto& c : cmds) g_queue.push_back(c);
    }
    logger::Info("DevTest: probe on, {} command(s) after {:.0f} s of gameplay", cmds.size(), g_probeDelay);
    if (g_listen)
        logger::Info("Dev: listening for commands in DS2Fix_devcmd (one per line; read and deleted every 0.5 s in "
                     "gameplay)");
}
}  // namespace

void InstallEarly(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_devtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    // Read, not deleted (ReadProbe takes it later): the guard is on before the title can load and autosave a slot
    // (Start in your last save picks it ~6 s after launch, before the hooks are in).
    if (ChangesGame(ProbeCommands(flag, nullptr))) savebackup::SetDevGuardEarly("dev: DS2Fix_devtest at launch");
}

void Install(const std::wstring& gameDir) {
    g_dir = gameDir;
    randomizer::AddSpawnWatch(&OnSpawn);
    auto call = [](uintptr_t insn) -> uintptr_t {
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    if (uintptr_t site = memory::Resolve(patches::kInventoryFind)) {
        g_nameCtor = reinterpret_cast<NameCtor_t>(call(site + 0x4A));
        g_nameDtor = reinterpret_cast<NameDtor_t>(call(site + 0xB9));
    }
    // Name -> C string from itemhelp: it has inline-hooked the item list builder by now, so resolving
    // kItemListEntry here no longer matches (and logged a pattern warning).
    g_nameStr = [](const Name* n) -> const char* { return fixes::itemhelp::NameString(n); };
    g_find = reinterpret_cast<FindObject_t>(memory::Resolve(patches::kFindObjectByName));
    g_exec = reinterpret_cast<ExecEvent_t>(memory::Resolve(patches::kExecuteEvent));
    g_getFlag = reinterpret_cast<GetFlag_t>(memory::Resolve(patches::kGetSaveFlag));
    g_setFlag = reinterpret_cast<SetFlag_t>(memory::Resolve(patches::kSetSaveFlag));
    if (uintptr_t site = memory::Resolve(patches::kCineModuleInput)) {
        g_cineComp = reinterpret_cast<GetCineComp_t>(call(site + patches::kCineModuleGetComponentCall));
        g_cinePlay = reinterpret_cast<CinePlay_t>(call(site + patches::kCineModulePlayCall));
    }
    g_visCall = reinterpret_cast<VisCall_t>(memory::Resolve(patches::kVisScriptCall));
    hud::AddUpdateListener(&OnWhere);  // always: problem reports and the log say where Death is
    bool external = gfx::InstallExternal();
    if (!g_nameCtor || !g_nameDtor || !g_nameStr || !g_find || !external) {
        logger::Info("Dev: toolkit NOT installed (names {}/{}/{}, find {}, script calls {})", g_nameCtor != nullptr,
                     g_nameDtor != nullptr, g_nameStr != nullptr, g_find != nullptr, external);
        return;
    }
    framelimiter::AddTickListener(&OnTick);
    hud::AddUpdateListener(&OnHudUpdate);
    g_ready = true;
    ReadProbe();
    logger::Info("Dev: toolkit ready ({} worlds, {} regions, {} waypoints, {} fast travel points, {} scenes, {} bosses; "
                 "events {}, flags {}, scenes {}, script calls {})",
                 std::size(devplaces::kWorlds), std::size(devplaces::kRegions), std::size(devplaces::kWaypoints),
                 std::size(devplaces::kFastTravel), std::size(devplaces::kScenes), std::size(devplaces::kBosses),
                 g_exec != nullptr, g_getFlag && g_setFlag, g_cineComp && g_cinePlay, g_visCall != nullptr);
}

bool Ready() { return g_ready; }
unsigned FailCount() { return g_failCount.load(); }
bool ProbeRunning() { return g_probe && !g_probeReported; }

bool Queue(const std::string& command) {
    std::lock_guard lk(g_m);
    if (g_queue.size() >= 64) return false;
    g_queue.push_back(command);
    return true;
}

std::vector<std::string> Recent() {
    std::lock_guard lk(g_m);
    return {g_recent.begin(), g_recent.end()};
}

std::string Busy() {
    std::lock_guard lk(g_m);
    return g_busy;
}

void RunNow(const std::string& command) {
    std::lock_guard lk(g_m);
    g_nowReq = true;
    g_now = command;
}

void Stop() { RunNow(""); }

size_t Pending() {
    std::lock_guard lk(g_m);
    return g_queue.size();
}

bool BossWaiting() { return g_run.phase == Phase::BossWait; }
void BossSpawnNow() { g_bossSpawnNow = true; }
void BossCallNow() {
    if (BossWaiting() && !g_run.bossCalled) g_run.bossPlayed = 60;
}
bool Position(void* obj, float out[4]) { return obj && GetPos(obj, out); }
bool MoveObject(void* obj, const float to[3]) {
    alignas(16) const float in[4] = {to[0], to[1], to[2], 0.f};
    return obj && SetPosRaw(obj, in);
}
bool InWorld(void* obj) { return obj && WorldOf(obj) != nullptr; }
bool TakeOut(void* obj) { return scriptvm::Call0(obj, "removeObjectFromWorld", nullptr) == 0; }
bool PlaceDeath(const float at[3]) {
    std::string moved;
    const bool ok = SetPlayerPos(at, moved);
    logger::Info("Dev: Death placed: {}", moved);
    return ok;
}
bool Idle() {
    std::lock_guard lk(g_m);
    return g_queue.empty() && g_busy.empty() && !g_nowReq;
}

bool Unqueue(const std::string& command) {
    std::lock_guard lk(g_m);
    for (auto it = g_queue.rbegin(); it != g_queue.rend(); ++it)
        if (*it == command) {
            g_queue.erase(std::next(it).base());
            return true;
        }
    return false;
}

uint64_t NoteSerial() {
    std::lock_guard lk(g_m);
    return g_noteSerial;
}

std::vector<std::string> NotesSince(uint64_t serial) {
    std::lock_guard lk(g_m);
    std::vector<std::string> out;
    for (auto& n : g_notes)
        if (n.first > serial) out.push_back(n.second);
    return out;
}

wherelogic::Snapshot WhereNow() {
    AcquireSRWLockShared(&g_whereLock);
    wherelogic::Snapshot w = g_whereSnap;
    double at = g_whereAt;
    ReleaseSRWLockShared(&g_whereLock);
    if (w.ok) w.age = std::max(0.0, timing::Seconds() - at);
    return w;
}

std::string WhereLine() {
    if (!TryAcquireSRWLockShared(&g_whereLock)) return "";
    std::string line = g_whereLine;
    ReleaseSRWLockShared(&g_whereLock);
    return line;
}

bool Where(std::string& world, float pos[3]) {
    std::lock_guard lk(g_m);
    if (!g_whereOk) return false;
    world = g_whereWorld;
    std::copy(g_wherePos, g_wherePos + 3, pos);
    return true;
}

std::vector<std::string> PositionNames() {
    std::vector<std::string> out;
    for (auto& s : LoadPositions()) out.push_back(s.name);
    return out;
}

bool MapCursor(float& x, float& y) { return worldmap::ViewCenter(x, y); }
}  // namespace fixes::devtools
