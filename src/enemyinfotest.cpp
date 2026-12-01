// Boss name / level probe (see enemyinfotest.h).
#include "enemyinfotest.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>

#include "config.h"
#include "enemyinfologic.h"
#include "fixes/enemyinfo.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "log.h"
#include "timing.h"

namespace enemyinfotest {
namespace {
namespace ei = fixes::enemyinfo;
constexpr double kSampleEvery = 0.5;

enum class Step { WaitGameplay, Game, Boss, Never, GameLevel, Done };
const char* StepName(Step s) {
    switch (s) {
        case Step::Game: return "game";
        case Step::Boss: return "boss";
        case Step::Never: return "never";
        case Step::GameLevel: return "game level";
        default: return "-";
    }
}

Step g_step = Step::WaitGameplay;
double g_delay = 0, g_wait = 600, g_timeout = 600;
double g_start = 0, g_phaseAt = 0, g_nextSample = 0, g_doneAt = 0;
timing::Sustain g_steady;
uint64_t g_lastFrame = 0;
bool g_finished = false, g_fail = false;
std::string g_failures;
int g_samples = 0, g_judged = 0;
bool g_seenBoss = false, g_seenLevel = false, g_seenNoLevel = false, g_seenLocked = false, g_seenTopBar = false;
bool g_shot[8] = {};

void Fail(const std::string& why) {
    g_fail = true;
    if (g_failures.size() < 700) g_failures += (g_failures.empty() ? "" : "; ") + why;
}

void Shot(int i, const char* name) {
    if (g_shot[i]) return;
    g_shot[i] = true;
    logger::Info("EnemyInfoTest: SHOT {}", name);
}

void SetModes(const wchar_t* name, const wchar_t* level) {
    config::SetOverride(L"HUD", L"BossName", name);
    config::SetOverride(L"HUD", L"BossLevel", level);
    ei::Reload();
}

void Finish(const char* verdict, const std::string& why) {
    if (g_finished) return;
    g_finished = true;
    g_step = Step::Done;
    config::ClearOverride(L"HUD", L"BossName");
    config::ClearOverride(L"HUD", L"BossLevel");
    config::ClearOverride(L"HUD", L"HideAll");
    config::ClearOverride(L"HUD", L"HideBossHealth");
    ei::Reload();
    ei::SetProbe(false);
    logger::Info("EnemyInfoTest: RESULT {} {}", verdict, why);
}

std::string Squash(const std::string& s) {  // runs of white space as one space
    std::string o;
    for (char c : s) {
        bool ws = c == ' ' || c == '\t' || c == '\r' || c == '\n' || static_cast<unsigned char>(c) == 0xA0;
        if (ws) {
            if (!o.empty() && o.back() != ' ') o += ' ';
        } else {
            o += c;
        }
    }
    while (!o.empty() && o.back() == ' ') o.pop_back();
    return o;
}

void Sample(double t) {
    ei::Status s;
    if (!ei::Last(s) || s.frame == g_lastFrame) return;
    g_lastFrame = s.frame;
    ++g_samples;
    logger::Info("EnemyInfoTest: {} t={:.1f} boss reg={} alive={} bar={} ({:.0f}..{:.0f}) name='{}' lv={} locked={} "
                 "(reticle vis={} opacity={:.2f}) angle={:.1f} looking={} cam={} showLv={} | label wanted={} y={:.0f} "
                 "found={} visible={} text='{}' width={:.0f} y={:.0f} font='{}' glyphs={:.2f}",
                 StepName(g_step), t, s.bossRegistered ? 1 : 0, s.bossAlive ? 1 : 0, s.bossBar ? 1 : 0, s.barTop,
                 s.barBottom, s.name, s.level, s.locked ? 1 : 0, s.reticleVisible ? 1 : 0, s.reticleOpacity, s.angle,
                 s.looking ? 1 : 0, s.cameraOk ? 1 : 0, s.showLevel ? 1 : 0, s.labelWanted ? 1 : 0, s.labelY,
                 s.labelFound ? 1 : 0, s.labelVisible ? 1 : 0, s.labelText, s.labelWidth, s.labelReadY, s.font,
                 s.glyphRatio);
    if (!fixes::gamestate::InGameplay() || fixes::hud::HiddenNow()) return;  // not judged
    ++g_judged;
    std::string where = std::format("{} t={:.1f}", StepName(g_step), t);
    if (g_step == Step::Game) {
        if (s.labelVisible) Fail(where + ": label shown with BossName = Game");
        return;
    }
    bool want = s.bossAlive && s.bossBar && !s.name.empty();
    if (s.labelWanted != want) Fail(std::format("{}: label wanted={} but boss alive={} bar={}", where, s.labelWanted, s.bossAlive, s.bossBar));
    if (s.labelWanted) {
        g_seenBoss = true;
        std::string text = ::enemyinfo::LabelText(s.name, s.level, s.showLevel);
        if (s.font.empty() || !::enemyinfo::GlyphsDrawn(s.glyphRatio, 1))
            Fail(std::format("{}: no font draws the label's letters (glyph check {:.2f}: boxes)", where, s.glyphRatio));
        else if (!s.labelFound || !s.labelVisible) Fail(where + ": label wanted but not shown");
        else if (Squash(s.labelText) != Squash(text)) Fail(std::format("{}: label says '{}', want '{}'", where, s.labelText, text));
        else if (!(s.labelWidth > 0)) Fail(where + ": label text not laid out (textWidth 0)");
        if (s.barTop >= 0) {
            double top = s.labelReadY, bottom = s.labelReadY + ::enemyinfo::kLabelHeight;
            if (top < s.barBottom && bottom > s.barTop)
                Fail(std::format("{}: label ({:.0f}..{:.0f}) overlaps the boss bar ({:.0f}..{:.0f})", where, top, bottom,
                                 s.barTop, s.barBottom));
            if (s.barTop < ::enemyinfo::kLabelTop + ::enemyinfo::kLabelHeight) g_seenTopBar = true;
            else if (s.labelReadY != ::enemyinfo::kLabelTop) Fail(where + ": label not at the top though the bar is below");
        }
        if (!s.cameraOk) Fail(where + ": camera matrix not read (looking can't work)");
    } else if (s.labelVisible) {
        Fail(where + ": label shown without a boss bar");
    }
    if (g_step == Step::Boss && s.labelWanted) {
        if (s.locked) {
            g_seenLocked = true;
            Shot(2, "boss_locked");
        } else if (s.showLevel) {
            g_seenLevel = true;
            Shot(0, "boss_level");
        } else {
            g_seenNoLevel = true;
            Shot(1, "boss_nolevel");
        }
        if (s.showLevel != (s.locked || s.looking)) Fail(where + ": Looking: level shown != (locked or looking)");
    }
    if (g_step == Step::Never && s.labelWanted) {
        if (s.showLevel) Fail(where + ": Never: level shown");
        Shot(3, "boss_never");
    }
    if (g_step == Step::GameLevel && s.labelWanted && s.showLevel != s.locked) Fail(where + ": Game: level shown != locked on");
}

void Enter(Step s, double now) {
    g_step = s;
    g_phaseAt = now;
    g_nextSample = now;
    g_doneAt = 0;
    switch (s) {
        case Step::Game:
            SetModes(L"Game", L"Game");
            logger::Info("EnemyInfoTest: phase game (6 s): no label");
            break;
        case Step::Boss:
            SetModes(L"Top", L"Looking");
            logger::Info("EnemyInfoTest: phase boss: start the boss fight, keep the boss in the middle of the screen, "
                         "turn the camera away from it, lock on (up to {:.0f} s)", g_wait);
            break;
        case Step::Never:
            SetModes(L"Top", L"Never");
            logger::Info("EnemyInfoTest: phase never (15 s): no level");
            break;
        case Step::GameLevel:
            SetModes(L"Top", L"Game");
            logger::Info("EnemyInfoTest: phase game level (20 s): level only while locked on (lock on to the boss)");
            break;
        default: break;
    }
}

void OnTick() {
    if (g_finished) return;
    double now = timing::Seconds();
    if (g_start == 0) g_start = now;
    if (g_step == Step::WaitGameplay) {
        bool ready = fixes::gamestate::InGameplay() && !fixes::framelimiter::Loading() && fixes::hud::ActiveGearRoot();
        if (!g_steady.Update(ready, now, 30, 2.0 + g_delay)) {
            if (now - g_start > g_timeout) Finish("SKIP", "no gameplay with the HUD up in time");
            return;
        }
        config::SetOverride(L"HUD", L"HideAll", L"0");
        config::SetOverride(L"HUD", L"HideBossHealth", L"0");
        fixes::hud::Reload();
        ei::SetProbe(true);
        Enter(Step::Game, now);
        return;
    }
    double t = now - g_phaseAt;
    if (now >= g_nextSample) {
        g_nextSample = now + kSampleEvery;
        Sample(t);
    }
    switch (g_step) {
        case Step::Game:
            if (t >= 6) Enter(Step::Boss, now);
            return;
        case Step::Boss:
            if (!g_doneAt && g_seenBoss && g_seenLevel && g_seenNoLevel) g_doneAt = now + 2;
            if ((g_doneAt && now >= g_doneAt) || t >= g_wait) {
                if (!g_seenBoss) {
                    Finish("SKIP", "no boss health bar came within the wait (start a boss fight during phase boss)");
                    return;
                }
                Enter(Step::Never, now);
            }
            return;
        case Step::Never:
            if (t >= 15) Enter(Step::GameLevel, now);
            return;
        case Step::GameLevel:
            if (t < 20) return;
            if (!g_seenLevel) Fail("never saw the level shown while looking at the boss");
            if (!g_seenNoLevel) Fail("never saw the name without the level (camera turned away)");
            if (g_fail) Finish("FAIL", g_failures);
            else
                Finish("PASS", std::format("{} samples ({} judged): label matched every time; boss name shown with its "
                                           "bar, level while looking and not otherwise{}{}",
                                           g_samples, g_judged, g_seenLocked ? ", lock-on seen" : ", lock-on not tried",
                                           g_seenTopBar ? ", boss bar at the top: name under it" : ""));
            return;
        default: return;
    }
}

double Option(const char* buf, const char* key, double lo, double hi, double def) {
    const char* s = std::strstr(buf, key);
    if (!s) return def;
    double n = std::atof(s + std::strlen(key));
    return n >= lo && n <= hi ? n : def;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_enemyinfotest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    g_delay = Option(buf, "delay=", 0, 600, 0);
    g_wait = Option(buf, "wait=", 10, 3600, 600);
    g_timeout = Option(buf, "timeout=", 30, 3600, 600);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("EnemyInfoTest: probe on: delay {:.0f} s, wait {:.0f} s, timeout {:.0f} s", g_delay, g_wait, g_timeout);
}
}  // namespace enemyinfotest
