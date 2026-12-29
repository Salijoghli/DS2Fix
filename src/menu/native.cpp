// "Mod Settings" entries in the game's own pause menu and title menu. Choosing one opens the game's own Options screen
// as the Mod Settings page (menu/modpage.cpp): DS2Fix hands the game its own Options choice and the page takes over
// the Options movie as it opens. Without an Options row in the menu (pause menu test modes) the F2 menu opens on top
// instead; closing that (Esc, F2, pad B) returns to the pause menu.
//
// The pause menu is the script class PauseMenu (window ui_core/pausemenu in media/scripts.obsp). It shows its buttons
// through the generic list dialog ui_core/genericselection (movie ui_GenericSelection, script class
// GenericSelection): it sets the dialog's TitleText ("$UI.Paused"), ButtonText[] ("$UI.PauseMenu.Resume", "...Save",
// "...Options", "$UI.CombatMove.Header.Remappable" = Key Bindings, "$UI.PauseMenu.Quit"; some are left out in
// dialogue, cinematics or when saving is disabled) and DefaultButton, then calls initFlash, which invokes into the
// movie: Callback_SetTitleText(text), Callback_SetButtonCount(n), Callback_SetButtonText(i, text) for each button,
// Callback_SetDefaultButton(i), Callback_ShowDialog(). The movie reports the choice with
// ExternalInterface.call("A", "parent", "returnSelection", index) ("onSelectionChanged" on highlight, "returnCancel"
// on Back), which the script turns into WindowManager.dialogResult(index) -> PauseMenu.setDialogResults, compared
// with the indices it gave each button.
//
// DS2Fix watches those calls. When ShowDialog arrives for a list that holds the Quit button, it sends the list again
// with "Mod Settings" inserted before Quit (and Restart after Resume, see below), and maps the movie's indices back to
// the game's on the way out (g_rows), so the game never sees the extra rows. Choosing it reaches the game as its Options row (after modpage::Request). The F2
// fallback swallows the choice instead; the movie expects the dialog to close after a choice, so the chosen row is
// left in its pressed / "release" look, and DS2Fix selects it again so it shows the normal highlight.
//
// The movie has five row clips (m_Renderer1..5 next to the list m_List in _root.m_PageMC); a CLIK list with more
// items than rows scrolls. So all rows stay visible, DS2Fix duplicates the last row clip one row lower and registers
// it with the list (setUpRenderer + renderers.push, then a redraw). If that fails the list still works, scrolling.
// The dialog's frame (one bitmap, 658 x 386 px, unnamed clip at depth 3 of m_PageMC) is then fitted to the row count
// (width, x and top edge kept, the bottom edge moved) without scaling it: see FitFrame. Every row clip is placed at its
// own height from the first row (LayoutRows): 37.25 px apart as in the SWF while the frame ends above kMaxFrameBottom
// (eight rows end at y 584 of the 720 px stage), closer together beyond that, so no row ever ends below the frame.
//
// "Restart from checkpoint" is the second row, right after Resume (2026-11-29). It reloads the active save slot (the last checkpoint
// autosave, or a later manual save) the way the game's own "Load Last Save" script module (base/loadlastsave, event
// LoadAutosave, used by level scripts) does, without the main menu and without saving:
//   Save.loadContinueGame()                        native 0x1402B1374 (patch restart.loadContinueGame): queues a load
//                                                  of the active slot, false if there is none or a load is under way
//   WindowManager.setWindow("ui_core/loadingscreen")   clears the window stack and the overlay (the pause menu and its
//                                                  dialog close, the game unpauses) and shows the loading screen
//   WindowManager.setUITransition("ui_hud/hud", "Hud", 3)   back to the HUD (UI category Hud) once loaded
// The game's in-game Load Game (genericpopup) does the same: clearOverlayWindow, Save.scriptLoadGame(slot, 0) (the
// same request as loadContinueGame: +0x1E8 slot, +0x1EC mode 0), setWindow("ui_core/loadingscreen"),
// setUITransition("ui_hud/hud", "Hud", 3), Sound.stopMenuMusic(); DS2Fix mirrors it (loadContinueGame first, as it
// checks the slot). Every setUITransition in the scripts passes all three arguments.
// The main menu's Continue and the in-game Load Game (Save.scriptLoadGame(slot, 0)) queue the same kind of load and
// show the same loading screen window. The frame limiter's "loading" state (the map loader's request) does not come up
// for save loads (not for the main menu's load either), so the reload is followed through the save manager, the game
// state, the player object and the window in front instead (ReloadWatch, logged as "load state" lines).
// DS2Fix makes these script calls through the game's own ExternalInterface handler ("A" with a global script object
// as target, as movies call "Sound" or "Game"; gfx::CallGame), borrowing the movie call that confirmed. The main
// menu's Continue (LoadingScreen_LoadGame.onInit) calls the same Save.loadContinueGame.
// Choosing the row asks first with the game's own Quit confirmation (ui_core/genericpopup, Yes / No): DS2Fix hands
// the game a Quit choice, so PauseMenu.confirmQuit opens its popup, and retitles that popup's texts. Yes (the popup's
// "returnTrue") is kept from the game, which would quit, and runs the reload; No / Back go to the game, which shows
// the pause menu again (with the Restart row highlighted). The row is left out when the game offers only Resume and
// Quit (cutscene / dialogue), during a loading screen and when there is no player (main menu).
//
// "Photo mode" comes right after Restart, under the same conditions plus photomode::Available() (gameplay camera
// rendered). Choosing it hands the game its Resume row and starts photo mode (menu/photomode.cpp), which opens the
// pause menu again when it ends.
//
// The title menu (movie ui_dlc/DLC_MainMenu, docs/development.md, The title menu entry) builds its rows in ActionScript:
// OnPageStart pushes {label, action} objects into _root.g_MainMenuDataProvider (Continue, Options, Credits,
// Additional Campaigns, Exit to Desktop) and gives it to the list m_PageMC.m_MainMenu.m_Menu.m_List; a click sends
// "A parent handleMenuAction (action)". At the movie's first "A parent getDLCStatus" (OnPageLoop, the list is filled)
// DS2Fix adds a row before Exit to Desktop. Its item is an empty movie clip with label "Mod Settings" and action
// "ds2fix_settings" (any object with those two members works, and createEmptyMovieClip makes one without a way to
// create plain objects from C++). The list has five row clips (m_Item1..5), so a sixth is duplicated as in the pause
// menu. handleMenuAction "ds2fix_settings" is kept from the game, which gets handleMenuAction "options" instead.
// The row is added at the movie's first draw once OnPageStart filled the list (the menus are still hidden then; the
// getDLCStatus call is the fallback), so the menus and the logo are moved before they are ever seen.
//
// Lists open without their rows changing in the first frames (see "No row flicker as a list opens" below): rows are
// hidden until the game has set the list up and drawn at once after ShowDialog, not at the movie's next Advance.

#include "menu/native.h"
#include <utility>

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <format>
#include <fstream>
#include <initializer_list>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "buildcheck.h"
#include "inlinehook.h"

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/levelscaling.h"
#include "fixes/loadtimes.h"
#include "fixes/rematch.h"
#include "fixes/renderer.h"
#include "fixes/runsummary.h"
#include "gfx.h"
#include "gfxdraw.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "menucloselogic.h"
#include "menu/menu.h"
#include "menu/menuclose.h"
#include "menu/modpage.h"
#include "menu/photomode.h"
#include "patches.h"
#include "pauserowslogic.h"
#include "d3d9hook.h"
#include "popuplogic.h"
#include "probeskiplogic.h"
#include "rematchlogic.h"
#include "timing.h"

namespace menu::native {
namespace {
constexpr const char* kLabel = "Mod Settings";
// During a boss rematch the row gives it up: the same reload, with other words.
const char* RestartLabel() { return fixes::rematch::Active() ? "Give up the rematch" : "Restart from checkpoint"; }
constexpr const char* kPhotoLabel = "Photo mode";
const char* RestartTitle() { return RestartLabel(); }
const char* RestartDesc() { return fixes::rematch::Active() ? "Give up this fight and go back to your last save?" : "Reload the last checkpoint? Progress since then will be lost."; }
constexpr const char* kQuitText = "$UI.PauseMenu.Quit";
constexpr const char* kOptionsText = "$UI.PauseMenu.Options";
constexpr const char* kTitleAction = "ds2fix_settings";  // the title menu row's action
constexpr const char* kQuitHeader = "$UI.QuitGame.Header";  // the game's Quit confirmation (genericpopup) texts
constexpr const char* kQuitDesc = "$UI.QuitGame.Confirmation";
// Row clips the list gets at most (the vanilla five, Mod Settings, Restart and Photo mode); FitFrame sizes the frame
// for any count.
constexpr int kMaxRows = 8;

struct Dialog {
    void* root = nullptr;
    std::string title;
    std::vector<std::string> texts;
    int def = -1;
};
Dialog g_dlg;                 // the list the game last set up in a genericselection movie (game thread)
void* g_pauseRoot = nullptr;  // the pause menu movie while it shows our entry (an address: see PauseMarked)
// Set inside the pause movie with DS2Fix's rows: the opening is told by it, not by g_pauseRoot's address
// (pauserowslogic.h).
constexpr const char* kPauseMark = "_root.ds2fixPauseRows";
bool PauseMarked(void* root) {
    double v = 0;
    return gfx::GetNumber(root, kPauseMark, v) && v != 0;
}
// The pause list as the movie shows it: per row the game's index, or one of ours. Empty while it isn't our list.
constexpr int kRowMod = -1, kRowRestart = -2, kRowPhoto = -3;
std::atomic<bool> g_photoShown{false};  // the last pause menu offered Photo mode (phototest)
bool g_lateRows = false;  // the shown pause list got DS2Fix's rows at a later draw, not at ShowDialog (pausetest)
bool g_addingLate = false;  // PauseRowsLate is setting the list up
std::vector<int> g_rows;
int g_quitIndex = -1;         // the game's index of its Quit row
bool g_confirm = false;       // the game's Quit confirmation is up, asking for our Restart row
void* g_popupRoot = nullptr;  // that confirmation's movie (genericpopup), once seen
bool g_backFromConfirm = false;  // No / Back in it: highlight the Restart row when the pause menu comes back
bool g_testRestart = false;   // test mode "restart": Restart row and Yes are preselected
std::atomic<bool> g_choosePhoto{false};  // test probe (phototest): choose the Photo mode row at the next draw
std::atomic<bool> g_chooseMod{false};    // test probe (camedtest): choose the Mod Settings row at the next draw
std::atomic<uint32_t> g_selDrawn{0}, g_selShown{0};  // test probe (camedtest): list draws, those with the list visible
std::atomic<bool> g_armRestart{false};  // test probes (ArmTestRestart): "restart" for the next pause menu
bool g_testModSettings = false;  // test mode "modsettings": Mod Settings row preselected (pause and title menu)
bool g_testQuit = false;         // test mode "quit": Quit Game preselected, No preselected in the game's popups
bool g_titleTestDone = false;    // the title menu row was preselected once
bool g_quiet = false;         // our own selection changes: don't report them to the game
void* g_fittedRoot = nullptr; // the movie whose frame we resized
std::wstring g_testFlag;      // test mode (developer): the flag file DS2Fix_pausetest, read at every pause menu
std::atomic<DWORD> g_gameThread{0};  // set by OnTick; the draw listener only works on this thread
void (*g_shownListener)(void* root, int rows) = nullptr;  // pausetest probe

// The frame clip as placed by the movie once its intro zoom ends (frame 11 of m_PageMC): left edge x, bottom edge y
// (the bitmap's registration point is its bottom-left corner), size. Rows: m_Renderer1 at y 256, 37.25 px apart.
constexpr double kFrameX = 299, kFrameBottom = 501, kFrameW = 657.95, kFrameH = 386;
constexpr double kRowStep = 37.25;
// Gap above the first row: the title text field (y 177, 48 px tall) ends at 225, Resume starts at 256.
constexpr double kTitleBottom = 177 + 48, kFirstRowY = 256;
constexpr double kTopGap = kFirstRowY - kTitleBottom;  // 31 px
// The frame art's bottom border inside the bitmap's edge. Estimated from the in-game screenshot of the first version
// (66.75 px from the last row to the bitmap edge looked like a ~56 px empty band).
constexpr double kBottomBorder = 11;
// From the end of the last row to the bitmap's bottom edge. The same gap as above the first row (42) still looked
// too tall under Quit Game (the row box ends below the text), so 12 px less (2026-11-28).
constexpr double kBottomMargin = kTopGap + kBottomBorder - 12;
// Where the frame's two pieces meet (see FitFrame): in the row area, below the title band and the first row, and high
// enough that with three rows (bottom piece 103 px up) the bottom piece still starts above its border art.
constexpr double kSeamY = 300;
// The lowest the frame's bottom edge goes (stage 1280 x 720): more rows than fit above it are moved closer together.
constexpr double kMaxFrameBottom = 610;
std::atomic<int> g_testDrop{0};  // test probe (pausetest): next pause menu without Photo (1) or Restart and Photo (2)
double g_frameBottom = 0, g_rowStep = 0, g_seam = 0;  // the pause menu's last layout (FitFrame), for the probe

const char* FnName(const char* path) { return std::strncmp(path, "_root.", 6) == 0 ? path + 6 : path; }

int ArgInt(const gfx::Value* a, unsigned n, unsigned i, int def = -1) {
    double d;
    return i < n && a[i].Num(d) ? static_cast<int>(d) : def;
}

std::string ArgStr(const gfx::Value* a, unsigned n, unsigned i) {
    const char* s = i < n ? a[i].Str() : nullptr;
    return s ? s : "";
}

void SetNum(gfx::Value& v, int i) {
    if ((v.type & 0x8F) == 5) v.n = i;
    else v.i = i;
}

int ToMovie(int gameIndex) {
    for (int i = 0; i < static_cast<int>(g_rows.size()); ++i)
        if (g_rows[i] == gameIndex) return i;
    return gameIndex;
}

int MovieRow(int code) {  // the movie's row of one of ours (kRowMod / kRowRestart), -1 if it isn't there
    for (int i = 0; i < static_cast<int>(g_rows.size()); ++i)
        if (g_rows[i] == code) return i;
    return -1;
}

// The game's index for a movie row; our rows report the next game row (Quit after Mod Settings, Save after Restart),
// so the game plays its cursor sound when they are highlighted.
int ToGame(int movieRow) {
    for (int i = std::max(0, movieRow); i < static_cast<int>(g_rows.size()); ++i)
        if (g_rows[i] >= 0) return g_rows[i];
    return g_quitIndex;
}

int GameIndexOf(const char* text) {  // the game's index of its row with `text`, -1 if it isn't there
    for (int j = 0; j < static_cast<int>(g_dlg.texts.size()); ++j)
        if (g_dlg.texts[j] == text) return j;
    return -1;
}

// What movie row i does when chosen: its code (the game's index or one of ours) and the index the game is handed
// (Mod Settings: Options, -1 without one: the F2 menu; Photo mode: Resume; Restart: Quit, whose confirmation becomes
// the Restart one). OnExternal and the pausetest probe both go through this.
struct Choice {
    int code = 0, game = -1;
};
Choice Resolve(int i) {
    bool in = i >= 0 && i < static_cast<int>(g_rows.size());
    int code = in ? g_rows[i] : i;
    if (code == kRowMod) return {code, GameIndexOf(kOptionsText)};
    if (code == kRowPhoto) return {code, GameIndexOf("$UI.PauseMenu.Resume")};
    if (code == kRowRestart) return {code, g_quitIndex};
    return {code, code >= 0 && in ? code : ToGame(i)};
}

void Call(void* root, const char* fn, std::initializer_list<gfx::Value> args) {
    gfx::Invoke(root, fn, args.size() ? args.begin() : nullptr, static_cast<unsigned>(args.size()));
}

void SetText(void* root, int i, const char* text) {
    Call(root, "_root.Callback_SetButtonText", {gfx::Value::Number(i), gfx::Value::String(text)});
}

// ---- Restart from checkpoint ----
using GetPlayer_t = void*(__fastcall*)(void*);
using GetPos_t = float*(__fastcall*)(void*, float*);
GetPlayer_t g_getPlayer = nullptr;  // the game's getPlayer (patch cheats.getPlayer)
SafetyHookInline g_loadHook;        // Save.loadContinueGame
std::atomic<unsigned> g_saveLoads{0};
void* g_scriptMovie = nullptr;  // Script goes through this movie instead of the one whose call is being answered
int g_loadResult = -1;              // its last result while we watch: -1 not seen, 0 refused, 1 queued

// The player's position (vtbl +0x70, Actor position getter; as an in-game check). False if there is no player.
bool PlayerPos(float out[3]) {
    __try {
        void* p = g_getPlayer ? g_getPlayer(nullptr) : nullptr;
        if (!p) return false;
        auto fn = reinterpret_cast<GetPos_t>((*reinterpret_cast<void***>(p))[0x70 / 8]);
        float buf[4]{};
        const float* r = fn(p, buf);
        if (!r) return false;
        std::memcpy(out, r, 3 * sizeof(float));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool HavePlayer() {
    __try {
        return g_getPlayer && g_getPlayer(nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::string PosText() {
    float p[3];
    if (!PlayerPos(p)) return "none";
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.2f, %.2f, %.2f", p[0], p[1], p[2]);
    return buf;
}

void* g_saveMgr = nullptr;  // the save manager (static object; `this` of loadContinueGame)
uintptr_t g_activeSlotFn = 0;  // getActiveSaveSlot (the call at +9 of loadContinueGame), for fixes/title
void** g_game = nullptr;    // the game object global (getPlayer's `mov rcx, [rip+X]`)
void** g_saveIo = nullptr;  // the save I/O object global (patch restart.saveIoRef)

bool __fastcall LoadContinueDetour(void* save) {
    bool ok = g_loadHook.call<bool>(save);
    g_saveMgr = save;
    g_loadResult = ok ? 1 : 0;
    if (ok) ++g_saveLoads;
    if (ok) fixes::loadtimes::NoteTrigger("checkpoint reload (death or the game's Load Last Save)");
    int slot = -1;
    if (ok) slot = *reinterpret_cast<const int*>(static_cast<const char*>(save) + 0x1E8);
    logger::Info("Save.loadContinueGame (save manager {}): {}", save,
                 ok ? std::format("load of save slot {} queued", slot)
                    : std::string("refused (no save in the active slot, or a load is under way)"));
    return ok;
}

// What a reload goes through, read each frame while it runs. The save manager's update (0x1402B2070) takes the queued
// request (+0x1E8 slot, +0x1EC mode) once the save I/O object is idle (+0x18 == 0): it reads the slot (+0x1E4 = 2),
// then posts a "load save" game state to the game object (0x1409E3F60: game +0x10 pending, +0x1A1 switch flag), which
// Game::Tick switches to (game +0x08 = current state); the level loads and a new player object appears.
struct LoadState {
    bool save = false, game = false;
    int busy = -1, state = -1, slot = 0, mode = 0, io = -1, switching = -1;
    void *current = nullptr, *pending = nullptr, *player = nullptr;
    bool operator==(const LoadState&) const = default;
};

LoadState ReadLoadState() {
    LoadState r;
    __try {
        if (auto* m = static_cast<const uint8_t*>(g_saveMgr)) {
            r.busy = m[0x4D];
            r.state = m[0x1E4];
            r.slot = *reinterpret_cast<const int*>(m + 0x1E8);
            r.mode = *reinterpret_cast<const int*>(m + 0x1EC);
            r.save = true;
        }
        if (g_saveIo && *g_saveIo) r.io = *reinterpret_cast<const int*>(static_cast<const char*>(*g_saveIo) + 0x18);
        if (g_game && *g_game) {
            auto* g = static_cast<const uint8_t*>(*g_game);
            r.current = *reinterpret_cast<void* const*>(g + 0x08);
            r.pending = *reinterpret_cast<void* const*>(g + 0x10);
            r.switching = g[0x1A1];
            r.game = true;
        }
        r.player = g_getPlayer ? g_getPlayer(nullptr) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return r;
}

void* Vtbl(void* obj) {
    __try {
        return obj ? *static_cast<void**>(obj) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// After a restart: logs the load state machine and the return to gameplay (game thread, every frame).
struct ReloadWatch {
    bool on = false;
    LARGE_INTEGER start{};
    LoadState first, last;
    int lines = 0;
    bool taken = false, switched = false, loadingWindow = false, newPlayer = false, waitNoted = false;
    double loadedAt = 0;
} g_watch;

double Since(const LARGE_INTEGER& t) {
    LARGE_INTEGER now, f;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&f);
    return static_cast<double>(now.QuadPart - t.QuadPart) / f.QuadPart;
}

bool LoadingWindow() {
    const char* w = fixes::gamestate::ActiveWindowName();
    return w && std::strstr(w, "loadingscreen");
}

const char* LimiterState() {
    return fixes::framelimiter::Loading() ? "loading" : fixes::framelimiter::Paused() ? "paused" : "gameplay";
}

void LogLoadState(const char* what, const LoadState& s, double t) {
    const char* window = fixes::gamestate::ActiveWindowName();
    logger::Info("Restart from checkpoint: {} t={:.2f} s | save manager busy={} state={} slot={} mode={} io={} | game "
                 "state {} (vtbl {}) pending {} switch={} | player {} | window '{}' | frame limiter {} | {}",
                 what, t, s.busy, s.state, s.slot, s.mode, s.io, s.current, Vtbl(s.current), s.pending, s.switching,
                 s.player, window ? window : "", LimiterState(), fixes::gamestate::Reason());
}

void OnTick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    if (!g_watch.on) return;
    auto& w = g_watch;
    double t = Since(w.start);
    LoadState s = ReadLoadState();
    if (!(s == w.last) && w.lines < 120) {
        ++w.lines;
        LogLoadState("load state", s, t);
    }
    w.last = s;
    if (!w.taken && s.save && (s.slot != w.first.slot || s.state != w.first.state)) {
        w.taken = true;
        logger::Info("Restart from checkpoint: load request taken by the save manager after {:.1f} s (state {}, "
                     "slot {})", t, s.state, s.slot);
    }
    if (!w.switched && s.game && s.current != w.first.current) {
        w.switched = true;
        logger::Info("Restart from checkpoint: game state switched after {:.1f} s ({} -> {}, vtbl {})", t,
                     w.first.current, s.current, Vtbl(s.current));
    }
    const char* window = fixes::gamestate::ActiveWindowName();
    if (!w.loadingWindow && window && std::strstr(window, "loadingscreen")) {
        w.loadingWindow = true;
        logger::Info("Restart from checkpoint: loading screen window '{}' after {:.1f} s", window, t);
    }
    if (!w.newPlayer && s.player && s.player != w.first.player) {
        w.newPlayer = true;
        w.loadedAt = t;
        logger::Info("Restart from checkpoint: new player object after {:.1f} s (level loaded), player at {}", t,
                     PosText());
    }
    if ((w.switched || w.newPlayer) && s.player && fixes::gamestate::InGameplay()) {
        w.on = false;
        logger::Info("Restart from checkpoint: back in gameplay after {:.1f} s ({}new player object), player at {}", t,
                     w.newPlayer ? "" : "NO ", PosText());
        return;
    }
    if (w.newPlayer && !w.waitNoted && t - w.loadedAt > 10) {
        w.waitNoted = true;
        LogLoadState("level loaded 10 s ago but not in gameplay yet (waiting for a key on the loading screen?)", s,
                     t);
    }
    if (!w.taken && !w.switched && t > 20) {
        w.on = false;
        LogLoadState("FAILED, the save manager did not take the load request within 20 s;", s, t);
    } else if (t > 240) {
        w.on = false;
        LogLoadState("FAILED, not back in gameplay within 240 s;", s, t);
    }
}

// Calls a script function on a global script object through the confirming movie's ExternalInterface call.
// Arguments are strings, or numbers when given as "#<n>"; strings pass for the script's Name parameters, as the movies'
// own calls do.
bool Script(const char* object, const char* fn, std::initializer_list<const char*> args = {}) {
    gfx::Value a[8] = {gfx::Value::String(object), gfx::Value::String(fn)};
    unsigned n = 2;
    std::string text;
    for (const char* arg : args) {
        if (n == 8) break;
        bool num = arg[0] == '#';
        a[n++] = num ? gfx::Value::Number(std::atof(arg + 1)) : gfx::Value::String(arg);
        if (!text.empty()) text += ", ";
        text += num ? std::string(arg + 1) : "\"" + std::string(arg) + "\"";
    }
    bool ok = g_scriptMovie ? gfx::CallGameOn(g_scriptMovie, "A", a, n) : gfx::CallGame("A", a, n);
    logger::Info("Restart from checkpoint: script {}.{}({}){}", object, fn, text,
                 ok ? "" : " NOT called (no movie call to go through)");
    return ok;
}

// Yes in the confirmation: reload the active save slot. False if the game refused (nothing changed then).
bool Restart() {
    logger::Info("Restart from checkpoint: confirmed, player at {}", PosText());
    if (fixes::framelimiter::Loading() || LoadingWindow()) {
        logger::Info("Restart from checkpoint: a loading screen is up, not restarting");
        return false;
    }
    // Death is dying: the game loads the save itself in a moment, and a second load hangs it.
    if (void* p = g_getPlayer ? g_getPlayer(nullptr) : nullptr) {
        const float health = fixes::levelscaling::test::Health(p);
        if (health > -0.5f && health <= 0) {
            logger::Info("Restart from checkpoint: Death is dying, the game loads the save itself");
            return false;
        }
    }
    g_loadResult = -1;
    if (!Script("Save", "loadContinueGame")) return false;
    if (g_loadResult == 0) return false;
    if (g_loadResult < 0)
        logger::Info("Restart from checkpoint: loadContinueGame's result not seen (hook missing); going on, as the "
                     "game's own script does");
    fixes::loadtimes::NoteTrigger("Restart from checkpoint");
    g_watch = ReloadWatch{};
    g_watch.first = ReadLoadState();
    g_watch.last = g_watch.first;
    QueryPerformanceCounter(&g_watch.start);
    LogLoadState("load state", g_watch.first, 0);
    // The rest as the game's in-game Load Game (genericpopup, after Save.scriptLoadGame(slot, 0)) and "Load Last Save"
    // do it. setUITransition takes (window, UI category, mode): with the window alone the loading screen never got its
    // UI category and stayed up (in-game run of 05fe729).
    Script("WindowManager", "clearOverlayWindow");
    Script("WindowManager", "setWindow", {"ui_core/loadingscreen"});
    Script("WindowManager", "setUITransition", {"ui_hud/hud", "Hud", "#3"});
    Script("Sound", "stopMenuMusic");
    g_watch.on = true;
    return true;
}

// Space between rows for `rows` rows: the SWF's, or less where the frame would end below kMaxFrameBottom.
double RowStep(int rows) {
    if (rows <= 1) return kRowStep;
    return std::min(kRowStep, (kMaxFrameBottom - kBottomMargin - kRowStep - kFirstRowY) / (rows - 1));
}

// Every row clip at its place for `rows` rows (the vanilla five stay at their SWF heights while the step is the SWF's).
void LayoutRows(void* root, int rows) {
    double step = RowStep(rows), y = 0;
    for (int i = 1; i <= kMaxRows; ++i) {
        std::string clip = "_root.m_PageMC.m_Renderer" + std::to_string(i) + "._y";
        if (!gfx::GetNumber(root, clip.c_str(), y)) break;
        double want = kFirstRowY + step * (i - 1);
        if (std::fabs(y - want) > 0.01) gfx::SetNumber(root, clip.c_str(), want);
    }
}

// Gives the list at least `want` row clips (up to kMaxRows) by duplicating the last one.
void EnsureRows(void* root, int want) {
    int added = gfx::EnsureListRows(root, "_root.m_PageMC", "m_Renderer", "_root.m_PageMC.m_List", want, kMaxRows);
    if (added < 0) {
        logger::Info("Native menu: pause menu rows not found, the list will scroll");
        return;
    }
    if (added == 0) return;
    double total = 0;
    gfx::GetNumber(root, "_root.m_PageMC.m_List.renderers.length", total);
    logger::Info("Native menu: added {} pause menu row(s), list has {} rows", added, total);
    buildcheck::ToastOnce();  // the title menu was skipped (start in the last save)
    fixes::renderer::NoteMenuShown();
}

// Finds the frame clip (at `timelineDepth` of m_PageMC: 3 in genericselection, 2 in genericpopup) and stores a
// reference in m_PageMC.ds2fixFrame; returns a path to it ("" if not found).
std::string FindFrame(void* root, int timelineDepth = 3) {
    // Timeline depth d is ActionScript depth d - 16384.
    for (double depth : {timelineDepth - 16384.0, static_cast<double>(timelineDepth)}) {
        gfx::Value clip;
        gfx::Value arg = gfx::Value::Number(depth);
        bool ok = gfx::InvokeResult(root, "_root.m_PageMC.getInstanceAtDepth", &arg, 1, clip) &&
                  (clip.type & 0x8F) == 10 && gfx::SetValue(root, "_root.m_PageMC.ds2fixFrame", clip);
        gfx::ReleaseValue(clip);
        if (!ok) continue;
        std::string path = "_root.m_PageMC.ds2fixFrame", name;
        double w = 0, h = 0;
        if (gfx::GetString(root, "_root.m_PageMC.ds2fixFrame._name", name) && !name.empty() &&
            gfx::GetNumber(root, ("_root.m_PageMC." + name + "._height").c_str(), h))
            path = "_root.m_PageMC." + name;
        // The frame is the 658 x 386 bitmap: scaled evenly by the intro zoom, and 0.8 to 1.25 times as tall by us if the
        // movie is reused.
        double ratio = kFrameH / kFrameW;
        if (gfx::GetNumber(root, (path + "._width").c_str(), w) && gfx::GetNumber(root, (path + "._height").c_str(), h) &&
            w > 0 && h / w > ratio * 0.8 && h / w < ratio * 1.25)
            return path;
    }
    return "";
}

// Fits the frame to `rows` rows: the same gap below the last row whatever the count, taller with our extra row, shorter
// when the game leaves rows out (no Save during a locked fight, only Resume and Quit in a cutscene; review in game: no gap where
// Save was).
// The frame is one bitmap with a title band at the top and a border at the bottom, so it isn't scaled (that squashed
// the title band to 0.73 with three rows): it is shown as two pieces at scale 1. The top piece is the frame itself in
// its place, masked to end at kSeamY (title band and the start of the row area, so the title and the first row keep
// their gaps). The bottom piece is a copy of it moved up or down by the change in height, masked to start at kSeamY
// (rest of the row area and the bottom border). Around the seam the art is the plain row background, so cutting
// out a band (fewer rows) or repeating one (more rows) doesn't show.
// The movie's intro (m_PageMC frames 1-10) places the frame at alpha 0 and scale 1.18 and fades / zooms it in; the
// outro (18-22) does the reverse. Setting any of the clip's properties from script detaches it from the timeline (GFx
// as Flash: no more timeline moves, including colour), and ShowDialog arrives on frame 1, so the frame would stay at
// alpha 0, invisible. So alpha and visibility are set along with the transform: the frame then shows at its final
// size and full opacity right away (without the short fade / zoom) while the dim behind it still fades in.
// (Scaling m_PageMC and counter-scaling its other children instead would keep the animation, but the CLIK rows
// reset their own size in draw() and their text constraints follow the clip scale, so that isn't reliable.)
void PlaceFrame(void* root, const std::string& clip, double y) {
    gfx::SetNumber(root, (clip + "._xscale").c_str(), 100);
    gfx::SetNumber(root, (clip + "._yscale").c_str(), 100);
    gfx::SetNumber(root, (clip + "._x").c_str(), kFrameX);
    gfx::SetNumber(root, (clip + "._y").c_str(), y);
    gfx::SetNumber(root, (clip + "._alpha").c_str(), 100);
    gfx::SetNumber(root, (clip + "._visible").c_str(), 1);
}

// Masks `clip` with a new (or replaced) rectangle clip m_PageMC.<name> covering y0..y1 across the frame.
bool MaskFrame(void* root, const std::string& clip, const char* name, double depth, double y0, double y1) {
    Call(root, "_root.m_PageMC.createEmptyMovieClip", {gfx::Value::String(name), gfx::Value::Number(depth)});
    std::string mask = std::string("_root.m_PageMC.") + name;
    double x0 = kFrameX - 4, x1 = kFrameX + kFrameW + 4;
    Call(root, (mask + ".beginFill").c_str(), {gfx::Value::Number(0xFFFFFF), gfx::Value::Number(100)});
    Call(root, (mask + ".moveTo").c_str(), {gfx::Value::Number(x0), gfx::Value::Number(y0)});
    Call(root, (mask + ".lineTo").c_str(), {gfx::Value::Number(x1), gfx::Value::Number(y0)});
    Call(root, (mask + ".lineTo").c_str(), {gfx::Value::Number(x1), gfx::Value::Number(y1)});
    Call(root, (mask + ".lineTo").c_str(), {gfx::Value::Number(x0), gfx::Value::Number(y1)});
    Call(root, (mask + ".endFill").c_str(), {});
    gfx::Value m;
    bool ok = gfx::GetValue(root, mask.c_str(), m) && (m.type & 0x8F) == 10;
    if (ok) ok = gfx::Invoke(root, (clip + ".setMask").c_str(), &m, 1);
    gfx::ReleaseValue(m);
    return ok;
}

// The frame shown from its top (y 115) down to `bottom` as two pieces at scale 1, meeting at `seam` (see above).
// `lowDepth` is a free ActionScript depth between the frame and the rows for the bottom piece. False if the pieces
// couldn't be made (the frame is then scaled, the title band with it).
bool FrameTwoPieces(void* root, const std::string& frame, double bottom, double seam, double lowDepth) {
    double top = kFrameBottom - kFrameH;
    PlaceFrame(root, frame, kFrameBottom);
    const std::string low = "_root.m_PageMC.ds2fixFrameLow";
    Call(root, (frame + ".duplicateMovieClip").c_str(),
         {gfx::Value::String("ds2fixFrameLow"), gfx::Value::Number(lowDepth)});
    double h = 0;
    bool ok = gfx::GetNumber(root, (low + "._height").c_str(), h) && h > 0;
    if (ok) {
        PlaceFrame(root, low, bottom);
        ok = MaskFrame(root, frame, "ds2fixMaskTop", 1001, top - 4, seam) &&
             MaskFrame(root, low, "ds2fixMaskLow", 1002, seam, bottom + 4);
    }
    if (!ok) {
        gfx::SetNumber(root, (low + "._visible").c_str(), 0);
        gfx::Value none;
        none.type = 1;  // null
        gfx::Invoke(root, (frame + ".setMask").c_str(), &none, 1);
        gfx::SetNumber(root, (frame + "._yscale").c_str(), (bottom - top) / kFrameH * 100);
        gfx::SetNumber(root, (frame + "._y").c_str(), bottom);
    }
    return ok;
}

// ---- Confirmation popups (movie genericpopup: Quit, the Restart confirmation, and every other dialog the game shows
// with it)
// Layout (the SWF's tags; a text field's _y reads 2 less): frame (the pause menu's 658 x 386 bitmap) at depth 2, bottom-left at (299, 501); title
// m_TitleText at y 177 (35 px font); the question m_MessageText at y 249, a 484 x 123 px multi-line field (20 px font);
// the rows m_Button1 / m_Button2 at y 387 / 423 (37.25 px row fields as in the pause menu, 36 px apart). Nothing
// else: the movie's only other elements are the dim backdrop and an empty clip. Its Callback_SetSelectionMode
// (_root.g_SelectionMode) shows both rows (0 Accept / Cancel, 1 Yes / No), only m_Button1 (2, Accept) or none.
// The game sizes it for long texts; a one-line question left ~120 px of black above the rows (review in game: Restart, then
// the game's own Quit). At every ShowDialog the rows move up to a normal gap under the text's real height and the
// frame ends the pause menu's gap below the last row, for dialogs with one or two rows. Dialogs without rows (none
// seen; their use can't be told from the movie) get the movie's own layout.
// The places and the fit: popuplogic.h.
static_assert(popuplogic::kFrameBottom == kFrameBottom && popuplogic::kRowHeight == kRowStep &&
              popuplogic::kBottomMargin == kBottomMargin);
constexpr double kPopupSeamY = 280;   // below the title band, above the moved bottom piece's border art
void* g_fittedPopup = nullptr;        // the popup movie whose layout we changed (put back for the game's own dialogs)
// SetPopupText: the next genericpopup text the game sends as this key gets this text instead (one shot).
std::string g_popupKey, g_popupText;
// AskInInventory / AskInShop: the question being asked.
struct Ask {
    std::string title, text;
    void (*yes)() = nullptr;
    void* root = nullptr;  // the box's movie, once it got the title
    double at = 0;
} g_ask;

// True for a genericpopup movie with its layout (title / question where the movie puts them).
bool IsPopup(void* root) {
    double title = 0, msg = 0, b1 = 0, b2 = 0, mode = 0;
    if (!gfx::GetNumber(root, "_root.m_PageMC.m_TitleText._y", title) ||
        !gfx::GetNumber(root, "_root.m_PageMC.m_MessageText._y", msg) ||
        !gfx::GetNumber(root, "_root.m_PageMC.m_Button1._y", b1) ||
        !gfx::GetNumber(root, "_root.m_PageMC.m_Button2._y", b2) || !gfx::GetNumber(root, "_root.g_SelectionMode", mode))
        return false;
    if (popuplogic::IsPopup(title, msg)) return true;
    logger::Info("Native menu: confirmation box not recognised (title at {:.1f}, question at {:.1f}), left as is", title, msg);
    return false;
}

void FitPopup(void* root, int rows) {
    std::string frame = FindFrame(root, 2);
    double textH = 0;
    if (frame.empty() || !gfx::GetNumber(root, "_root.m_PageMC.m_MessageText.textHeight", textH) || textH <= 0) {
        logger::Info("Native menu: confirmation layout left as is (frame {}, text height {:.0f})",
                     frame.empty() ? "not found" : "found", textH);
        return;
    }
    const auto [textEnd, yes, no, lastRowEnd, bottom] = popuplogic::Fit(textH, rows);
    gfx::SetNumber(root, "_root.m_PageMC.m_Button1._y", yes);
    gfx::SetNumber(root, "_root.m_PageMC.m_Button2._y", no);
    bool pieces = FrameTwoPieces(root, frame, bottom, std::min(kPopupSeamY, yes - 6), -16381);
    g_fittedPopup = root;
    std::string title;
    gfx::GetString(root, "_root.m_PageMC.m_TitleText.text", title);
    logger::Info("Native menu: confirmation fitted ('{}', {} row{}): text {:.0f} px ({:.0f} lines) ends at y {:.0f}, "
                 "first row at {:.0f} (gap {:.0f}), last row at {:.0f}, frame y {:.0f}..{:.0f} (bottom piece moved "
                 "{:+.0f} px, {}), gap below the last row {:.1f} (pause menu {:.1f})",
                 title, rows, rows == 1 ? "" : "s", textH, std::round(textH / 23), textEnd, yes, yes - textEnd,
                 rows >= 2 ? no : yes, kFrameBottom - kFrameH, bottom, bottom - kFrameBottom,
                 pieces ? "two pieces" : "FALLBACK scaled", bottom - lastRowEnd, kBottomMargin);
}

// The game's own dialog in a popup movie we fitted: everything back where the movie put it.
void RestorePopup(void* root) {
    std::string frame = FindFrame(root, 2);
    if (!frame.empty()) {
        gfx::Value none;
        none.type = 1;
        gfx::Invoke(root, (frame + ".setMask").c_str(), &none, 1);
        PlaceFrame(root, frame, kFrameBottom);
    }
    gfx::SetNumber(root, "_root.m_PageMC.ds2fixFrameLow._visible", 0);
    gfx::SetNumber(root, "_root.m_PageMC.m_Button1._y", popuplogic::kYesY);
    gfx::SetNumber(root, "_root.m_PageMC.m_Button2._y", popuplogic::kNoY);
    g_fittedPopup = nullptr;
    logger::Info("Native menu: popup layout put back (a dialog without rows)");
}

// A genericpopup dialog is about to show: fit it to its rows, or give a dialog without rows the movie's layout.
void OnPopupShow(void* root) {
    double mode = -1;
    gfx::GetNumber(root, "_root.g_SelectionMode", mode);
    int rows = popuplogic::Rows(mode);
    if (rows > 0) FitPopup(root, rows);
    else if (root == g_fittedPopup) RestorePopup(root);
    if (g_testQuit && !(g_confirm && root == g_popupRoot)) {
        Call(root, "_root.Callback_SetDefault", {gfx::Value::String("no")});
        logger::Info("Native menu TEST: game confirmation shown, No preselected");
    }
}

void FitFrame(void* root, int rows) {
    if (rows <= 0) return;
    std::string frame = FindFrame(root);
    if (frame.empty()) {
        logger::Write("Native menu: pause menu frame not found, left as is");
        return;
    }
    // Rows sit at fixed heights from the top, so the top edge stays and the bottom edge moves (whole pixels, so the
    // moved piece's bitmap isn't resampled between pixels).
    double top = kFrameBottom - kFrameH;
    double step = RowStep(rows);
    double lastRowEnd = kFirstRowY + step * (rows - 1) + kRowStep;
    double shift = std::round(lastRowEnd + kBottomMargin - kFrameBottom);
    double bottom = kFrameBottom + shift;
    // The bottom piece shows its art from the seam's height minus the shift: kept at or below the art's first row.
    // With a fixed seam the band under the title showed across the rows once the frame grew by more than ~45 px (eight
    // rows, +83 px: the art from y 217 at y 300, behind Restart and Photo mode). The top piece then reaches further
    // down, over the art's plain row area.
    double seam = std::max(kSeamY, kFirstRowY - 2 + shift);
    g_fittedRoot = root;
    g_frameBottom = bottom;
    g_rowStep = step;
    g_seam = seam;
    // The copy goes between the frame (depth 3, ActionScript -16381) and the rows (depth 5); masks don't draw.
    const std::string low = "_root.m_PageMC.ds2fixFrameLow";
    bool ok = FrameTwoPieces(root, frame, bottom, seam, -16380);
    double w = 0, x = 0, y = 0, yLow = 0, alpha = -1, visible = -1;
    gfx::GetNumber(root, (frame + "._width").c_str(), w);
    gfx::GetNumber(root, (frame + "._x").c_str(), x);
    gfx::GetNumber(root, (frame + "._y").c_str(), y);
    gfx::GetNumber(root, (low + "._y").c_str(), yLow);
    gfx::GetNumber(root, (frame + "._alpha").c_str(), alpha);
    gfx::GetNumber(root, (frame + "._visible").c_str(), visible);
    logger::Info("Native menu: pause menu frame x {:.1f}..{:.1f}, y {:.1f}..{:.1f}, {} (top piece to y {:.0f}, bottom "
                 "piece moved {:+.0f} px, at {:.1f}), last row ends at {:.2f}, gap to the frame edge {:.2f}, alpha {:.0f}, "
                 "visible {:.0f}, {} rows {:.2f} px apart",
                 x, x + w, top, bottom, ok ? "two pieces at scale 1" : "FALLBACK scaled", seam, shift, yLow,
                 lastRowEnd, bottom - lastRowEnd, alpha, visible, rows, step);
}

// Selects row i again (via no selection), so a row left in its pressed / released look shows the normal highlight.
void RefreshRow(void* root, int i) {
    g_quiet = true;
    Call(root, "_root.Callback_SetDefaultButton", {gfx::Value::Number(-1)});
    Call(root, "_root.Callback_SetDefaultButton", {gfx::Value::Number(i)});
    g_quiet = false;
}

void LogDialog() {
    std::string s = "Native menu: dialog '" + g_dlg.title + "':";
    for (auto& t : g_dlg.texts) s += " [" + t + "]";
    logger::Write(s);
}

// The test flag file's first line ("" without the file).
std::string TestMode() {
    if (g_testFlag.empty() || GetFileAttributesW(g_testFlag.c_str()) == INVALID_FILE_ATTRIBUTES) return "";
    std::string mode;
    std::getline(std::ifstream(g_testFlag), mode);
    while (!mode.empty() && (mode.back() == '\r' || mode.back() == ' ')) mode.pop_back();
    return mode;
}

// Test mode (flag file DS2Fix_pausetest, read each time the pause menu opens): "3" keeps only Resume and Quit (as in a
// cutscene), "4" Resume, Options and Quit, "raw" leaves the game's menu as it is (no Mod Settings, frame untouched),
// "restart" is the normal menu with the Restart row highlighted and Yes preselected in its confirmation (so Space,
// Space restarts; tools/restarttest.ps1), "modsettings" the normal menu with Mod Settings highlighted (and the title
// menu's Mod Settings row once; the page then runs its test steps, tools/modmenutest.ps1), "quit" the normal menu
// with Quit Game highlighted and No preselected in the game's confirmation popups (restarttest.ps1 backs out of the
// Quit confirmation with Esc, it never quits); anything else is the
// normal menu. The game's indices aren't mapped for the dropped rows: only Back works properly. Returns false for
// "raw".
bool ApplyTestRows() {
    std::string mode = TestMode();
    g_testRestart = mode == "restart";
    g_testModSettings = mode == "modsettings";
    g_testQuit = mode == "quit";
    menu::modpage::SetTest(g_testModSettings);
    if (g_testQuit) logger::Info("Native menu TEST: Quit Game row preselected, No in its confirmation");
    if (g_testRestart) logger::Info("Native menu TEST: Restart row and Yes preselected");
    if (g_testModSettings) logger::Info("Native menu TEST: Mod Settings row preselected");
    if (mode == "raw") {
        logger::Info("Native menu TEST: raw game menu");
        return false;
    }
    std::vector<std::string> keep;
    if (mode == "3") keep = {"$UI.PauseMenu.Resume", kQuitText};
    else if (mode == "4") keep = {"$UI.PauseMenu.Resume", "$UI.PauseMenu.Options", kQuitText};
    else return true;
    std::vector<std::string> texts;
    for (auto& t : g_dlg.texts)
        for (auto& k : keep)
            if (t == k) texts.push_back(t);
    g_dlg.texts = texts;
    g_dlg.def = 0;
    logger::Info("Native menu TEST: kept {} of the game's rows", texts.size());
    return true;
}

// The game finished setting up a genericselection list (before ShowDialog reaches the movie).
void OnShowDialog(void* root) {
    LogDialog();
    bool pause = false;
    for (auto& t : g_dlg.texts) pause |= t == kQuitText;
    if (!pause) return;
    g_testRestart = false;
    g_testModSettings = false;
    g_testQuit = false;
    if (g_armRestart.exchange(false)) {
        g_testRestart = true;
        logger::Info("Native menu TEST: Restart row and Yes preselected (test probe)");
    }
    if (!g_testFlag.empty() && GetFileAttributesW(g_testFlag.c_str()) != INVALID_FILE_ATTRIBUTES && !ApplyTestRows())
        return;
    int count = static_cast<int>(g_dlg.texts.size());
    int k = -1;
    for (int i = 0; i < count; ++i)
        if (g_dlg.texts[i] == kQuitText) k = i;
    if (k < 0) return;

    // Restart only where it makes sense: not when the game offers just Resume and Quit (cutscene, dialogue), not
    // during a loading screen, not without a player (main menu).
    const int drop = g_testDrop.exchange(0);
    const char* noRestart = count <= 2                       ? "the game offers only Resume and Quit"
                            : fixes::framelimiter::Loading() || LoadingWindow() ? "loading screen"
                            : !HavePlayer()                  ? "no player"
                            : drop >= 2                      ? "test probe"
                                                             : nullptr;
    // Rows added late (PauseRowsLate): the game's calls into movies may not reach DS2Fix, so its Quit confirmation
    // couldn't be retitled for Restart. Photo mode and Mod Settings go through the movie's answers only.
    const char* lateNoRestart = g_addingLate && !noRestart ? "rows added at a later draw: the game's Quit "
                                                             "confirmation couldn't be retitled" : nullptr;
    bool back = g_backFromConfirm;
    g_confirm = false;
    g_popupRoot = nullptr;
    g_backFromConfirm = false;
    // Restart right after Resume (the first row if Resume isn't there), Mod Settings right before Quit.
    int resume = 0;
    bool haveResume = false;
    for (int i = 0; i < count; ++i)
        if (g_dlg.texts[i] == "$UI.PauseMenu.Resume") resume = i, haveResume = true;
    // Photo mode after Restart, where Restart may be (gameplay with a player) and the gameplay camera is the rendered
    // one; choosing it hands the game its Resume row.
    const bool photo = haveResume && !noRestart && drop < 1 && menu::photomode::Available();
    if (lateNoRestart) noRestart = lateNoRestart;
    g_photoShown = photo;
    g_rows.clear();
    for (int i = 0; i < count; ++i) {
        if (i == k) g_rows.push_back(kRowMod);
        g_rows.push_back(i);
        if (i == resume && !noRestart) g_rows.push_back(kRowRestart);
        if (i == resume && photo) g_rows.push_back(kRowPhoto);
    }
    g_quitIndex = k;
    int rows = static_cast<int>(g_rows.size());
    EnsureRows(root, rows);
    LayoutRows(root, rows);
    g_pauseRoot = root;
    gfx::SetNumber(root, kPauseMark, 1);  // this movie has DS2Fix's rows (pauserowslogic.h)
    Call(root, "_root.Callback_SetButtonCount", {gfx::Value::Number(rows)});
    for (int j = 0; j < rows; ++j)
        SetText(root, j,
                g_rows[j] == kRowMod       ? kLabel
                : g_rows[j] == kRowRestart ? RestartLabel()
                : g_rows[j] == kRowPhoto   ? kPhotoLabel
                                           : g_dlg.texts[g_rows[j]].c_str());
    int def = g_dlg.def >= 0 ? ToMovie(g_dlg.def) : -1;
    if (MovieRow(kRowRestart) >= 0 && (back || g_testRestart)) def = MovieRow(kRowRestart);
    if (g_testModSettings) def = MovieRow(kRowMod);
    if (g_testQuit) def = ToMovie(g_quitIndex);
    if (def >= 0) Call(root, "_root.Callback_SetDefaultButton", {gfx::Value::Number(def)});
    logger::Info("Native menu: added '{}' to the pause menu (row {} of {})", kLabel, MovieRow(kRowMod) + 1, rows);
    if (photo) logger::Info("Native menu: added '{}' to the pause menu (row {} of {})", kPhotoLabel, MovieRow(kRowPhoto) + 1, rows);
    if (noRestart) logger::Info("Native menu: '{}' left out ({})", RestartLabel(), noRestart);
    else
        logger::Info("Native menu: added '{}' to the pause menu (row {} of {})", RestartLabel(), MovieRow(kRowRestart) + 1,
                     rows);
    FitFrame(root, rows);
}

// ---- No row flicker as a list opens (2026-11-30: the pause menu's rows flashed for ~0.1 s on Esc)
// The movie fills its rows late: Callback_SetButtonCount gives the CLIK list a new data provider, which only marks it
// invalid (UIComponent.invalidate: setInterval(validateNow, 1)), so the row labels are written at the movie's next
// Advance, not when the game (and DS2Fix, which sends the list again with its rows) sets them up. The movie is also
// drawn before the game sets the list up: its rows then show the SWF's placeholder text ("textField"). And the row
// clips DS2Fix duplicates get their label only once their onLoad runs. Any of these shows the rows changing in the
// first frames. So:
//  - every genericselection movie's row clips are hidden while it is drawn before the game has given it rows;
//  - at ShowDialog (after the game's call and DS2Fix's rows), the rows are shown again, duplicated rows that haven't
//    run onLoad yet are initialized, and the list and its rows are drawn at once (validateNow);
//  - for the first kSettleDraws draws after that, any redraw the list or a row still has pending is done right before
//    the movie is drawn, not a frame later.
constexpr int kSettleDraws = 10;
const std::string kPage = "_root.m_PageMC.";

std::string RowClip(int i) { return kPage + "m_Renderer" + std::to_string(i); }

bool Pending(void* root, const std::string& clip) {  // a UIComponent with an invalidate() not drawn yet
    double id = 0;
    return gfx::GetNumber(root, (clip + ".invalidationIntervalID").c_str(), id) && id != 0;
}

// Pending redraws of the list and its rows, done now. Returns how many there were.
int FlushRows(void* root) {
    int n = 0;
    if (Pending(root, kPage + "m_List")) {
        gfx::Call(root, kPage + "m_List.validateNow");
        ++n;
    }
    double y = 0;
    for (int i = 1; i <= kMaxRows && gfx::GetNumber(root, (RowClip(i) + "._y").c_str(), y); ++i)
        if (Pending(root, RowClip(i))) {
            gfx::Call(root, RowClip(i) + ".validateNow");
            ++n;
        }
    return n;
}

// True for a genericselection movie (the pause menu and the game's other list dialogs).
bool IsSelection(void* root) {
    double v = 0;
    return gfx::GetNumber(root, "_root.g_ButtonDataProvider.length", v) &&
           gfx::GetNumber(root, (RowClip(1) + "._y").c_str(), v);
}

// The list is set up (`why`): rows shown and drawn now (see above).
void SettleList(void* root, const char* why) {
    double hidden = 0, hiddenDraws = 0;
    bool wasHidden = gfx::GetNumber(root, "_root.ds2fixRowsHidden", hidden) && hidden != 0;
    gfx::GetNumber(root, "_root.ds2fixHiddenDraws", hiddenDraws);
    int rows = 0, early = 0;
    double y = 0;
    for (int i = 1; i <= kMaxRows && gfx::GetNumber(root, (RowClip(i) + "._y").c_str(), y); ++i) {
        ++rows;
        if (wasHidden) gfx::SetBool(root, (RowClip(i) + "._visible").c_str(), true);
        double init = 0;
        if (!gfx::GetNumber(root, (RowClip(i) + ".initialized").c_str(), init) || init == 0) {
            gfx::Call(root, RowClip(i) + ".onLoad");  // UIComponent.onLoadImpl: once, the movie's own onLoad then returns
            ++early;
        }
    }
    gfx::Call(root, kPage + "m_List.validateNow");
    int pending = FlushRows(root);
    gfx::SetNumber(root, "_root.ds2fixRowsHidden", 0);
    gfx::SetNumber(root, "_root.ds2fixListShown", 1);
    gfx::SetNumber(root, "_root.ds2fixSettle", kSettleDraws);
    std::string first;
    gfx::GetString(root, (RowClip(1) + ".textField.text").c_str(), first);
    logger::Info("Native menu: list rows drawn at {} ({} row clips, {} initialized early, {} row redraw(s) still "
                 "pending after the list's; rows hidden for {:.0f} draw(s) before; row 1 '{}')",
                 why, rows, early, pending, wasHidden ? hiddenDraws : 0, first);
}

// The game's texts in the movie's list: Callback_SetButtonText keeps them in g_ButtonDataProvider. False if a row
// can't be read.
bool ReadButtonTexts(void* root, int count, std::vector<std::string>& texts) {
    texts.clear();
    gfx::Value sep = gfx::Value::String("\n"), joined;
    if (gfx::InvokeResult(root, "_root.g_ButtonDataProvider.join", &sep, 1, joined) && joined.Str()) {
        std::string all = joined.Str();
        size_t at = 0;
        for (size_t nl; (nl = all.find('\n', at)) != std::string::npos; at = nl + 1)
            texts.push_back(all.substr(at, nl - at));
        texts.push_back(all.substr(at));
    }
    gfx::ReleaseValue(joined);
    if (static_cast<int>(texts.size()) == count) return true;
    texts.clear();
    for (int i = 0; i < count; ++i) {
        std::string t;
        if (!gfx::GetString(root, std::format("_root.g_ButtonDataProvider.{}", i).c_str(), t)) return false;
        texts.push_back(t);
    }
    return true;
}

// A pause list shown without its ShowDialog reaching OnInvoke (none of the game's calls into the movie did: the
// Invoke filters were off, 2026-12-02, see gfx::CallInvoke): DS2Fix's rows are added now, from the game's texts and
// default row read back from the movie, as OnShowDialog does at ShowDialog. True when they were.
bool PauseRowsLate(void* root) {
    if (PauseMarked(root)) return false;  // by the movie's marker, not its address (pauserowslogic.h)
    double count = 0, sel = -1;
    if (!gfx::GetNumber(root, "_root.g_ButtonDataProvider.length", count) || count <= 0 || count >= 64) return false;
    Dialog d{root};
    if (!ReadButtonTexts(root, static_cast<int>(count), d.texts)) {
        logger::Info("Native menu: list of {:.0f} rows shown without ShowDialog, its texts unreadable; left as it is",
                     count);
        return false;
    }
    bool quit = std::find(d.texts.begin(), d.texts.end(), kQuitText) != d.texts.end();
    if (!pauserows::AddLate(false, static_cast<int>(count), quit)) return false;  // not the pause menu
    if (gfx::GetNumber(root, "_root.m_PageMC.m_List.selectedIndex", sel) && sel >= 0 && sel < count)
        d.def = static_cast<int>(sel);
    gfx::GetString(root, "_root.m_PageMC.m_TitleText.text", d.title);
    g_dlg = d;
    logger::Info("Native menu: pause list shown without the game's ShowDialog reaching DS2Fix (its calls into the "
                 "movie were not seen); adding the rows at its draw");
    g_addingLate = true;
    OnShowDialog(root);
    g_addingLate = false;
    if (root != g_pauseRoot) return false;
    Call(root, "_root.Callback_ShowDialog", {});  // the movie takes the new list, as after the game's ShowDialog
    g_lateRows = true;
    return true;
}

// Rows after a device reset (a live resolution change with the pause menu up, 2026-12-20, 2560x720 -> 1920x1200): the
// movie draws its five SWF row clips again but not the ones DS2Fix duplicated, although they are still there, visible,
// with their text and in the list's renderers (read back from the movie). Hiding them for one draw and showing them
// again brings them back, so after a reset the pause menu's draws count down: two draws to let the UI re-init finish,
// one with the duplicated rows hidden, one with them shown.
constexpr int kVanillaRows = 5;
std::atomic<int> g_redrawRows{0};
void OnBeforeReset() {
    if (g_pauseRoot) g_redrawRows.store(4);
}
void RedrawRowsAfterReset(void* root) {
    const int step = g_redrawRows.load();
    if (step <= 0) return;
    g_redrawRows.store(step - 1);
    if (step > 2) return;
    int n = 0;
    for (int i = kVanillaRows + 1; i <= static_cast<int>(g_rows.size()) && i <= kMaxRows; ++i) {
        double y = 0;
        if (!gfx::GetNumber(root, (RowClip(i) + "._y").c_str(), y)) break;
        gfx::SetBool(root, (RowClip(i) + "._visible").c_str(), step == 1);
        ++n;
    }
    if (step == 1 && n) logger::Info("Native menu: {} added pause menu row(s) drawn again after a device reset", n);
}

// ---- Boss list (menu/bosslist.cpp, fixes/rematch.cpp): the pause menu's list with the bosses in it. The movie's list scrolls by
// itself when it has more entries than rows, so the frame and the rows stay as the pause menu has them. Ours: the best times
// right of the names, a bar that says where in the list the rows are, and the note under the frame, in one clip. The game knows
// nothing of it: a chosen boss hands it its Resume row, and Back puts the pause menu's own rows back.
constexpr const char* kBossMark = "_root.ds2fixBossList";
const std::string kBossClip = "_root.m_PageMC.ds2fixBosses";
constexpr double kBossTimeX = 752, kBossTimeW = 120, kBossTimeSize = 20, kBossBarX = 884, kBossBarW = 4;
constexpr double kBossMid = 642, kBossNoteW = 480;  // the frame's art ends 28 above its bitmap
std::atomic<bool> g_bossWanted{false}, g_bossUp{false};
std::vector<fixes::rematch::Row> g_bosses;
int g_bossLast = 0;       // the one fought last
int g_bossScroll = -1;    // the first boss shown, as last drawn
bool g_bossBack = false;  // Back was pressed: the pause menu's rows at the next draw

bool BossList(void* root) {
    double v = 0;
    return gfx::GetNumber(root, kBossMark, v) && v != 0;
}
double BossRows(void* root) {
    double rows = 0;
    gfx::GetNumber(root, "_root.m_PageMC.m_List.renderers.length", rows);
    return std::max(1.0, rows);
}

void ShowBosses(void* root) {
    g_bosses = fixes::rematch::Rows();
    const int n = static_cast<int>(g_bosses.size());
    const double rows = BossRows(root), step = RowStep(static_cast<int>(rows)), listH = step * rows;
    gfx::SetNumber(root, kBossMark, 1);
    g_quiet = true;
    gfx::SetString(root, "_root.m_PageMC.m_List.wrapping", "wrap");
    Call(root, "_root.Callback_SetTitleText", {gfx::Value::String("Boss rematch")});
    Call(root, "_root.Callback_SetButtonCount", {gfx::Value::Number(n)});
    for (int i = 0; i < n; ++i) SetText(root, i, g_bosses[i].name.c_str());
    Call(root, "_root.Callback_ShowDialog", {});
    SettleList(root, "the boss list");
    Call(root, "_root.Callback_SetDefaultButton", {gfx::Value::Number(std::clamp(g_bossLast, 0, n - 1))});
    g_quiet = false;

    using namespace gfxdraw;
    const std::string model = "_root.m_PageMC.m_TitleText";
    constexpr const char* font = "$MenuFontLarge";
    Clip(root, "_root.m_PageMC", "ds2fixBosses", 1100);
    bool ok = Field(root, model, kBossClip, "head", 1, kBossTimeX, kFirstRowY - 24, kBossTimeW, font, 15, 0x999999, "right");
    gfx::SetString(root, (kBossClip + ".head.text").c_str(), "Best time");
    for (int i = 0; i < static_cast<int>(rows); ++i)
        ok &= Field(root, model, kBossClip, "time" + std::to_string(i), 10 + i, kBossTimeX, kFirstRowY + step * i + 4, kBossTimeW, font,
                    kBossTimeSize, 0xCCCCCC, "right");
    const char* note[] = {"Nothing of a rematch is saved. Afterwards your last save is loaded:",
                          "what you did since then is lost, so save before you start."};
    Clip(root, kBossClip, "plate", 39);
    Fill(root, kBossClip + ".plate", kBossNoteW, 52, 0, 75, true);
    Set(root, kBossClip + ".plate._x", kBossMid - kBossNoteW / 2);
    Set(root, kBossClip + ".plate._y", g_frameBottom - 16);
    for (int i = 0; i < 2; ++i) {
        const std::string f = "note" + std::to_string(i);
        ok &= Field(root, model, kBossClip, f, 40 + i, kBossMid - kBossNoteW / 2, g_frameBottom - 13 + 22 * i, kBossNoteW, font, 16, 0xBBBBBB, "center");
        gfx::SetString(root, (kBossClip + "." + f + ".text").c_str(), note[i]);
    }
    Clip(root, kBossClip, "track", 50);
    Fill(root, kBossClip + ".track", kBossBarW, listH, 0x333338, 100, false);
    Clip(root, kBossClip, "thumb", 51);
    Fill(root, kBossClip + ".thumb", kBossBarW, listH * std::min(1.0, rows / n), 0x9C94D0, 100, false);
    for (const char* c : {".track", ".thumb"}) Set(root, kBossClip + c + "._x", kBossBarX), Set(root, kBossClip + c + "._y", kFirstRowY);
    g_bossScroll = -1;
    g_bossBack = false;
    logger::Info("BossList: open ({} rows, {:.0f} at once{})", n, rows, ok ? "" : "; its own texts could not be made");
}

void HideBosses(void* root) {
    gfx::Call(root, kBossClip + ".removeMovieClip");
    gfx::SetNumber(root, kBossMark, 0);
    gfx::SetString(root, "_root.m_PageMC.m_List.wrapping", "normal");
    Call(root, "_root.Callback_SetTitleText", {gfx::Value::String(g_dlg.title.c_str())});
    OnShowDialog(root);
    Call(root, "_root.Callback_ShowDialog", {});
    SettleList(root, "the pause menu again");
    logger::Info("BossList: closed, back to the pause menu");
}

// Every draw of a list, after its rows were seen to.
void BossDraw(void* root) {
    double shown = 0;
    if (!BossList(root)) {
        if (g_bossWanted && root == g_pauseRoot && !g_rows.empty() && gfx::GetNumber(root, "_root.ds2fixListShown", shown) && shown != 0) {
            ShowBosses(root);
            g_bossWanted = false;
            g_bossUp = true;
        } else {
            return;
        }
    }
    if (std::exchange(g_bossBack, false)) return HideBosses(root);
    double scroll = 0;
    if (!gfx::GetNumber(root, "_root.m_PageMC.m_List.scrollPosition", scroll) || static_cast<int>(scroll) == g_bossScroll) return;
    g_bossScroll = static_cast<int>(scroll);
    const int rows = static_cast<int>(BossRows(root)), n = static_cast<int>(g_bosses.size());
    for (int i = 0; i < rows; ++i) {
        const int b = g_bossScroll + i;
        gfx::SetString(root, (kBossClip + ".time" + std::to_string(i) + ".text").c_str(),
                       b < n ? rematchlogic::Clock(g_bosses[b].best).c_str() : "");
    }
    gfx::SetNumber(root, (kBossClip + ".thumb._y").c_str(), kFirstRowY + RowStep(rows) * rows * g_bossScroll / std::max(1, n));
}

// The list's calls to the game while it has the bosses. True: the game doesn't get this one.
bool OnBossExternal(const char* fn, gfx::Value* a, unsigned n) {
    if (std::strcmp(fn, "returnCancel") == 0) {
        if (!menu::IsOpen() && !input::Blocked()) g_bossBack = true;
        return true;
    }
    const bool select = std::strcmp(fn, "returnSelection") == 0;
    if (!select && std::strcmp(fn, "onSelectionChanged") != 0) return false;
    double d = 0;
    if (g_quiet || n < 3 || !a[2].Num(d)) return true;
    const int i = static_cast<int>(d);
    if (!select) {
        SetNum(a[2], i & 1);  // another of the game's rows each time: its cursor sound
        return false;
    }
    const int resume = GameIndexOf("$UI.PauseMenu.Resume");
    if (i < 0 || i >= static_cast<int>(g_bosses.size()) || resume < 0) return true;
    logger::Info("BossList: {}", g_bosses[i].key);
    g_bossLast = i;
    fixes::rematch::Start(g_bosses[i].key);
    SetNum(a[2], resume);
    g_pauseRoot = nullptr;
    g_rows.clear();
    g_dlg = Dialog{};
    return false;
}

// Every draw of a genericselection movie (game thread, before the movie is drawn).
void SelectionDraw(void* root) {
    if (root == g_pauseRoot) RedrawRowsAfterReset(root);
    if (root == g_pauseRoot && !pauserows::SameOpening(true, PauseMarked(root))) {
        // A new movie at the address of the last opening's (its calls into the movie, which would have said so, were
        // not seen): that opening is over, its rows don't belong to this list.
        logger::Info("Native menu: a new list movie at the last pause menu's address; that opening is forgotten");
        g_pauseRoot = nullptr;
        g_rows.clear();
    }
    double shown = 0;
    if (gfx::GetNumber(root, "_root.ds2fixListShown", shown) && shown != 0) {
        double settle = 0;
        if (gfx::GetNumber(root, "_root.ds2fixSettle", settle) && settle > 0) {
            if (int n = FlushRows(root))
                logger::Info("Native menu: {} pending list redraw(s) done before draw {} of the list", n,
                             kSettleDraws - static_cast<int>(settle) + 1);
            gfx::SetNumber(root, "_root.ds2fixSettle", settle - 1);
        }
        return;
    }
    double count = 0, waited = 0;
    if (gfx::GetNumber(root, "_root.g_ButtonDataProvider.length", count) && count > 0) {
        // Rows given but no ShowDialog seen (the game sets the list up and shows it in one go, so its ShowDialog
        // didn't reach OnInvoke): wait a few draws for it, then add DS2Fix's rows to a pause list here and show the
        // rows, so a list is never left hidden or without our rows.
        gfx::GetNumber(root, "_root.ds2fixShowWait", waited);
        gfx::SetNumber(root, "_root.ds2fixShowWait", waited + 1);
        if (waited + 1 >= kSettleDraws) {
            bool late = PauseRowsLate(root);
            SettleList(root, late ? "a draw without ShowDialog, pause rows added there" : "a draw without ShowDialog");
            if (late && g_shownListener) g_shownListener(root, static_cast<int>(g_rows.size()));
            return;
        }
    }
    double hidden = 0, draws = 0;
    if (!gfx::GetNumber(root, "_root.ds2fixRowsHidden", hidden) || hidden == 0) {
        double y = 0;
        for (int i = 1; i <= kMaxRows && gfx::GetNumber(root, (RowClip(i) + "._y").c_str(), y); ++i)
            gfx::SetBool(root, (RowClip(i) + "._visible").c_str(), false);
        gfx::SetNumber(root, "_root.ds2fixRowsHidden", 1);
    }
    gfx::GetNumber(root, "_root.ds2fixHiddenDraws", draws);
    gfx::SetNumber(root, "_root.ds2fixHiddenDraws", draws + 1);
}

// The game's Quit confirmation opened for our Restart row (while g_confirm is set): its title and text are replaced.
// Returns true to drop the game's call.
bool OnConfirmInvoke(void* root, const char* fn, const gfx::Value* a, unsigned n) {
    if (std::strcmp(fn, "SetTitleText") == 0) {
        std::string text = ArgStr(a, n, 0);
        if (root != g_popupRoot && text != kQuitHeader) return false;
        g_popupRoot = root;
        Call(root, "_root.Callback_SetTitleText", {gfx::Value::String(RestartTitle())});
        logger::Info("Native menu: confirmation title '{}' -> '{}'", text, RestartTitle());
        return true;
    }
    if (std::strcmp(fn, "SetDescriptionText") == 0) {  // genericpopup only
        if (g_popupRoot && root != g_popupRoot) return false;
        std::string text = ArgStr(a, n, 0);
        g_popupRoot = root;
        Call(root, "_root.Callback_SetDescriptionText", {gfx::Value::String(RestartDesc())});
        logger::Info("Native menu: confirmation text '{}' -> '{}'{}", text, RestartDesc(),
                     text == kQuitDesc ? "" : " (not the Quit text the game normally sends)");
        return true;
    }
    bool list = root == g_dlg.root && !g_dlg.texts.empty();  // a genericselection list (the pause menu again)
    if (std::strcmp(fn, "ShowDialog") == 0 && !g_popupRoot && !list) {
        // The texts didn't come as expected: the first dialog shown now is the confirmation all the same (its Yes must
        // never reach the game as a Quit), so it gets our texts here.
        g_popupRoot = root;
        Call(root, "_root.Callback_SetTitleText", {gfx::Value::String(RestartTitle())});
        Call(root, "_root.Callback_SetDescriptionText", {gfx::Value::String(RestartDesc())});
        logger::Info("Native menu: confirmation texts not seen, set at ShowDialog");
    }
    if (std::strcmp(fn, "ShowDialog") == 0 && root == g_popupRoot) {
        logger::Info("Native menu: '{}' confirmation shown", RestartLabel());
        if (g_testRestart) Call(root, "_root.Callback_SetDefault", {gfx::Value::String("yes")});
    }
    return false;
}

// The game's calls into movies (game thread).
bool OnInvoke(void* root, const char* path, const gfx::Value* a, unsigned n) {
    const char* fn = FnName(path);
    if (std::strncmp(fn, "Callback_", 9) != 0) return false;
    fn += 9;
    if (g_confirm && OnConfirmInvoke(root, fn, a, n)) return true;
    if (std::strcmp(fn, "ShowDialog") == 0 && g_ask.yes && root == g_ask.root)
        Call(root, "_root.Callback_SetSelectionMode", {gfx::Value::Number(1)});  // Yes / No; the sacrifice has Accept / Cancel
    if (std::strcmp(fn, "ShowDialog") == 0 && IsPopup(root)) {
        bool summary = fixes::runsummary::Wanted();  // the first box after the credits
        if (summary) {
            RestorePopup(root);
            summary = fixes::runsummary::Show(root);
        }
        if (!summary) OnPopupShow(root);
    }
    const bool askTitle = std::strcmp(fn, "SetTitleText") == 0;
    if (g_ask.yes && (askTitle || std::strcmp(fn, "SetDescriptionText") == 0) && (!g_ask.root || root == g_ask.root)) {
        // The first box that gets its texts after the question was asked is ours: it comes up inside that very call.
        if (!g_ask.root && timing::Seconds() - g_ask.at > 3) {
            g_ask = {};  // it never came up: this one is the game's
        } else {
            g_ask.root = root;
            gfx::Value v = gfx::Value::String((askTitle ? g_ask.title : g_ask.text).c_str());
            gfx::ForwardInvoke(root, path, &v, 1);
            if (askTitle) return true;
            double mode = -1;
            gfx::GetNumber(root, "_root.g_SelectionMode", mode);
            if (const int rows = popuplogic::Rows(mode); root == g_fittedPopup && rows > 0) FitPopup(root, rows);
            return true;
        }
    }
    if (std::strcmp(fn, "SetDescriptionText") == 0 && !g_popupKey.empty() && ArgStr(a, n, 0) == g_popupKey) {
        // A text another module asked for (SetPopupText): the movie gets it in place of the game's key, then the
        // popup is fitted to it as usual (here when it is already fitted, else at its ShowDialog).
        std::string text = std::move(g_popupText);
        logger::Info("Native menu: popup text '{}' -> '{}'", g_popupKey, text);
        g_popupKey.clear();
        g_popupText.clear();
        gfx::Value v = gfx::Value::String(text.c_str());
        gfx::ForwardInvoke(root, path, &v, 1);
        double mode = -1;
        gfx::GetNumber(root, "_root.g_SelectionMode", mode);
        int rows = popuplogic::Rows(mode);
        if (root == g_fittedPopup && rows > 0) FitPopup(root, rows);
        return true;
    }
    if (std::strcmp(fn, "SetDescriptionText") == 0 && root == g_fittedPopup) {
        // A new text for a popup we fitted (a dialog that changes its text while shown): fit to the new height.
        gfx::ForwardInvoke(root, path, a, n);
        double mode = -1;
        gfx::GetNumber(root, "_root.g_SelectionMode", mode);
        int rows = popuplogic::Rows(mode);
        if (rows > 0) FitPopup(root, rows);
        return true;
    }
    if (std::strcmp(fn, "SetTitleText") == 0) {
        if (root != g_dlg.root) g_dlg = Dialog{root};
        g_dlg.title = ArgStr(a, n, 0);
        return false;
    }
    if (std::strcmp(fn, "SetButtonCount") == 0) {
        if (root != g_dlg.root) g_dlg = Dialog{root};
        int count = ArgInt(a, n, 0, 0);
        g_dlg.texts.assign(count > 0 && count < 64 ? count : 0, std::string());
        g_dlg.def = -1;
        if (root == g_pauseRoot) {  // the game sets the list up again
            g_pauseRoot = nullptr;
            gfx::SetNumber(root, kPauseMark, 0);
        }
        return false;
    }
    if (std::strcmp(fn, "ShowDialog") == 0 && IsSelection(root)) {
        if (root != g_pauseRoot && root == g_dlg.root) {
            g_lateRows = false;
            OnShowDialog(root);
        }
        gfx::ForwardInvoke(root, path, a, n);  // the movie's own ShowDialog first, then the rows drawn at once
        SettleList(root, "ShowDialog");
        if (root == g_pauseRoot && g_shownListener) g_shownListener(root, static_cast<int>(g_rows.size()));
        return true;
    }
    if (root != g_dlg.root) return false;
    if (std::strcmp(fn, "SetButtonText") == 0) {
        int i = ArgInt(a, n, 0);
        std::string text = ArgStr(a, n, 1);
        if (i >= 0 && i < static_cast<int>(g_dlg.texts.size())) g_dlg.texts[i] = text;
        if (root != g_pauseRoot || i < 0) return false;
        SetText(root, ToMovie(i), text.c_str());  // a later change to a shown button: skip our row
        return true;
    }
    if (std::strcmp(fn, "SetDefaultButton") == 0) {
        g_dlg.def = ArgInt(a, n, 0);
        if (root != g_pauseRoot || g_dlg.def < 0) return false;
        Call(root, "_root.Callback_SetDefaultButton", {gfx::Value::Number(ToMovie(g_dlg.def))});
        return true;
    }
    return false;
}

// Answers from the Restart confirmation (the game's Quit popup).
bool OnConfirmExternal(void* root, const char* fn) {
    if (!g_popupRoot) return false;  // not shown yet (the pause list's own last calls)
    if (root != g_popupRoot) return false;
    if (std::strcmp(fn, "returnTrue") == 0) {
        g_confirm = false;
        g_popupRoot = nullptr;
        if (Restart()) return true;  // the game never sees Yes (it would quit)
        logger::Info("Restart from checkpoint: not possible now, back to the pause menu");
        g_backFromConfirm = true;
        gfx::Value no[2] = {gfx::Value::String("parent"), gfx::Value::String("returnFalse")};
        gfx::CallGame("A", no, 2);
        return true;
    }
    if (std::strcmp(fn, "returnFalse") == 0 || std::strcmp(fn, "returnCancel") == 0) {
        logger::Info("Native menu: '{}' cancelled ({})", RestartLabel(), fn);
        g_confirm = false;
        g_popupRoot = nullptr;
        g_backFromConfirm = true;
    }
    return false;
}

// ---- Title menu entry (see the top of the file)
bool IsObject(const gfx::Value& v) {
    unsigned t = v.type & 0x8F;
    return t >= 8 && t <= 11;
}

// The logo above the title menu (unnamed clip at timeline depth 26 of m_PageMC) appears at m_PageMC frame 9 and slides
// down / fades in until the timeline stops at frame 13. Moving the logo clip itself would take it off the timeline
// (its slide stops where it is) and, done at frame 13, made it jump up after it had shown for four frames. So its
// art (the one clip inside it, depth 1) is moved up instead, from the first frame the logo is drawn (title draw
// listener), and the logo keeps its own animation. True once the art is in place.
bool ShiftLogo(void* root) {
    double up = 0;
    if (!gfx::GetNumber(root, "_root.ds2fixUp", up) || up <= 0) return false;
    gfx::Value clip;
    gfx::Value depth = gfx::Value::Number(26 - 16384);
    bool ok = gfx::InvokeResult(root, "_root.m_PageMC.getInstanceAtDepth", &depth, 1, clip) && IsObject(clip) &&
              gfx::SetValue(root, "_root.m_PageMC.ds2fixLogo", clip);
    gfx::ReleaseValue(clip);
    if (!ok) return false;
    depth = gfx::Value::Number(1 - 16384);
    ok = gfx::InvokeResult(root, "_root.m_PageMC.ds2fixLogo.getInstanceAtDepth", &depth, 1, clip) && IsObject(clip) &&
         gfx::SetValue(root, "_root.m_PageMC.ds2fixLogoArt", clip);
    gfx::ReleaseValue(clip);
    if (!ok) return false;
    double scale = 100, y = 0, frame = 0;
    if (!gfx::GetNumber(root, "_root.m_PageMC.ds2fixLogo._yscale", scale) || scale <= 0) scale = 100;
    double want = -up * 100 / scale;
    if (!gfx::GetNumber(root, "_root.m_PageMC.ds2fixLogoArt._y", y)) return false;
    if (std::fabs(y - want) < 0.01) return true;
    gfx::SetNumber(root, "_root.m_PageMC.ds2fixLogoArt._y", want);
    gfx::GetNumber(root, "_root.m_PageMC._currentframe", frame);
    double logoY = 0, alpha = 0;
    gfx::GetNumber(root, "_root.m_PageMC.ds2fixLogo._y", logoY);
    gfx::GetNumber(root, "_root.m_PageMC.ds2fixLogo._alpha", alpha);
    logger::Info("Native menu: title logo art moved up {:.0f} px at m_PageMC frame {:.0f} (logo at y {:.1f}, alpha {:.0f}, "
                 "still on its timeline)",
                 up, frame, logoY, alpha);
    return true;
}

void OnTitleMenu(void* root, const char* when);

// Every draw of the title menu movie: the row is added as soon as the list is filled (OnPageStart, m_PageMC frame 1;
// the menu itself stays hidden until frame 13), and the logo art is kept moved up.
void TitleDraw(void* root) {
    double added = 0, len = 0, renderers = 0;
    if ((!gfx::GetNumber(root, "_root.ds2fixMenuAdded", added) || added == 0) &&
        gfx::GetNumber(root, "_root.g_MainMenuDataProvider.length", len) && len > 0 &&
        gfx::GetNumber(root, "_root.m_PageMC.m_MainMenu.m_Menu.m_List.renderers.length", renderers) && renderers >= 2)
        OnTitleMenu(root, "first draw");
    ShiftLogo(root);
}

void OnTitleMenu(void* root, const char* when) {
    const std::string menuPath = "_root.m_PageMC.m_MainMenu.m_Menu";
    gfx::Value v;
    bool ok = gfx::GetValue(root, (menuPath + ".m_List").c_str(), v) && IsObject(v);
    gfx::ReleaseValue(v);
    double added = 0;
    if (!ok || (gfx::GetNumber(root, "_root.ds2fixMenuAdded", added) && added != 0)) return;
    gfx::SetNumber(root, "_root.ds2fixMenuAdded", 1);
    Call(root, "_root.createEmptyMovieClip", {gfx::Value::String("ds2fixMenuItem"), gfx::Value::Number(16000)});
    gfx::SetString(root, "_root.ds2fixMenuItem.label", kLabel);
    gfx::SetString(root, "_root.ds2fixMenuItem.action", kTitleAction);
    gfx::Value item, last;
    if (!gfx::GetValue(root, "_root.ds2fixMenuItem", item) || !IsObject(item)) {
        gfx::ReleaseValue(item);
        logger::Write("Native menu: title menu row NOT added (no item)");
        return;
    }
    // Before Exit to Desktop, the last row on PC.
    std::string lastAction;
    bool popped = gfx::InvokeResult(root, "_root.g_MainMenuDataProvider.pop", nullptr, 0, last) && IsObject(last);
    if (popped && gfx::SetValue(root, "_root.ds2fixLastItem", last))
        gfx::GetString(root, "_root.ds2fixLastItem.action", lastAction);
    bool beforeLast = popped && lastAction == "exitdesktop";
    if (popped && !beforeLast) gfx::Invoke(root, "_root.g_MainMenuDataProvider.push", &last, 1);
    gfx::Invoke(root, "_root.g_MainMenuDataProvider.push", &item, 1);
    if (beforeLast) gfx::Invoke(root, "_root.g_MainMenuDataProvider.push", &last, 1);
    gfx::ReleaseValue(item);
    gfx::ReleaseValue(last);
    double len = 0;
    gfx::GetNumber(root, "_root.g_MainMenuDataProvider.length", len);
    int count = static_cast<int>(len);
    int row = beforeLast ? count - 2 : count - 1;
    int rows = gfx::EnsureListRows(root, menuPath, "m_Item", menuPath + ".m_List", count, 7);
    for (int i = 1; i <= count; ++i)
        gfx::SetBool(root, (menuPath + ".m_Item" + std::to_string(i) + "._visible").c_str(), true);
    Call(root, (menuPath + ".m_List.invalidateData").c_str(), {});
    // With a sixth row the last one sat on the bottom bar (y 610 in m_PageMC, in-game screenshot): the menus (rows from
    // y 400, 42 px apart) and the logo above them (unnamed clip at timeline depth 26, y 256..384) move up together.
    // The menus are hidden until m_PageMC frame 13 (SwitchMenu "show"), so moving them now is never seen; the logo's
    // art follows (ShiftLogo).
    if (count > 5) {
        double up = 42.0 * (count - 5) + 6;
        int moved = 0;
        for (const char* m : {"m_MainMenu", "m_DLCMenu", "m_CampaignMenu"}) {
            std::string path = std::string("_root.m_PageMC.") + m + "._y";
            double my = 0;
            if (gfx::GetNumber(root, path.c_str(), my)) {
                gfx::SetNumber(root, path.c_str(), my - up);
                ++moved;
            }
        }
        gfx::SetNumber(root, "_root.ds2fixUp", up);
        bool logoNow = ShiftLogo(root);
        logger::Info("Native menu: title menu moved up {:.0f} px ({} menus, logo {})", up, moved,
                     logoNow ? "art moved" : "not placed yet, its art moves when it appears");
    }
    double y = 0;
    gfx::GetNumber(root, (menuPath + ".m_Item" + std::to_string(count) + "._y").c_str(), y);
    std::string clips = rows < 0    ? std::string("row clips NOT found, the list scrolls")
                        : rows > 0 ? std::format("{} row clip(s) added", rows)
                                   : std::string("enough row clips");
    double frame = 0, shown = -1;
    gfx::GetNumber(root, "_root.m_PageMC._currentframe", frame);
    gfx::GetNumber(root, "_root.m_PageMC.m_MainMenu._visible", shown);
    logger::Info("Native menu: added '{}' to the title menu (row {} of {}{}; {}; last row clip at y {:.0f}; at {}, "
                 "m_PageMC frame {:.0f}, menu visible {:.0f})",
                 kLabel, row + 1, count, beforeLast ? ", before Exit to Desktop" : "", clips, y, when, frame, shown);
    buildcheck::ToastOnce();  // another game version: say so once (Mod Settings > General has the details)
    fixes::renderer::NoteMenuShown();
    if (TestMode() == "modsettings" && !g_titleTestDone) {
        g_titleTestDone = true;
        menu::modpage::SetTest(true);
        gfx::SetNumber(root, (menuPath + ".m_List.selectedIndex").c_str(), row);
        logger::Info("Native menu TEST: title menu row '{}' preselected", kLabel);
    }
}

// The movies' calls to the game (game thread).
bool OnExternal(void* root, const char* method, gfx::Value* a, unsigned n) {
    if (std::strcmp(method, "A") != 0 || n < 2) return false;
    const char* target = a[0].Str();
    const char* fn = a[1].Str();
    if (!target || !fn || std::strcmp(target, "parent") != 0) return false;
    if (std::strcmp(fn, "getDLCStatus") == 0) {
        OnTitleMenu(root, "getDLCStatus");
        return false;
    }
    if (std::strcmp(fn, "handleMenuAction") == 0) {
        const char* action = n >= 3 ? a[2].Str() : nullptr;
        if (!action || std::strcmp(action, kTitleAction) != 0) return false;
        logger::Info("Native menu: title menu '{}' chosen, opening the game's Options screen as the Mod Settings page",
                     kLabel);
        menu::modpage::Request("title menu");
        gfx::Value options[3] = {gfx::Value::String("parent"), gfx::Value::String("handleMenuAction"),
                                 gfx::Value::String("options")};
        if (!gfx::CallGame("A", options, 3)) logger::Write("Native menu: the title menu's Options could not be called");
        return true;
    }
    if (g_ask.yes && root == g_ask.root) {
        const bool yes = std::strcmp(fn, "returnTrue") == 0;
        if (yes || std::strcmp(fn, "returnFalse") == 0 || std::strcmp(fn, "returnCancel") == 0) {
            const Ask ask = std::exchange(g_ask, {});
            logger::Info("Native menu: '{}': {}", ask.title, yes ? "Yes" : "No");
            if (!yes) return false;
            ask.yes();
            gfx::Value no[2] = {gfx::Value::String("parent"), gfx::Value::String("returnFalse")};
            gfx::CallGame("A", no, 2);
            return true;  // on Yes the game would sacrifice the item, or sell the one the list is on
        }
    }
    if (fixes::runsummary::ShownIn(root) && std::strncmp(fn, "return", 6) == 0) {  // no answer to the question under it
        if (fixes::runsummary::MayClose()) {
            fixes::runsummary::Hide(root);
            OnPopupShow(root);
        }
        return true;
    }
    if (g_confirm) return OnConfirmExternal(root, fn);
    if (BossList(root)) return OnBossExternal(fn, a, n);
    if (root != g_pauseRoot || g_rows.empty()) return false;
    // Back while the settings are open, or from the Esc / B that closed them, must not close the pause menu.
    if (std::strcmp(fn, "returnCancel") == 0) return menu::IsOpen() || input::Blocked();
    bool select = std::strcmp(fn, "returnSelection") == 0;
    if (!select && std::strcmp(fn, "onSelectionChanged") != 0) return false;
    if (!select && g_quiet) return true;
    double d;
    if (n < 3 || !a[2].Num(d)) return false;
    int i = static_cast<int>(d);
    const Choice c = Resolve(i);
    if (c.code == kRowMod && select) {
        // The game gets its Options row and opens its Options screen, which becomes the Mod Settings page. The pause
        // list goes away with it.
        if (c.game >= 0) {
            logger::Info("Native menu: '{}' selected, opening the game's Options screen as the Mod Settings page", kLabel);
            menu::modpage::Request("pause menu");
            SetNum(a[2], c.game);
            g_pauseRoot = nullptr;
            g_rows.clear();
            g_dlg = Dialog{};
            return false;
        }
        logger::Info("Native menu: '{}' selected, no Options row in this menu: opening the F2 settings", kLabel);
        RefreshRow(root, i);
        menu::Open();
        return true;
    }
    if (c.code == kRowPhoto && select && c.game >= 0) {
        // The game gets its Resume row (the pause menu closes, the game resumes) and photo mode starts once the game
        // is back in gameplay.
        logger::Info("Native menu: '{}' selected, resuming the game into photo mode", kPhotoLabel);
        menu::photomode::Open();
        SetNum(a[2], c.game);
        g_pauseRoot = nullptr;
        g_rows.clear();
        g_dlg = Dialog{};
        return false;
    }
    if (c.code == kRowRestart && select) {
        // The game gets a Quit choice and opens its own Quit confirmation, which OnConfirmInvoke retitles. The pause
        // list goes away with it.
        logger::Info("Native menu: '{}' selected, asking with the game's Quit confirmation", RestartLabel());
        SetNum(a[2], c.game);
        g_confirm = true;
        g_popupRoot = nullptr;
        g_pauseRoot = nullptr;
        g_rows.clear();
        g_dlg = Dialog{};
        return false;
    }
    // A game row, or one of ours highlighted (the next game row, so the game plays its cursor sound).
    SetNum(a[2], c.code >= 0 ? c.game : ToGame(i));
    return false;
}
// What a drawn movie is, kept in its _root.ds2fixKind: 1 genericselection, 2 the title menu, 0 neither. Unknown
// (not stored, -1) while a movie is too young to tell (its first frame's script hasn't defined its variables yet).
int MovieKind(void* root) {
    double kind = 0;
    if (gfx::GetNumber(root, "_root.ds2fixKind", kind)) return static_cast<int>(kind);
    double v = 0;
    int k = 0;
    if (IsSelection(root)) k = 1;
    else if (gfx::GetNumber(root, "_root.g_MainMenuDataProvider.length", v) &&
             gfx::GetNumber(root, "_root.m_PageMC.m_MainMenu.m_Menu._y", v))
        k = 2;
    else {
        // genericselection defines its variables on frame 1, DLC_MainMenu on frame 2: a movie that is neither past
        // frame 2 (or after 30 draws, for movies that stop earlier) never becomes one.
        double frame = 0, tries = 0;
        gfx::GetNumber(root, "_root._currentframe", frame);
        gfx::GetNumber(root, "_root.ds2fixKindTries", tries);
        if (frame < 3 && tries < 30) {
            gfx::SetNumber(root, "_root.ds2fixKindTries", tries + 1);
            return -1;
        }
    }
    gfx::SetNumber(root, "_root.ds2fixKind", k);
    return k;
}

// The probe's choice of one of our rows (Photo mode, Mod Settings): the movie's own click handler (OnListClick sends
// returnSelection with the list's selected row), so it reaches the game exactly as a click or Enter on the row does.
void ChooseRow(void* root, int code, const char* label) {
    int row = MovieRow(code);
    if (row < 0) {
        logger::Info("Native menu TEST: '{}' is not in the pause menu, not chosen", label);
        return;
    }
    gfx::SetNumber(root, "_root.m_PageMC.m_List.selectedIndex", row);
    logger::Info("Native menu TEST: choosing '{}' (row {})", label, row + 1);
    Call(root, "_root.OnListClick", {});
}

// A genericselection movie by its file name, for a movie too young for MovieKind (its first draws).
bool SelectionUrl(void* root) {
    std::string url;
    if (!gfx::GetString(root, "_root._url", url)) return false;
    for (auto& c : url) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return url.find("genericselection") != std::string::npos;
}

// The camera editor / Appearance... closing the menus directly (menu/menuclose.h, menucloselogic.h): a list drawn meanwhile (the
// pause menu coming back after the Mod Settings page, or the one under the F2 menu) is not drawn (its root hidden)
// and, once set up (rows shown), gets the release of Cancel its own handleInput takes ("A parent returnCancel", what
// the player's Esc runs; no key event), again after a second if it stays. Shown again if it outlives the closing.
double g_edBackAt = -1;
void DirectCloseDraw(void* root, int kind) {
    using MC = menu::menuclose::Do;
    const MC mc = menu::menuclose::Now();
    double hidden = 0;
    gfx::GetNumber(root, "_root.ds2fixEdHidden", hidden);
    if (mc == MC::None) {
        g_edBackAt = -1;
        if (hidden != 0) {
            gfx::SetBool(root, "_root._visible", true);
            gfx::SetNumber(root, "_root.ds2fixEdHidden", 0);
            logger::Write("Native menu: list shown again (the direct closing is over)");
        }
        return;
    }
    // Every draw: the game shows the control again after it set the list up (run 1 on 2026-12-11: hidden once at the
    // first draw, visible again from the next).
    gfx::SetBool(root, "_root._visible", false);
    if (hidden == 0) {
        gfx::SetNumber(root, "_root.ds2fixEdHidden", 1);
        logger::Info("Native menu: list hidden while {} closes the menus", menu::menuclose::Who());
    }
    // Back only once the list takes input: set up (rows shown) and its intro over (OnPageLoop sets g_AllowSound at
    // the end of m_PageMC's intro). A Cancel during the intro resumed the game but left the list on screen for good,
    // with no gameplay HUD (run 1 on 2026-12-11); the player's Esc can't reach it that early.
    double shown = 0, allow = 0;
    bool ready = kind == 1 && gfx::GetNumber(root, "_root.ds2fixListShown", shown) && shown != 0 &&
                 gfx::GetNumber(root, "_root.g_AllowSound", allow) && allow != 0;
    bool sent = false;
    if (mc == MC::HideAndBack && ready && !g_bossWanted && !g_bossUp && ::menuclose::BackDue(timing::Seconds(), g_edBackAt)) {
        g_edBackAt = timing::Seconds();
        logger::Info("Native menu: {} closes the menus: the list's own Back (its Cancel release, no key)",
                     menu::menuclose::Who());
        sent = gfx::SendKeyUp(root, 8);  // DSNavigationCode.CANCEL
        if (!sent) logger::Write("Native menu: the list's Back could not be called");
    }
    menu::menuclose::NoteMenu(1, sent);
}

// Movies that are neither list nor title (kind 0, kept in the movie): not read again every draw (probeskiplogic.h).
probeskip::MissCache g_otherMovies;
void DrawBody(void* root) {
    bool skip = !fixes::hud::TestNoProbeSkip();
    if (skip && !g_otherMovies.Probe(root, fixes::framelimiter::Frame())) return;
    int kind = MovieKind(root);
    if (skip) g_otherMovies.Result(root, kind != 0);
    if (kind == 1) {
        SelectionDraw(root);
        BossDraw(root);
    }
    else if (kind == 2) TitleDraw(root);
    if (kind == 1 && root == g_pauseRoot && !g_rows.empty() && g_choosePhoto.exchange(false))
        ChooseRow(root, kRowPhoto, kPhotoLabel);
    if (kind == 1 && root == g_pauseRoot && !g_rows.empty() && g_chooseMod.exchange(false)) ChooseRow(root, kRowMod, kLabel);
    bool selection = kind == 1 || (kind < 0 && SelectionUrl(root));
    if (!selection) return;
    DirectCloseDraw(root, kind);
    double visible = 1;
    gfx::GetNumber(root, "_root._visible", visible);
    ++g_selDrawn;
    if (visible != 0) ++g_selShown;
}

bool SafeDraw(void* root) {
    __try {
        DrawBody(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Every UI movie draw (fixes::hud draw listener, before the movie is drawn).
void OnDraw(void* root) {
    static bool failed = false;
    if (failed || !root || GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    if (!SafeDraw(root)) {
        failed = true;
        logger::Write("Native menu: exception in the list draw listener; rows are no longer prepared before the first "
                      "draw this session");
    }
}
}  // namespace

void SetPauseShownListener(void (*fn)(void* root, int rows)) { g_shownListener = fn; }
bool PhotoRowShown() { return g_photoShown.load(); }
void TestChoosePhotoRow() { g_choosePhoto = true; }
void TestChooseModRow() { g_chooseMod = true; }
SelectionDraws GetSelectionDraws() { return {g_selDrawn.load(), g_selShown.load()}; }

void SetTestDrop(int drop) { g_testDrop = drop; }

static bool AskThrough(std::initializer_list<const char*> call, const std::string& title, const std::string& text, void (*yes)()) {
    g_ask = {title, text, yes, nullptr, timing::Seconds()};
    gfx::Value a[4];
    unsigned n = 0;
    for (const char* s : call) a[n++] = gfx::Value::String(s);
    if (gfx::CallGame("A", a, n)) return true;
    g_ask = {};
    return false;
}
bool AskInInventory(const std::string& title, const std::string& text, void (*yes)()) {
    return AskThrough({"parent", "confirmFeedOperation"}, title, text, yes);
}
bool AskInShop(const std::string& title, const std::string& text, void (*yes)()) {
    return AskThrough({"parent", "showTransactionPopup", "sell"}, title, text, yes);
}
void SetPopupText(const char* key, const std::string& text) {
    g_popupKey = key && !text.empty() ? key : "";
    g_popupText = g_popupKey.empty() ? std::string() : text;
}

PauseInfo GetPauseInfo() {
    PauseInfo info;
    info.frameBottom = g_frameBottom;
    info.rowStep = g_rowStep;
    info.seam = g_seam;
    info.late = g_lateRows;
    info.gameRows = static_cast<int>(g_dlg.texts.size());
    for (int i = 0; i < static_cast<int>(g_rows.size()); ++i) {
        const Choice c = Resolve(i);
        PauseRow r;
        r.action = c.code == kRowMod       ? (c.game >= 0 ? "modsettings" : "f2menu")
                   : c.code == kRowRestart ? "restart"
                   : c.code == kRowPhoto   ? "photo"
                                           : "game";
        if (c.code == kRowMod) r.label = kLabel;
        else if (c.code == kRowRestart) r.label = RestartLabel();
        else if (c.code == kRowPhoto) r.label = kPhotoLabel;
        else if (c.code >= 0 && c.code < info.gameRows) r.label = g_dlg.texts[c.code];
        r.game = c.game;
        if (c.game >= 0 && c.game < info.gameRows) r.gameText = g_dlg.texts[c.game];
        info.rows.push_back(r);
    }
    return info;
}

void ArmTestRestart() { g_armRestart = true; }
bool ReloadLastSave(void* movie) {
    g_scriptMovie = movie;
    bool ok = Restart();
    g_scriptMovie = nullptr;
    return ok;
}
unsigned SaveLoads() { return g_saveLoads; }
void NoteSaveLoad() { ++g_saveLoads; }

void WantBossList(bool on) {
    g_bossUp = false;
    g_bossWanted = on;
}
bool BossListUp() { return g_bossUp; }

uintptr_t ActiveSaveSlotFunction() { return g_activeSlotFn; }

void Install(const std::wstring& gameDir) {
    d3d9hook::AddListener(nullptr, &OnBeforeReset);
    std::wstring flag = gameDir + L"DS2Fix_pausetest";
    if (GetFileAttributesW(flag.c_str()) != INVALID_FILE_ATTRIBUTES) {
        g_testFlag = flag;
        logger::Write("Native menu TEST MODE: DS2Fix_pausetest picks the pause menu rows");
    }
    if (!gfx::Install() || !gfx::InstallExternal()) {
        logger::Write("Native menu: NOT applied");
        return;
    }
    gfx::AddInvokeFilter(OnInvoke);
    gfx::AddExternalFilter(OnExternal);
    menu::modpage::Install();

    uintptr_t getPlayer = memory::Resolve(patches::kGetPlayer);
    g_getPlayer = reinterpret_cast<GetPlayer_t>(getPlayer);
    auto* b = reinterpret_cast<const uint8_t*>(getPlayer + 6);  // mov rcx, [rip+X]: X = the game object global
    if (getPlayer && b[0] == 0x48 && b[1] == 0x8B && b[2] == 0x0D)
        g_game = reinterpret_cast<void**>(memory::RelTarget(getPlayer + 6, 3, 7));
    if (uintptr_t io = memory::Resolve(patches::kSaveIoRef))
        g_saveIo = reinterpret_cast<void**>(memory::RelTarget(io, 3, 7));
    if (uintptr_t at = memory::Resolve(patches::kLoadContinueGame)) {
        // getActiveSaveSlot for fixes/title, read before the hook rewrites the function's first bytes (the pattern
        // no longer matches after it; the call at +9 stays as it is).
        auto* b = reinterpret_cast<const uint8_t*>(at + 9);
        if (b[0] == 0xE8) g_activeSlotFn = memory::RelTarget(at + 9, 1, 5);
        hooks::Inline(g_loadHook, reinterpret_cast<void*>(at), reinterpret_cast<void*>(&LoadContinueDetour));
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    fixes::hud::AddDrawListener(&OnDraw);
    logger::Info("Native menu: Restart from checkpoint ready (getPlayer {}, loadContinueGame hook {}, game object {}, "
                 "save I/O {})",
                 g_getPlayer ? "found" : "NOT found", g_loadHook ? "on" : "NOT on", g_game ? "found" : "NOT found",
                 g_saveIo ? "found" : "NOT found");
}
}  // namespace menu::native
