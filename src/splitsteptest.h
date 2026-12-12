#pragma once
// Probe for the middle-click split footstep loop (TODO: with keyboard movement, a middle-click Soul Splitter split
// while running left the left-behind body with its running footstep sound looping; F2 Dev > Testing "Middle-click
// split: stop first", gearscroll SetSplitStill). Inactive unless the flag file DS2Fix_splitsteptest is in the game
// folder at launch: then it deletes the flag file and, once Death has been in gameplay for 2 s (plus "delay=<s>"),
// selects Soul Splitter with the wheel (rejoins first if split) and runs tries, alternating the switch off / on
// ("tries=<n>" per value, 1-8, default 5), running Forward and Back by turns (keys read from the input map):
//   hold the move key 1.5 s, middle click (held 0.3 s), keep the key 1 s after the split, release, then a 3 s window
//   (split + 2 s .. + 5 s) in which it counts step-like Wwise events (foot / step / walk / run / jog) and animation
//   sound triggers per object (SoundComponent +0x18 -> +0x18; "you" = the body in control), and reads the position of
//   every other object that fired a trigger since the split (moved = more than 30 units over the window); then a middle
//   click rejoins.
// Then one try from standing with the switch on, and one control try (run and stop without a split).
// Per try: "SplitStepTest: try <n> (stop first on|off, ...): split after <ms> ms; window: step-like <n> [names];
// triggers you <a>, others <b> [...]; other bodies moved ...". Verdict "SplitStepTest: RESULT PASS|FAIL|SKIP":
// PASS = every off try has footsteps (step-like events or other-body triggers) in the window and no on try has;
// SKIP "not reproduced" = no off try had them. The switch is left as it was at the start.
#include <string>

namespace splitsteptest {
// After fixes::audio, keymove and gearscroll. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace splitsteptest
