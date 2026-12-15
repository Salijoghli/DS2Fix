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
}  // namespace renderscale
