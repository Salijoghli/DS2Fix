#pragma once
// Probe for the pickup guns (Salvation, the angel gun on Earth; fixes::gun and the No gun overheat cheat). Inactive
// unless the flag file DS2Fix_earthguntest is in the game folder at launch: then it deletes the flag file and, once
// Death has been in gameplay for 2 s (plus "delay=<s>"), waits until he holds a pickup gun (a UseAmmo ProjectileWeapon
// updating while the aim camera runs). Needs a save on Earth with the gun in hand or next to Death.
// It logs "EarthGunTest:" lines:
//   - the gun: class, RangedWeaponDesc values (ammo, movement spread, reticle) and every fire description it uses
//     (cooldown, charge, recoil, overheat);
//   - each shot: heat, shots in a row, cooldown; overheat start / end and how long the gun was locked;
//   - each recoil kick (from its start in the weapon's animation event): the picked kick height (0 = removed by No
//     recoil), which key fired it, and how far the aim camera's own pitch / yaw (where the kick goes: TargetCameraState
//     +0xA4 / +0xA0) and the rendered view pitch moved in the next 0.6 s against the view just before the kick;
//   - the aim camera (distance, FOV, side / up offset, yaw / pitch), the rendered FOV, the reticle scale and spread,
//     standing vs walking, each split into firing (a shot in the last 1.2 s) and not firing; every 5 s, every 0.25 s
//     while walking, and in the summary;
//   - each jump key press while holding the gun: Death's move state before and whether he left the ground within
//     0.6 s;
//   - each interact key press: the active context (0 = none: with a gun the game drops it; 7 = pick up item, 15 =
//     pick up the gun), held back / passed by the hold to drop, and whether the gun was still in hand after the hold
//     time + 1.2 s.
// Options in the flag file: "game" = act like the game (recoil, movement spread and drop on a tap are left as the game
// has them) to see vanilla behaviour; "auto" = drive the keys itself once the gun is held (walk without firing, aim with
// the gun's aim key, walk, fire taps, hold fire and walk, two charged shots, jump; then the hold to drop: tap interact
// (DS2Fix: kept), pick the gun up again if the tap dropped it, hold interact for the hold time + 0.3 s (at least 0.6 s:
// dropped), tap again to pick it up; each checked "ok" / "FAILED" in the summary); "chest" (with "auto") = Death
// starts next to a closed chest with the gun in hand: the first step taps interact there and checks that the game
// used the press (the chest opens) and the gun stayed in hand ("tap at a chest opens it"; then the script waits 4 s
// and runs as above);
// "timeout=<s>" (default 1800). Ends with "EarthGunTest: RESULT LOGGED <summary>" (or SKIP when no gun was held).
#include <string>

namespace earthguntest {
// After fixes::gun and camera. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace earthguntest
