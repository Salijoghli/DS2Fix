#pragma once
// Environment light volumes (the deferred ambient pass): each area's ambient light is a box drawn twice into the HDR
// target with one pixel shader: first the box's 12 triangles mark the stencil (no colour), then the volume adds its
// ambient (two cube maps on stages 3 / 4, alpha blend) where the stencil is not 0. Its pixel constants: c52 the
// camera position, c103 the box centre, c115 its size (x, y, z). When the camera is inside a volume the marking can
// miss most of the screen for some camera positions (Weeping Crag, Z1_OS_06: the area's volume drops from the whole
// view to a fraction for ~1 s while riding, the frame goes ~4x darker). With the camera inside, the volume covers
// everything the camera sees anyway, so its ambient is drawn without the stencil test. Pure logic; see
// src/fixes/envvolume.cpp.
#include <cmath>

namespace envvolumelogic {
constexpr int kRegCamera = 52, kRegCentre = 103, kRegSize = 115;
// Margin around the faces for "inside". 0: from outside, the box's front and back faces would both be drawn (no
// culling) and the ambient blended twice over the pixels behind it, so the camera must really be inside.
constexpr float kNearMargin = 0.0f;
constexpr unsigned kCmpNotEqual = 6;  // D3DCMP_NOTEQUAL

// The volume's ambient draw: stencil test on with "not equal", colour written, alpha blended, cube maps on 3 and 4.
inline bool IsVolumeAmbientDraw(bool stencilOn, unsigned stencilFunc, unsigned colourWrite, bool blend, bool cubes) {
    return cubes && stencilOn && stencilFunc == kCmpNotEqual && colourWrite != 0 && blend;
}

// The constants look like a camera, a box centre and a size (positions with w = 1, sizes > 0, all finite).
inline bool Plausible(const float cam[4], const float centre[4], const float size[4]) {
    for (int i = 0; i < 4; ++i)
        if (!std::isfinite(cam[i]) || !std::isfinite(centre[i]) || !std::isfinite(size[i])) return false;
    if (cam[3] != 1.0f || centre[3] != 1.0f) return false;
    for (int i = 0; i < 3; ++i)
        if (!(size[i] > 0.0f) || size[i] > 1.0e6f) return false;
    return true;
}

// Camera inside the box (size = full extent per axis, so half of it each side of the centre; if c115 were half extents
// this box is the smaller one, so the test stays on the safe side), widened by `margin` (negative: shrunk).
inline bool CameraInside(const float cam[4], const float centre[4], const float size[4], float margin = kNearMargin) {
    for (int i = 0; i < 3; ++i)
        if (std::fabs(cam[i] - centre[i]) > size[i] * 0.5f + margin) return false;
    return true;
}
}  // namespace envvolumelogic
