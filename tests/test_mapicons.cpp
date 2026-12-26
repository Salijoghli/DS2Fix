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

TEST_CASE("icons keep their 1080p share of the screen at every resolution") {
    // The share of the viewport height an icon covers, as the quad drawer draws it with the scale DS2Fix passes.
    auto share = [](float scale, float vpH) { return IconPixels(kMarker, ScaledIconScale(scale, vpH)) / vpH; };
    for (float scale : {0.8f, 1.0f, 1.5f}) {
        const float at1080 = share(scale, 1080);
        CHECK(at1080 == doctest::Approx(IconPixels(kMarker, scale) / 1080));  // 1080p: the game's own size
        for (float vpH : {1200.0f, 1440.0f, 1600.0f, 2160.0f, 2880.0f, 4320.0f}) CHECK(share(scale, vpH) == doctest::Approx(at1080));
        // Below 1080 nothing shrinks: the game's pixel size (a bigger share of a small window).
        for (float vpH : {480.0f, 720.0f, 900.0f, 1079.0f}) {
            CHECK(ScaledIconScale(scale, vpH) == doctest::Approx(scale));
            CHECK(share(scale, vpH) >= at1080);
        }
    }
    CHECK(ResolutionFactor(2160) == doctest::Approx(2));
    CHECK(ResolutionFactor(1440) == doctest::Approx(1440.0f / 1080));
    CHECK(IconPixels(kMarker, ScaledIconScale(1, 2160)) == doctest::Approx(48));  // the quest marker: 24 px -> 48 px
    // Unknown height (0, negative, NaN, inf): the game's size.
    for (float bad : {0.0f, -1.0f, NAN, INFINITY}) CHECK(ResolutionFactor(bad) == 1);
}

TEST_CASE("the spread follows the icon size: one (bigger) icon apart at 4K, the same share of the screen") {
    // The same pair spread at 1080p and at 2160p (with the scaled icon scale) sits the same share of the screen apart.
    const std::vector<Pt> spots = {{1000, 1000}, {1000, 1000}};
    float shares[2];
    int i = 0;
    for (float vpH : {1080.0f, 2160.0f}) {
        float vpW = vpH * 16 / 9;
        std::vector<Pt> v = spots;
        REQUIRE(SpreadAtGameZoom(v, kRef, ScaledIconScale(kScale, vpH), vpW, kMarker, kNear, kRadius));
        shares[i++] = Px(Dist(v[0], v[1]), kRef, vpW) / vpH;
        CHECK(Px(Dist(v[0], v[1]), kRef, vpW) == doctest::Approx(2 * kRadius * IconPixels(kMarker, ScaledIconScale(kScale, vpH))));
    }
    CHECK(shares[0] == doctest::Approx(shares[1]));
}

TEST_CASE("the map's rooms are its room meshes, however many icons carry a room number") {
    struct Tile {
        const void* vtbl;
        int room;
        bool icon;
    };
    static const int mesh = 0, icon = 0, door = 0;
    // The Forge Lands map as read in the game: 18 room meshes, 19 icons with a room, one other tile.
    std::vector<Tile> t;
    for (int i = 0; i < 19; ++i) t.push_back({&icon, 101, true});
    t.push_back({&door, 103, true});
    for (int i = 0; i < 18; ++i) t.push_back({&mesh, 100 + i, false});
    int k = RoomMeshTile(t.data(), static_cast<int>(t.size()));
    REQUIRE(k >= 0);
    CHECK(t[k].vtbl == &mesh);
    // Icons without a room don't count, and a map with nothing but icons has no room mesh.
    std::vector<Tile> only = {{&icon, 502, true}, {&icon, 0, true}, {&mesh, 0, false}};
    CHECK(RoomMeshTile(only.data(), 3) == -1);
    CHECK(RoomMeshTile(only.data(), 0) == -1);
}
