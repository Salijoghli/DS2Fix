#pragma once
// Measuring probe for the jump camera hold (test only; no PASS / FAIL on looks, numbers for the user).
// Inactive unless the flag file DS2Fix_jumpcamtest is in the game folder at launch: then it deletes the flag file and,
// once Death has been in gameplay for 2 s (+ "delay=<s>"), notes where he stands and runs every case twice in a row:
// off (the game's camera) and hold ("Jump camera: hold through jumps" on). The switch is put back at the end. Before
// each run Death is put back where he stood (dev toolkit pos=), turned to the case heading (face=), the camera is
// turned (mouse moves) to the same yaw and pitch every time, then he stands 1.5 s. Cases (keys from the gameplay
// bindings; W = forward):
//   stand     jump in place                      run       W held, jump at 0.7 s, W let go at 1.6 s
//   double    jump, jump again at 0.2 / 0.35 / 0.5 s (Death has no double jump on foot: should look like stand)
//   aircombo  jump, primary attack at 0.3 / 0.55 / 0.8 / 1.05 s
//   slam      jump, secondary attack at 0.3 / 0.45 s (an air slam with a heavy secondary: equip one with the dev
//             toolkit's equip= first)
//   dodge     evade on the ground                airdodge  jump, evade at 0.3 s
//   ledge     W held until Death drops 40 below the start (at most 3 s): a walk off a real edge. Only with
//             "ledge=<region>/<x>,<y>,<z>" and "ledgeface=<x>,<y>,<z>": after the other cases the probe travels there
//             (goto=) and runs it facing ledgeface.
// Every gameplay camera matrix of a case goes into DS2Fix_jumpcam.csv in the game folder (one row per rendered frame:
// the game's camera and the camera after the jump hold, Death's focus point, hold / release flags, move state index),
// and each case logs a "JumpCamTest: case" summary and its move states. tools/jumpcam.py turns the CSV into the
// per-case table (landing offset, catch-up time, largest one-frame steps).
// "JumpCamTest: SHOT <rep>_<mode>_<case>_<nn>" every "shot=<s>" (default 0.25, 0 = none) in the first 3.5 s of a case,
// first repetition only. Flag file: "rounds=<n>" repetitions (1-3), "delay=<s>", "weaponkey=0x.." / "evadekey=0x.."
// override keys, "cases=stand,run,..." a subset, "heading=<deg>" the case heading (default: the camera's yaw at the
// start). Death needs open flat ground with headroom.
#include <string>

namespace jumpcamtest {
void Install(const std::wstring& gameDir);
}  // namespace jumpcamtest
