#pragma once
// Portal flights at the current frame rate (docs/development.md, known bug #34: in the Ivory Citadel the Soul Splitter statue,
// launched through two charged Voidwalker portals, stops short at the grate above ~60 FPS; Death himself can fall
// short the same way). Inactive unless the flag file DS2Fix_portaltest is in the game folder at launch: it deletes the
// flag file, hooks the portal exit state's update (PlayerPortalExit, patches.h kPortalExitUpdate) and logs
// "PortalTest:" lines for every character that leaves a portal:
//   - the start: who (the player character or another one, e.g. the statue body), the push-out speed (+0x140), the
//     frame rate (updates per second) and the dt the state gets, whether DS2Fix's move check fix is on;
//   - the exit point (when the state is through the portal) and then once a second: horizontal distance from the exit
//     point and the speed over that second, height change, the stick (the move check only runs while it is pushed),
//     the move check's stuck counter (+0xF4) and whether it blocked the state (+0x54);
//   - the end of the flight (the state left, then up to 3 s until the body stops): total horizontal distance, time,
//     average speed, where it stopped and the closest it came to the Ivory Citadel grate (Z3_LD_Rm08 entrance grate,
//     29517, 42141, where the Z3_LD_Rm02 statue must land).
// After `count` flights (default 1): "PortalTest: RESULT PASS" when a flight that started near the grate (within 4000
// units) reached it (within 200 units horizontally, or dropped through it), FAIL when it stopped short (with the
// closest distance), SKIP when no flight was near the grate (the measurements are still logged) or none came within
// `wait` seconds of gameplay (default 1800).
// Compare the lines at 60 FPS and at 144+ ([FrameLimiter] MaxFps, or `fps=` below), and with F2 Dev > Testing "Move:
// stuck check per time" on and off.
// Flag file content (optional): "count=<n> wait=<s> fps=<cap>" (fps: a gameplay frame cap for this session, 0 =
// uncapped; default: leave the frame rate as it is). Zero cost without the flag file (no hook).
#include <string>

namespace portaltest {
void Install(const std::wstring& gameDir);
}  // namespace portaltest
