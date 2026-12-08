// Subtitle size, background box and speaker names (Accessibility > Subtitles, [Subtitles]).
//
// The subtitles are the movie ui_Subtitles (stage 1280 x 150, see subtitlelogic.h and docs/development.md, "How the
// subtitle options work"). The game shows a line with `_root.displayText(txt, showBG)` (from C++ and from the
// Subtitles script classes); the movie writes it into _root.subtitleText.allTxt.mainTxt.txtFld (htmlText) at once or,
// while the previous line fades out, at the end of that fade (_root.cycleSubtitles from the clip's timeline). So DS2Fix
// does not act in the call but at the movie's draws (hud::AddDrawListener, game thread): a line is new when the field's
// plain text changed since DS2Fix last saw it.
//
// Size: subtitleText is scaled by the size factor and centred; the field gets narrower in the same proportion when the
// larger text would not fit the screen's width, so long lines wrap into more lines, and taller, so no line is cut. The
// first line stays where the game puts it while the text fits the movie's visible area (Stage.visibleRect), else the
// block moves up; if it still doesn't fit, the factor is lowered for that line (subtitlelogic::Place).
// Background: a clip drawn inside allTxt under the text (so it fades in and out with it): a black box around the text
// block at the chosen opacity. The movie's own background clip has no shapes in this build (the game's showBG draws
// nothing), so the box is DS2Fix's for every line.
// Speaker names: a dialogue line's voice is a sound event named after the line ("vo_z1_mq1_dlg04_line02_maker_eld"),
// posted when the line starts (fixes::audio::SetVoiceWatcher). A new subtitle line takes the speaker of the newest
// voice event posted within 4 s before it (or up to 0.8 s after it), each event once; the following parts of the same
// line (the subtitle stays up) keep that speaker. Known speakers (subtitlelogic::kSpeakers) get "<Name>: " in gold in
// front of the line. The video cutscenes' voices are in the video files (no event), so their lines get no name.
// Logged: the first voice events and the first lines with the speaker found (DS2Fix.log, "Subtitles:").
// Where the line is on screen (Track, always, whatever the options): handed to the HUD, which keeps the button prompts
// off it (LineOnScreen; fixes/hud.cpp).
#include "fixes/subtitles.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

#include "config.h"
#include "fixes/audio.h"
#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "gfx.h"
#include "log.h"
#include "subtitlelogic.h"
#include "timing.h"

namespace fixes::subtitles {
namespace {
namespace sl = subtitlelogic;
constexpr const char* kClip = "_root.subtitleText";
constexpr const char* kAll = "_root.subtitleText.allTxt";
constexpr const char* kMain = "_root.subtitleText.allTxt.mainTxt";
constexpr const char* kField = "_root.subtitleText.allTxt.mainTxt.txtFld";
constexpr const char* kBg = "_root.subtitleText.allTxt.ds2fixBg";
constexpr unsigned kNameRgb = 0xEDE27C;  // the gold of legendary item names (itemhelplogic::kGoldRgb)
constexpr double kBgPad = 8;             // around the text, field units
constexpr uint64_t kVoiceBeforeMs = 4000, kVoiceAfterMs = 800, kChunkGapMs = 600;

std::atomic<float> g_size{100};
std::atomic<bool> g_bg{false};
std::atomic<float> g_bgOpacity{60};
std::atomic<bool> g_speakers{false};
std::atomic<int> g_serial{1};  // +1 on every Reload: lay the line out again
std::atomic<DWORD> g_gameThread{0};
bool g_installed = false;  // hooks in place (Reload sets the voice watcher)

// The newest voice event (any thread writes, the game thread reads).
SRWLOCK g_voLock = SRWLOCK_INIT;
char g_voName[96] = {};
uint64_t g_voMs = 0, g_voSeq = 0;
std::atomic<int> g_voLogged{0};

struct Voice {
    std::string name;
    uint64_t ms = 0, seq = 0;
};
Voice LastVoice() {
    Voice v;
    AcquireSRWLockShared(&g_voLock);
    v.name = g_voName;
    v.ms = g_voMs;
    v.seq = g_voSeq;
    ReleaseSRWLockShared(&g_voLock);
    return v;
}

void OnVoicePosted(const char* name, uint32_t) {
    if (!name || !sl::IsVoice(name)) return;
    AcquireSRWLockExclusive(&g_voLock);
    strncpy_s(g_voName, name, _TRUNCATE);
    g_voMs = timing::Ms();
    ++g_voSeq;
    ReleaseSRWLockExclusive(&g_voLock);
    if (g_voLogged.fetch_add(1) < 30) {
        const char* who = sl::SpeakerOf(name);
        logger::Info("Subtitles: voice event '{}' (speaker {})", name, who ? who : "not known");
    }
}

// Per subtitle movie (the video cutscenes may use another instance of it).
struct Movie {
    void* root = nullptr;
    unsigned lastUse = 0;
    std::string plain;         // the field's plain text as DS2Fix left it ("" none)
    std::string gameHtml;      // the line's html as the game set it (before a speaker name)
    bool named = false;        // DS2Fix put a speaker name in front of the current line
    int laidSerial = 0;        // settings serial the current line was laid out for
    bool touched = false;      // DS2Fix changed the clip's layout (put back when the settings return to the game's)
    int copies = -1;           // how many of the outline copies txt1..16 the movie has (-1 not looked yet)
    const char* speaker = nullptr;  // the current line's speaker
    const char* current = nullptr;  // speaker of the line part shown last (kept for the next part of the same line)
    uint64_t consumed = 0;     // voice event already used
    uint64_t lineMs = 0;       // when the current line appeared
    uint64_t emptySince = 0;   // when the text went empty (0: shown)
    bool awaiting = false;     // the line has no speaker yet; a voice event may still come (kVoiceAfterMs)
    double visX = 0, visY = 0, visW = 0, visH = 0;  // Stage.visibleRect the layout used
};
Movie g_movies[3];
unsigned g_clock = 0;
int g_lineLogs = 0;
int g_layoutLogs = 0;

Movie& SlotFor(void* root) {
    Movie* best = &g_movies[0];
    for (auto& m : g_movies) {
        if (m.root == root) return m;
        if (m.lastUse < best->lastUse) best = &m;
    }
    *best = Movie();
    best->root = root;
    return *best;
}

bool Num(void* root, const std::string& path, double& out) { return gfx::GetNumber(root, path.c_str(), out); }
void SetNum(void* root, const std::string& path, double v) { gfx::SetNumber(root, path.c_str(), v); }
bool Exists(void* root, const std::string& clip) {
    double x = 0;
    return Num(root, clip + "._x", x);
}

// Sets the line's html on the field and on the outline copies the movie has.
void SetHtml(void* root, Movie& m, const std::string& html) {
    gfx::SetString(root, (std::string(kField) + ".htmlText").c_str(), html.c_str());
    if (m.copies < 0) {
        m.copies = 0;
        while (m.copies < 16 && Exists(root, std::string(kAll) + ".txt" + std::to_string(m.copies + 1) + ".txtFld"))
            ++m.copies;
    }
    for (int i = 1; i <= m.copies; ++i)
        gfx::SetString(root, (std::string(kAll) + ".txt" + std::to_string(i) + ".txtFld.htmlText").c_str(), html.c_str());
}

// Puts `name` (nullptr: none) in front of the current line, from the game's html of the line (so a name given earlier
// is replaced, not doubled).
void ApplySpeaker(void* root, Movie& m, const char* name) {
    m.speaker = name;
    m.current = name;
    if (!g_speakers.load() || m.gameHtml.empty() || (!name && !m.named)) return;
    if (name && sl::HasSpeaker(m.plain, name) && m.named) return;
    SetHtml(root, m, name ? sl::WithSpeaker(m.gameHtml, name, kNameRgb) : m.gameHtml);
    m.named = name != nullptr;
    gfx::GetString(root, (std::string(kField) + ".text").c_str(), m.plain);
    m.laidSerial = 0;  // the text changed: lay it out again
}

void LogLine(const Movie& m, const char* how, const Voice* v, uint64_t now) {
    if (g_lineLogs >= 40) return;
    ++g_lineLogs;
    std::string start = m.plain.substr(0, 48);
    for (auto& c : start)
        if (c == '\r' || c == '\n') c = ' ';
    if (v)
        logger::Info("Subtitles: line \"{}\": speaker {} ({}; voice event '{}' {:.1f} s {})", start,
                     m.speaker ? m.speaker : "not known", how, v->name,
                     std::fabs((static_cast<double>(now) - static_cast<double>(v->ms)) / 1000.0),
                     v->ms <= now ? "before" : "after");
    else
        logger::Info("Subtitles: line \"{}\": speaker {} ({})", start, m.speaker ? m.speaker : "not known", how);
}

// A new line (or the next part of one) appeared at `now`.
void NewLine(void* root, Movie& m, uint64_t now) {
    m.lineMs = now;
    m.awaiting = false;
    m.named = false;
    m.gameHtml.clear();
    gfx::GetString(root, (std::string(kField) + ".htmlText").c_str(), m.gameHtml);
    bool continued = m.current && m.emptySince == 0;
    if (!continued && m.current && m.emptySince && now - m.emptySince <= kChunkGapMs) continued = true;
    m.emptySince = 0;
    Voice v = LastVoice();
    if (v.seq > m.consumed && v.ms + kVoiceBeforeMs >= now) {
        m.consumed = v.seq;
        ApplySpeaker(root, m, sl::SpeakerOf(v.name));
        LogLine(m, "voice event", &v, now);
    } else if (continued) {
        ApplySpeaker(root, m, m.current);
        m.awaiting = true;  // a voice event right after the text means a new line after all
        LogLine(m, "same line, next part", nullptr, now);
    } else {
        m.speaker = m.current = nullptr;
        m.awaiting = true;  // the voice may start a moment after the text
    }
}

// The line's layout (size, place) and background box. Called when the line, the settings or the visible area changed.
void Layout(void* root, Movie& m) {
    double k = g_size.load() / 100.0;
    bool bg = g_bg.load();
    bool game = std::fabs(k - 1) < 0.001;
    if (game && !bg && !m.touched) return;  // nothing of DS2Fix's on this movie
    double vx = 0, vy = 0, vw = 0, vh = 0;
    bool known = Num(root, "Stage.visibleRect.x", vx) && Num(root, "Stage.visibleRect.y", vy) &&
                 Num(root, "Stage.visibleRect.width", vw) && Num(root, "Stage.visibleRect.height", vh);
    m.visX = vx, m.visY = vy, m.visW = vw, m.visH = vh;
    sl::Rect vis = sl::Visible(known, vx, vy, vw, vh);
    std::string f = kField;
    double fieldW = game ? sl::kBoxW : sl::FieldWidth(vis, k);
    SetNum(root, f + "._width", fieldW);
    SetNum(root, f + "._height", 720);  // tall while measuring: textHeight is the whole text
    double textH = 0, textW = 0;
    Num(root, f + ".textHeight", textH);
    Num(root, f + ".textWidth", textW);
    sl::Placement p = sl::Place(vis, k, fieldW, textH);
    SetNum(root, f + "._height", p.fieldH);
    std::string c = kClip;
    SetNum(root, c + "._xscale", p.xscale);
    SetNum(root, c + "._yscale", p.yscale);
    SetNum(root, c + "._x", p.x);
    SetNum(root, c + "._y", p.y);
    m.touched = !game || bg;

    // Background box, inside allTxt under the text.
    std::string b = kBg;
    if (bg && !Exists(root, b)) {
        gfx::Value args[2] = {gfx::Value::String("ds2fixBg"), gfx::Value::Number(-16384)};
        gfx::Invoke(root, (std::string(kAll) + ".createEmptyMovieClip").c_str(), args, 2);
        if (!Exists(root, b)) {  // that depth refused: on top, then swapped under the text
            gfx::Value d;
            double depth = 100;
            if (gfx::InvokeResult(root, (std::string(kAll) + ".getNextHighestDepth").c_str(), nullptr, 0, d)) d.Num(depth);
            gfx::ReleaseValue(d);
            gfx::Value a2[2] = {gfx::Value::String("ds2fixBg"), gfx::Value::Number(depth)};
            gfx::Invoke(root, (std::string(kAll) + ".createEmptyMovieClip").c_str(), a2, 2);
            gfx::Value main;
            if (Exists(root, b) && gfx::GetValue(root, kMain, main)) {
                gfx::Invoke(root, (b + ".swapDepths").c_str(), &main, 1);
                gfx::ReleaseValue(main);
            }
        }
        logger::Info("Subtitles: background box clip {}", Exists(root, b) ? "created" : "NOT created (no box)");
    }
    if (Exists(root, b)) {
        gfx::Invoke(root, (b + ".clear").c_str(), nullptr, 0);
        bool show = bg && !m.plain.empty() && textH > 0;
        if (show) {
            double mx = 2, my = 1, fx = 2, fy = 10.7;  // SWF places (mainTxt in allTxt, txtFld in mainTxt)
            Num(root, std::string(kMain) + "._x", mx);
            Num(root, std::string(kMain) + "._y", my);
            Num(root, f + "._x", fx);
            Num(root, f + "._y", fy);
            sl::Rect r = sl::BackgroundBox(fieldW, textW, textH, mx + fx - sl::kGutter, my + fy - sl::kGutter, kBgPad);
            gfx::Value fill[2] = {gfx::Value::Number(0x000000),
                                  gfx::Value::Number(std::clamp(static_cast<double>(g_bgOpacity.load()), 0.0, 100.0))};
            gfx::Invoke(root, (b + ".beginFill").c_str(), fill, 2);
            double pts[5][2] = {{r.l, r.t}, {r.r, r.t}, {r.r, r.b}, {r.l, r.b}, {r.l, r.t}};
            for (int i = 0; i < 5; ++i) {
                gfx::Value xy[2] = {gfx::Value::Number(pts[i][0]), gfx::Value::Number(pts[i][1])};
                gfx::Invoke(root, (b + (i == 0 ? ".moveTo" : ".lineTo")).c_str(), xy, 2);
            }
            gfx::Invoke(root, (b + ".endFill").c_str(), nullptr, 0);
        }
        gfx::SetBool(root, (b + "._visible").c_str(), show);
    }
    if (g_layoutLogs < 12 && !m.plain.empty()) {
        ++g_layoutLogs;
        logger::Info("Subtitles: layout at {:.0f}% (asked {:.0f}%): visible area {} {:.0f},{:.0f} {:.0f}x{:.0f}; field "
                     "{:.0f} wide, text {:.0f} x {:.0f}; clip at ({:.1f}, {:.1f}) scale {:.1f} x {:.1f}; text block "
                     "y {:.1f}..{:.1f}; background {}",
                     p.k * 100, k * 100, known ? "Stage.visibleRect" : "(stage)", vis.l, vis.t, vis.w(), vis.h(),
                     fieldW, textW, textH, p.x, p.y, p.xscale, p.yscale, p.text.t, p.text.b, bg ? "on" : "off");
    }
}

void Draw(void* root) {
    bool any = g_size.load() != 100.0f || g_bg.load() || g_speakers.load();
    Movie* known = nullptr;
    for (auto& m : g_movies)
        if (m.root == root && m.touched) known = &m;
    if (!any && !known) return;
    double w = 0;
    if (!Num(root, std::string(kField) + "._width", w)) return;  // not the subtitle movie
    Movie& m = SlotFor(root);
    m.lastUse = ++g_clock;
    uint64_t now = timing::Ms();
    std::string plain;
    gfx::GetString(root, (std::string(kField) + ".text").c_str(), plain);
    if (plain.empty()) {
        if (!m.plain.empty() && m.emptySince == 0) m.emptySince = now;
        m.plain.clear();
        m.awaiting = false;
        gfx::SetBool(root, (std::string(kBg) + "._visible").c_str(), false);
        return;
    }
    if (plain != m.plain) {
        m.plain = plain;
        m.laidSerial = 0;
        if (g_speakers.load()) NewLine(root, m, now);
    } else if (m.awaiting && g_speakers.load()) {
        if (now > m.lineMs + kVoiceAfterMs) {
            m.awaiting = false;
            if (!m.speaker) LogLine(m, "no voice event", nullptr, now);
        } else {
            Voice v = LastVoice();
            if (v.seq > m.consumed && v.ms + kVoiceBeforeMs >= m.lineMs) {
                m.consumed = v.seq;
                m.awaiting = false;
                ApplySpeaker(root, m, sl::SpeakerOf(v.name));
                LogLine(m, "voice event after the text", &v, now);
            }
        }
    }
    // The visible area can change with the window (resolution, borderless).
    double vx = 0, vy = 0, vw = 0, vh = 0;
    bool visChanged = m.touched && Num(root, "Stage.visibleRect.width", vw) && Num(root, "Stage.visibleRect.height", vh) &&
                      Num(root, "Stage.visibleRect.x", vx) && Num(root, "Stage.visibleRect.y", vy) &&
                      (vx != m.visX || vy != m.visY || vw != m.visW || vh != m.visH);
    int serial = g_serial.load();
    if (m.laidSerial != serial || visChanged) {
        m.laidSerial = serial;
        Layout(root, m);
    }
}

// Where the line is on screen (LineOnScreen; fixes/hud.cpp keeps the button prompts off it): the text block through
// the clips' transforms (subtitlelogic::TextOnStage) and the movie's viewport (hud::DrawViewport), every draw while a
// line is up, whether DS2Fix changed the layout or not.
SRWLOCK g_lineLock = SRWLOCK_INIT;
sl::Rect g_linePx;
int g_lineBufW = 0, g_lineBufH = 0;
uint64_t g_lineMs = 0;
int g_lineRectLogs = 0;
sl::Rect g_lineLogged;

void Track(void* root) {
    std::string text;
    if (!gfx::GetString(root, (std::string(kField) + ".text").c_str(), text) || text.empty()) return;
    std::string label;
    if (gfx::GetString(root, (std::string(kClip) + "._currentlabel").c_str(), label) && label == "off") return;
    int vl = 0, vt = 0, vw = 0, vh = 0, bw = 0, bh = 0;
    if (!hud::DrawViewport(vl, vt, vw, vh, bw, bh)) return;
    double fieldW = 0, textW = 0, textH = 0;
    if (!Num(root, std::string(kField) + "._width", fieldW) || !Num(root, std::string(kField) + ".textWidth", textW) ||
        !Num(root, std::string(kField) + ".textHeight", textH) || fieldW <= 0 || textH <= 0)
        return;
    sl::Xform chain[4];
    const char* paths[4] = {kField, kMain, kAll, kClip};
    for (int i = 0; i < 4; ++i) {
        std::string c = paths[i];
        Num(root, c + "._x", chain[i].x);
        Num(root, c + "._y", chain[i].y);
        if (i == 0) continue;  // the field's _width is its width (not a scale)
        Num(root, c + "._xscale", chain[i].sx);
        Num(root, c + "._yscale", chain[i].sy);
    }
    double vx = 0, vy = 0, vw2 = 0, vh2 = 0;
    bool known = Num(root, "Stage.visibleRect.x", vx) && Num(root, "Stage.visibleRect.y", vy) &&
                 Num(root, "Stage.visibleRect.width", vw2) && Num(root, "Stage.visibleRect.height", vh2);
    sl::Rect stage = sl::TextOnStage(chain, 4, fieldW, textW, textH);
    sl::Rect px = sl::StageToPixels(stage, sl::Visible(known, vx, vy, vw2, vh2), vl, vt, vw, vh);
    if (px.w() <= 0 || px.h() <= 0) return;
    AcquireSRWLockExclusive(&g_lineLock);
    g_linePx = px;
    g_lineBufW = bw, g_lineBufH = bh;
    g_lineMs = timing::Ms();
    ReleaseSRWLockExclusive(&g_lineLock);
    if (g_lineRectLogs < 12 && (std::fabs(px.t - g_lineLogged.t) > 2 || std::fabs(px.b - g_lineLogged.b) > 2)) {
        ++g_lineRectLogs;
        g_lineLogged = px;
        logger::Info("Subtitles: line on screen at {:.0f},{:.0f} - {:.0f},{:.0f} px (viewport {},{} {}x{} on {}x{})", px.l,
                     px.t, px.r, px.b, vl, vt, vw, vh, bw, bh);
    }
}

bool g_failed = false;
bool SafeDraw(void* root) {
    __try {
        Draw(root);
        Track(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnDraw(void* root) {
    if (g_failed || !root || GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    if (!SafeDraw(root)) {
        g_failed = true;
        logger::Write("Subtitles: exception while laying out a subtitle; subtitle options off for this session");
    }
}

void OnTick() { g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed); }
}  // namespace

bool LineOnScreen(double& l, double& t, double& r, double& b, int& bufferWidth, int& bufferHeight, uint64_t& ms) {
    AcquireSRWLockShared(&g_lineLock);
    bool have = g_lineMs != 0;
    l = g_linePx.l, t = g_linePx.t, r = g_linePx.r, b = g_linePx.b;
    bufferWidth = g_lineBufW, bufferHeight = g_lineBufH;
    ms = g_lineMs;
    ReleaseSRWLockShared(&g_lineLock);
    return have;
}

bool BackgroundOn() { return config::GetBool(L"Subtitles", L"Background", false); }

void Reload() {
    g_size = std::clamp(config::GetFloat(L"Subtitles", L"Size", 100), 100.0f, 200.0f);
    g_bg = config::GetBool(L"Subtitles", L"Background", false);
    g_bgOpacity = std::clamp(config::GetFloat(L"Subtitles", L"BackgroundOpacity", 60), 10.0f, 100.0f);
    g_speakers = config::GetBool(L"Subtitles", L"SpeakerNames", false);
    g_serial.fetch_add(1);
    // Voice events are watched only while speaker names are on (each watched post looks its name up).
    if (g_installed) audio::SetVoiceWatcher(g_speakers.load() ? OnVoicePosted : nullptr);
}

void Install() {
    if (!gfx::Install()) {
        logger::Write("Subtitles: NOT applied (no Scaleform hook)");
        return;
    }
    framelimiter::AddTickListener(OnTick);
    hud::AddDrawListener(OnDraw);
    g_installed = true;
    Reload();
    logger::Info("Subtitles: installed (size {:.0f}%, background {}, speaker names {}{})", g_size.load(),
                 g_bg.load() ? "on" : "off", g_speakers.load() ? "on" : "off",
                 audio::PostHooked() ? "" : "; sound events NOT watched, so no speaker names");
}
}  // namespace fixes::subtitles
