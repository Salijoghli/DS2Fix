#include "fixes/drawdiff.h"

#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <atomic>
#include <format>
#include <string>
#include <vector>

#include "d3d9hook.h"
#include "log.h"

namespace fixes::drawdiff {
namespace {
struct Draw {
    uintptr_t rt, ds, vs, ps, vb, ib;
    int base;
    unsigned start, count, pass, tex0;
    bool operator<(const Draw& o) const {
        if (rt != o.rt) return rt < o.rt;
        if (vs != o.vs) return vs < o.vs;
        if (ps != o.ps) return ps < o.ps;
        if (ib != o.ib) return ib < o.ib;
        if (base != o.base) return base < o.base;
        if (start != o.start) return start < o.start;
        return count < o.count;
    }
    bool Same(const Draw& o) const {
        return rt == o.rt && vs == o.vs && ps == o.ps && ib == o.ib && base == o.base && start == o.start && count == o.count;
    }
};
std::vector<Draw> g_now, g_prev;
std::atomic<int> g_left{0};
std::atomic<unsigned> g_minPrims{300};
uintptr_t g_lastRt = 0;
unsigned g_pass = 0, g_frame = 0;

uintptr_t Rel(IUnknown* p) {
    if (!p) return 0;
    p->Release();
    return reinterpret_cast<uintptr_t>(p);
}
void OnDraw(IDirect3DDevice9* dev, int base, unsigned start, unsigned count, bool indexed) {
    if (g_left.load(std::memory_order_relaxed) <= 0) return;
    IDirect3DSurface9* rt = nullptr;
    dev->GetRenderTarget(0, &rt);
    const uintptr_t r = Rel(rt);
    if (r != g_lastRt) g_lastRt = r, ++g_pass;
    if (count < g_minPrims.load(std::memory_order_relaxed)) return;
    Draw d{};
    d.rt = r;
    IDirect3DSurface9* ds = nullptr;
    dev->GetDepthStencilSurface(&ds);
    d.ds = Rel(ds);
    IDirect3DVertexShader9* vs = nullptr;
    dev->GetVertexShader(&vs);
    d.vs = Rel(vs);
    IDirect3DPixelShader9* ps = nullptr;
    dev->GetPixelShader(&ps);
    d.ps = Rel(ps);
    IDirect3DVertexBuffer9* vb = nullptr;
    UINT off = 0, stride = 0;
    dev->GetStreamSource(0, &vb, &off, &stride);
    d.vb = Rel(vb);
    if (indexed) {
        IDirect3DIndexBuffer9* ib = nullptr;
        dev->GetIndices(&ib);
        d.ib = Rel(ib);
    }
    d.base = base;
    d.start = start;
    d.count = count;
    d.pass = g_pass;
    d.tex0 = static_cast<unsigned>(reinterpret_cast<uintptr_t>(d3d9hook::BoundTexture(0)) & 0xFFFFFFF);
    if (g_now.size() < 20000) g_now.push_back(d);
}
std::string Text(const Draw& d) {
    return std::format("pass {} rt {:x} ds {:x} vs {:x} ps {:x} vb {:x} ib {:x} base {} start {} count {} tex0 {:x}", d.pass, d.rt & 0xFFFFFFF,
                       d.ds & 0xFFFFFFF, d.vs & 0xFFFFFFF, d.ps & 0xFFFFFFF, d.vb & 0xFFFFFFF, d.ib & 0xFFFFFFF, d.base, d.start, d.count,
                       d.tex0);
}
void OnPresent(IDirect3DDevice9*) {
    ++g_frame;
    g_pass = 0;
    g_lastRt = 0;
    if (g_left.load(std::memory_order_relaxed) <= 0) {
        g_now.clear();
        g_prev.clear();
        return;
    }
    std::vector<Draw> now = g_now;
    std::sort(now.begin(), now.end());
    if (!g_prev.empty()) {
        std::string gone, added;
        int ng = 0, na = 0;
        size_t i = 0, j = 0;
        while (i < g_prev.size() || j < now.size()) {
            if (j == now.size() || (i < g_prev.size() && g_prev[i] < now[j])) {
                if (ng++ < 10) gone += "\n    - " + Text(g_prev[i]);
                ++i;
            } else if (i == g_prev.size() || now[j] < g_prev[i]) {
                if (na++ < 10) added += "\n    + " + Text(now[j]);
                ++j;
            } else {
                ++i, ++j;
            }
        }
        if (ng || na) {
            g_left.fetch_sub(1, std::memory_order_relaxed);
            logger::Info("DrawDiff: frame {} ({} big draws, was {}): {} gone, {} new{}{}", g_frame, now.size(), g_prev.size(), ng, na, gone, added);
        }
    }
    g_prev.swap(now);
    g_now.clear();
}
void OnBeforeReset() {}
}  // namespace

void Install() {
    d3d9hook::SetDrawObserver(&OnDraw);
    d3d9hook::AddListener(&OnPresent, &OnBeforeReset);
}
std::string Arm(int lines, int minPrims) {
    if (minPrims > 0) g_minPrims = static_cast<unsigned>(minPrims);
    g_left = lines;
    return std::format("drawdiff {} lines, draws of {}+ primitives", lines, g_minPrims.load());
}
}  // namespace fixes::drawdiff
