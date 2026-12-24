// The way from the title into the game: followed and timed, and Start in your last save.
//
// The game's way in (media/scripts.obsp, movies in <dumps>\as2): the press-any-key screen (window ui_shell/startmenu,
// movie startmenu: a key plays the button's animation, whose last frame calls _root.onExit -> "A parent
// onStartMenuExit") -> a short loading screen (profile / storage) -> the save list (ui_shell/startmenu_gamedata, movie
// StartMenu_GameData: picking a save calls "A parent loadGame index"; the script's loadGame first shows the autosave
// notification (ui_shell/autosavenotification, movie AutosaveNotification: its Accept button sends "A parent returnTrue
// true"), then doLoadGame runs Sound.stopMenuMusic, Save.loadGame(slot), WindowManager.pushWindow("ui_core/
// loadingscreen") and setUITransition("ui_shell/mainmenuload", "Shell")) -> the world of that save loads behind a
// loading screen (run 30: 4.4 s) -> the main menu (ui_shell/mainmenu, movie DLC_MainMenu; Death stands in his world)
// -> Continue (MainMenu.continueGame: loading screen ui_core/loadingscreenmainmenu + transition to the HUD, 0.07 s).
// Run 30 baseline: launch -> press-any-key 5.4 s, key -> save list 0.35 s, pick -> main menu 4.4 s, main menu ->
// gameplay 1.8 s.
//
// Save.loadGame(slot) is native 0x1402B13B4 (patch title.loadGame): save manager +0x1E8 = slot, +0x1EC = 1 (the title
// load). Hooked only to note when it is asked for ("picked" in the timeline); it always goes on to the game.
//
// Tried and dropped: loading that save early, while the press-any-key screen or the save list is up. A level load and
// a playing Bink video share one memory block (0x140126B90; taken twice, the game sleeps 10 s and crashes on purpose),
// and the title's background video holds it on both screens (run 29: crash in every launch at the press-any-key
// screen; run 30: the block never came free at the save list). See docs/development.md.
//
// The title movies are told apart by their file name (_root._url, %-escaped; titlelogic::ScreenOfUrl), by their own
// clips if a movie has no URL, and the save list also by its window name. Each step is logged as a "Title:" line; the
// way from launch to gameplay is one line at the end (and GetTimeline for the probe DS2Fix_titletest).
//
// Start in your last save ([IntroVideos] SkipTitle, off by default; General > Intros and scenes): DS2Fix takes the player's steps
// itself through the movies' own ActionScript, as a key press / pick / click would: the press-any-key screen's
// _root.onExit (once the save manager lists a save in the active slot, or after 1.5 s: the saves may only be read
// after the key), the save list's row of the active slot (selectedIndex, read back) and _root.activateSelectedGame
// (only for a plain save: an empty, damaged, recovered or content-restricted row stops here and leaves the save list
// to the player; and only once DS2Fix's own hook installs are over and 1 s more has passed: run 31 asked for the save
// at 6.3 s, while InitHooks still installed hooks, each suspending the game's threads, and the load took 7.5 s
// instead of 4.4), the autosave notification's Accept (_root.OnButtonClick with its m_Button1, what Space does), the
// main menu's first row when it is Continue (_root.OnMenuListItemClick with that row, once the menu is set up). Shift
// or Esc held while the game starts (until Continue is chosen) stops it: the normal title. A step that doesn't get its
// next screen within 90 s stops it too. Steps are logged as "SkipTitle:" lines.

#include "fixes/title.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <format>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/loadtimes.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "menu/native.h"
#include "patches.h"
#include "textscroll.h"
#include "titlelogic.h"

namespace fixes::title {
namespace {
namespace tl = titlelogic;

using ActiveSlot_t = int(__fastcall*)(void*);

ActiveSlot_t g_activeSlot = nullptr; // getActiveSaveSlot (from menu::native, which hooks loadContinueGame); ignores this
void** g_saveMgrRef = nullptr;       // the save manager singleton pointer (patch title.saveManagerRef)
SafetyHookInline g_loadGameHook;     // Save.loadGame (patch title.loadGame), timing only

std::atomic<tl::Skip> g_skip{tl::Skip::Off};  // [IntroVideos] SkipTitle; written on the game thread after Install
std::atomic<int> g_testSkip{-1};              // probe override, may come before Install
std::atomic<double> g_settle{0.0};  // seconds after the hook installs before the save is picked (run32: 0 is fastest, 13.4 s)
std::atomic<double> g_hooksDone{-1};          // NoteHooksDone (SinceStart), -1 = not yet
bool g_settleLogged = false;
double g_skipStepAt = 0;
bool g_popupAccepted = false;
std::atomic<DWORD> g_gameThread{0};

// The title movies, recognised when they are drawn.
enum Movie { kNone, kStart, kList, kPopup, kMain, kMovies };
const char* const kMovieNames[] = {"", "press-any-key screen", "save list", "autosave notification", "main menu"};
struct Seen {
    void* root = nullptr;
    uint64_t frame = 0;
    uint64_t draws = 0;
    bool ever = false;
};
Seen g_seen[kMovies];
struct Known {
    void* root = nullptr;
    Movie movie = kNone;
    uint64_t checked = 0;
};
Known g_known[8];
int g_knownNext = 0;

std::mutex g_tlMutex;
Timeline g_tl;  // under g_tlMutex; written on the game thread only
bool g_finished = false;  // in gameplay after the main menu: nothing more to do this session

double Now() { return loadtimes::SinceStart(); }

void SetTime(double Timeline::*field, double now) {
    std::lock_guard lock(g_tlMutex);
    if (g_tl.*field < 0) g_tl.*field = now;
}

bool SkipActive() {
    tl::Skip s = g_skip.load();
    return s == tl::Skip::Armed || s == tl::Skip::KeySent || s == tl::Skip::Picked || s == tl::Skip::ContinueSent;
}

void SetSkip(tl::Skip s, double now) {
    g_skip = s;
    g_skipStepAt = now;
}

void StopSkip(const std::string& why) {
    g_skip = tl::Skip::Stopped;
    logger::Info("SkipTitle: stopped: {}", why);
}

int ActiveSlot() {
    __try {
        return g_activeSlot ? g_activeSlot(nullptr) : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// The save manager lists a save in `slot` (+0x78 + slot * 0x30 == 1).
bool SlotHasSave(int slot) {
    __try {
        auto* m = g_saveMgrRef ? static_cast<const uint8_t*>(*g_saveMgrRef) : nullptr;
        return m && slot >= 0 && slot < 8 && m[0x78 + slot * 0x30] == 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- Save.loadGame (after the save list's pick and the autosave notification): timing only
void __fastcall LoadGameDetour(void* mgr, int slot) {
    if (!g_finished && GetCurrentThreadId() == g_gameThread.load()) {
        double now = Now();
        SetTime(&Timeline::picked, now);
        loadtimes::SetTitleLoad(true);
        logger::Info("Title: save slot {} asked to load {:.2f} s after launch", slot, now);
    }
    g_loadGameHook.call<void>(mgr, slot);
    ::menu::native::NoteSaveLoad();
}

// The press-any-key screen's exit reached the game (the key press, after the button's animation).
bool OnExternal(void*, const char* method, gfx::Value* args, unsigned n) {
    if (g_finished || !method || n < 2 || std::strcmp(method, "A") != 0) return false;
    const char* target = args[0].Str();
    const char* fn = args[1].Str();
    if (!target || !fn || std::strcmp(target, "parent") != 0 || std::strcmp(fn, "onStartMenuExit") != 0) return false;
    // Skip title sent the exit: a key the player pressed as well doesn't exit twice.
    bool again = g_tl.keyPressed >= 0;
    SetTime(&Timeline::keyPressed, Now());
    return SkipActive() && again && !g_seen[kList].ever;
}

// ---- movies
// By the movie's file name (_root._url, %-escaped: "startmenu%5fgamedata"); by its own clips if it has no URL.
Movie Identify(void* root) {
    std::string url;
    if (gfx::GetString(root, "_root._url", url) && !url.empty()) {
        switch (tl::ScreenOfUrl(textscroll::UrlKey(url))) {
            case tl::Screen::PressAnyKey: return kStart;
            case tl::Screen::SaveList: return kList;
            case tl::Screen::AutosavePopup: return kPopup;
            case tl::Screen::MainMenu: return kMain;
            case tl::Screen::None: return kNone;
        }
    }
    double v = 0;
    if (gfx::GetNumber(root, "_root.BtnStart_mc.button_mc._visible", v)) return kStart;
    if (gfx::GetNumber(root, "_root.m_PageMC.m_RegionPreviewMC._visible", v)) return kList;
    if (gfx::GetNumber(root, "_root.g_MainMenuDataProvider.length", v)) return kMain;
    return kNone;
}

Movie Lookup(void* root, uint64_t frame) {
    for (auto& k : g_known)
        if (k.root == root && frame - k.checked < 10) return k.movie;  // a freed root may come back as another movie
    Movie m = Identify(root);
    for (auto& k : g_known)
        if (k.root == root) {
            k.movie = m;
            k.checked = frame;
            return m;
        }
    g_known[g_knownNext] = {root, m, frame};
    g_knownNext = (g_knownNext + 1) % 8;
    return m;
}

// The save list's window in front (gamestate's window name), for when its movie isn't recognised.
bool SaveListWindow() {
    const char* w = gamestate::ActiveWindowName();
    return w && std::strstr(w, "startmenu_gamedata") != nullptr;
}

// ---- skip title
bool IsObject(const gfx::Value& v) {
    unsigned t = v.type & 0x8F;
    return t >= 8 && t <= 11;
}

// item = list.dataProvider.requestItemAt(index), kept as _root.<name>. False if there is no such item.
bool KeepItem(void* root, const std::string& list, int index, const char* name) {
    gfx::Value idx = gfx::Value::Number(index), item;
    bool ok = gfx::InvokeResult(root, (list + ".dataProvider.requestItemAt").c_str(), &idx, 1, item) &&
              IsObject(item) && gfx::SetValue(root, (std::string("_root.") + name).c_str(), item);
    gfx::ReleaseValue(item);
    return ok;
}

bool Flag(void* root, const char* path) {
    double v = 0;
    return gfx::GetNumber(root, path, v) && v != 0;
}

// fn({<member>: <clip>}): an event object made as an empty clip (the movies' handlers only read its members).
bool CallWithEvent(void* root, const char* fn, const char* eventName, double depth, const char* member,
                   const char* clipPath) {
    gfx::Call(root, "_root.createEmptyMovieClip", {gfx::Value::String(eventName), gfx::Value::Number(depth)});
    std::string event = std::string("_root.") + eventName;
    gfx::Value clip, evt;
    bool ok = gfx::GetValue(root, clipPath, clip) && IsObject(clip) &&
              gfx::SetValue(root, (event + "." + member).c_str(), clip) && gfx::GetValue(root, event.c_str(), evt) &&
              IsObject(evt);
    gfx::ReleaseValue(clip);
    if (ok) ok = gfx::Invoke(root, fn, &evt, 1);
    gfx::ReleaseValue(evt);
    return ok;
}

void SkipStep(Movie m, void* root, double now) {
    tl::Skip step = g_skip.load();
    if (m == kStart && step == tl::Skip::Armed && g_seen[kStart].draws >= 3) {
        int slot = ActiveSlot();
        bool listed = SlotHasSave(slot);
        if (!listed && now - g_tl.pressAnyKey < tl::kSkipSaveWait) return;
        if (!listed)
            logger::Info("SkipTitle: no save listed for slot {} yet (the saves may be read after the key); going on, "
                         "the save list decides",
                         slot);
        logger::Info("SkipTitle: pressing a key at the press-any-key screen ({:.2f} s after launch; hold Shift or Esc "
                     "while the game starts for the title screen)",
                     now);
        SetSkip(tl::Skip::KeySent, now);
        gfx::Call(root, "_root.onExit");
        return;
    }
    if (m == kList && step == tl::Skip::KeySent && g_seen[kList].draws >= 3) {
        // DS2Fix's startup first (at most 15 s on the save list).
        double hooks = g_hooksDone.load(), settle = g_settle.load();
        if ((hooks < 0 || now < hooks + settle) && now - g_tl.saveList < 15) {
            if (!g_settleLogged) {
                g_settleLogged = true;
                logger::Info("SkipTitle: at the save list {:.2f} s after launch; picking the save {:g} s after DS2Fix's "
                             "startup is over ({})",
                             now, settle, hooks < 0 ? "not yet" : std::format("at {:.2f} s", hooks));
            }
            return;
        }
        const std::string list = "_root.m_PageMC.m_List";
        double len = 0;
        if (!gfx::GetNumber(root, (list + ".dataProvider.length").c_str(), len) || len < 1) return;
        int slot = ActiveSlot();
        if (slot < 0 || slot >= static_cast<int>(len)) slot = 0;
        tl::SaveRow row;
        row.exists = KeepItem(root, list, slot, "ds2fixRow");
        if (row.exists) {
            row.empty = Flag(root, "_root.ds2fixRow.empty");
            row.corrupted = Flag(root, "_root.ds2fixRow.corrupted");
            row.recovered = Flag(root, "_root.ds2fixRow.recoveredSave");
            row.dlcRestricted = Flag(root, "_root.ds2fixRow.dlcRestricted");
            row.downloadRestricted = Flag(root, "_root.ds2fixRow.downloadRestricted");
        }
        if (std::string problem = tl::RowProblem(row); !problem.empty()) {
            StopSkip(std::format("save slot {}: {}; the save list is yours", slot, problem));
            return;
        }
        gfx::SetNumber(root, (list + ".selectedIndex").c_str(), slot);
        double selected = -1;
        if (!gfx::GetNumber(root, (list + ".selectedIndex").c_str(), selected) || static_cast<int>(selected) != slot) {
            StopSkip(std::format("could not select save slot {} in the save list (it shows row {:.0f})", slot,
                                 selected));
            return;
        }
        logger::Info("SkipTitle: picking save slot {} (the last one played)", slot);
        SetSkip(tl::Skip::Picked, now);
        gfx::Call(root, "_root.activateSelectedGame");
        return;
    }
    if (m == kPopup && step == tl::Skip::Picked && !g_popupAccepted) {
        // Set up: OnPageLoop ran (g_AllowSound) and the game showed its Accept button; or 1 s after it appeared.
        bool ready = Flag(root, "_root.g_AllowSound") && Flag(root, "_root.m_PageMC.m_Button1._visible");
        if (!ready && now - g_tl.popup < 1.0) return;
        if (!Flag(root, "_root.m_PageMC.m_Button1._visible")) {
            StopSkip("the autosave notification shows no Accept button; it is yours");
            return;
        }
        g_popupAccepted = true;
        SetSkip(tl::Skip::Picked, now);  // the next screen's wait starts here
        bool ok = CallWithEvent(root, "_root.OnButtonClick", "ds2fixAccept", 16011, "target", "_root.m_PageMC.m_Button1");
        logger::Info("SkipTitle: accepting the autosave notification{}", ok ? "" : " (call FAILED)");
        return;
    }
    if (m == kMain && step == tl::Skip::Picked) {
        // Set up: OnPageLoop ran (g_CurrentMenu "Main") and the menu's intro stopped (m_PageMC frame 13); or 2 s.
        std::string current;
        double frame = 0;
        bool ready = gfx::GetString(root, "_root.g_CurrentMenu", current) && current == "Main" &&
                     gfx::GetNumber(root, "_root.m_PageMC._currentframe", frame) && frame >= 13;
        if (!ready && now - g_tl.mainMenu < 2.0) return;
        const std::string list = "_root.m_PageMC.m_MainMenu.m_Menu.m_List";
        std::string action;
        if (!KeepItem(root, list, 0, "ds2fixFirstRow") || !gfx::GetString(root, "_root.ds2fixFirstRow.action", action) ||
            !tl::IsContinueAction(action)) {
            StopSkip(std::format("the main menu's first row is not Continue ('{}'); the main menu is yours", action));
            return;
        }
        gfx::SetNumber(root, (list + ".selectedIndex").c_str(), 0);
        logger::Info("SkipTitle: choosing Continue ({:.2f} s after launch)", now);
        SetSkip(tl::Skip::ContinueSent, now);
        // The click handler takes the focused list's selected row, else the event's item: give it both.
        if (!CallWithEvent(root, "_root.OnMenuListItemClick", "ds2fixClick", 16010, "item", "_root.ds2fixFirstRow"))
            gfx::Call(root, "_root.OnMenuListItemClick");
    }
}

void OnDraw(void* root) {
    if (g_finished || !root || GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    uint64_t frame = framelimiter::Frame();
    Movie m = Lookup(root, frame);
    if (m == kNone) return;
    double now = Now();
    Seen& s = g_seen[m];
    s.root = root;
    if (s.frame != frame || !s.ever) ++s.draws;
    s.frame = frame;
    if (!s.ever) {
        s.ever = true;
        double Timeline::*field = m == kStart  ? &Timeline::pressAnyKey
                                  : m == kList ? &Timeline::saveList
                                  : m == kPopup ? &Timeline::popup
                                                : &Timeline::mainMenu;
        SetTime(field, now);
        if (m == kStart) loadtimes::NoteTitleScreen();
        if (m == kMain) loadtimes::SetTitleLoad(false);
        if (m == kMain && g_tl.picked >= 0)
            logger::Info("Title: main menu shown {:.2f} s after launch, {:.2f} s after the save was asked to load", now,
                         now - g_tl.picked);
        else
            logger::Info("Title: {} shown {:.2f} s after launch", kMovieNames[m], now);
    }
    if (SkipActive()) SkipStep(m, root, now);
}

void LogSummary() {
    Timeline t = GetTimeline();
    auto at = [](double v) { return v < 0 ? std::string("-") : std::format("{:.2f} s", v); };
    logger::Info("Title: in gameplay {:.2f} s after launch | press-any-key {}, key {}, save list {}, DS2Fix hooks in "
                 "{}, autosave notification {}, load asked {}, main menu {} ({} after the load was asked), gameplay {} "
                 "({} after the key)",
                 t.gameplay, at(t.pressAnyKey), at(t.keyPressed), at(t.saveList), at(t.hooksDone), at(t.popup),
                 at(t.picked),
                 at(t.mainMenu), t.picked >= 0 && t.mainMenu >= 0 ? at(t.mainMenu - t.picked) : std::string("-"),
                 at(t.gameplay), t.keyPressed >= 0 ? at(t.gameplay - t.keyPressed) : std::string("-"));
}

void OnTick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    if (g_finished) return;
    double now = Now();
    if (SaveListWindow() && g_tl.saveList < 0) {
        SetTime(&Timeline::saveList, now);
        logger::Info("Title: save list in front {:.2f} s after launch (window; its movie not recognised yet)", now);
    }

    tl::Skip skip = g_skip.load();
    if (tl::SkipCancels(skip, input::KeyDown(VK_SHIFT), input::KeyDown(VK_ESCAPE))) {
        StopSkip(skip == tl::Skip::Armed ? "Shift / Esc held while the game started: the title screen is yours"
                                         : "Shift / Esc pressed: the title is yours from here");
    } else if ((skip == tl::Skip::KeySent || skip == tl::Skip::Picked || skip == tl::Skip::ContinueSent) &&
               now - g_skipStepAt > tl::kSkipStepTimeout) {
        StopSkip(std::format("no next screen within {:.0f} s ({})", tl::kSkipStepTimeout, tl::SkipName(skip)));
    }

    if (double hooks = g_hooksDone.load(); hooks >= 0 && g_tl.hooksDone < 0) SetTime(&Timeline::hooksDone, hooks);
    // The title load is over at the main menu (also if that was missed: 120 s after the request).
    if (g_tl.picked >= 0 && (g_seen[kMain].ever || now - g_tl.picked > 120)) loadtimes::SetTitleLoad(false);
    if (g_seen[kMain].ever && gamestate::InGameplay()) {
        SetTime(&Timeline::gameplay, now);
        g_finished = true;
        if (g_skip.load() == tl::Skip::ContinueSent) {
            g_skip = tl::Skip::Done;
            logger::Info("SkipTitle: in gameplay {:.2f} s after launch", now);
        }
        LogSummary();
    }
}
}  // namespace

bool SkipTitleSetting() { return config::GetBool(L"IntroVideos", L"SkipTitle", false); }
void SetTestSkip(int on) {
    g_testSkip = on ? 1 : 0;
    tl::Skip s = g_skip.load();
    if (s == tl::Skip::Off || s == tl::Skip::Armed) g_skip = on ? tl::Skip::Armed : tl::Skip::Off;
}
std::string SkipState() { return tl::SkipName(g_skip.load()); }
void SetTestSettle(double seconds) { g_settle = seconds < 0 ? 0 : seconds; }
void NoteHooksDone() { g_hooksDone = Now(); }

Timeline GetTimeline() {
    std::lock_guard lock(g_tlMutex);
    return g_tl;
}

void Install() {
    int testSkip = g_testSkip.load();
    if (testSkip >= 0 ? testSkip != 0 : SkipTitleSetting()) g_skip = tl::Skip::Armed;
    // Never menu::native's hooked loadContinueGame pattern again: it no longer matches once hooked.
    g_activeSlot = reinterpret_cast<ActiveSlot_t>(menu::native::ActiveSaveSlotFunction());
    if (uintptr_t ref = memory::Resolve(patches::kSaveManagerRef))
        g_saveMgrRef = reinterpret_cast<void**>(memory::RelTarget(ref, 3, 7));
    if (uintptr_t at = memory::Resolve(patches::kTitleLoadGame))
        hooks::Inline(g_loadGameHook, reinterpret_cast<void*>(at), reinterpret_cast<void*>(&LoadGameDetour));
    bool gfxOk = gfx::Install() && gfx::InstallExternal();
    if (gfxOk) gfx::AddExternalFilter(&OnExternal);
    // The screens are followed (log timeline, probe) even when skip title can't run.
    hud::AddDrawListener(&OnDraw);
    framelimiter::AddTickListener(&OnTick);
    bool found = g_activeSlot && g_saveMgrRef;
    if ((!gfxOk || !found) && g_skip.load() == tl::Skip::Armed) g_skip = tl::Skip::Off;
    logger::Info("Title: installed (skip title {}; load request timing {}{}{})",
                 g_skip.load() == tl::Skip::Armed ? "on ([IntroVideos] SkipTitle)" : "off",
                 g_loadGameHook ? "on" : "NOT available", gfxOk ? "" : "; movie calls NOT hooked",
                 found ? "" : std::format("; game functions NOT found: active slot {}, save manager {}",
                                          g_activeSlot ? "ok" : "missing", g_saveMgrRef ? "ok" : "missing"));
}
}  // namespace fixes::title
