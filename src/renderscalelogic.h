#pragma once
// Render scale ([Graphics] RenderScale / Upscaler): the pure parts, unit tested (tests/test_renderscale.cpp). The
// D3D9 side is in d3d9hook.cpp (smaller scene targets, viewports, the proxy back buffer), the upscale passes in
// fixes/postfx.cpp (FSR 1 EASU + RCAS, shaders/fsr_*.hlsl).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwchar>

namespace renderscale {
constexpr int kMinPct = 50, kMaxPct = 100;

// The setting (percent of the screen's width and height), clamped to 50..100; 0, negative or unreadable = 100.
inline int ClampPct(float pct) {
    if (!(pct > 0)) return kMaxPct;
    return std::clamp(static_cast<int>(std::lround(std::min(pct, 1000.0f))), kMinPct, kMaxPct);
}

enum class Upscaler { Fsr = 0, Bilinear = 1 };
inline Upscaler ParseUpscaler(const wchar_t* s) {
    return s && (std::wcscmp(s, L"Bilinear") == 0 || std::wcscmp(s, L"bilinear") == 0) ? Upscaler::Bilinear : Upscaler::Fsr;
}

// The scene size at `pct` of w x h: rounded, at least 1, never above the full size; 100 % = unchanged.
struct Size {
    unsigned w = 0, h = 0;
};
inline Size Scaled(unsigned w, unsigned h, int pct) {
    if (pct >= kMaxPct || w == 0 || h == 0) return {w, h};
    auto one = [&](unsigned v) {
        unsigned s = static_cast<unsigned>(std::lround(static_cast<double>(v) * pct / 100.0));
        return std::clamp(s, 1u, v);
    };
    return {one(w), one(h)};
}

// A rectangle the game gave in full-size pixels, moved onto a target of `to` that stands in for `from`: scaled by
// to / from, edges rounded, kept inside the target. Works for viewports (x, y, w, h) and RECTs (l, t, r, b).
struct Rect {
    long l = 0, t = 0, r = 0, b = 0;
};
inline Rect ScaleRect(const Rect& in, Size from, Size to) {
    if (!from.w || !from.h) return in;
    double sx = static_cast<double>(to.w) / from.w, sy = static_cast<double>(to.h) / from.h;
    auto cl = [](long v, long hi) { return std::clamp(v, 0L, hi); };
    Rect o;
    o.l = cl(std::lround(in.l * sx), static_cast<long>(to.w));
    o.t = cl(std::lround(in.t * sy), static_cast<long>(to.h));
    o.r = cl(std::lround(in.r * sx), static_cast<long>(to.w));
    o.b = cl(std::lround(in.b * sy), static_cast<long>(to.h));
    if (o.r < o.l) o.r = o.l;
    if (o.b < o.t) o.b = o.t;
    return o;
}

// FSR 1 EASU constants (AMD FidelityFX FsrEasuCon, float form) for an input of `in` (the part of the texture that
// holds the picture: the whole texture here) upscaled to `out`. Four float4s for the pixel shader (fsr_easu.hlsl).
struct EasuCon {
    float c[4][4];
};
inline EasuCon EasuConstants(Size in, Size out) {
    EasuCon k{};
    float iw = static_cast<float>(in.w), ih = static_cast<float>(in.h);
    float ow = static_cast<float>(out.w), oh = static_cast<float>(out.h);
    // c0: input pixels per output pixel and the offset that maps an output pixel centre onto input texel space.
    k.c[0][0] = iw / ow, k.c[0][1] = ih / oh;
    k.c[0][2] = 0.5f * iw / ow - 0.5f, k.c[0][3] = 0.5f * ih / oh - 0.5f;
    // c1: one input texel in uv.
    k.c[1][0] = 1.0f / iw, k.c[1][1] = 1.0f / ih, k.c[1][2] = iw, k.c[1][3] = ih;
    return k;
}

// RCAS sharpness: FSR's "stops" (0 = strongest, each stop halves it) as the shader's linear amount. With FSR the
// RCAS pass stands in for DS2Fix's own sharpen: [PostFX] Sharpen 0..1 maps to 0.5 .. 0 stops (0 = FSR's soft
// default, 100 % = its strongest).
inline float RcasStops(float sharpen01) { return 0.5f * (1.0f - std::clamp(sharpen01, 0.0f, 1.0f)); }
inline float RcasAmount(float stops) { return std::exp2(-std::max(0.0f, stops)); }

// Whether a render-target texture the game creates is one of its screen targets (scaled with the scene): exactly the
// back buffer's size. Smaller fractions of it (bloom, half-size SSAO) keep their size; they read the scaled targets by
// texture coordinate.
inline bool IsScreenTarget(unsigned w, unsigned h, unsigned bbW, unsigned bbH) { return bbW && bbH && w == bbW && h == bbH; }

// Passes outside the main view render (the inventory's paper doll) use the screen targets too, but with fixed-size
// viewports (1024 x 1024) and a composite into a fixed-size target that reads them by pixel position: on the smaller
// targets the picture breaks. There they get full-size stand-ins instead, and the engine's ScreenDimensions shader
// constant (w, h, 1 / w, 1 / h of the scaled target) is put back to the full size. True if `c` is that constant for
// a target of `scene`.
inline bool IsScreenDims(const float* c, Size scene) {
    if (!c || !scene.w || !scene.h) return false;
    auto same = [](float a, float b) { return std::fabs(a - b) <= std::fabs(b) * 1e-5f; };
    return c[0] == static_cast<float>(scene.w) && c[1] == static_cast<float>(scene.h) &&
           same(c[2], 1.0f / static_cast<float>(scene.w)) && same(c[3], 1.0f / static_cast<float>(scene.h));
}
// Rewrites every float4 register in `c` (count registers) that is ScreenDimensions for `scene` to `full`; returns how
// many it changed.
inline int PatchScreenDims(float* c, unsigned count, Size scene, Size full) {
    int n = 0;
    if (!c || !full.w || !full.h || (scene.w == full.w && scene.h == full.h)) return 0;
    for (unsigned i = 0; i < count; ++i) {
        float* r = c + 4 * i;
        if (!IsScreenDims(r, scene)) continue;
        r[0] = static_cast<float>(full.w), r[1] = static_cast<float>(full.h);
        r[2] = 1.0f / static_cast<float>(full.w), r[3] = 1.0f / static_cast<float>(full.h);
        ++n;
    }
    return n;
}

// gViewport (pixel shader c50 of every shader that has it: x, y, width, height of the viewport as a share of the target;
// the lamp lights read depth and normals with it, the tone mapping reads the bloom with it). The engine divides its own
// full-size numbers by a scaled target's real size, or the other way round, so the whole target comes out as full / scene
// (2 at 50 %) or scene / full (0.5) instead of 1: lamp light in the wrong place, bloom from a corner of the picture. Puts
// those two back to the share they have at full size; anything else stays. True = changed.
constexpr unsigned kViewportRegister = 50;
inline bool FixViewportShare(float* v, Size scene, Size full) {
    if (!v || !scene.w || !scene.h || !full.w || !full.h || (scene.w == full.w && scene.h == full.h)) return false;
    const float up[2] = {static_cast<float>(full.w) / static_cast<float>(scene.w),
                         static_cast<float>(full.h) / static_cast<float>(scene.h)};
    auto isAt = [](float a, float b) { return std::fabs(a - b) <= b * 2e-3f; };
    const bool larger = isAt(v[2], up[0]) && isAt(v[3], up[1]);
    const bool smaller = isAt(v[2], 1.0f / up[0]) && isAt(v[3], 1.0f / up[1]);
    if ((!larger && !smaller) || v[0] != 0.0f || v[1] != 0.0f) return false;
    v[2] = v[3] = 1.0f;
    return true;
}
}  // namespace renderscale
