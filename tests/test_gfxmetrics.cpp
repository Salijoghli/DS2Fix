#include <doctest/doctest.h>

#include <algorithm>
#include <tuple>

#include "gfxmetrics.h"

using namespace gfxmetrics;

namespace {
// w x h BGRX surface filled by fn(x, y) -> (r, g, b), with padding at the end of each row.
template <class F>
std::vector<uint8_t> Surface(int w, int h, int pitch, F fn) {
    std::vector<uint8_t> s(static_cast<size_t>(pitch) * h, 0xCD);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            auto [r, g, b] = fn(x, y);
            uint8_t* p = &s[static_cast<size_t>(y) * pitch + x * 4];
            p[0] = static_cast<uint8_t>(b);
            p[1] = static_cast<uint8_t>(g);
            p[2] = static_cast<uint8_t>(r);
            p[3] = 0xFF;
        }
    return s;
}

Image Flat(int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    Image i{w, h, {}};
    for (int k = 0; k < w * h; ++k) i.rgb.insert(i.rgb.end(), {r, g, b});
    return i;
}
}  // namespace

TEST_CASE("downscale averages boxes, ignores row padding and swaps BGR to RGB") {
    // Left half red 200, right half blue 100; 8x4 -> 2x1.
    auto s = Surface(8, 4, 8 * 4 + 12, [](int x, int) { return x < 4 ? std::tuple{200, 0, 0} : std::tuple{0, 0, 100}; });
    Image img = DownscaleBgra(s.data(), 8 * 4 + 12, 8, 4, 2);
    REQUIRE(img.w == 2);
    REQUIRE(img.h == 1);
    CHECK(img.px(0, 0)[0] == 200);
    CHECK(img.px(0, 0)[2] == 0);
    CHECK(img.px(1, 0)[2] == 100);
    CHECK(img.px(1, 0)[0] == 0);
    // Checkerboard 0/255 averages to ~128 in every box.
    auto c = Surface(16, 16, 64, [](int x, int y) { int v = ((x + y) & 1) * 255; return std::tuple{v, v, v}; });
    Image avg = DownscaleBgra(c.data(), 64, 16, 16, 4);
    CHECK(avg.w == 4);
    CHECK(avg.h == 4);
    for (int k = 0; k < 16 * 3; ++k) CHECK(std::abs(avg.rgb[k] - 128) <= 1);
}

TEST_CASE("crop keeps native pixels and clamps to the surface") {
    auto s = Surface(10, 10, 40, [](int x, int y) { return std::tuple{x * 10, y * 10, 7}; });
    Image c = CropBgra(s.data(), 40, 10, 10, 8, 8, 5, 5);
    REQUIRE(c.w == 2);
    REQUIRE(c.h == 2);
    CHECK(c.px(0, 0)[0] == 80);
    CHECK(c.px(1, 1)[1] == 90);
    CHECK(c.px(1, 1)[2] == 7);
}

TEST_CASE("mean luminance and channels") {
    Stats w = Measure(Flat(4, 4, 255, 255, 255));
    CHECK(w.luma == doctest::Approx(255.0f).epsilon(0.001));
    Stats g = Measure(Flat(4, 4, 0, 100, 0));
    CHECK(g.luma == doctest::Approx(71.52f).epsilon(0.001));
    CHECK(g.g == doctest::Approx(100.0f));
    CHECK(g.r == 0.0f);
    CHECK(Measure(Image{}).luma == 0.0f);
}

TEST_CASE("diff: identical, uniform shift, partial change, size mismatch") {
    Image a = Flat(10, 10, 50, 50, 50);
    Diff same = Compare(a, a);
    CHECK(same.valid);
    CHECK(same.meanAbs == 0.0f);
    CHECK(same.changedPct == 0.0f);

    Diff shift = Compare(a, Flat(10, 10, 60, 60, 60));
    CHECK(shift.meanAbs == doctest::Approx(10.0f));
    CHECK(shift.changedPct == 0.0f);  // below the 12 threshold

    Image b = a;
    for (int k = 0; k < 25 * 3; ++k) b.rgb[k] = 250;  // first 25 of 100 pixels
    Diff part = Compare(a, b);
    CHECK(part.changedPct == doctest::Approx(25.0f));
    CHECK(part.meanAbs == doctest::Approx(50.0f));

    CHECK_FALSE(Compare(a, Flat(5, 5, 0, 0, 0)).valid);
}

TEST_CASE("high-frequency energy: flat 0, checkerboard high, smooth gradient ~0") {
    CHECK(HighFreq(Flat(8, 8, 90, 90, 90)) == 0.0f);
    Image cb{8, 8, {}};
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x) {
            uint8_t v = ((x + y) & 1) ? 255 : 0;
            cb.rgb.insert(cb.rgb.end(), {v, v, v});
        }
    CHECK(HighFreq(cb) == doctest::Approx(255.0f).epsilon(0.01));
    Image grad{16, 4, {}};
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 16; ++x) {
            uint8_t v = static_cast<uint8_t>(x * 10);
            grad.rgb.insert(grad.rgb.end(), {v, v, v});
        }
    CHECK(HighFreq(grad) < 0.5f);  // a linear ramp has no second derivative
}

TEST_CASE("frame stats and cap tolerance") {
    std::vector<double> iv(100, 1.0 / 30);
    FrameStats f = Frames(iv);
    CHECK(f.frames == 100);
    CHECK(f.meanFps == doctest::Approx(30.0));
    CHECK(f.meanMs == doctest::Approx(33.333).epsilon(0.001));
    iv[0] = 0.1;
    f = Frames(iv);
    CHECK(f.maxMs == doctest::Approx(100.0));
    CHECK(f.p99Ms == doctest::Approx(33.333).epsilon(0.001));  // one outlier in 100 is the top 1%
    CHECK(HoldsCap(29.0, 30.0));
    CHECK_FALSE(HoldsCap(40.0, 30.0));
    CHECK_FALSE(HoldsCap(0.0, 30.0));
    CHECK(Frames({}).frames == 0);
}

TEST_CASE("change and restore verdicts against the noise floor") {
    CHECK(Changed(3.0f, 0.5f, 1.0f));
    CHECK_FALSE(Changed(1.2f, 0.5f, 1.0f));  // 3x the noise is 1.5
    CHECK_FALSE(Changed(0.9f, 0.0f, 1.0f));  // no noise: still needs minAbs
    CHECK(Restored(0.6f, 0.5f, 0.3f));
    CHECK_FALSE(Restored(2.0f, 0.5f, 0.3f));
}

TEST_CASE("BMP encoding: header, padding and bottom-up BGR rows") {
    Image img{3, 2, {}};
    img.rgb = {255, 0, 0, 0, 255, 0, 0, 0, 255,  // top row: red green blue
               1, 2, 3, 4, 5, 6, 7, 8, 9};
    auto f = EncodeBmp(img);
    int rowBytes = 12;  // 9 padded to 12
    REQUIRE(f.size() == 54u + rowBytes * 2);
    CHECK(f[0] == 'B');
    CHECK(f[1] == 'M');
    CHECK(f[28] == 24);
    // Bottom-up: file row 0 is the image's last row; pixel (0,1) = 1,2,3 stored as 3,2,1.
    CHECK(f[54] == 3);
    CHECK(f[56] == 1);
    // File row 1 = top row; first pixel red stored as B,G,R = 0,0,255.
    CHECK(f[54 + rowBytes + 2] == 255);
    CHECK(f[54 + rowBytes + 0] == 0);
    CHECK(EncodeBmp(Image{}).empty());
}

TEST_CASE("stable diff ignores pixels that moved between base and rest") {
    Image base = Flat(10, 10, 100, 100, 100);
    Image rest = base, value = base;
    // 20 animated pixels: different in rest and in value (noise).
    for (int k = 0; k < 20 * 3; ++k) rest.rgb[k] = value.rgb[k] = 200;
    StableDiff none = CompareStable(base, value, rest);
    CHECK(none.valid);
    CHECK(none.stablePct == doctest::Approx(80.0f));
    CHECK(none.changedPct == 0.0f);
    CHECK(none.meanAbs == 0.0f);
    // The setting brightens 8 still pixels by 30: 10% of the 80 stable ones.
    for (int k = 50 * 3; k < 58 * 3; ++k) value.rgb[k] = 130;
    StableDiff some = CompareStable(base, value, rest);
    CHECK(some.changedPct == doctest::Approx(10.0f));
    CHECK(some.meanAbs == doctest::Approx(3.0f));
    // Not restored: rest differs everywhere, nothing is stable.
    StableDiff moved = CompareStable(base, value, Flat(10, 10, 0, 0, 0));
    CHECK(moved.stablePct == 0.0f);
    CHECK_FALSE(CompareStable(base, value, Flat(5, 5, 0, 0, 0)).valid);
}

TEST_CASE("block change counts blocks that changed only with the setting") {
    Image base = Flat(64, 32, 100, 100, 100);  // 4 x 2 blocks of 16
    Image value = base, rest = base;
    CHECK(BlockChangePct(base, value, rest) == 0.0f);
    // Block (0,0): animated, differs in rest and value alike -> not counted.
    // Block (2,1): only the value is brighter -> counted.
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x)
            for (int c = 0; c < 3; ++c) {
                rest.rgb[(y * 64 + x) * 3 + c] = 140;
                value.rgb[(y * 64 + x) * 3 + c] = 140;
                value.rgb[((16 + y) * 64 + 32 + x) * 3 + c] = 110;
            }
    CHECK(BlockChangePct(base, value, rest) == doctest::Approx(12.5f));  // 1 of 8
    // A change below the margin doesn't count.
    Image faint = base;
    for (int k = 0; k < 16 * 3; ++k) faint.rgb[k] = 100;  // no-op
    faint.rgb[0] = 101;
    CHECK(BlockChangePct(base, faint, base) == 0.0f);
    CHECK(BlockChangePct(base, value, Flat(8, 8, 0, 0, 0)) == 0.0f);
}

TEST_CASE("block luma and darkening: a darker block counts, animation doesn't") {
    Image base = Flat(32, 16, 100, 100, 100), rest = base, value = base;
    auto l = BlockLuma(base);
    REQUIRE(l.size() == 2);
    CHECK(l[0] == doctest::Approx(100).epsilon(0.01));
    CHECK(Darkening(base, value, rest) == doctest::Approx(0));
    // Left block 40 darker with the setting: 40 missing in one of two blocks -> 20 per block.
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x)
            for (int c = 0; c < 3; ++c) value.rgb[(y * 32 + x) * 3 + c] = 60;
    CHECK(Darkening(base, value, rest) == doctest::Approx(20).epsilon(0.02));
    // The same block also animated by 40 between base and rest: discounted.
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x)
            for (int c = 0; c < 3; ++c) rest.rgb[(y * 32 + x) * 3 + c] = 60;
    CHECK(Darkening(base, value, rest) == doctest::Approx(0));
    // Brighter with the setting is not darkening.
    Image bright = Flat(32, 16, 150, 150, 150);
    CHECK(Darkening(base, bright, base) == doctest::Approx(0));
}

TEST_CASE("pops: jumps between neighbouring steps above the threshold") {
    Pops smooth = CountPops({0, 0.1f, 0.2f, 0.3f, 0.2f, 0.1f}, 0.5f);
    CHECK(smooth.count == 0);
    CHECK(smooth.maxJump == doctest::Approx(0.1f));
    Pops popping = CountPops({0, 0, 2.0f, 2.0f, 0, 0.1f}, 0.5f);
    CHECK(popping.count == 2);
    CHECK(popping.maxJump == doctest::Approx(2.0f));
    CHECK(CountPops({}, 0.5f).count == 0);
}

TEST_CASE("center zoom: k = 1 keeps the picture, k = 2 shows the middle half") {
    Image img{8, 8, {}};
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x) img.rgb.insert(img.rgb.end(), {static_cast<uint8_t>(x * 30), static_cast<uint8_t>(y * 30), 0});
    Image same = CenterZoom(img, 1.0f);
    CHECK(same.rgb == img.rgb);
    Image z = CenterZoom(img, 2.0f);
    REQUIRE(z.w == 8);
    // The left edge of the zoomed picture comes from around x = 2 of the source, the right edge from around x = 5.
    CHECK(std::abs(z.px(0, 4)[0] - 2 * 30 + 15) <= 16);
    CHECK(std::abs(z.px(7, 4)[0] - 5 * 30 - 15) <= 16);
    CHECK(z.px(3, 4)[0] < z.px(4, 4)[0]);
}

TEST_CASE("dark blocks: only large drops inside the region count") {
    Image ref = Flat(64, 32, 120, 120, 120), img = ref;
    CHECK(DarkBlocksPct(ref, img, 0, 0, 1, 1) == doctest::Approx(0));
    // Right half black: 4 of 8 blocks.
    for (int y = 0; y < 32; ++y)
        for (int x = 32; x < 64; ++x)
            for (int c = 0; c < 3; ++c) img.rgb[(y * 64 + x) * 3 + c] = 5;
    CHECK(DarkBlocksPct(ref, img, 0, 0, 1, 1) == doctest::Approx(50));
    // Only the left half is looked at: nothing.
    CHECK(DarkBlocksPct(ref, img, 0, 0, 0.5f, 1) == doctest::Approx(0));
    // A mild darkening (120 -> 90) is not a black-out.
    Image mild = Flat(64, 32, 90, 90, 90);
    CHECK(DarkBlocksPct(ref, mild, 0, 0, 1, 1) == doctest::Approx(0));
}

TEST_CASE("BMP decode reads what encode writes") {
    Image img{3, 2, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18}};
    Image back;
    REQUIRE(DecodeBmp(EncodeBmp(img), back));
    CHECK(back.w == 3);
    CHECK(back.h == 2);
    CHECK(back.rgb == img.rgb);
    CHECK_FALSE(DecodeBmp({1, 2, 3}, back));
}

TEST_CASE("cascade coverage: a box round the slice covers it, a near plane cut into it or a narrow box doesn't") {
    // Camera at the origin looking along +y (back = -y), z up; 90 deg across, 60-ish up.
    ViewCamera v{{{1, 0, 0}, {0, 0, 1}, {0, -1, 0}, {0, 0, 0}}, 1.0f, 0.5f};
    // Sun straight down: the shadow camera 5000 above, looking along -z; x / y of the box along world x / y.
    ShadowBox b{{{1, 0, 0}, {0, 1, 0}, {0, 0, -1}}, {0, 500, 5000}, 4000, 6000, 1200, 1200};
    // Slice 100..500: x within +-500, y 100..500 (box y: eye 500 +-600), z within +-250 (depth 4750..5250).
    auto ok = CoverSlice(v, 100, 500, b);
    CHECK(ok.outsidePct == 0.0f);
    CHECK(ok.behindMax == 0.0f);
    // Near plane 4900: everything above z = 100 is in front of it (toward the sun).
    ShadowBox cut = b;
    cut.nearZ = 4900;
    auto c = CoverSlice(v, 100, 500, cut);
    CHECK(c.outsidePct > 10.0f);
    CHECK(c.depthPct == doctest::Approx(c.outsidePct));
    CHECK(c.behindMax == doctest::Approx(150.0f).epsilon(0.01));
    // Box only 600 wide: the slice's sides stick out.
    ShadowBox narrow = b;
    narrow.width = 600;
    auto s = CoverSlice(v, 100, 500, narrow);
    CHECK(s.outsidePct > 10.0f);
    CHECK(s.depthPct == 0.0f);
}

TEST_CASE("relit blocks: a darkened quarter counts either way, small changes don't") {
    Image a;
    a.w = 64;
    a.h = 64;
    a.rgb.assign(64 * 64 * 3, 150);
    Image b = a;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) std::memset(&b.rgb[(static_cast<size_t>(y) * 64 + x) * 3], 60, 3);
    CHECK(RelitBlocksPct(a, b, 0, 0, 1, 1) == doctest::Approx(25.0f));
    CHECK(RelitBlocksPct(b, a, 0, 0, 1, 1) == doctest::Approx(25.0f));
    Image c = a;
    for (auto& v : c.rgb) v = 158;
    CHECK(RelitBlocksPct(a, c, 0, 0, 1, 1) == 0.0f);
}

TEST_CASE("bright pixel loss looks only at the brightest pixels of the base") {
    // 100 pixels: 2 bright (flames), 98 dark.
    Image base = Flat(10, 10, 40, 40, 40), value = Flat(10, 10, 20, 20, 20);
    for (int i : {0, 1}) {
        for (int c = 0; c < 3; ++c) base.rgb[i * 3 + c] = 250, value.rgb[i * 3 + c] = 250;
    }
    CHECK(BrightLoss(base, value, 2.0f) == doctest::Approx(0.0f));  // dark areas halved, flames kept
    for (int c = 0; c < 3; ++c) value.rgb[c] = 125, value.rgb[3 + c] = 125;
    CHECK(BrightLoss(base, value, 2.0f) == doctest::Approx(0.5f));  // flames halved
    CHECK(BrightLoss(base, Image{}, 2.0f) == 0.0f);
}

TEST_CASE("crease concentration: contact shading in dark detailed blocks, not a uniform dimming") {
    // 32x32 in 8x8 blocks (16 blocks): the left half is dark and detailed (stripes 30 / 70), the right half bright and
    // flat (160). The dark detailed half is the crease half.
    Image base = Flat(32, 32, 0, 0, 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            uint8_t v = x < 16 ? (x % 2 ? 70 : 30) : 160;
            for (int c = 0; c < 3; ++c) base.rgb[(static_cast<size_t>(y) * 32 + x) * 3 + c] = v;
        }
    // Uniform dimming x0.8: the bright half loses 32 levels, the dark half 10: less than even.
    Image dim = base;
    for (auto& v : dim.rgb) v = static_cast<uint8_t>(v * 0.8f);
    float u = CreaseConcentration(base, dim);
    CHECK(u > 0.0f);
    CHECK(u < 1.0f);
    // Darkening only in the dark detailed half: all of it in half the frame = 2.
    Image ao = base;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 16; ++x)
            for (int c = 0; c < 3; ++c) ao.rgb[(static_cast<size_t>(y) * 32 + x) * 3 + c] -= 10;
    CHECK(CreaseConcentration(base, ao) == doctest::Approx(2.0f));
    CHECK(CreaseConcentration(base, base) == 0.0f);
    CHECK(CreaseConcentration(base, Image{}) == 0.0f);
}

TEST_CASE("shadow blocks: a darkened copy of the ground counts, an object over it doesn't") {
    // Textured ground (a diagonal pattern), 64 x 32: 8 x 4 blocks of 8 px.
    Image hidden{64, 32, {}};
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 64; ++x) {
            uint8_t v = static_cast<uint8_t>(90 + ((x + y) % 8) * 12);
            hidden.rgb.insert(hidden.rgb.end(), {v, static_cast<uint8_t>(v * 0.9), static_cast<uint8_t>(v * 0.7)});
        }
    Image shown = hidden;
    auto set = [&](int x, int y, uint8_t r, uint8_t g, uint8_t b) {
        uint8_t* p = &shown.rgb[(static_cast<size_t>(y) * shown.w + x) * 3];
        p[0] = r, p[1] = g, p[2] = b;
    };
    // Shadow: the left two block columns at half brightness (same texture, same hue).
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 16; ++x) {
            const uint8_t* h = hidden.px(x, y);
            set(x, y, h[0] / 2, h[1] / 2, h[2] / 2);
        }
    // Object: the right two block columns a flat saturated colour (not the ground's pattern or hue).
    for (int y = 0; y < 32; ++y)
        for (int x = 48; x < 64; ++x) set(x, y, 40, 70, 160);
    ShadowBlocks s = FindShadow(shown, hidden);
    CHECK(s.total == 32);
    CHECK(s.shadow == 8);
    CHECK(s.changed == 16);
    CHECK(s.mask[0] == 1);
    CHECK(s.mask[7] == 0);
    // Nothing changed: no shadow, nothing changed.
    ShadowBlocks none = FindShadow(hidden, hidden);
    CHECK(none.shadow == 0);
    CHECK(none.changed == 0);
    // A near-black hidden picture (a dark room) can't show a shadow.
    Image dark = Flat(64, 32, 10, 10, 10), darker = Flat(64, 32, 5, 5, 5);
    CHECK(FindShadow(darker, dark).shadow == 0);
    // Size mismatch: nothing.
    CHECK(FindShadow(Flat(8, 8, 1, 1, 1), hidden).total == 0);
    // The overlay tints exactly the shadow blocks.
    Image o = ShadowOverlay(shown, s);
    CHECK(o.px(0, 0)[0] != shown.px(0, 0)[0]);
    CHECK(o.px(40, 0)[0] == shown.px(40, 0)[0]);
}

namespace {
Image Plain(int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    Image img;
    img.w = w, img.h = h;
    img.rgb.resize(static_cast<size_t>(w) * h * 3);
    for (size_t i = 0; i < img.rgb.size(); i += 3) img.rgb[i] = r, img.rgb[i + 1] = g, img.rgb[i + 2] = b;
    return img;
}
void Put(Image& img, int x, int y, uint8_t v) {
    uint8_t* p = &img.rgb[(static_cast<size_t>(y) * img.w + x) * 3];
    p[0] = p[1] = p[2] = v;
}
}  // namespace

TEST_CASE("spread: contrast and saturation") {
    Image grey = Plain(8, 8, 100, 100, 100);
    PictureSpread s = MeasureSpread(grey);
    CHECK(s.lumaStd == doctest::Approx(0.0f));
    CHECK(s.chroma == doctest::Approx(0.0f));
    Image red = Plain(8, 8, 200, 50, 50);
    CHECK(MeasureSpread(red).chroma == doctest::Approx(150.0f));
    Image half = Plain(8, 8, 0, 0, 0);
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 4; ++x) Put(half, x, y, 200);
    CHECK(MeasureSpread(half).lumaStd == doctest::Approx(100.0f).epsilon(0.01));
}

TEST_CASE("edge / flat change: edge AA moves edges only") {
    // A jagged diagonal edge (black / white staircase) on a flat field.
    Image base = Plain(32, 32, 0, 0, 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
            if (x > y) Put(base, x, y, 255);
    // "AA": the pixels right at the edge go grey; everything else stays.
    Image aa = base;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
            if (x == y + 1 || x == y) Put(aa, x, y, 128);
    EdgeChange c = EdgeFlatChange(base, aa, base);
    CHECK(c.edgePx > 0);
    CHECK(c.flatPx > c.edgePx);
    CHECK(c.edge > 50.0f);
    CHECK(c.flat == doctest::Approx(0.0f));
    CHECK(c.edgeRest == doctest::Approx(0.0f));
    // A uniform brightening (not AA) moves the flat pixels too.
    Image bright = base;
    for (auto& v : bright.rgb) v = static_cast<uint8_t>(std::min(255, v + 20));
    EdgeChange b = EdgeFlatChange(base, bright, base);
    CHECK(b.flat > 10.0f);
    CHECK(b.flatMovedPct > 50.0f);
    // Size mismatch: nothing measured.
    CHECK(EdgeFlatChange(base, Plain(8, 8, 0, 0, 0), base).edgePx == 0);
}

TEST_CASE("HUD kept: a change before the HUD leaves opaque HUD pixels alone") {
    // Scene grey 100 with an opaque white HUD box (x < 8); the change halves the scene.
    Image offHidden = Plain(16, 16, 100, 100, 100), onHidden = Plain(16, 16, 50, 50, 50);
    Image offShown = offHidden, onBefore = onHidden;
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 8; ++x) Put(offShown, x, y, 255), Put(onBefore, x, y, 255);
    HudKeep k = HudKept(offShown, offHidden, onBefore, onHidden);
    CHECK(k.hudPx == 128);
    CHECK(k.eligible == 128);
    CHECK(k.keptPct == doctest::Approx(100.0f));
    CHECK(k.sceneMovedPct == doctest::Approx(100.0f));
    // The same change drawn after the HUD: the HUD halves too.
    Image onAfter = onHidden;
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 8; ++x) Put(onAfter, x, y, 128);
    CHECK(HudKept(offShown, offHidden, onAfter, onHidden).keptPct == doctest::Approx(0.0f));
}
