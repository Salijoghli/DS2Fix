#pragma once
// Image and frame-time metrics for the graphics self-test (gfxtest.cpp). Pure functions on plain buffers, so they are
// unit tested (tests/test_gfxmetrics.cpp) without a game or a device.
//
// Images are RGB8, row-major, no padding. Luminance uses Rec. 709 weights on the stored (gamma-encoded) values: the
// test only compares frames with each other, so a perceptual-ish scale is enough and keeps numbers in 0..255.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace gfxmetrics {

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgb;  // w * h * 3
    bool empty() const { return w <= 0 || h <= 0; }
    const uint8_t* px(int x, int y) const { return &rgb[(static_cast<size_t>(y) * w + x) * 3]; }
};

inline float Luma(const uint8_t* p) { return 0.2126f * p[0] + 0.7152f * p[1] + 0.0722f * p[2]; }

// Box-filtered downscale of a 32-bit BGRX/BGRA surface (D3DFMT_X8R8G8B8 / A8R8G8B8 memory layout) to outW pixels wide,
// keeping the aspect ratio. Every source pixel lands in exactly one output pixel.
inline Image DownscaleBgra(const uint8_t* bits, int pitch, int w, int h, int outW) {
    Image out;
    if (!bits || w <= 0 || h <= 0 || outW <= 0) return out;
    outW = std::min(outW, w);
    int outH = std::max(1, static_cast<int>(static_cast<int64_t>(h) * outW / w));
    out.w = outW;
    out.h = outH;
    out.rgb.assign(static_cast<size_t>(outW) * outH * 3, 0);
    std::vector<uint64_t> acc(static_cast<size_t>(outW) * 3);
    std::vector<uint32_t> cnt(outW);
    for (int oy = 0; oy < outH; ++oy) {
        int y0 = static_cast<int>(static_cast<int64_t>(oy) * h / outH), y1 = static_cast<int>(static_cast<int64_t>(oy + 1) * h / outH);
        std::fill(acc.begin(), acc.end(), 0);
        std::fill(cnt.begin(), cnt.end(), 0);
        for (int y = y0; y < y1; ++y) {
            const uint8_t* row = bits + static_cast<size_t>(y) * pitch;
            for (int x = 0; x < w; ++x) {
                int ox = static_cast<int>(static_cast<int64_t>(x) * outW / w);
                acc[ox * 3 + 0] += row[x * 4 + 2];  // R
                acc[ox * 3 + 1] += row[x * 4 + 1];  // G
                acc[ox * 3 + 2] += row[x * 4 + 0];  // B
                ++cnt[ox];
            }
        }
        for (int ox = 0; ox < outW; ++ox) {
            uint32_t n = std::max<uint32_t>(1, cnt[ox]);
            for (int c = 0; c < 3; ++c)
                out.rgb[(static_cast<size_t>(oy) * outW + ox) * 3 + c] = static_cast<uint8_t>((acc[ox * 3 + c] + n / 2) / n);
        }
    }
    return out;
}

// A native-resolution rectangle of a BGRX surface (no filtering): fine detail (grain, sharpening) survives.
inline Image CropBgra(const uint8_t* bits, int pitch, int w, int h, int cx, int cy, int cw, int ch) {
    Image out;
    if (!bits || w <= 0 || h <= 0) return out;
    cx = std::clamp(cx, 0, w - 1);
    cy = std::clamp(cy, 0, h - 1);
    cw = std::min(cw, w - cx);
    ch = std::min(ch, h - cy);
    if (cw <= 0 || ch <= 0) return out;
    out.w = cw;
    out.h = ch;
    out.rgb.resize(static_cast<size_t>(cw) * ch * 3);
    for (int y = 0; y < ch; ++y) {
        const uint8_t* row = bits + static_cast<size_t>(cy + y) * pitch + static_cast<size_t>(cx) * 4;
        uint8_t* o = &out.rgb[static_cast<size_t>(y) * cw * 3];
        for (int x = 0; x < cw; ++x) {
            o[x * 3 + 0] = row[x * 4 + 2];
            o[x * 3 + 1] = row[x * 4 + 1];
            o[x * 3 + 2] = row[x * 4 + 0];
        }
    }
    return out;
}

struct Stats {
    float luma = 0, r = 0, g = 0, b = 0;
};

// How much the brightest pixels of `base` (the top `topPct` % by luma: flames, lamps, glow) lost in `value`: 1 - mean
// luma of those same pixels in value / their mean luma in base (0 = unchanged, 0.2 = 20 % darker, negative = brighter).
// For effects that must leave light sources alone (ambient occlusion). 0 for empty or mismatched images.
inline float BrightLoss(const Image& base, const Image& value, float topPct = 2.0f) {
    if (base.empty() || base.w != value.w || base.h != value.h) return 0;
    size_t n = static_cast<size_t>(base.w) * base.h;
    std::vector<float> l(n);
    for (size_t i = 0; i < n; ++i) l[i] = Luma(&base.rgb[i * 3]);
    std::vector<float> sorted = l;
    size_t k = std::min(n - 1, static_cast<size_t>(n * (1.0 - topPct / 100.0)));
    std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(k), sorted.end());
    float cut = sorted[k];
    double b = 0, v = 0;
    for (size_t i = 0; i < n; ++i)
        if (l[i] >= cut) {
            b += l[i];
            v += Luma(&value.rgb[i * 3]);
        }
    return b > 0 ? static_cast<float>(1.0 - v / b) : 0.0f;
}

// Where an effect's darkening went (ambient occlusion): the share of the frame's darkening (base - value, per block,
// clamped at 0) that falls in "crease" blocks, divided by the share of the frame those blocks are. Crease blocks are
// darker than the median block and have more detail than the median (luma standard deviation inside the block): in
// a still frame that is where geometry meets (corners, the gap under a ledge, the ground between grass blades) and
// shading varies, a stand-in for the depth variance the test can't capture. 1 = darkening spread evenly over the
// frame; a uniform dimming (every pixel x k) gives less than 1, since dark blocks lose fewer levels; contact shading
// gives more. 0 when there is no darkening or the images don't match.
inline float CreaseConcentration(const Image& base, const Image& value, int size = 8) {
    if (base.empty() || base.w != value.w || base.h != value.h || size <= 0) return 0;
    int bw = base.w / size, bh = base.h / size;
    if (bw <= 0 || bh <= 0) return 0;
    size_t nb = static_cast<size_t>(bw) * bh;
    std::vector<float> mean(nb), dev(nb), dark(nb);
    for (int by = 0; by < bh; ++by)
        for (int bx = 0; bx < bw; ++bx) {
            double sb = 0, sb2 = 0, sv = 0;
            for (int y = by * size; y < (by + 1) * size; ++y)
                for (int x = bx * size; x < (bx + 1) * size; ++x) {
                    float lb = Luma(base.px(x, y));
                    sb += lb;
                    sb2 += static_cast<double>(lb) * lb;
                    sv += Luma(value.px(x, y));
                }
            double n = static_cast<double>(size) * size, m = sb / n;
            size_t i = static_cast<size_t>(by) * bw + bx;
            mean[i] = static_cast<float>(m);
            dev[i] = static_cast<float>(std::sqrt(std::max(0.0, sb2 / n - m * m)));
            dark[i] = static_cast<float>(std::max(0.0, m - sv / n));
        }
    auto median = [](std::vector<float> v) {
        std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2), v.end());
        return v[v.size() / 2];
    };
    float mMed = median(mean), dMed = median(dev);
    double all = 0, crease = 0;
    size_t count = 0;
    for (size_t i = 0; i < nb; ++i) {
        all += dark[i];
        if (mean[i] <= mMed && dev[i] >= dMed) {
            crease += dark[i];
            ++count;
        }
    }
    if (all <= 1e-6 * nb || count == 0) return 0;
    return static_cast<float>((crease / all) / (static_cast<double>(count) / nb));
}

inline Stats Measure(const Image& img) {
    Stats s;
    if (img.empty()) return s;
    double l = 0, r = 0, g = 0, b = 0;
    size_t n = static_cast<size_t>(img.w) * img.h;
    for (size_t i = 0; i < n; ++i) {
        const uint8_t* p = &img.rgb[i * 3];
        l += Luma(p);
        r += p[0];
        g += p[1];
        b += p[2];
    }
    s.luma = static_cast<float>(l / n);
    s.r = static_cast<float>(r / n);
    s.g = static_cast<float>(g / n);
    s.b = static_cast<float>(b / n);
    return s;
}

struct Diff {
    float meanAbs = 0;       // mean |a - b| over all channels, 0..255
    float changedPct = 0;    // % of pixels whose largest channel difference exceeds the threshold
    bool valid = false;      // same size
};

inline Diff Compare(const Image& a, const Image& b, int threshold = 12) {
    Diff d;
    if (a.empty() || a.w != b.w || a.h != b.h) return d;
    d.valid = true;
    size_t n = static_cast<size_t>(a.w) * a.h;
    uint64_t sum = 0, changed = 0;
    for (size_t i = 0; i < n; ++i) {
        int m = 0;
        for (int c = 0; c < 3; ++c) {
            int v = std::abs(static_cast<int>(a.rgb[i * 3 + c]) - static_cast<int>(b.rgb[i * 3 + c]));
            sum += v;
            m = std::max(m, v);
        }
        if (m > threshold) ++changed;
    }
    d.meanAbs = static_cast<float>(static_cast<double>(sum) / (n * 3));
    d.changedPct = static_cast<float>(100.0 * changed / n);
    return d;
}

// Change from `base` to `value`, measured only where the picture was still: pixels whose largest channel difference
// between `base` and `rest` (taken after `value`, with the setting back) is at most stableTol. Animated parts (the
// character's idle animation, foliage, animated HUD icons) differ between base and rest and drop out, so a small,
// local effect (a bloom halo, distant blur) stands out instead of drowning in that noise. stablePct is how much of the
// picture was still: a low value means the scene moved, or the setting didn't come back.
struct StableDiff {
    float stablePct = 0;   // % of all pixels
    float meanAbs = 0;     // mean |base - value| over stable pixels, all channels
    float changedPct = 0;  // % of stable pixels whose largest channel difference exceeds changeTol
    bool valid = false;
};

inline StableDiff CompareStable(const Image& base, const Image& value, const Image& rest, int stableTol = 6,
                                int changeTol = 6) {
    StableDiff d;
    if (base.empty() || base.w != value.w || base.h != value.h || base.w != rest.w || base.h != rest.h) return d;
    d.valid = true;
    size_t n = static_cast<size_t>(base.w) * base.h, stable = 0, changed = 0;
    uint64_t sum = 0;
    for (size_t i = 0; i < n; ++i) {
        int still = 0, diff = 0, s = 0;
        for (int c = 0; c < 3; ++c) {
            int b = base.rgb[i * 3 + c];
            still = std::max(still, std::abs(b - static_cast<int>(rest.rgb[i * 3 + c])));
            int v = std::abs(b - static_cast<int>(value.rgb[i * 3 + c]));
            diff = std::max(diff, v);
            s += v;
        }
        if (still > stableTol) continue;
        ++stable;
        sum += s;
        if (diff > changeTol) ++changed;
    }
    d.stablePct = static_cast<float>(100.0 * stable / n);
    if (stable) {
        d.meanAbs = static_cast<float>(static_cast<double>(sum) / (stable * 3));
        d.changedPct = static_cast<float>(100.0 * changed / stable);
    }
    return d;
}

// % of size x size blocks where the picture clearly changed from `base` to `value` while it stayed put from `base`
// to `rest` (taken after `value`, with the setting back): mean |base - value| and mean |rest - value| both exceed
// 2 * mean |base - rest| + t. Animated parts change in both directions and drop out; a local effect (a bloom halo, a
// distant object fading out) fills whole blocks and stays. Partial blocks at the right / bottom edge are skipped.
inline float BlockChangePct(const Image& base, const Image& value, const Image& rest, int size = 16, float t = 1.0f) {
    if (base.empty() || base.w != value.w || base.h != value.h || base.w != rest.w || base.h != rest.h) return 0;
    int bw = base.w / size, bh = base.h / size;
    if (bw <= 0 || bh <= 0) return 0;
    int changed = 0;
    for (int by = 0; by < bh; ++by)
        for (int bx = 0; bx < bw; ++bx) {
            uint64_t bv = 0, rv = 0, br = 0;
            for (int y = by * size; y < (by + 1) * size; ++y)
                for (int x = bx * size; x < (bx + 1) * size; ++x)
                    for (int c = 0; c < 3; ++c) {
                        int b = base.px(x, y)[c], v = value.px(x, y)[c], r = rest.px(x, y)[c];
                        bv += std::abs(b - v);
                        rv += std::abs(r - v);
                        br += std::abs(b - r);
                    }
            float n = static_cast<float>(size * size * 3);
            float noise = 2 * (br / n) + t;
            if (bv / n > noise && rv / n > noise) ++changed;
        }
    return 100.0f * changed / (bw * bh);
}

// Mean luminance of each size x size block (row-major, bw = w / size by bh = h / size; partial blocks skipped).
inline std::vector<float> BlockLuma(const Image& img, int size = 16) {
    std::vector<float> out;
    if (img.empty() || size <= 0) return out;
    int bw = img.w / size, bh = img.h / size;
    out.reserve(static_cast<size_t>(bw) * bh);
    for (int by = 0; by < bh; ++by)
        for (int bx = 0; bx < bw; ++bx) {
            double sum = 0;
            for (int y = by * size; y < (by + 1) * size; ++y)
                for (int x = bx * size; x < (bx + 1) * size; ++x) sum += Luma(img.px(x, y));
            out.push_back(static_cast<float>(sum / (size * size)));
        }
    return out;
}

// How much darker `value` is than the picture with the setting at the player's value (`base` before, `rest` after),
// as mean luminance missing per block over the whole frame (0..255): per block max(0, (base + rest) / 2 - value -
// |base - rest|), so animation (base and rest disagree) is discounted. Used for lights the game fades out.
inline float Darkening(const Image& base, const Image& value, const Image& rest, int size = 16) {
    auto b = BlockLuma(base, size), v = BlockLuma(value, size), r = BlockLuma(rest, size);
    if (b.empty() || b.size() != v.size() || b.size() != r.size()) return 0;
    double sum = 0;
    for (size_t i = 0; i < b.size(); ++i) sum += std::max(0.0f, (b[i] + r[i]) / 2 - v[i] - std::fabs(b[i] - r[i]));
    return static_cast<float>(sum / b.size());
}

// Light pops along a camera turn: steps where the darkening (above) jumps by more than `jump` between two
// neighbouring camera angles. A light that fades smoothly changes it a little per step; one that switches on or off
// changes it at once.
struct Pops {
    int count = 0;
    float maxJump = 0;
};
inline Pops CountPops(const std::vector<float>& darkening, float jump) {
    Pops p;
    for (size_t i = 1; i < darkening.size(); ++i) {
        float d = std::fabs(darkening[i] - darkening[i - 1]);
        p.maxJump = std::max(p.maxJump, d);
        if (d > jump) ++p.count;
    }
    return p;
}

// The middle 1/k of the picture, scaled up to the full size (bilinear). With the FOV widened through the tangent
// (fov.cpp: tan(f'/2) = k * tan(f/2)), the middle 1/k of the wide frame shows exactly what the game's own FOV shows,
// so the two can be compared block by block (the HUD, which doesn't scale, has to be left out).
inline Image CenterZoom(const Image& img, float k) {
    Image out;
    if (img.empty() || k <= 0) return out;
    out.w = img.w;
    out.h = img.h;
    out.rgb.resize(img.rgb.size());
    float cx = img.w * 0.5f, cy = img.h * 0.5f;
    for (int y = 0; y < img.h; ++y)
        for (int x = 0; x < img.w; ++x) {
            float sx = std::clamp(cx + (x + 0.5f - cx) / k - 0.5f, 0.0f, img.w - 1.0f);
            float sy = std::clamp(cy + (y + 0.5f - cy) / k - 0.5f, 0.0f, img.h - 1.0f);
            int x0 = static_cast<int>(sx), y0 = static_cast<int>(sy);
            int x1 = std::min(x0 + 1, img.w - 1), y1 = std::min(y0 + 1, img.h - 1);
            float fx = sx - x0, fy = sy - y0;
            uint8_t* o = &out.rgb[(static_cast<size_t>(y) * img.w + x) * 3];
            for (int c = 0; c < 3; ++c) {
                float top = img.px(x0, y0)[c] * (1 - fx) + img.px(x1, y0)[c] * fx;
                float bot = img.px(x0, y1)[c] * (1 - fx) + img.px(x1, y1)[c] * fx;
                o[c] = static_cast<uint8_t>(std::lround(top * (1 - fy) + bot * fy));
            }
        }
    return out;
}

// Area where a shadow went wrong: % of size x size blocks inside the region (fractions of the picture: x0..x1,
// y0..y1) that are much darker in `img` than in `ref` (luma below ratio * ref's and at least minDiff lower). Animation
// and small camera differences move a few blocks a little; a shadow cascade that samples the wrong part of the
// shadow map blacks out large areas outright.
inline float DarkBlocksPct(const Image& ref, const Image& img, float x0, float y0, float x1, float y1, int size = 16,
                           float ratio = 0.5f, float minDiff = 25.0f) {
    if (ref.empty() || ref.w != img.w || ref.h != img.h) return 0;
    auto lr = BlockLuma(ref, size), li = BlockLuma(img, size);
    int bw = ref.w / size, bh = ref.h / size, in = 0, dark = 0;
    for (int by = 0; by < bh; ++by)
        for (int bx = 0; bx < bw; ++bx) {
            if (bx * size < x0 * ref.w || (bx + 1) * size > x1 * ref.w || by * size < y0 * ref.h || (by + 1) * size > y1 * ref.h)
                continue;
            ++in;
            float r = lr[static_cast<size_t>(by) * bw + bx], v = li[static_cast<size_t>(by) * bw + bx];
            if (v < r * ratio && r - v >= minDiff) ++dark;
        }
    return in ? 100.0f * dark / in : 0;
}

// Area shaded differently: % of size x size blocks inside the region whose mean luma differs between a and b by at
// least minDiff and at least `rel` of the brighter one, either way (a shadow that appears or goes away; animation and
// noise move few blocks that much).
inline float RelitBlocksPct(const Image& a, const Image& b, float x0, float y0, float x1, float y1, int size = 16,
                            float minDiff = 12.0f, float rel = 0.2f) {
    if (a.empty() || a.w != b.w || a.h != b.h) return 0;
    auto la = BlockLuma(a, size), lb = BlockLuma(b, size);
    int bw = a.w / size, bh = a.h / size, in = 0, changed = 0;
    for (int by = 0; by < bh; ++by)
        for (int bx = 0; bx < bw; ++bx) {
            if (bx * size < x0 * a.w || (bx + 1) * size > x1 * a.w || by * size < y0 * a.h || (by + 1) * size > y1 * a.h)
                continue;
            ++in;
            float u = la[static_cast<size_t>(by) * bw + bx], v = lb[static_cast<size_t>(by) * bw + bx];
            float d = std::fabs(u - v);
            if (d >= minDiff && d >= rel * std::max(u, v)) ++changed;
        }
    return in ? 100.0f * changed / in : 0;
}

// Mean |4 * L(x,y) - L(left) - L(right) - L(up) - L(down)| / 4 over the interior: how much fine detail (edges, grain)
// the picture has. Sharpening and film grain raise it; blur lowers it.
inline float HighFreq(const Image& img) {
    if (img.w < 3 || img.h < 3) return 0;
    std::vector<float> l(static_cast<size_t>(img.w) * img.h);
    for (int y = 0; y < img.h; ++y)
        for (int x = 0; x < img.w; ++x) l[static_cast<size_t>(y) * img.w + x] = Luma(img.px(x, y));
    double sum = 0;
    for (int y = 1; y < img.h - 1; ++y)
        for (int x = 1; x < img.w - 1; ++x) {
            size_t i = static_cast<size_t>(y) * img.w + x;
            sum += std::fabs(4 * l[i] - l[i - 1] - l[i + 1] - l[i - img.w] - l[i + img.w]) / 4;
        }
    return static_cast<float>(sum / (static_cast<double>(img.w - 2) * (img.h - 2)));
}

// Picture spread for the brightness / contrast / saturation check: standard deviation of luma (contrast) and the mean
// chroma, max - min channel per pixel (saturation).
struct PictureSpread {
    float lumaStd = 0, chroma = 0;
};
inline PictureSpread MeasureSpread(const Image& img) {
    PictureSpread s;
    if (img.empty()) return s;
    size_t n = static_cast<size_t>(img.w) * img.h;
    double sum = 0, sq = 0, ch = 0;
    for (size_t i = 0; i < n; ++i) {
        const uint8_t* p = &img.rgb[i * 3];
        double l = Luma(p);
        sum += l, sq += l * l;
        ch += std::max({p[0], p[1], p[2]}) - std::min({p[0], p[1], p[2]});
    }
    double mean = sum / n;
    s.lumaStd = static_cast<float>(std::sqrt(std::max(0.0, sq / n - mean * mean)));
    s.chroma = static_cast<float>(ch / n);
    return s;
}

// Anti-aliasing check (SMAA): how much the luma changed from `base` to `value` at edge pixels (a 4-neighbour of the
// base differs by edgeT or more) and at flat pixels (the base's 3x3 around them spans at most flatT), and the same from
// `base` to `rest` (the restored frame: what animation alone changes). Edge AA must move edge pixels and leave flat ones
// exactly as they were (SMAA blends a pixel only across an edge next to it).
struct EdgeChange {
    float edge = 0, flat = 0;          // mean |value - base| luma at edge / flat pixels
    float edgeRest = 0, flatRest = 0;  // the same for rest
    float flatMovedPct = 0;            // % of flat pixels that moved by more than 2 (value) minus the same for rest
    int edgePx = 0, flatPx = 0;
};
inline EdgeChange EdgeFlatChange(const Image& base, const Image& value, const Image& rest, float edgeT = 48, float flatT = 3) {
    EdgeChange r;
    if (base.empty() || value.w != base.w || value.h != base.h || rest.w != base.w || rest.h != base.h) return r;
    int w = base.w, h = base.h;
    std::vector<float> l(static_cast<size_t>(w) * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) l[static_cast<size_t>(y) * w + x] = Luma(base.px(x, y));
    double e = 0, f = 0, er = 0, fr = 0;
    int fMoved = 0, fMovedRest = 0;
    for (int y = 1; y < h - 1; ++y)
        for (int x = 1; x < w - 1; ++x) {
            size_t i = static_cast<size_t>(y) * w + x;
            float c = l[i];
            float grad = std::max({std::fabs(c - l[i - 1]), std::fabs(c - l[i + 1]), std::fabs(c - l[i - w]), std::fabs(c - l[i + w])});
            float lo = c, hi = c;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    float v = l[i + dy * w + dx];
                    lo = std::min(lo, v), hi = std::max(hi, v);
                }
            float dv = std::fabs(Luma(value.px(x, y)) - c), dr = std::fabs(Luma(rest.px(x, y)) - c);
            if (grad >= edgeT) {
                e += dv, er += dr, ++r.edgePx;
            } else if (hi - lo <= flatT) {
                f += dv, fr += dr, ++r.flatPx;
                fMoved += dv > 2.0f, fMovedRest += dr > 2.0f;
            }
        }
    if (r.edgePx) r.edge = static_cast<float>(e / r.edgePx), r.edgeRest = static_cast<float>(er / r.edgePx);
    if (r.flatPx) {
        r.flat = static_cast<float>(f / r.flatPx), r.flatRest = static_cast<float>(fr / r.flatPx);
        r.flatMovedPct = 100.0f * static_cast<float>(fMoved - fMovedRest) / r.flatPx;
    }
    return r;
}

// Whether a picture change happened before the HUD was drawn: four frames of the same view, the change off / on, each
// with the HUD shown and hidden. HUD pixels: shown and hidden differ by more than hudT in luma (off). Of those, the
// ones whose scene underneath the change moved by more than sceneT (hidden off -> on) should keep their shown value
// (within keepT) where the HUD is opaque: a change drawn after the HUD would move them all.
struct HudKeep {
    int hudPx = 0, eligible = 0;
    float keptPct = 0;   // % of eligible HUD pixels whose shown value stayed
    float sceneMovedPct = 0;  // % of non-HUD pixels that moved (the change itself)
};
inline HudKeep HudKept(const Image& offShown, const Image& offHidden, const Image& onShown, const Image& onHidden,
                       float hudT = 25, float sceneT = 8, float keepT = 4) {
    HudKeep r;
    if (offShown.empty() || offHidden.w != offShown.w || onShown.w != offShown.w || onHidden.w != offShown.w ||
        offHidden.h != offShown.h || onShown.h != offShown.h || onHidden.h != offShown.h)
        return r;
    int kept = 0, scene = 0, sceneMoved = 0;
    for (int y = 0; y < offShown.h; ++y)
        for (int x = 0; x < offShown.w; ++x) {
            float os = Luma(offShown.px(x, y)), oh = Luma(offHidden.px(x, y));
            float ns = Luma(onShown.px(x, y)), nh = Luma(onHidden.px(x, y));
            bool moved = std::fabs(nh - oh) > sceneT;
            if (std::fabs(os - oh) > hudT) {
                ++r.hudPx;
                if (moved) ++r.eligible, kept += std::fabs(ns - os) <= keepT;
            } else {
                ++scene, sceneMoved += moved;
            }
        }
    if (r.eligible) r.keptPct = 100.0f * kept / r.eligible;
    if (scene) r.sceneMovedPct = 100.0f * sceneMoved / scene;
    return r;
}

// A cast shadow, from two frames of the same view with an object shown (`shown`) and taken out of the scene
// (`hidden`). The ground under a shadow keeps its texture and hue and only gets darker, so a shadow block is one where
// `shown` is a darkened copy of `hidden`: every channel's block mean at kShadowMin..kShadowMax of the hidden one, the
// three ratios within kShadowHue of each other, the hidden block not near black, and the block's luma pattern
// following the hidden one (correlation >= 0.6) unless the hidden block is flat. The object's own pixels (its colours
// over the background, another pattern) mostly fail these. `changed`: blocks whose mean luma moved by more than 6
// (the object and its shadow). `mask`: 1 per shadow block, row-major bw x bh.
struct ShadowBlocks {
    int shadow = 0, changed = 0, total = 0;
    int bw = 0, bh = 0, size = 0;
    std::vector<uint8_t> mask;
};
constexpr float kShadowMin = 0.15f, kShadowMax = 0.85f, kShadowHue = 0.15f;
inline ShadowBlocks FindShadow(const Image& shown, const Image& hidden, int size = 8) {
    ShadowBlocks r;
    if (shown.empty() || shown.w != hidden.w || shown.h != hidden.h || size <= 1) return r;
    r.size = size;
    r.bw = shown.w / size;
    r.bh = shown.h / size;
    r.total = r.bw * r.bh;
    r.mask.assign(static_cast<size_t>(r.total), 0);
    const int n = size * size;
    std::vector<float> ls(static_cast<size_t>(n)), lh(static_cast<size_t>(n));
    for (int by = 0; by < r.bh; ++by)
        for (int bx = 0; bx < r.bw; ++bx) {
            double cs[3] = {}, ch[3] = {};
            int k = 0;
            for (int y = by * size; y < (by + 1) * size; ++y)
                for (int x = bx * size; x < (bx + 1) * size; ++x, ++k) {
                    const uint8_t *s = shown.px(x, y), *h = hidden.px(x, y);
                    for (int c = 0; c < 3; ++c) cs[c] += s[c], ch[c] += h[c];
                    ls[k] = Luma(s);
                    lh[k] = Luma(h);
                }
            double ms = 0, mh = 0;
            for (int i = 0; i < n; ++i) ms += ls[i], mh += lh[i];
            ms /= n;
            mh /= n;
            if (std::fabs(ms - mh) > 6) ++r.changed;
            if (mh < 20) continue;
            float kmin = 9, kmax = -9;
            bool ok = true;
            for (int c = 0; c < 3; ++c) {
                double h = ch[c] / n, s = cs[c] / n;
                if (h < 4) continue;  // a channel too dark to give a ratio (deep blue / red ground)
                float kc = static_cast<float>(s / h);
                kmin = std::min(kmin, kc);
                kmax = std::max(kmax, kc);
            }
            if (kmax < kmin || kmin < kShadowMin || kmax > kShadowMax || kmax - kmin > kShadowHue) ok = false;
            if (ok) {
                double vs = 0, vh = 0, cov = 0;
                for (int i = 0; i < n; ++i) {
                    double a = ls[i] - ms, b = lh[i] - mh;
                    vs += a * a;
                    vh += b * b;
                    cov += a * b;
                }
                double sdh = std::sqrt(vh / n);
                if (sdh >= 4) ok = vs > 0 && cov / std::sqrt(vs * vh) >= 0.6;
                else ok = std::sqrt(vs / n) < 4 + sdh;  // flat ground stays flat in the shadow
            }
            if (ok) {
                ++r.shadow;
                r.mask[static_cast<size_t>(by) * r.bw + bx] = 1;
            }
        }
    return r;
}

// `img` with the shadow blocks of `s` tinted red (for the report's pictures).
inline Image ShadowOverlay(const Image& img, const ShadowBlocks& s) {
    Image out = img;
    if (s.size <= 0 || img.w < s.bw * s.size || img.h < s.bh * s.size) return out;
    for (int by = 0; by < s.bh; ++by)
        for (int bx = 0; bx < s.bw; ++bx) {
            if (!s.mask[static_cast<size_t>(by) * s.bw + bx]) continue;
            for (int y = by * s.size; y < (by + 1) * s.size; ++y)
                for (int x = bx * s.size; x < (bx + 1) * s.size; ++x) {
                    uint8_t* p = &out.rgb[(static_cast<size_t>(y) * out.w + x) * 3];
                    p[0] = static_cast<uint8_t>(std::min(255, p[0] / 2 + 128));
                    p[1] = static_cast<uint8_t>(p[1] / 2);
                    p[2] = static_cast<uint8_t>(p[2] / 2);
                }
        }
    return out;
}

// Frame pacing from a list of frame intervals in seconds.
struct FrameStats {
    int frames = 0;
    double meanFps = 0;
    double meanMs = 0, minMs = 0, maxMs = 0;
    double p99Ms = 0;  // 99th percentile frame time
};

inline FrameStats Frames(std::vector<double> intervals) {
    FrameStats f;
    if (intervals.empty()) return f;
    double sum = 0;
    for (double v : intervals) sum += v;
    std::sort(intervals.begin(), intervals.end());
    f.frames = static_cast<int>(intervals.size());
    f.meanMs = sum * 1000.0 / intervals.size();
    f.meanFps = sum > 0 ? intervals.size() / sum : 0;
    f.minMs = intervals.front() * 1000.0;
    f.maxMs = intervals.back() * 1000.0;
    size_t p = std::min(intervals.size() - 1, static_cast<size_t>(std::ceil(intervals.size() * 0.99)) - 1);
    f.p99Ms = intervals[p] * 1000.0;
    return f;
}

// Whether a measured fps holds a cap: the mean within tol (fraction) of the cap.
inline bool HoldsCap(double meanFps, double cap, double tol = 0.05) { return meanFps > 0 && std::fabs(meanFps - cap) <= cap * tol; }

// Image-change verdict. noise = the same comparison between two frames with nothing changed (animation, particles).
// A change has to clear the noise clearly (3x, and at least `minAbs`) to count; a restore has to be back within the
// noise band (2x plus a small margin).
inline bool Changed(float d, float noise, float minAbs) { return d >= std::max(noise * 3.0f, noise + minAbs); }
inline bool Restored(float d, float noise, float margin) { return d <= noise * 2.0f + margin; }

// 24-bit bottom-up BMP file contents.
inline std::vector<uint8_t> EncodeBmp(const Image& img) {
    std::vector<uint8_t> f;
    if (img.empty()) return f;
    int rowBytes = (img.w * 3 + 3) & ~3;
    uint32_t dataSize = static_cast<uint32_t>(rowBytes) * img.h;
    uint32_t fileSize = 54 + dataSize;
    f.assign(fileSize, 0);
    auto put16 = [&](size_t at, uint16_t v) { std::memcpy(&f[at], &v, 2); };
    auto put32 = [&](size_t at, uint32_t v) { std::memcpy(&f[at], &v, 4); };
    f[0] = 'B';
    f[1] = 'M';
    put32(2, fileSize);
    put32(10, 54);
    put32(14, 40);
    put32(18, static_cast<uint32_t>(img.w));
    put32(22, static_cast<uint32_t>(img.h));
    put16(26, 1);
    put16(28, 24);
    put32(34, dataSize);
    put32(38, 2835);  // 72 dpi
    put32(42, 2835);
    for (int y = 0; y < img.h; ++y) {
        uint8_t* row = &f[54 + static_cast<size_t>(img.h - 1 - y) * rowBytes];
        for (int x = 0; x < img.w; ++x) {
            const uint8_t* p = img.px(x, y);
            row[x * 3 + 0] = p[2];
            row[x * 3 + 1] = p[1];
            row[x * 3 + 2] = p[0];
        }
    }
    return f;
}

// Reads what EncodeBmp writes (24-bit, uncompressed, bottom-up or top-down). False if it isn't that.
inline bool DecodeBmp(const std::vector<uint8_t>& f, Image& out) {
    if (f.size() < 54 || f[0] != 'B' || f[1] != 'M') return false;
    auto get16 = [&](size_t at) { uint16_t v; std::memcpy(&v, &f[at], 2); return v; };
    auto get32 = [&](size_t at) { int32_t v; std::memcpy(&v, &f[at], 4); return v; };
    int32_t off = get32(10), w = get32(18), h = get32(22);
    if (get16(28) != 24 || get32(30) != 0 || w <= 0 || h == 0 || w > 16384 || std::abs(h) > 16384) return false;
    bool bottomUp = h > 0;
    h = std::abs(h);
    size_t rowBytes = (static_cast<size_t>(w) * 3 + 3) & ~size_t{3};
    if (off < 54 || static_cast<size_t>(off) + rowBytes * h > f.size()) return false;
    out.w = w;
    out.h = h;
    out.rgb.resize(static_cast<size_t>(w) * h * 3);
    for (int y = 0; y < h; ++y) {
        const uint8_t* row = &f[off + rowBytes * (bottomUp ? h - 1 - y : y)];
        for (int x = 0; x < w; ++x) {
            uint8_t* o = &out.rgb[(static_cast<size_t>(y) * w + x) * 3];
            o[0] = row[x * 3 + 2];
            o[1] = row[x * 3 + 1];
            o[2] = row[x * 3 + 0];
        }
    }
    return true;
}

// ---- sun shadow cascades
//
// Each sun cascade is an orthographic shadow camera that has to contain its slice of the rendered view: a point of the
// slice outside the box gets no shadow (or a wrong one) on screen. The box: from `eye`, x / y along rows[0] / rows[1]
// within +-width/2 / +-height/2, depth along rows[2] within nearZ..farZ. The view: camera rows right, up, back and the
// position (it looks along -back), and the rendered projection's tan of the half FOV across and up.
struct ShadowBox {
    float rows[3][3];
    float eye[3];
    float nearZ, farZ, width, height;
};
struct ViewCamera {
    float cam[4][3];
    float tanX, tanY;
};
struct SliceCoverage {
    float outsidePct = 0;  // share of the slice's sample points outside the box
    float depthPct = 0;    // ... of those, outside the depth range only (in front of the near plane or past the far)
    float behindMax = 0;   // how far the slice reaches in front of the near plane, toward the sun (world units, >= 0)
};
// The slice between distances n and f along the view direction, sampled evenly across the screen (grid x grid) and
// the slice's depth (grid steps). Points within a small tolerance of the box (0.2% of its size) count as inside.
inline SliceCoverage CoverSlice(const ViewCamera& v, float n, float f, const ShadowBox& b, int grid = 11) {
    SliceCoverage r;
    if (grid < 2 || f <= n) return r;
    const float tolXY = 0.002f * std::max(b.width, b.height) + 1.0f;
    const float tolZ = 0.002f * std::fabs(b.farZ - b.nearZ) + 1.0f;
    int total = 0, outside = 0, depthOnly = 0;
    for (int iz = 0; iz < grid; ++iz) {
        float d = n + (f - n) * iz / (grid - 1);
        for (int iy = 0; iy < grid; ++iy)
            for (int ix = 0; ix < grid; ++ix) {
                float cx = (2.0f * ix / (grid - 1) - 1.0f) * v.tanX * d, cy = (2.0f * iy / (grid - 1) - 1.0f) * v.tanY * d, cz = -d;
                float p[3], q[3];
                for (int k = 0; k < 3; ++k) p[k] = cx * v.cam[0][k] + cy * v.cam[1][k] + cz * v.cam[2][k] + v.cam[3][k];
                for (int k = 0; k < 3; ++k) q[k] = p[k] - b.eye[k];
                float lx = q[0] * b.rows[0][0] + q[1] * b.rows[0][1] + q[2] * b.rows[0][2];
                float ly = q[0] * b.rows[1][0] + q[1] * b.rows[1][1] + q[2] * b.rows[1][2];
                float lz = q[0] * b.rows[2][0] + q[1] * b.rows[2][1] + q[2] * b.rows[2][2];
                bool side = std::fabs(lx) > b.width * 0.5f + tolXY || std::fabs(ly) > b.height * 0.5f + tolXY;
                bool depth = lz < b.nearZ - tolZ || lz > b.farZ + tolZ;
                ++total;
                if (side || depth) ++outside;
                if (depth && !side) ++depthOnly;
                if (lz < b.nearZ) r.behindMax = std::max(r.behindMax, b.nearZ - lz);
            }
    }
    r.outsidePct = 100.0f * outside / total;
    r.depthPct = 100.0f * depthOnly / total;
    return r;
}

}  // namespace gfxmetrics
