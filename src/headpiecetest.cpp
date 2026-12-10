// "Hide head piece" probe (see headpiecetest.h).
#include "headpiecetest.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>

#include "appearancelist.h"
#include "config.h"
#include "fixes/appearance.h"
#include "fixes/appearancemenu.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "log.h"
#include "timing.h"

namespace headpiecetest {
namespace {
namespace al = appearancelist;
namespace ap = fixes::appearance;
namespace am = fixes::appearancemenu;

constexpr double kApplyTimeout = 25.0, kShotWait = 2.5;

bool g_sweepOpt = false, g_catalogOpt = false, g_quickOpt = false, g_watchOpt = false;
double g_delay = 0;

enum class Step {
    WaitGameplay, Parts, Sweep, SweepWait, AbyOff, AbyOffWait, AbyOffShot, AbyOn, AbyOnShot, CrowWait, CrowShot,
    BackWait, BackShot, Photo, PhotoBack, LiveOff, LiveCheck, LiveOffShot, LiveOn, CatWait, CatOn, CatOff, CatOffShot,
    CatOn2, CatOn2Shot, Result, Watch, Done
};
Step g_step = Step::WaitGameplay;
double g_t = 0, g_start = 0;
timing::Sustain g_steady;
int g_abyssal = -1, g_crow = -1;
int g_sweepLook = -1;
std::string g_withHead, g_sweepFailed;
int g_sweepCount = 0;
int g_fails = 0;
std::string g_failText;
// watch
std::string g_watchLine;
double g_drawnSince = 0, g_nextWatch = 0;
int g_watchFails = 0;

void Go(Step s, double now) {
    g_step = s;
    g_t = now;
}

void Check(bool ok, const std::string& what) {
    logger::Info("HeadPieceTest: check {}: {}", ok ? "ok" : "FAILED", what);
    if (ok) return;
    ++g_fails;
    if (g_failText.size() < 600) g_failText += (g_failText.empty() ? "" : "; ") + what;
}

std::string StateText(const ap::HeadPieceState& s) {
    return std::format("setting {}, {} bod{}, head parts {} ({} drawn, {} out by DS2Fix), other shoulder parts {} ({} "
                       "drawn)",
                       s.on ? "on" : "off", s.bodies, s.bodies == 1 ? "y" : "ies", s.parts, s.drawn, s.ours, s.shoulder,
                       s.shoulderDrawn);
}

void Shot(const char* name) { logger::Info("HeadPieceTest: SHOT {}", name); }

void SetHide(bool on) {
    config::SetOverride(L"Appearance", L"HideHeadPiece", on ? L"1" : L"0");  // memory only
    ap::Reload();
}

void SetShoulders(int look) {
    config::SetOverride(L"Appearance", al::kSlots[al::kShoulders].key, look >= 0 ? al::kLooks[look].label : al::kDefault);
    ap::Reload();
}

std::string Label(int look) {
    std::string s;
    for (const wchar_t* p = al::kLooks[look].label; *p; ++p) s += static_cast<char>(*p);
    return s;
}

// The shoulder piece shows `look` (re-loaded, merged into Death).
bool Shows(int look) {
    ap::SlotState s;
    return ap::Inspect(al::kShoulders, s) && s.shownLook == look && s.loadState == 2 && s.visual && s.mergeState != 0 &&
           !s.pending;
}

int NextShoulderLook(int from) {
    for (int i = from + 1; i < al::kLookCount; ++i)
        if (al::kLooks[i].visual[al::kShoulders]) return i;
    return -1;
}

void DropOverrides() {
    config::ClearOverride(L"Appearance", al::kSlots[al::kShoulders].key);
    config::ClearOverride(L"Appearance", L"HideHeadPiece");
    config::ClearOverride(L"Appearance", L"AnyLook");
    ap::Reload();
}

void Finish(const char* verdict, const std::string& detail) {
    logger::Info("HeadPieceTest: RESULT {} {}", verdict, detail);
    if (g_watchOpt && std::strcmp(verdict, "SKIP") != 0) {
        SetShoulders(g_abyssal);
        SetHide(true);
        logger::Write("HeadPieceTest: watch: Shoulders = Abyssal and the setting on stay (memory); state every 0.5 s");
        g_step = Step::Watch;
        return;
    }
    DropOverrides();
    g_step = Step::Done;
}

void WatchTick(double now) {
    if (now < g_nextWatch) return;
    g_nextWatch = now + 0.5;
    if (fixes::framelimiter::Loading()) return;
    ap::HeadPieceState s = ap::GetHeadPieceState();
    std::string line = StateText(s);
    if (line != g_watchLine) {
        g_watchLine = line;
        logger::Info("HeadPieceTest: watch: {} (menu '{}')", line, fixes::gamestate::ActiveWindowName());
    }
    if (s.on && s.drawn > 0) {
        if (g_drawnSince == 0) g_drawnSince = now;
        if (now - g_drawnSince >= 1.0 && g_watchFails < 20) {
            ++g_watchFails;
            g_drawnSince = now + 1e9;  // once per stretch
            logger::Info("HeadPieceTest: watch: head piece drawn for 1 s with the setting on (FAILED): {}", line);
        }
    } else {
        g_drawnSince = 0;
    }
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    if (g_start == 0) g_start = now;
    if (g_step == Step::Watch) return WatchTick(now);
    if (g_step == Step::WaitGameplay) {
        bool ready = fixes::gamestate::InGameplay() && !fixes::framelimiter::Loading() && ap::GetHeadPieceState().bodies;
        if (!g_steady.Update(ready, now, 30, 2.0 + g_delay)) {
            if (now - g_start > 900) Finish("SKIP", "no gameplay within 900 s");
            return;
        }
        ap::HeadPieceState s = ap::GetHeadPieceState();
        if (!s.available) return Finish("SKIP", "the scene calls were not found (hide head piece not available)");
        ap::SlotState sl;
        if (!ap::Inspect(al::kShoulders, sl) || !sl.item || sl.loadState != 2)
            return Finish("SKIP", "no loaded shoulder piece equipped");
        return Go(Step::Parts, now);
    }
    ap::HeadPieceState s;
    switch (g_step) {
        case Step::Parts:
            logger::Info("HeadPieceTest: {}", StateText(ap::GetHeadPieceState()));
            logger::Info("HeadPieceTest: parts of Death's visual: {}", ap::DescribeParts(false));
            config::SetOverride(L"Appearance", L"AnyLook", L"1");
            SetHide(false);
            g_sweepLook = -1;
            return Go(g_sweepOpt ? Step::Sweep : Step::AbyOff, now);
        case Step::Sweep:
            g_sweepLook = NextShoulderLook(g_sweepLook);
            if (g_sweepLook < 0) {
                logger::Info("HeadPieceTest: sweep: {} shoulder look(s); looks with a head piece: {}", g_sweepCount,
                             g_withHead.empty() ? "none" : g_withHead);
                Check(g_sweepFailed.empty(), "sweep: every shoulder look applied" +
                                                 (g_sweepFailed.empty() ? std::string() : " (not: " + g_sweepFailed + ")"));
                Check(g_withHead.find("Abyssal") != std::string::npos, "sweep: Abyssal has a head piece");
                return Go(Step::AbyOff, now);
            }
            SetShoulders(g_sweepLook);
            return Go(Step::SweepWait, now);
        case Step::SweepWait: {
            bool shown = Shows(g_sweepLook);
            if (!shown && now - g_t < kApplyTimeout) return;
            if (shown && now - g_t < 0.3) return;  // a frame for the merge's parts
            ++g_sweepCount;
            s = ap::GetHeadPieceState();
            std::string label = Label(g_sweepLook);
            if (!shown) g_sweepFailed += (g_sweepFailed.empty() ? "" : ", ") + label;
            logger::Info("HeadPieceTest: look {} ({}): {}{} head part(s); shoulder parts: {}", label,
                         al::kLooks[g_sweepLook].visual[al::kShoulders], shown ? "" : "NOT applied, ", s.parts,
                         ap::DescribeParts(true));
            if (shown && s.parts > 0) g_withHead += (g_withHead.empty() ? "" : ", ") + label;
            return Go(Step::Sweep, now);
        }
        case Step::AbyOff:
            SetShoulders(g_abyssal);
            return Go(Step::AbyOffWait, now);
        case Step::AbyOffWait: {
            bool shown = Shows(g_abyssal);
            if (!shown && now - g_t < kApplyTimeout) return;
            if (shown && now - g_t < 1.0) return;
            s = ap::GetHeadPieceState();
            logger::Info("HeadPieceTest: Abyssal, off: {}; {}", StateText(s), ap::DescribeParts(true));
            Check(shown, "Abyssal shoulders applied");
            Check(s.parts >= 1 && s.drawn == s.parts, "off: the Abyssal head piece is there and drawn");
            Check(s.shoulderDrawn >= 1, "off: the rest of the shoulder piece is drawn");
            Shot("abyssal_off");
            return Go(Step::AbyOffShot, now);
        }
        case Step::AbyOffShot:
            if (now - g_t < kShotWait) return;
            SetHide(true);
            return Go(Step::AbyOn, now);
        case Step::AbyOn:
            if (now - g_t < 0.5) return;
            s = ap::GetHeadPieceState();
            logger::Info("HeadPieceTest: Abyssal, on: {}; {}", StateText(s), ap::DescribeParts(true));
            Check(s.parts >= 1 && s.drawn == 0 && s.ours == s.parts, "on: the head piece is out of the scene");
            Check(s.shoulderDrawn >= 1 && s.shoulderDrawn == s.shoulder, "on: the rest of the shoulder piece is drawn");
            Shot("abyssal_on");
            return Go(Step::AbyOnShot, now);
        case Step::AbyOnShot:
            if (now - g_t < kShotWait) return;
            if (g_quickOpt) return Go(Step::LiveOff, now);
            SetShoulders(g_crow);
            return Go(Step::CrowWait, now);
        case Step::CrowWait: {
            bool shown = Shows(g_crow);
            if (!shown && now - g_t < kApplyTimeout) return;
            if (shown && now - g_t < 0.5) return;
            s = ap::GetHeadPieceState();
            logger::Info("HeadPieceTest: Crow, on: {}; {}", StateText(s), ap::DescribeParts(true));
            Check(shown, "Crow shoulders applied");
            Check(s.parts == 0 && s.shoulderDrawn >= 1 && s.shoulderDrawn == s.shoulder,
                  "Crow (no head piece): every shoulder part drawn");
            Shot("crow_on");
            return Go(Step::CrowShot, now);
        }
        case Step::CrowShot:
            if (now - g_t < kShotWait) return;
            SetShoulders(g_abyssal);
            return Go(Step::BackWait, now);
        case Step::BackWait: {
            bool shown = Shows(g_abyssal);
            if (!shown && now - g_t < kApplyTimeout) return;
            if (shown && now - g_t < 0.5) return;
            s = ap::GetHeadPieceState();
            logger::Info("HeadPieceTest: Abyssal again, on: {}", StateText(s));
            Check(shown && s.parts >= 1 && s.drawn == 0, "look change: the new Abyssal head piece is out of the scene");
            Check(s.shoulderDrawn >= 1, "look change: the rest of the shoulder piece is drawn");
            Shot("abyssal_back_on");
            return Go(Step::BackShot, now);
        }
        case Step::BackShot:
            if (now - g_t < kShotWait) return;
            return Go(Step::Photo, now);
        case Step::Photo:
            ap::SetDeathHidden(true, nullptr, false);  // every frame while hidden, as photo mode does
            if (now - g_t < 1.0) return;
            ap::SetDeathHidden(false, nullptr, false);
            return Go(Step::PhotoBack, now);
        case Step::PhotoBack:
            if (now - g_t < 0.5) return;
            s = ap::GetHeadPieceState();
            logger::Info("HeadPieceTest: after photo mode's hide and put-back: {}", StateText(s));
            Check(s.parts >= 1 && s.drawn == 0 && s.shoulderDrawn >= 1,
                  "photo mode's hide / put-back: the head piece stays out, the rest is drawn again");
            return Go(Step::LiveOff, now);
        case Step::LiveOff:
            SetHide(false);
            return Go(Step::LiveCheck, now);
        case Step::LiveCheck:
            if (now - g_t < 0.5) return;
            s = ap::GetHeadPieceState();
            logger::Info("HeadPieceTest: off (live): {}", StateText(s));
            Check(s.parts >= 1 && s.drawn == s.parts && s.ours == 0, "off (live): the head piece is drawn again");
            Shot("abyssal_off_live");
            return Go(Step::LiveOffShot, now);
        case Step::LiveOffShot:
            if (now - g_t < kShotWait) return;
            SetHide(true);
            return Go(Step::LiveOn, now);
        case Step::LiveOn:
            if (now - g_t < 0.5) return;
            s = ap::GetHeadPieceState();
            logger::Info("HeadPieceTest: on again (live): {}", StateText(s));
            Check(s.parts >= 1 && s.drawn == 0, "on again (live): the head piece is out");
            if (g_catalogOpt && !g_quickOpt) {
                logger::Write("HeadPieceTest: catalog: Appearance... (opening the inventory)");
                am::OpenCatalog();
                return Go(Step::CatWait, now);
            }
            return Go(Step::Result, now);
        case Step::CatWait: {
            int slot = -1;
            if (!(am::CatalogShown(slot) && am::PageSettled())) {
                if (now - g_t > 90) {
                    Check(false, "catalog: did not show within 90 s");
                    return Go(Step::Result, now);
                }
                return;
            }
            return Go(Step::CatOn, now);
        }
        case Step::CatOn: {
            if (now - g_t < 2.0) return;
            int parts = 0, in = 0;
            bool open = ap::PreviewParts(parts, in);
            s = ap::GetHeadPieceState();
            logger::Info("HeadPieceTest: catalog, on: {}; inventory preview {} ({} of {} other parts in it)",
                         StateText(s), open ? "open" : "NOT open", in, parts);
            Check(open && in == parts && parts > 0, "catalog, on: the 3D Death shows every part but the head piece");
            Check(s.parts >= 1 && s.drawn == 0, "catalog, on: the head piece is not in the preview");
            Shot("catalog_on");
            return Go(Step::CatOff, now);
        }
        case Step::CatOff:
            if (now - g_t < kShotWait) return;
            SetHide(false);
            return Go(Step::CatOffShot, now);
        case Step::CatOffShot: {
            if (now - g_t < 1.0) return;
            int parts = 0, in = 0;
            bool open = ap::PreviewParts(parts, in);
            s = ap::GetHeadPieceState();
            logger::Info("HeadPieceTest: catalog, off: {}; preview {} of {} parts in it", StateText(s), in, parts);
            Check(open && in == parts && s.parts >= 1 && s.drawn == s.parts,
                  "catalog, off: the head piece is back in the preview");
            Shot("catalog_off");
            return Go(Step::CatOn2, now);
        }
        case Step::CatOn2:
            if (now - g_t < kShotWait) return;
            SetHide(true);
            return Go(Step::CatOn2Shot, now);
        case Step::CatOn2Shot: {
            if (now - g_t < 1.0) return;
            int parts = 0, in = 0;
            bool open = ap::PreviewParts(parts, in);
            s = ap::GetHeadPieceState();
            logger::Info("HeadPieceTest: catalog, on again: {}; preview {} of {}", StateText(s), in, parts);
            Check(open && in == parts && s.parts >= 1 && s.drawn == 0, "catalog, on again: the head piece is out");
            Shot("catalog_on2");
            return Go(Step::Result, now);
        }
        case Step::Result: {
            if (now - g_t < kShotWait) return;
            s = ap::GetHeadPieceState();
            std::string summary = std::format("{} check(s) failed{}{}", g_fails, g_fails ? ": " : "", g_failText);
            if (g_sweepOpt) summary += "; looks with a head piece: " + (g_withHead.empty() ? "none" : g_withHead);
            if (s.faults) summary += std::format("; {} guarded fault(s)", s.faults);
            if (g_fails || s.faults) return Finish("FAIL", summary);
            return Finish("PASS", std::string("the head piece goes out of the scene with the setting on and comes back "
                                              "with it off, the rest of the shoulder piece stays") +
                                      (g_quickOpt ? "" : " (look change, photo mode") +
                                      (g_quickOpt ? "" : g_catalogOpt ? ", catalog)" : ")") +
                                      (g_sweepOpt ? "; looks with a head piece: " + g_withHead : ""));
        }
        default:
            return;
    }
}

bool Opt(const char* buf, const char* key) {
    const char* s = std::strstr(buf, key);
    return s && std::atoi(s + std::strlen(key)) != 0;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_headpiecetest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* d = std::strstr(buf, "delay=")) {
        double v = std::atof(d + 6);
        g_delay = v >= 0 && v <= 600 ? v : 0;
    }
    g_sweepOpt = Opt(buf, "sweep=");
    g_catalogOpt = Opt(buf, "catalog=");
    g_quickOpt = Opt(buf, "quick=");
    g_watchOpt = Opt(buf, "watch=");
    g_abyssal = al::LookByLabel(L"Abyssal");
    g_crow = al::LookByLabel(L"Crow");
    if (g_abyssal < 0 || g_crow < 0) {
        logger::Write("HeadPieceTest: RESULT SKIP the Abyssal / Crow looks are not in appearancelist.h");
        return;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("HeadPieceTest: probe on: delay {:.0f} s{}{}{}{}", g_delay, g_sweepOpt ? ", sweep" : "",
                 g_catalogOpt ? ", catalog" : "", g_quickOpt ? ", quick" : "", g_watchOpt ? ", watch" : "");
}
}  // namespace headpiecetest
