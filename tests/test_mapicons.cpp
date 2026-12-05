#include <doctest/doctest.h>

#include <cmath>
#include <vector>

#include "mapiconlogic.h"

using namespace mapiconlogic;

namespace {
// collectibles.cpp's numbers: the quest marker size and the spread (fractions of the icon size).
constexpr float kMarker = 48.0f, kNear = 0.75f, kRadius = 0.5f;

struct Pt {
    float x, y;
};

// Screen pixels from world x on an orthographic full map view `viewW` world units across `vpW` pixels.
float Px(float worldDx, float viewW, float vpW) { return worldDx / viewW * vpW; }

// What collectibles.cpp does for one frame.
void SpreadFrame(std::vector<Pt>& items, float viewW, float scale, float vpW) {
    float per = WorldPerUnit(viewW, scale, vpW);
    Spread(items, kMarker * kNear * per, kMarker * kRadius * per);
}

float Dist(const Pt& a, const Pt& b) { return std::hypot(a.x - b.x, a.y - b.y); }
}  // namespace

TEST_CASE("an icon covers as much of the map as the game's quad drawer draws it") {
    // The quad drawer: size * scale^2 / viewport width clip units, clip x spans 2: size * scale^2 / 2 pixels.
    for (float vpW : {1280.0f, 1920.0f, 2560.0f, 3840.0f})
        for (float scale : {0.8f, 1.0f, 1.5f})
            for (float viewW : {10000.0f, 40000.0f, 240000.0f}) {  // DS2Fix's zoom 0.25 .. 6 on Z1_OS
                float world = kMarker * WorldPerUnit(viewW, scale, vpW);
                CHECK(Px(world, viewW, vpW) == doctest::Approx(IconPixels(kMarker, scale)));
                CHECK(IconPixels(kMarker, scale) == doctest::Approx(kMarker * scale * scale / 2));
            }
}

TEST_CASE("no view: no size; unknown icon scale or viewport: the stage guess") {
    CHECK(WorldPerUnit(0, 1, 2560) == 0);
    CHECK(WorldPerUnit(-5, 1, 2560) == 0);
    CHECK(WorldPerUnit(40000, 0, 2560) == doctest::Approx(40000 / kStageWidth));
    CHECK(WorldPerUnit(40000, 1, 0) == doctest::Approx(40000 / kStageWidth));
}

TEST_CASE("items apart on screen stay pinned to their spots at every zoom") {
    // Two collectibles 2.5 icons apart on a 2560 px screen at the game's zoom (Z1_OS: 40000 world units across).
    const float vpW = 2560, scale = 1, view1 = 40000;
    const float apart = 2.5f * IconPixels(kMarker, scale) / vpW * view1;
    const std::vector<Pt> spots = {{1000, 500}, {1000 + apart, 500}};

    // The old guess (1280 icon units across the screen) took them as overlapping and moved both: the bug.
    {
        std::vector<Pt> v = spots;
        float per = WorldPerUnit(view1, 0, 0);
        Spread(v, kMarker * kNear * per, kMarker * kRadius * per);
        CHECK(Dist(v[0], spots[0]) > 1.0f);
    }
    // Zoom 1 and every zoom in: they don't cover each other, so they stay exactly where they are.
    for (float zoom : {1.0f, 0.87f, 0.5f, 0.25f}) {
        std::vector<Pt> v = spots;
        SpreadFrame(v, view1 * zoom, scale, vpW);
        CHECK(v[0].x == spots[0].x);
        CHECK(v[0].y == spots[0].y);
        CHECK(v[1].x == spots[1].x);
        CHECK(v[1].y == spots[1].y);
    }
}

TEST_CASE("items that would cover each other are moved apart by about one icon, around their middle") {
    const float scale = 1;
    const std::vector<Pt> spots = {{5000, 5000}, {5010, 5004}};
    const Pt mid = {5005, 5002};
    for (float vpW : {1920.0f, 2560.0f})
        for (float viewW : {10000.0f, 40000.0f, 69960.0f, 240000.0f}) {
            std::vector<Pt> v = spots;
            SpreadFrame(v, viewW, scale, vpW);
            // On screen: one icon width apart (two spread radii), whatever the zoom: a small, steady offset.
            CHECK(Px(Dist(v[0], v[1]), viewW, vpW) == doctest::Approx(2 * kRadius * IconPixels(kMarker, scale)));
            Pt m = {(v[0].x + v[1].x) / 2, (v[0].y + v[1].y) / 2};
            CHECK(m.x == doctest::Approx(mid.x));
            CHECK(m.y == doctest::Approx(mid.y));
            // Each one stays within half an icon of its spot (the old guess moved them two icons at 2560 px).
            CHECK(Px(Dist(v[0], spots[0]), viewW, vpW) <= IconPixels(kMarker, scale) * 0.51f);
        }
}

TEST_CASE("a dense field (more than 8 together) is left as is") {
    std::vector<Pt> v;
    for (int i = 0; i < 9; ++i) v.push_back({100.0f + i, 100.0f});
    const std::vector<Pt> before = v;
    SpreadFrame(v, 240000, 1, 2560);
    for (size_t i = 0; i < v.size(); ++i) CHECK(v[i].x == before[i].x);
}
