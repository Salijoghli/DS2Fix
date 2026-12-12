#pragma once
// Measuring probe for the jump camera switches (test only; no PASS / FAIL on looks, numbers for the user).
// Inactive unless the flag file DS2Fix_jumpcamtest is in the game folder at launch: then it deletes the flag file and,
// once Death has been in gameplay for 2 s (+ "delay=<s>"), notes where he stands and runs every case in three modes:
// off (both F2 switches off: the game's camera), hold ("Jump camera: hold through jumps" on), shake (hold and "skip the
// landing shake" on). The switches are put back at the end. Before each case Death is put back where he stood
// (dev toolkit pos=) and left standing 2 s. Cases (keys from the gameplay bindings; W = forward):
//   stand     jump in place                      run       W held, jump at 0.7 s, W let go at 1.6 s
//   double    jump, jump again at 0.35 s          aircombo  jump, primary attack at 0.3 / 0.55 / 0.8 / 1.05 s
//   slam      jump, secondary attack 4x from 0.3  dodge     evade on the ground
//   airdodge  jump, evade at 0.3 s                fall      put 600 units above the spot (pos=), falls and lands
// Every gameplay camera matrix of a case goes into DS2Fix_jumpcam.csv in the game folder (one row per rendered frame:
// the game's camera and the camera after the jump hold, Death's focus point, hold / release flags, move state index),
// and each case logs a "JumpCamTest: case" summary (rise, camera travel, largest one-frame steps, landing time,
// catch-up, shake, framing) and its move states. tools/jumpcam.py turns the CSV into the per-case table.
// "JumpCamTest: SHOT <rep>_<mode>_<case>_<nn>" every "shot=<s>" (default 0.25, 0 = none) in the first 3.5 s of a case,
// first repetition only. Flag file: "rounds=<n>" repetitions (1-3), "delay=<s>", "weaponkey=0x.." /
// "evadekey=0x.." override keys, "cases=stand,run,..." a subset. Death needs open flat ground with headroom.
#include <string>

namespace jumpcamtest {
void Install(const std::wstring& gameDir);
}  // namespace jumpcamtest
