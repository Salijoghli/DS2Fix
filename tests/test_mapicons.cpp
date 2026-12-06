#include <doctest/doctest.h>

#include <cmath>
#include <vector>

#include "mapiconlogic.h"

using namespace mapiconlogic;

namespace {
// collectibles.cpp's numbers: the quest marker size and the spread (fractions of the icon size).
constexpr float kMarker = 48.0f, kNear = 0.75f, kRadius = 0.5f;
// Z3_Earth as logged: 60000 world units across at the map's own scale, icon scale 1, 2560 px; DS2Fix's zoom 0.25 .. 6.
constexpr float kRef = 60000, kScale = 1, kVpW = 2560;
constexpr float kZooms[] = {0.25f, 0.37f, 0.42f, 0.66f, 0.87f, 1.0f, 1.15f, 1.71f, 2.98f, 5.22f, 6.0f};

struct Pt {
    float x, y;
};

// Screen pixels of a world distance on an orthographic full map view `viewW` world units across `vpW` pixels.
float Px(float worldD, float viewW, float vpW) { return worldD / viewW * vpW; }

// What collectibles.cpp does each frame (the zoom is not an input: that is the point).
std::vector<Pt> Frame(const std::vector<Pt>& spots) {
    std::vector<Pt> v = spots;
    REQUIRE(SpreadAtGameZoom(v, kRef, kScale, kVpW, kMarker, kNear, kRadius));
    return v;
}

float Dist(const Pt& a, const Pt& b) { return std::hypot(a.x - b.x, a.y - b.y); }

// One icon width in world units at the map's own scale.
float IconWorld() { return kMarker * WorldPerUnit(kRef, kScale, kVpW); }
}  // namespace

TEST_CASE("an icon covers as much of the map as the game's quad drawer draws it") {
    // The quad drawer: size * scale^2 / viewport width clip units, clip x spans 2: size * scale^2 / 2 pixels.
    for (float vpW : {1280.0f, 1920.0f, 2560.0f, 3840.0f})
        for (float scale : {0.8f, 1.0f, 1.5f})
            for (float viewW : {10000.0f, 40000.0f, 360000.0f}) {
                float world = kMarker * WorldPerUnit(viewW, scale, vpW);
                CHECK(Px(world, viewW, vpW) == doctest::Approx(IconPixels(kMarker, scale)));
                CHECK(IconPixels(kMarker, scale) == doctest::Approx(kMarker * scale * scale / 2));
            }
    CHECK(IconPixels(kMarker, 1) == doctest::Approx(24));  // the log: "quest marker 24 px" at icon scale 1.00
}

TEST_CASE("no view: no size; unknown icon scale or viewport: the stage guess; the spread needs the game's values") {
    CHECK(WorldPerUnit(0, 1, 2560) == 0);
    CHECK(WorldPerUnit(-5, 1, 2560) == 0);
    CHECK(WorldPerUnit(40000, 0, 2560) == doctest::Approx(40000 / kStageWidth));
    CHECK(WorldPerUnit(40000, 1, 0) == doctest::Approx(40000 / kStageWidth));
    std::vector<Pt> v = {{0, 0}, {1, 1}};
    CHECK_FALSE(SpreadAtGameZoom(v, kRef, 0, kVpW, kMarker, kNear, kRadius));
    CHECK_FALSE(SpreadAtGameZoom(v, 0, kScale, kVpW, kMarker, kNear, kRadius));
    CHECK(v[0].x == 0);
    CHECK(v[1].x == 1);
}

TEST_CASE("icons never move against the map: the same world positions at every zoom") {
    // A mix: an exact stack (chest and coin on one spot), a near pair, a pair that only touches when zoomed out, and
    // a lone item. Each zoom is a separate frame, in an order that goes in, out and in again.
    const float icon = IconWorld();
    const std::vector<Pt> spots = {{1000, 1000}, {1000, 1000}, {5000, 5000}, {5000 + icon * 0.3f, 5000},
                                   {9000, 9000}, {9000 + icon * 2.0f, 9000}, {-7000, 3000}};
    const std::vector<Pt> first = Frame(spots);
    for (int pass = 0; pass < 2; ++pass)
        for (float zoom : kZooms) {
            const std::vector<Pt> v = Frame(spots);
            REQUIRE(v.size() == first.size());
            for (size_t i = 0; i < v.size(); ++i) {
                CHECK(v[i].x == first[i].x);
                CHECK(v[i].y == first[i].y);
            }
            (void)zoom;
        }
    // The lone item and the pair two icons apart are exactly on their spots.
    CHECK(first[6].x == spots[6].x);
    CHECK(first[4].x == spots[4].x);
    CHECK(first[5].x == spots[5].x);
}

TEST_CASE("a stack or near pair is moved apart by one icon at the map's own scale, around its middle") {
    const float icon = IconWorld();
    const std::vector<Pt> pairs[] = {{{1000, 1000}, {1000, 1000}}, {{5000, 5000}, {5000 + icon * 0.3f, 5000 + 4}}};
    for (const auto& spots : pairs) {
        const std::vector<Pt> v = Frame(spots);
        CHECK(Dist(v[0], v[1]) == doctest::Approx(2 * kRadius * icon));
        CHECK((v[0].x + v[1].x) / 2 == doctest::Approx((spots[0].x + spots[1].x) / 2));
        CHECK((v[0].y + v[1].y) / 2 == doctest::Approx((spots[0].y + spots[1].y) / 2));
        // On screen: one icon apart at the map's own scale, more when zoomed in, closer when zoomed out, always the
        // map's own scaling (the gap in pixels is proportional to 1 / zoom, nothing jumps).
        for (float zoom : kZooms) {
            float px = Px(Dist(v[0], v[1]), kRef * zoom, kVpW);
            CHECK(px == doctest::Approx(IconPixels(kMarker, kScale) / zoom));
        }
    }
}

TEST_CASE("Spread: a dense field (more than 8 together) is left as is") {
    std::vector<Pt> v;
    for (int i = 0; i < 9; ++i) v.push_back({100.0f + i, 100.0f});
    const std::vector<Pt> before = v;
    Spread(v, 50, 10);
    for (size_t i = 0; i < v.size(); ++i) CHECK(v[i].x == before[i].x);
}
