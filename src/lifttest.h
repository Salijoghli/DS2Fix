#pragma once
// Probe for the moving-platform camera check (one section of a combined test session). Inactive unless the flag file
// DS2Fix_lifttest is in the game folder at launch: then it deletes the flag file and, once Death has been in gameplay
// for 2 s (plus "delay=<s>"), waits for a lift ride: it does not start a lift itself (lifts are started by levers,
// crystal switches or scripts), so the player rides one, standing still on it. While fixes::camera reports a ride
// ("Camera: moving platform ride ..."), it samples each frame the game's camera height minus the platform camera's
// focus height (Death + focus height offset) and the view pitch, relative to the ride's first frame, and logs
// "LiftTest:" lines. After each ride: Death's height change, the camera carry, and the largest deviation of the
// camera-to-Death height and of the pitch. PASS needs every ride's height deviation within the tolerance (default 6
// units; Death's height must change by at least 50 units for the ride to count). "RESULT PASS|FAIL|SKIP" after
// "rides=<n>" rides (default 1), SKIP when none came within "timeout=<s>" (default 900) of the start.
// Flag file content "log": log only (a sample line every 0.5 s during rides, no verdict but "RESULT LOGGED");
// "tolerance=<units>" changes the tolerance.
#include <string>

namespace lifttest {
// After camera. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace lifttest
