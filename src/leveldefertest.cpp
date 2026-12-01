// Level-up hold test probe (see leveldefertest.h).
#include "leveldefertest.h"

#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "fixes/camera.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/leveldefer.h"
#include "log.h"
#include "timing.h"

namespace leveldefertest {
namespace {
namespace ld = fixes::leveldefer;

enum class Step { Wait, Scene, Held, Done };
Step g_step = Step::Wait;
double g_wait = 600, g_delay = 5;
bool g_scene = false;
double g_played = 0, g_last = 0, g_t = 0;
int g_level = 0;
unsigned g_applied0 = 0;
bool g_sceneEnded = false;

void Finish(const char* verdict, const std::string& why) {
    ld::SetTestHold(false);
    logger::Info("LevelTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

// Gives the XP the current level needs (hold on or a scene up), checks the level stayed and a level-up is pending.
void Give() {
    int level = 0;
    unsigned need = 0;
    if (!ld::PlayerLevel(&level, &need) || need == 0 || need > 100000000)
        return Finish("FAIL", "player level / required XP not readable");
    g_level = level;
    g_applied0 = ld::Applied();
    unsigned held0 = ld::Held();
    bool ok = ld::GiveXp(static_cast<int>(need));
    int now = 0;
    unsigned need2 = 0;
    ld::PlayerLevel(&now, &need2);
    logger::Info("LevelTest: gave {} XP at level {} ({}): level now {}, pending {}, held {} -> {}", need, level,
                 g_scene ? "scene camera up" : "test hold", now, ld::Pending(), held0, ld::Held());
    if (!ok) return Finish("FAIL", "addExperience failed");
    if (now != level) return Finish("FAIL", "the level-up was not held back");
    if (!ld::Pending()) return Finish("SKIP", "no level-up was due (at the level cap?)");
    ld::SetTestHold(false);
    g_step = Step::Held;
    g_t = 0;
    g_sceneEnded = false;
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    double dt = g_last > 0 ? std::min(now - g_last, 0.25) : 0;
    g_last = now;
    if (fixes::framelimiter::Loading() || fixes::framelimiter::Paused()) return;
    bool gameplay = fixes::gamestate::InGameplay();
    switch (g_step) {
        case Step::Wait: {
            if (!gameplay) return;
            g_played += dt;
            int level = 0;
            unsigned need = 0;
            if (g_played < g_delay) return;
            if (!ld::Ready()) return Finish("FAIL", "level-up hold not installed");
            if (!ld::PlayerLevel(&level, &need)) {
                if (g_played >= g_wait) Finish("SKIP", "no player in time");
                return;
            }
            if (g_scene) {
                logger::Info("LevelTest: waiting for a cutscene or NPC dialogue (talk to an NPC)");
                g_step = Step::Scene;
                g_t = 0;
                return;
            }
            ld::SetTestHold(true);
            return Give();
        }
        case Step::Scene:
            g_t += dt;
            if (fixes::camera::ScriptedCameraActive()) return Give();
            if (g_t >= g_wait) Finish("SKIP", "no scene / dialogue within the wait");
            return;
        case Step::Held: {
            if (g_scene && fixes::camera::ScriptedCameraActive()) {
                if (ld::Applied() != g_applied0) return Finish("FAIL", "the level-up was made while the scene was up");
                return;
            }
            if (!g_sceneEnded) {
                g_sceneEnded = true;
                logger::Info("LevelTest: hold over ({}), waiting for the level-up", g_scene ? "scene ended" : "test hold off");
            }
            if (gameplay) g_t += dt;
            int level = 0;
            unsigned need = 0;
            if (ld::Applied() != g_applied0 && ld::PlayerLevel(&level, &need)) {
                char b[160];
                std::snprintf(b, sizeof b, "held level-up made after %.1f s of gameplay: level %d -> %d", g_t, g_level,
                              level);
                return Finish(level == g_level + 1 ? "PASS" : "FAIL", b);
            }
            if (g_t > 5) Finish("FAIL", ld::Pending() ? "still pending after 5 s of gameplay" : "pending dropped, no level-up");
            return;
        }
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_leveltest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[128]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "delay=")) {
        int n = std::atoi(s + 6);
        if (n >= 0 && n <= 3600) g_delay = n;
    }
    if (const char* s = std::strstr(buf, "wait=")) {
        int n = std::atoi(s + 5);
        if (n >= 30 && n <= 7200) g_wait = n;
    }
    g_scene = std::strstr(buf, "scene=1") != nullptr;
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("LevelTest: probe on ({} hold, after {:.0f} s of gameplay)", g_scene ? "real scene" : "test", g_delay);
}
}  // namespace leveldefertest
