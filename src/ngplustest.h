#pragma once
// Probe for New Game Plus again (src/fixes/ngplus.cpp). Inactive unless the flag file DS2Fix_ngplustest is in the game
// folder at launch: then it deletes the flag file and logs "NgplusTest:" lines. Load an NG+ save (the end-game pop-up
// must be one the game would refuse):
//   1. after `delay` seconds of gameplay (default 5) it switches the dev save guard on and opens the end-game handler
//      as the epilogue's "Show New Game Plus Prompt" module does (WindowManager.setWindow(ui_hud/endcreditshandler));
//   2. waits for the pop-up (an overlay over the handler: ui_core/genericpopup, unnamed in the window log; the fix
//      answered "not NG+"): SHOT
//      ngplus_popup;
//   3. choose=yes: Space (held 0.2 s) accepts (Enter does nothing there); then waits for the redirected save (%TEMP%\DS2Fix dev saves, newer than
//      the probe start) and reads its header: a fresh NG+ start (NG+ 1, +0x12 1, played 0) at the same level =
//      PASS; then the title (SHOT ngplus_title). choose=no: Escape, then the title. choose=none (default): stops at
//      the pop-up (PASS when it showed).
//   "NgplusTest: RESULT PASS|FAIL|SKIP ...": SKIP when the loaded save isn't NG+ (vanilla offers it anyway).
// Never writes a real save: every save after step 1 goes to the dev saves folder. Flag file content (optional):
// "delay=<seconds>", "choose=yes|no|none". Zero cost without the flag file.
#include <string>

namespace ngplustest {
void Install(const std::wstring& gameDir);  // after the dev toolkit and the NG+ fix
}  // namespace ngplustest
