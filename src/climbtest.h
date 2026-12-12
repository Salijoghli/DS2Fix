#pragma once
// Climbing and moving at different frame rates (web sweep: vine walls lock movement, climbing fails above ~140 FPS;
// see docs/development.md, known bug #32-#33 and src/fixes/climb.cpp, which scales the climb and move states'
// per-frame stuck checks with dt). Inactive unless the flag file DS2Fix_climbtest is in the game folder at launch (it
// listens to the climb update and the move stuck check through the fix's hooks; nothing extra is hooked): it deletes
// the flag file and logs "ClimbTest:" lines. Input through the virtual pad (needs DS2Fix_padtest at launch): the
// stick is turned from world directions with the rendered camera; on the wall Up / Right / Left / Down are stick axes.
//   1. after `delay` seconds of gameplay (default 5) and once the dev toolkit is idle, finds a wall: for each `spot`
//      it travels there (goto=<region>/<pos> when the spot names a region other than the last, else pos=), turns
//      Death toward the spot's face point, pushes the stick toward it and taps Jump (A) (twice) and waits up to 3 s for the climb update
//      (PlayerClimb, patches.h kClimbUpdate) to run for 0.3 s. The first spot that climbs is used.
//   2. for each phase in `phases` (default 144:0,144:1,60:0,60:1 = gameplay cap : both stuck checks per time 1/0) it
//      sets the cap and the switches, gets on the wall at the spot, and climbs Up / Right / Left / Down for `step`
//      seconds each (default 1.5), then Up + Jump; per segment one line: path speed while climbing, displacement,
//      frame time, refused moves (+0x54) and stuck counter max (+0xF4), how often Death left the climb. Death is put
//      back on the wall when a segment starts off it.
//   3. then each `mrun` (place, face point, seconds of Forward) per phase: walking into walls / slopes, off ledges,
//      falls: path speed, height change, the move checks seen (per move state vtable), stuck counter max and refused.
//   4. "ClimbTest: RESULT DONE" with a summary per phase (or SKIP when no spot climbs).
// Flag file lines: delay=<s>  step=<s>  phases=<cap>:<fix>,...  spot=[<region>|]x,y,z|fx,fy,fz  (repeatable)
//                  mrun=x,y,z|fx,fy,fz|<seconds>  (repeatable; offsets from the wall spot when a wall was found:
//                  +y toward the wall, +x to its right, +z up; else absolute)
#include <string>

namespace climbtest {
void Install(const std::wstring& gameDir);
}  // namespace climbtest
