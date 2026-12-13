#include <doctest/doctest.h>

#include <cmath>

#include "envvolumelogic.h"

using namespace envvolumelogic;

// The Weeping Crag step (Z1_OS_06, 2026-12-11): volume B and the camera at the darkening.
static const float kCentreB[4] = {16733.3f, -771.0f, 13645.2f, 1.0f};
static const float kSizeB[4] = {3500.0f, 5000.0f, 2500.0f, 0.1f};
static const float kCamStep[4] = {15461.5f, -288.2f, 12871.4f, 1.0f};

TEST_CASE("envvolume: the ambient draw is the stencil-tested, blended one with two cube maps") {
    CHECK(IsVolumeAmbientDraw(true, 6, 0xF, true, true));
    CHECK_FALSE(IsVolumeAmbientDraw(true, 8, 0, false, true));    // the marking draw: stencil always, no colour
    CHECK_FALSE(IsVolumeAmbientDraw(false, 6, 0xF, true, true));  // no stencil test: nothing to change
    CHECK_FALSE(IsVolumeAmbientDraw(true, 6, 0xF, true, false));  // other shaders
    CHECK_FALSE(IsVolumeAmbientDraw(true, 6, 0xF, false, true));
}

TEST_CASE("envvolume: the camera at the crag step is inside volume B") {
    REQUIRE(Plausible(kCamStep, kCentreB, kSizeB));
    CHECK(CameraInside(kCamStep, kCentreB, kSizeB));
    CHECK(CameraInside(kCamStep, kCentreB, kSizeB, 0.0f));
}

TEST_CASE("envvolume: other volumes of that frame do not contain the camera") {
    const float a[4] = {3413.6f, -4198.4f, 13684.8f, 1.0f}, aSize[4] = {12500.0f, 15000.0f, 5000.0f, 0.1f};
    const float c[4] = {18304.3f, 2400.0f, 13622.2f, 1.0f}, cSize[4] = {150.0f, 200.0f, 150.0f, 0.1f};
    const float d[4] = {17211.3f, 2563.0f, 13273.2f, 1.0f}, dSize[4] = {1400.0f, 800.0f, 250.0f, 0.1f};
    CHECK_FALSE(CameraInside(kCamStep, a, aSize));
    CHECK_FALSE(CameraInside(kCamStep, c, cSize));
    CHECK_FALSE(CameraInside(kCamStep, d, dSize));
}

TEST_CASE("envvolume: inside means inside the faces; a margin widens or shrinks the box") {
    const float centre[4] = {0, 0, 0, 1}, size[4] = {100, 100, 100, 0};
    float cam[4] = {49.5f, 0, 0, 1};
    CHECK(CameraInside(cam, centre, size));
    CHECK_FALSE(CameraInside(cam, centre, size, -1.0f));
    cam[0] = 50.5f;  // just outside the x face: front and back faces would both be drawn
    CHECK_FALSE(CameraInside(cam, centre, size));
    CHECK(CameraInside(cam, centre, size, 1.0f));
    cam[0] = -49.0f;
    cam[2] = 51.0f;
    CHECK_FALSE(CameraInside(cam, centre, size));
}

TEST_CASE("envvolume: implausible constants are left alone") {
    const float centre[4] = {0, 0, 0, 1}, size[4] = {100, 100, 100, 0};
    float cam[4] = {0, 0, 0, 1};
    CHECK(Plausible(cam, centre, size));
    cam[3] = 0.0f;  // not a position
    CHECK_FALSE(Plausible(cam, centre, size));
    cam[3] = 1.0f;
    const float zero[4] = {0, 100, 100, 0};
    CHECK_FALSE(Plausible(cam, centre, zero));
    const float nan[4] = {NAN, 0, 0, 1};
    CHECK_FALSE(Plausible(cam, nan, size));
}

TEST_CASE("envvolume: a zone of another type seen through a doorway is left out") {
    CHECK(SkipDoorwayZone(2, 1));         // the Tree's interior seen from outdoors
    CHECK(SkipDoorwayZone(1, 2));         // the outside seen from inside
    CHECK_FALSE(SkipDoorwayZone(1, 1));   // another outdoor zone: combined as before
    CHECK_FALSE(SkipDoorwayZone(2, -1));  // nothing combined yet: the game's choice
    CHECK_FALSE(SkipDoorwayZone(-1, 1));
    CHECK_FALSE(SkipDoorwayZone(0, 1));   // a room without the sun behind a dungeon doorway: as before
    CHECK_FALSE(SkipDoorwayZone(1, 0));
}

TEST_CASE("envvolume: a volume without cube maps (cave Z2_OS_08_06) is left out, both draws") {
    // The cave volume and the camera at the black-out (2026-12-13 frame capture).
    const float centre[4] = {29425.0f, -13498.2f, -2405.1f, 1.0f}, size[4] = {2500.0f, 2500.0f, 2500.0f, 0.1f};
    const float cam[4] = {29729.2f, -13898.2f, -2616.8f, 1.0f};
    CHECK(IsVolumeDraw(true, kCmpAlways, 0, false));    // marking
    CHECK(IsVolumeDraw(true, kCmpNotEqual, 0xF, true));  // ambient
    CHECK_FALSE(IsVolumeDraw(true, kCmpAlways, 0xF, false));
    CHECK_FALSE(IsVolumeDraw(false, kCmpAlways, 0, false));
    CHECK_FALSE(IsVolumeDraw(true, kCmpNotEqual, 0xF, false));
    CHECK(SkipVolumeWithoutCubes(true, true, true, false, false, true, cam, centre, size));
    // its neighbours have cube maps: drawn as the game draws them
    CHECK_FALSE(SkipVolumeWithoutCubes(true, true, true, true, true, true, cam, centre, size));
    CHECK_FALSE(SkipVolumeWithoutCubes(true, true, true, true, false, true, cam, centre, size));
    // another shader, other states, nothing bound, or constants that are not a volume's
    CHECK_FALSE(SkipVolumeWithoutCubes(false, true, true, false, false, true, cam, centre, size));
    CHECK_FALSE(SkipVolumeWithoutCubes(true, true, true, false, false, false, cam, centre, size));
    CHECK_FALSE(SkipVolumeWithoutCubes(true, false, true, false, false, true, cam, centre, size));
    const float noFade[4] = {2500.0f, 2500.0f, 2500.0f, 0.0f};
    CHECK_FALSE(SkipVolumeWithoutCubes(true, true, true, false, false, true, cam, centre, noFade));
    const float notPos[4] = {29729.2f, -13898.2f, -2616.8f, 0.0f};
    CHECK_FALSE(SkipVolumeWithoutCubes(true, true, true, false, false, true, notPos, centre, size));
}
