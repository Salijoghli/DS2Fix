#pragma once
// Probe for sounds that don't play (the roll sound check). Inactive unless the flag file DS2Fix_soundtest is in the
// game folder at launch: then it deletes the flag file and, once Death has been in gameplay for 2 s, rolls a number of
// times at each of a few gameplay frame rate caps and logs "SoundTest:" lines.
// Each roll: hold Forward, press Evade (GAMEPLAY_BLOCK) after 0.2 s, release Forward at 1.0 s, the roll's window ends
// at 1.3 s, the next starts 0.5 s later. Per roll it logs Death's move states (a roll is counted as performed when one
// of them is named like a roll / evade / dodge), how many animation sound triggers fired (SoundComponent::playSoundId
// calls; and how many played nothing) and which sound events the game posted to Wwise (refused ones marked).
// Per phase (frame rate cap): the measured fps, rolls performed, and for every event that came with most rolls (the
// roll's own sounds) the rolls it was missing from, plus voices stopped by the voice limit and refused events during
// the phase. Then "SoundTest: RESULT PASS|FAIL|SKIP": PASS = every such event came with every performed roll in every
// phase; SKIP = no roll seen. The trigger callers (return addresses) are logged once, to find the animation trigger code.
// Needs: Death on open, flat ground with room ahead (rolls go forward), no enemies, the game window in the foreground or a test session.
// Flag file content: "delay=<s>" waits that much longer before starting, "rolls=<n>" rolls per phase (2-32,
// default 8), "fps=60,0,30" the gameplay caps of the phases (0 = uncapped; default 60,0), "rollkey=0x.." /
// "forwardkey=0x.." override the keys (Windows VK codes). The frame rate cap goes back to [FrameLimiter] MaxFps after.
#include <string>

namespace soundtest {
// After fixes::audio and keybinds. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace soundtest
