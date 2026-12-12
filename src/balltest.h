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
// A ball is taken only after the DS2Fix_devtest commands have run (a goto has arrived) and the toolkit was idle for 2 s,
// never one resting on its puzzle's pressure plate (solved), and with "ball=<part of its name>" only that one (e.g.
// ball=DLC2_SD_Rm05 for the Shadow Helm bridge ball); balls passed over are logged. A move that doesn't hold (the ball
// reads back at its old spot 1 s later) ends in SKIP, not FAIL. "ball=<a>,<b>" checks them one after the other (a
// RESULT line each; after one, a dev goto to the next one's room, e.g. through DS2Fix_devcmd).
// Flag file content (optional): "delay=<seconds> wait=<seconds> stuck=1 ball=<name>[,<name>...]". Zero cost without the flag file.
#include <string>

namespace balltest {
// After the rolleyball fix. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace balltest
