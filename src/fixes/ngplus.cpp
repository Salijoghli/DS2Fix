// New Game Plus again after an NG+ run (see ngplus.h).
//
// How the game decides (media/scripts.obsp, Z6_Epilogue's level script in worlds.bin, Darksiders2.exe):
//   The epilogue graph (Z6_Epilogue_VSM) plays Z6_Epilogue_Cine, then ShowCredits (ui_credits/endgamecredits, the
//   credits roll) and then "Show New Game Plus Prompt" (base/shownewgameplus), which sets the window
//   ui_hud/endcreditshandler. Its onInitTimer (bytecode, decoded):
//       if (Save.getDisableSave() || Game.isNewGamePlus() && Game.getNightmareMode()) Game.gotoStartMenu();
//       else if (Game.getNightmareMode()) { if (!Game.isNewGamePlus()) doNewGamePlusPopup(); else Game.gotoStartMenu(); }
//       else { Game.setNightmareMode(true); doNightmareModePopup(); }   // first finish: "Nightmare unlocked"
//   and the Nightmare popup's result again: if (!Game.isNewGamePlus()) doNewGamePlusPopup(); else Game.gotoStartMenu().
//   (The first condition is compiled as A B C op op; reading the inner op as && is the only way the else branches can
//   run. The in-game check confirms it: the pop-up comes on an NG+ save with Nightmare unlocked.)
//   getNightmareMode / setNightmareMode are a saved flag of the options object (+0x3D; setNightmareMode saves the
//   options): "Nightmare unlocked".
//   So on an NG+ save the pop-up never comes: the handler goes to the title. The NG+ pop-up (ui_core/genericpopup,
//   $UI.PostGame.NewGamePlus.Header / .Confirmation): Yes calls Save.saveNewGamePlus(), No goes to the title.
//   Game.isNewGamePlus() (0x1401430A4) returns the loaded save header's +0x11.
// What the NG+ save does (saveNewGamePlus 0x1402B1C1C sets the save manager's +0x4F / +0x50 and saves; the writer
// 0x1402C3C08 with both set): header +0x12 = 1 when the save is already NG+ or was played on Nightmare (difficulty 4),
// +0x11 = 1 (NG+), the difficulty copied to the root's +0xE8, the run statistics reset with a counter at +0x7C counted
// up (+0x80 the last completion time), the world's persistent data cleared except what NewGamePlusPersistence keeps,
// and +0x13 = 0 ("not played since the NG+ start"; any later save sets it to 1). Death, his level, inventory and skills
// are written as they are. The load (0x1402B1A78, given !+0x13) starts the new run; the title shows Continue Game+
// (getGameClassification 2 / 3) and displayNewGamePlusDifficulty (NG+ and not +0x13) the difficulty choice.
// Nothing in the writer refuses an NG+ save: the only gate is the script's isNewGamePlus check.
//
// The fix: an inline hook on isNewGamePlus answers false while the active window (WindowManager +0x50, named through
// itemhelp's get-window-by-name hook, gamestate.cpp) is ui_hud/endcreditshandler. The handler pauses the game while it
// is up, and every other caller (the NG+ enemy level scale, the title, other scripts) keeps the real value. The save it
// writes is the game's own NG+ save, so it loads without DS2Fix too. A higher NG+ tier is not possible with the game's
// data alone: NG+ is one flag and one scale step (ScaleLevelInNewGamePlus: MaxPlayerLevel -> MaxNGPPlayerLevel).
#include "fixes/ngplus.h"

#include <windows.h>
#include <atomic>
#include <cstdint>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "fixes/cheats.h"
#include "fixes/gamestate.h"
#include "log.h"
#include "memory.h"
#include "ngpluslogic.h"
#include "patches.h"
#include "runsummarylogic.h"

namespace fixes::ngplus {
namespace {
SafetyHookInline g_hook;
std::atomic<bool> g_enabled{true};
std::atomic<int> g_answers{0};
void* g_loggedWindow = nullptr;  // game thread: log once per opening of the handler

bool __fastcall IsNewGamePlusDetour() {
    bool real = g_hook.call<bool>();
    if (!real) return false;
    void* active = gamestate::ActiveWindowNow();
    const char* name = active ? gamestate::WindowName(active) : nullptr;
    bool answer = ngpluslogic::Answer(g_enabled.load(std::memory_order_relaxed), real, name);
    if (!answer) {
        g_answers.fetch_add(1, std::memory_order_relaxed);
        if (active != g_loggedWindow) {
            g_loggedWindow = active;
            logger::Write("NewGamePlus: the end-game handler asked on an NG+ save: answered 'not NG+', so it offers "
                          "New Game Plus again");
        }
    }
    return answer;
}

std::atomic<int> g_forcedRun{0};

int Finished() {  // runs finished with this save, -1 = no save loaded
    auto* data = static_cast<char*>(cheats::PlayerDataObject());
    if (!data) return -1;
    __try {
        const char* tracker = *reinterpret_cast<char**>(data + runsummarylogic::kTracker);
        return tracker ? *reinterpret_cast<const int*>(tracker + runsummarylogic::kFinished) : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
}  // namespace

int Step() {
    if (const int run = g_forcedRun) return ngpluslogic::Step(true, run - 1);
    return g_hook ? ngpluslogic::Step(g_hook.call<bool>(), Finished()) : 0;
}
void ForceRun(int run) { g_forcedRun = run; }

bool Enabled() { return g_enabled.load(std::memory_order_relaxed); }
void SetEnabled(bool on) {
    if (g_enabled.exchange(on) != on)
        logger::Info("NewGamePlus: New Game Plus again {} (F2 Testing)", on ? "on" : "off (the game's own check)");
}
int Answers() { return g_answers.load(std::memory_order_relaxed); }

void Install() {
    uintptr_t fn = memory::Resolve(patches::kIsNewGamePlus);
    if (fn) hooks::Inline(g_hook, reinterpret_cast<void*>(fn), reinterpret_cast<void*>(&IsNewGamePlusDetour));
    if (!g_hook) {
        logger::Write("NewGamePlus: NOT installed (isNewGamePlus not found); the end-game pop-up stays first-run only");
        return;
    }
    logger::Write("NewGamePlus: installed (the end-game pop-up offers New Game Plus on an NG+ save too)");
}
}  // namespace fixes::ngplus
