#include "fixes/envvolume.h"

#include <windows.h>
#include <d3d9.h>
#include <atomic>
#include <cmath>

#include "d3d9hook.h"
#include "envvolumelogic.h"
#include "log.h"

namespace fixes::envvolume {
namespace {
std::atomic<bool> g_on{true};
std::atomic<unsigned> g_applied{0};
float g_lastCentre[3] = {NAN, NAN, NAN};  // render thread: the last volume logged
int g_logged = 0;

bool IsCube(unsigned stage) {
    IDirect3DBaseTexture9* t = d3d9hook::BoundTexture(stage);
    return t && t->GetType() == D3DRTYPE_CUBETEXTURE;
}

bool Before(IDirect3DDevice9* dev) {
    if (!g_on.load(std::memory_order_relaxed) || !IsCube(3) || !IsCube(4)) return false;
    DWORD stencil = 0, func = 0, write = 0, blend = 0;
    if (FAILED(dev->GetRenderState(D3DRS_STENCILENABLE, &stencil)) || FAILED(dev->GetRenderState(D3DRS_STENCILFUNC, &func)) ||
        FAILED(dev->GetRenderState(D3DRS_COLORWRITEENABLE, &write)) || FAILED(dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend)))
        return false;  // a pure device: states not readable
    if (!envvolumelogic::IsVolumeAmbientDraw(stencil != 0, func, write, blend != 0, true)) return false;
    const float* cam = d3d9hook::PsConstant(envvolumelogic::kRegCamera);
    const float* centre = d3d9hook::PsConstant(envvolumelogic::kRegCentre);
    const float* size = d3d9hook::PsConstant(envvolumelogic::kRegSize);
    if (!envvolumelogic::Plausible(cam, centre, size) || !envvolumelogic::CameraInside(cam, centre, size)) return false;
    dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
    g_applied.fetch_add(1, std::memory_order_relaxed);
    if (g_logged < 20 && (centre[0] != g_lastCentre[0] || centre[1] != g_lastCentre[1] || centre[2] != g_lastCentre[2])) {
        ++g_logged;
        for (int i = 0; i < 3; ++i) g_lastCentre[i] = centre[i];
        logger::Info("EnvVolume: camera inside the ambient volume at {:.0f},{:.0f},{:.0f} (size {:.0f}x{:.0f}x{:.0f}): drawn "
                     "without the stencil test", centre[0], centre[1], centre[2], size[0], size[1], size[2]);
    }
    return true;
}

void After(IDirect3DDevice9* dev) { dev->SetRenderState(D3DRS_STENCILENABLE, TRUE); }
}  // namespace

void InstallEarly() {
    d3d9hook::SetDrawFilter(&Before, &After);
    logger::Write("EnvVolume: ambient volume fix ready (the camera inside an area's ambient volume: drawn without the "
                  "stencil test)");
}
bool Enabled() { return g_on.load(); }
void SetEnabled(bool on) {
    g_on = on;
    logger::Info("EnvVolume: ambient volume fix {} (F2 Testing)", on ? "on" : "off");
}
unsigned Applied() { return g_applied.load(); }
}  // namespace fixes::envvolume
