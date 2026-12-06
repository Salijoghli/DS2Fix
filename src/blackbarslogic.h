#pragma once
// Black bars (letterbox) the game draws over the picture: the decision and the game's own bar height, so the
// setting's switch and the probe's expected values are unit tested (tests/test_blackbars.cpp). See
// src/fixes/blackbars.cpp for where the game draws them.

namespace blackbarslogic {
// The camera keeps two sets of bars. Cinematic: in-engine scenes (DSCinematic with ShowBars) and the scene camera
// of scripted animations (AnimCameraState with ShowCinematicBars: finishers, some interactions). Focus: the lock-on
// camera (FocusCameraState and ForcedFocusCameraState).
enum class Kind { Cinematic = 0, Focus = 1 };

// Whether DS2Fix keeps the game from drawing that set: [Camera] NoCutsceneBars / NoLockOnBars.
inline bool Hide(Kind k, bool noCutsceneBars, bool noLockOnBars) {
    return k == Kind::Cinematic ? noCutsceneBars : noLockOnBars;
}

// The height in pixels of each bar (top and bottom) as the game computes it before drawing (0x1402D9D70), for a
// w x h camera viewport: the bars cut the picture to 2.35:1 (to 16:9 on screens narrower than 1.7:1, e.g. 16:10 and
// 4:3), scaled by how far the bars have slid in (amount 0..1) and by the set's size (the camera's: 1.0 cinematic,
// 0.4 lock-on). The game draws nothing when the result is 0 or less (ultrawide screens wider than 2.35:1), or while
// the amount is 0.0001 or less.
inline float BarHeight(float w, float h, float amount, float size) {
    if (w <= 0 || h <= 0 || !(amount > 0.0001f)) return 0;
    float aspect = w / h;
    float target = aspect < 1.7f ? 1.7777778f : 2.3529413f;
    float bar = (w / aspect - w / target) * (amount * 0.5f) * size;
    return bar > 0 ? bar : 0;
}
}  // namespace blackbarslogic
