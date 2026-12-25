#pragma once
// Environment light volumes (the deferred ambient pass): each area's ambient light is a box drawn twice into the HDR
// target with one pixel shader: first the box's 12 triangles mark the stencil (no colour), then the volume adds its
// ambient (two cube maps on stages 3 / 4, alpha blend) where the stencil is not 0. Its pixel constants: c52 the
// camera position, c103 the box centre, c115 its size (x, y, z). When the camera is inside a volume the marking can
// miss most of the screen for some camera positions (Weeping Crag, Z1_OS_06: the area's volume drops from the whole
// view to a fraction for ~1 s while riding, the frame goes ~4x darker). With the camera inside, the volume covers
// everything the camera sees anyway, so its ambient is drawn with the stencil test passing everywhere (still on, so
// the draw clears the box's marks for the next volume). Pure logic; see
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

// Camera inside the box, widened by `margin` (negative: shrunk). c115 is the volume's HALF extent per axis (Vulgrim
// report, 2026-12-13): the volume shader fades its ambient out at |world - c103| = c115 (alpha = 0 beyond; ProbeTrans
// c0..c3 is a pure translation by -c103), and the engine's bounds for these volumes are centre +- size * 0.5 with
// size = 2 * c115 (0x1408C0A24). Reading it as the full size tested the inner half only: a camera in the
// outer half (Vulgrim's ground, inside the crag's volume B) was left to the game's marking, whose misses switch the
// shade there as the camera moves.
inline bool CameraInside(const float cam[4], const float centre[4], const float size[4], float margin = kNearMargin) {
    for (int i = 0; i < 3; ++i)
        if (std::fabs(cam[i] - centre[i]) > size[i] + margin) return false;
    return true;
}

// A volume without its cube maps (the cave at Z2_OS_08_06, 2026-12-13): the box's two draws come with a plain 2D
// texture (the engine's 1x1 stand-in) on stages 3 and 4, which the shader samples as cube maps: its ambient comes out
// black, alpha blended over whatever the volumes drawn before it put there. The volumes' draw order changes with the
// camera's yaw, so a black box drawn after its neighbour erased the neighbour's ambient (a cave wall going black past
// one yaw, back when turning back), and drawn before it changed nothing. Both draws of such a volume are left out (no
// stencil marks, no colour): the picture the game shows when it draws that volume first.
constexpr unsigned kCmpAlways = 8;  // D3DCMP_ALWAYS
// One of a volume's two draws by its states: the marking draw (stencil always, no colour) or the ambient draw.
inline bool IsVolumeDraw(bool stencilOn, unsigned stencilFunc, unsigned colourWrite, bool blend) {
    if (!stencilOn) return false;
    if (stencilFunc == kCmpAlways) return colourWrite == 0;
    return stencilFunc == kCmpNotEqual && colourWrite != 0 && blend;
}
// The draw is the volume shader's (the pixel shader seen on volume ambient draws with cube maps), its stages 3 and 4
// hold textures that are not cube maps, and the constants are a volume's (size's w = the edge fade, 0..1).
inline bool SkipVolumeWithoutCubes(bool volumeShader, bool tex3, bool tex4, bool cube3, bool cube4, bool volumeStates,
                                   const float cam[4], const float centre[4], const float size[4]) {
    if (!volumeShader || !volumeStates || !tex3 || !tex4 || cube3 || cube4) return false;
    return Plausible(cam, centre, size) && size[3] > 0.0f && size[3] < 1.0f;
}
// ---- The box must not be cut off at the far plane
// With the camera inside, the volume's ambient reaches the screen through the box's back faces. What of them lies beyond the far
// plane is clipped, and the scene there stays without ambient: a black area with straight edges that changes as the camera turns
// (the title's camera, whose far plane is nearer than the box's far corners). The draw has no depth test, so its depth may be anything:
// z = w / 2 is never clipped, and w > 0 clips what is behind the camera.
// m = the vertex shader's world-view-projection, a register per output (x, y, z, w), each dotted with the position. True if it is a
// perspective one (the z row runs along the w row); z = the row to draw with, farPlane = where it clips now.
inline bool Unclipped(const float m[16], float z[4], float& farPlane) {
    const float *zr = m + 8, *wr = m + 12;
    const double ww = double(wr[0]) * wr[0] + double(wr[1]) * wr[1] + double(wr[2]) * wr[2];
    const double zz = double(zr[0]) * zr[0] + double(zr[1]) * zr[1] + double(zr[2]) * zr[2];
    const double zw = double(zr[0]) * wr[0] + double(zr[1]) * wr[1] + double(zr[2]) * wr[2];
    if (!(ww > 0.25 && ww < 4) || !(zw > 0) || !(zw * zw > 0.9999 * zz * ww)) return false;
    const double a = zw / ww, b = zr[3] - a * wr[3];  // z = a w + b; the far plane is z = w
    farPlane = a > 1 && b < 0 ? static_cast<float>(b / (1 - a)) : 0;
    for (int i = 0; i < 4; ++i) z[i] = wr[i] * 0.5f;
    return true;
}
}  // namespace envvolumelogic
