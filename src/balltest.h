#pragma once
// Probe for the push ball put-back (src/fixes/rolleyball.cpp). Inactive unless the flag file DS2Fix_balltest
// is in the game folder at launch: then it deletes the flag file and logs "BallTest:" lines:
//   1. waits (up to `wait` seconds of gameplay, default 900) until one of the four covered balls updates (Death in
//      the Drenchfort's room 01, 07 or 13), then `delay` more seconds (default 3);
//   2. shortens the fix's wait to 2 s and drops the ball 3000 units under its placed position with the game's
//      setPosition, as if it had fallen out of the room;
//   3. checks that the fix put it back: within 10 s a new put-back, and 2 s later the ball within 300 units of its
//      placed position. "BallTest: RESULT PASS|FAIL|SKIP ..." at the end (SKIP: no covered ball came up in time).
// Needs a save in the Drenchfort (the entrance room is enough; the ball can be on its statue or anywhere in the room).
// With "stuck=1" it checks the stuck rule of the Abyssal Forge balls instead (any save; the dev toolkit can take Death
// there, docs/test-recipes.md): it waits for a DLC ball with a stuck rule, shortens the stuck wait to 8 s and moves the
// ball into its trap (the Shadow Helm bridge ball onto the bridge) or 200 units from Death (the others: Death must
// stand still next to it), then expects a put-back for "stuck" within 40 s and the ball back on its spot 2 s later.
// Flag file content (optional): "delay=<seconds> wait=<seconds> stuck=1". Zero cost without the flag file.
#include <string>

namespace balltest {
// After the rolleyball fix. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace balltest
