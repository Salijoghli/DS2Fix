#pragma once
// Soul Splitter + aim probe (the v0.6.0 "aim stuck" report). Inactive unless the flag file DS2Fix_splitaimtest is in the
// game folder at launch: then it deletes the flag file and, once Death has been in gameplay for 2 s (plus
// "delay=<s>"), logs "SplitAimTest:" lines. Driven by hand (keyboard): select a real gear (Deathgrip), aim (aim key),
// select Soul Splitter with the wheel / split with middle click, switch to the other body and back, use the gear key /
// middle click, then press the aim key while the aim camera is up. It logs: the controlled body changes (split bodies
// are separate gear owners), aim camera up / down (and on which body), Soul Splitter selection, and every aim key press
// DS2Fix held back or passed with Soul Splitter selected. Each passed press is a check: the aim camera must be gone
// within 1 s ("aim left" ok / FAILED). The aim camera up with Soul Splitter selected for 20 s without a press is logged
// as a possible stuck aim. Carrying something (bomb ball, stone, gun) with Soul Splitter selected: logs who gets the
// middle click; anything but the game (throw) is FAILED. Every middle click that used Soul Splitter logs whether a
// push ball was held and the move state (to find a carry the checks miss); one while carrying is FAILED. Ball recipe:
// in the Abyssal Forge, pick up a push ball with Soul Splitter selected, middle click: the ball must be thrown. "timeout=<s>" (default 900); ends early after 3 checks. Ends with
// "SplitAimTest: RESULT PASS|FAIL|SKIP <summary>" (SKIP: no press while aiming with Soul Splitter selected).
// "pad=1" (with DS2Fix_padtest at launch; Soul Splitter and a holdable gear owned: devtest gear=soulsplitter,
// gear=deathgrip) drives the virtual pad itself: D-pad right to Soul Splitter, RT must split (a new splitApart),
// hold B (logged only: whether it switched souls), RT must rejoin (no new split, control back on the first body),
// D-pad to a holdable gear and RT must not split (the gear's move states are logged), back to Soul Splitter and RT
// must split again, RT rejoins. Each RT waits (up to 4 s) for a free state: a state that keeps the button gets it
// (the game's, by design). Each step logs "SplitAimTest: pad: <check> ok|FAILED"; the round ends the probe. With pad=1, delay= counts
// gameplay time outside menus and loads (tools/regress.py's "played" clock), not unbroken HUD-up time.
// "key=1" (Soul Splitter and a holdable gear owned) runs the keyboard round (after the pad round when both are on):
// "use gear" (GAMEPLAY_POWERATTACK, gameplay context) is bound to G for the round through the game's SetBinding (not
// saved; middle click again at the end), the wheel steps to Soul Splitter, middle click must not split, G must split
// and rejoin, with F2 Testing "Gear keys follow Key Bindings" off G must do nothing (the 0.7 behaviour), back on
// middle click the wheel must switch gear, with the game's gear scroll (GEAR_SCROLLUP) bound to the wheel for a moment
// it must be left to the game, and middle click must split and rejoin. Each step logs "SplitAimTest: key: <check> ok|FAILED".
#include <string>

namespace splitaimtest {
// After fixes::gun and gearscroll. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace splitaimtest
