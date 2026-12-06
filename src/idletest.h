#pragma once
// Probe for footstep sounds while Death stands still (reported in play: a steady walking sound while idle, keyboard and
// mouse). Inactive unless the flag file DS2Fix_idletest is in the game folder at launch: then it deletes the flag file
// and, once Death has been in gameplay for 2 s, runs phases of `secs` seconds each, alternating smooth keyboard
// movement on / off (fixes::keymove::SetSmoothForTest; the ini is not written), starting with on. It sends no input:
// the player leaves the keyboard alone. Per second it logs ("IdleTest:") the keyboard move stick reads (how many, how
// many non-zero, as the game made them and as sent on), Death's move states, animation sound triggers (and the object
// each belongs to: the body you control, a Soul Splitter twin, an NPC)
// (SoundComponent::playSoundId calls, the ones that played something) and the sound events posted to Wwise. Per phase
// a summary; then "IdleTest: RESULT PASS|FAIL|SKIP": FAIL = sound triggers or step-like events (names with foot /
// step / walk / run / jog) while every stick read was zero, with which phases had them (only with smooth movement on
// = DS2Fix's; in both = not the smooth movement). SKIP = a key was used in every phase, or gameplay was left.
// Flag file content: "secs=<n>" seconds per phase (5-120, default 15), "phases=<n>" (2-8, default 4),
// "delay=<s>" waits that much longer before starting.
#include <string>

namespace idletest {
// After fixes::audio and fixes::keymove. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace idletest
