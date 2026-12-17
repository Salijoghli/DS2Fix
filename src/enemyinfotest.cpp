// Boss name probe (see enemyinfotest.h).
#include "enemyinfotest.h"

#include <windows.h>
#include <cmath>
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
#include "probedelay.h"
#include "timing.h"

namespace enemyinfotest {
namespace {
namespace ei = fixes::enemyinfo;
constexpr double kSampleEvery = 0.5, kShownFor = 10;

enum class Step { WaitGameplay, Game, Boss, Done };

Step g_step = Step::WaitGameplay;
double g_delay = 0, g_wait = 600, g_timeout = 600;
double g_start = 0, g_phaseAt = 0, g_nextSample = 0, g_firstShown = 0;
timing::Sustain g_steady;
uint64_t g_lastFrame = 0;
bool g_finished = false, g_fail = false, g_seenTopBar = false, g_lineShot = false;
bool g_afterBoss = false, g_bossSeen = false;  // boss=1: start only once a boss is registered and alive
std::string g_failures;
int g_samples = 0, g_judged = 0, g_shownSamples = 0;

void Fail(const std::string& why) {
    g_fail = true;
    if (g_failures.size() < 700) g_failures += (g_failures.empty() ? "" : "; ") + why;
}

void SetMode(const wchar_t* name) {
    config::SetOverride(L"HUD", L"BossName", name);
    ei::Reload();
}

void Finish(const char* verdict, const std::string& why) {
    if (g_finished) return;
    g_finished = true;
    g_step = Step::Done;
    config::ClearOverride(L"HUD", L"BossName");
    config::ClearOverride(L"HUD", L"HideAll");
    config::ClearOverride(L"HUD", L"BossHealth");
    ei::Reload();
    fixes::hud::Reload();
    ei::SetProbe(false);
    logger::Info("EnemyInfoTest: RESULT {} {}", verdict, why);
}

void Sample(double t, double now) {
    ei::Status s;
    if (!ei::Last(s) || s.frame == g_lastFrame) return;
    g_lastFrame = s.frame;
    ++g_samples;
    const char* phase = g_step == Step::Game ? "game" : "boss";
    logger::Info("EnemyInfoTest: {} t={:.1f} boss reg={} alive={} bar={} ({:.0f}..{:.0f}) name='{}' | label wanted={} "
                 "y={:.0f} scale={:.2f} on {} line {:.0f}{} found={} visible={} text='{}' width={:.0f} y={:.0f} yscale={:.0f} "
                 "format font='{}' size={:.0f} color={:#08x} | glyphs={:.2f} | x: gap {:.1f}..{:.1f}{} centre {:.1f}, "
                 "text centre read {:.1f}{}",
                 phase, t, s.bossRegistered ? 1 : 0, s.bossAlive ? 1 : 0, s.bossBar ? 1 : 0, s.barTop, s.barBottom,
                 s.name, s.labelWanted ? 1 : 0, s.labelY, s.labelScale, s.aligned, s.alignCentre, s.moved ? " (moved clear)" : "",
                 s.labelFound ? 1 : 0, s.labelVisible ? 1 : 0, s.labelText,
                 s.labelWidth, s.labelReadY, s.labelReadScale, s.fmtFont, s.fmtSize, static_cast<long long>(s.fmtColor), s.glyphRatio,
                 s.gapL, s.gapR, s.gearLastKnown ? " (gear icon's last place)" : "", s.labelCx, s.labelReadCx,
                 s.lineMetrics ? "" : " (box)");
    if (!fixes::gamestate::InGameplay() || fixes::hud::HiddenNow()) return;  // not judged
    ++g_judged;
    std::string where = std::format("{} t={:.1f}", phase, t);
    if (g_step == Step::Game) {
        if (s.labelVisible) Fail(where + ": label shown with BossName = Game");
        return;
    }
    bool want = s.bossAlive && s.bossBar && !s.name.empty();
    if (s.labelWanted != want)
        Fail(std::format("{}: label wanted={} but boss alive={} bar={} name='{}'", where, s.labelWanted, s.bossAlive,
                         s.bossBar, s.name));
    if (s.labelWanted) {
        if (!g_firstShown) {
            g_firstShown = now;
            logger::Info("EnemyInfoTest: SHOT boss_name");
        }
        ++g_shownSamples;
        if (s.font.empty() || !::enemyinfo::GlyphsDrawn(s.glyphRatio, 1))
            Fail(std::format("{}: the reticle font draws no letters here (glyph check {:.2f}: boxes)", where, s.glyphRatio));
        else if (!s.labelFound || !s.labelVisible) Fail(where + ": label wanted but not shown");
        else if (s.labelText != s.name) Fail(std::format("{}: label says '{}', want '{}'", where, s.labelText, s.name));
        else if (!(s.labelWidth > 0)) Fail(where + ": label text not laid out (textWidth 0)");
        if (s.labelFound && (s.fmtFont != ::enemyinfo::kReticleFont || std::fabs(s.fmtSize - ::enemyinfo::kNameSize) > 0.5 ||
                             s.fmtColor != ::enemyinfo::kReticleNameColor))
            Fail(std::format("{}: label format font '{}' size {:.0f} colour {:#08x}, want the reticle name's", where,
                             s.fmtFont, s.fmtSize, static_cast<long long>(s.fmtColor)));
        if (s.labelFound) {
            double sc = s.labelReadScale / 100, top = s.labelReadY, bottom = top + ::enemyinfo::kLabelHeight * sc;
            if (std::fabs(sc - s.labelScale) > 0.01)
                Fail(std::format("{}: label scale {:.2f}, want {:.2f} (the {} part's)", where, sc, s.labelScale, s.aligned));
            // Centred on the top HUD row (health, or the gear icon in the bottom corners) unless moved clear.
            // Horizontally: the text's middle (read back) where decided: the middle of the gap between the health bars
            // and the gear icon (or the stage centre without both).
            if (std::fabs(s.labelReadCx - s.labelCx) > 3)
                Fail(std::format("{}: text centre x {:.1f}, placed at {:.1f}{}", where, s.labelReadCx, s.labelCx,
                                 s.lineMetrics ? "" : " (box middle; no line metrics)"));
            if (s.gapL >= 0 && std::fabs(s.labelCx - (s.gapL + s.gapR) / 2) > 0.5)
                Fail(std::format("{}: centre x {:.1f} is not the middle of the gap {:.1f}..{:.1f}", where, s.labelCx,
                                 s.gapL, s.gapR));
            if (s.alignCentre >= 0 && !s.moved && std::fabs((top + bottom) / 2 - s.alignCentre) > 2)
                Fail(std::format("{}: label centre y {:.0f}, the {} line is at {:.0f}", where, (top + bottom) / 2, s.aligned,
                                 s.alignCentre));
            if (s.barTop >= 0) {
                if (top < s.barBottom && bottom > s.barTop)
                    Fail(std::format("{}: label ({:.0f}..{:.0f}) overlaps the boss bar ({:.0f}..{:.0f})", where, top,
                                     bottom, s.barTop, s.barBottom));
                if (s.barTop < 360) g_seenTopBar = true;
            }
            if (s.alignCentre >= 0 && !g_lineShot) {
                g_lineShot = true;
                logger::Info("EnemyInfoTest: SHOT boss_name_{}", s.aligned);
            }
        }
    } else if (s.labelVisible) {
        Fail(where + ": label shown without a boss bar");
    }
}

void OnTick() {
    if (g_finished) return;
    double now = timing::Seconds();
    if (g_start == 0) g_start = now;
    if (g_step == Step::WaitGameplay) {
        bool ready = fixes::gamestate::InGameplay() && !fixes::framelimiter::Loading() && fixes::hud::ActiveGearRoot();
        if (g_afterBoss) {  // the regression launch: the Samael fight its scene step starts, minutes after the launch
            ei::Status s;
            bool boss = ei::Last(s) && s.bossRegistered && s.bossAlive;
            if (boss && !g_bossSeen) {
                g_bossSeen = true;
                logger::Info("EnemyInfoTest: boss registered ('{}'): starting after {:.0f} s of gameplay", s.name,
                             2.0 + g_delay);
            }
            ready = ready && boss;
        }
        if (!g_steady.Update(ready, now, 30, 2.0 + g_delay)) {
            if (now - g_start > g_timeout)
                Finish("SKIP", g_afterBoss && !g_bossSeen ? "no boss registered in time (boss=1)"
                                                          : "no gameplay with the HUD up in time");
            return;
        }
        config::SetOverride(L"HUD", L"HideAll", L"0");
        config::SetOverride(L"HUD", L"BossHealth", L"Auto");
        fixes::hud::Reload();
        ei::SetProbe(true);
        SetMode(L"Game");
        g_step = Step::Game;
        g_phaseAt = g_nextSample = now;
        logger::Info("EnemyInfoTest: phase game (6 s): no label");
        return;
    }
    double t = now - g_phaseAt;
    if (now >= g_nextSample) {
        g_nextSample = now + kSampleEvery;
        Sample(t, now);
    }
    if (g_step == Step::Game) {
        if (t < 6) return;
        SetMode(L"Top");
        g_step = Step::Boss;
        g_phaseAt = g_nextSample = now;
        logger::Info("EnemyInfoTest: phase boss: start the boss fight (up to {:.0f} s)", g_wait);
        return;
    }
    if (g_step != Step::Boss) return;
    if (g_firstShown && now - g_firstShown >= kShownFor) {
        if (g_fail) Finish("FAIL", g_failures);
        else
            Finish("PASS", std::format("{} samples ({} judged, {} with the name): the boss name showed with its bar, "
                                       "exactly the name, in the reticle name's style, in letters{}",
                                       g_samples, g_judged, g_shownSamples,
                                       g_seenTopBar ? ", boss bar at the top: kept clear of it" : ", on the top HUD row"));
    } else if (t >= g_wait) {
        if (g_fail) Finish("FAIL", g_failures);
        else Finish("SKIP", "no boss health bar came within the wait (start a boss fight during phase boss)");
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
    if (!probedelay::Read("EnemyInfoTest", buf, g_delay)) return;
    g_wait = Option(buf, "wait=", 10, 3600, 600);
    g_timeout = Option(buf, "timeout=", 30, 3600, 600);
    g_afterBoss = Option(buf, "boss=", 0, 1, 0) > 0;
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("EnemyInfoTest: probe on: delay {:.0f} s, wait {:.0f} s, timeout {:.0f} s{}", g_delay, g_wait, g_timeout,
                 g_afterBoss ? ", starts once a boss is registered (boss=1)" : "");
}
}  // namespace enemyinfotest
