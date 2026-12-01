// Photo mode (see photomode.h).
//
// Entering: Open() sets a request; Update (Present thread) takes it. From the pause menu row the game was handed its
// Resume choice (the dialog's own select, as the Resume row), so the game is back in gameplay within a few frames; input
// to the game is blocked from the request on (the release of the key that chose the row never reaches it). No key is
// synthesised to close the pause menu. Once the game is in gameplay with its gameplay camera, photo
// mode freezes the world (one DS2Fix pause count; framelimiter also holds the game time the shaders animate with, so
// rain on surfaces, water and animated materials stop too), hides the HUD (hud::SetEditorOverride) and starts the free camera at
// the rendered camera's position and direction. Nothing is entered during a loading screen, a cutscene or dialogue
// camera (the row is left out there, and the request is dropped if one comes up).
//
// While up: mouse look, WASD move along the view, Q / E up / down, Shift faster, Ctrl slower, wheel FOV
// (fov::SetScaleLive), Z / C roll, R back to the start view; F filter (postfx::PhotoFilterName: none, black and white,
// sepia, warm, cold, noir, vivid, faded film, teal and orange, cel, clarity), V vignette, T film grain (DS2Fix's grain:
// as set / off / light / medium / strong; its pattern holds still), B / N / M held + wheel brightness / contrast /
// saturation, X those three back to normal (all postfx::SetPhoto, drawn at Present), G Death shown / hidden
// (appearance::SetDeathHidden on the game thread: his, his weapons' and a held pickup gun's mesh parts out of the
// scene; the horse stays), H the key panel, Enter a screenshot. Pad: sticks move / look, triggers down / up, LB / RB
// roll, D-pad up / down FOV, A screenshot, X filter, Y Death, Back the panel, B back. The camera stays within kRange of
// Death (the world around Death is what is streamed in).
//
// Focus: while the game window isn't active (alt-tab, the Windows key, another window) photo mode stays up as it is
// (frozen, camera, look); it only stops reading keys, mouse and pad, and goes on once the window is back (keys held
// then act only after a release).
//
// Screenshot: the back buffer is read at the start of Update, after DS2Fix's post effects (filters) and before the
// overlay draws, so the panel is never in it. A worker thread writes it as PNG (WIC) to Pictures\DS2Fix photos and,
// with [Photo] SteamScreenshots, adds it to the game's Steam screenshot library through steam_api64's flat exports
// (AddScreenshotToLibrary with the PNG; WriteScreenshot with the pixels if that export is missing).
//
// Leaving: Esc / pad B, or a loading screen / cutscene camera (can't normally start while frozen). Everything is put
// back at once (free camera, FOV, HUD, filters, Death, freeze); input stays blocked until
// Esc / B are up (their release is hidden from the game), then, once the game is back in gameplay and the window is
// active, Esc is pressed for kEscHold (the game reads keys once a frame: a down and up sent together are lost) and the
// pause menu opens again; once more if it did not.

#include "menu/photomode.h"

#include <windows.h>
#include <d3d9.h>
#include <objbase.h>
#include <shlobj.h>
#include <wincodec.h>
#include <xinput.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <imgui.h>

#include "config.h"
#include "fixes/appearance.h"
#include "fixes/camera.h"
#include "fixes/fov.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gun.h"
#include "fixes/hud.h"
#include "fixes/postfx.h"
#include "input.h"
#include "log.h"
#include "menu/cameditor.h"
#include "menu/menu.h"
#include "timing.h"

namespace menu::photomode {
namespace {
namespace cam = fixes::camera;

constexpr double kOpenTimeout = 12.0, kReopenTimeout = 6.0, kEscHold = 0.1;
constexpr float kSpeed = 300.0f;      // game units per second
constexpr float kRange = 2500.0f;     // how far from Death the camera may go
constexpr float kMouseDeg = 0.08f;    // degrees per mouse count
constexpr float kRollRate = 45.0f;    // degrees per second
constexpr float kFovMin = 0.5f, kFovMax = 2.5f;
constexpr float kVignettes[3] = {0.0f, 0.35f, 0.7f};
constexpr float kGrains[5] = {-1.0f, 0.0f, 0.25f, 0.5f, 0.8f};  // -1: [PostFX] FilmGrain as set
constexpr const char* kGrainNames[5] = {"as set", "off", "light", "medium", "strong"};
constexpr float kAdjustStep = 0.05f;  // per wheel notch
constexpr float kAdjustMin = 0.5f, kAdjustMax = 1.5f, kSatMax = 2.0f;

enum class St { Idle, Entering, Active, Releasing, Reopen };

// Guarded by g_mx (Present thread, the check's calls).
std::mutex g_mx;
St g_st = St::Idle;
double g_t0 = 0, g_lastEsc = 0, g_last = 0, g_escUpAt = 0;
bool g_escHeld = false;  // the reopening Esc is down, released at g_escUpAt
timing::Sustain g_settle;
cam::FreeCam g_cam, g_start;
float g_anchor[3] = {};  // Death's focus point at entry
float g_fov0 = 1, g_fov = 1;
int g_filter = 0, g_vig = 0, g_grain = 0;
float g_bright = 1, g_contrast = 1, g_sat = 1;
bool g_unfocused = false;     // the window isn't active: input not read
bool g_testUnfocused = false;  // the check: as if it weren't
unsigned g_inputFrames = 0;   // frames whose input was read (checks)
bool g_grabWant = false;      // the check: read the back buffer this frame
std::vector<uint8_t> g_grabPrev, g_grabLast;
int g_grabW = 0, g_grabH = 0, g_grabPrevW = 0, g_grabPrevH = 0;
unsigned g_grabs = 0;
bool g_hideDeath = false, g_panel = true, g_reopen = false;
bool g_shotWant = false;
double g_savedUntil = 0;
std::string g_savedName;
bool g_padConnected = false;
double g_padRetry = 0;
bool g_reopenTapped = false;
std::string g_leaveWhy;

std::atomic<St> g_pub{St::Idle};
std::atomic<bool> g_request{false};
std::atomic<bool> g_eatEsc{false}, g_eatEnter{false};
std::atomic<bool> g_wantHide{false};  // the game thread hides Death (appearance::SetDeathHidden)
std::atomic<bool> g_visualFound{false};

// Screenshot results (worker threads).
std::mutex g_shotMx;
std::string g_lastShot;
std::string g_lastSteam;
std::atomic<unsigned> g_shots{0}, g_shotErrors{0};

struct Edge {
    bool was = false;
    bool Update(bool down) {
        bool e = down && !was;
        was = down;
        return e;
    }
};
Edge g_esc, g_enter, g_f, g_v, g_t, g_x, g_g, g_h, g_r, g_padA, g_padB, g_padX, g_padY, g_padBack;

void SetState(St s) {
    g_st = s;
    g_pub = s;
}

void SyncKeys() {  // keys held as photo mode opens act only after a release
    for (Edge* e : {&g_esc, &g_enter, &g_f, &g_v, &g_t, &g_x, &g_g, &g_h, &g_r, &g_padA, &g_padB, &g_padX, &g_padY,
                    &g_padBack})
        e->was = true;
}

bool SendEsc(bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(VK_ESCAPE, MAPVK_VK_TO_VSC));
    in.ki.dwFlags = KEYEVENTF_SCANCODE | (up ? KEYEVENTF_KEYUP : 0);
    return input::Send(in);
}
void PressEsc(double now) {  // down now, up from ReleaseEsc once kEscHold has passed
    if (!SendEsc(false)) return;
    g_escHeld = true;
    g_escUpAt = now + kEscHold;
}
void ReleaseEsc(double now, bool force = false) {
    if (g_escHeld && (force || now >= g_escUpAt)) {
        SendEsc(true);  // also when the window went away meanwhile: Send refuses then, and Windows sees no stuck key
        g_escHeld = false;
    }
}

float Dist(const float* a, const float* b) {
    float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return std::sqrt(x * x + y * y + z * z);
}

void ApplyLook() {
    fixes::fov::SetScaleLive(g_fov);
    fixes::postfx::PhotoLook look;
    look.active = true;
    look.filter = g_filter;
    look.vignette = kVignettes[g_vig];
    look.grain = kGrains[g_grain];
    look.brightness = g_bright;
    look.contrast = g_contrast;
    look.saturation = g_sat;
    fixes::postfx::SetPhoto(look);
    g_wantHide = g_hideDeath;
    cam::SetFreeCam(true, g_cam);
}

// ---- screenshot
std::string Utf8(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring PhotoDir() {
    PWSTR pics = nullptr;
    std::wstring dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Pictures, 0, nullptr, &pics)) && pics) dir = pics;
    CoTaskMemFree(pics);
    if (dir.empty()) return {};
    dir += L"\\DS2Fix photos";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

std::wstring NewPhotoPath() {
    std::wstring dir = PhotoDir();
    if (dir.empty()) return {};
    std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_s(&tm, &t);
    wchar_t base[64];
    std::swprintf(base, 64, L"Darksiders II %04d-%02d-%02d %02d-%02d-%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                  tm.tm_hour, tm.tm_min, tm.tm_sec);
    std::wstring path = dir + L"\\" + base + L".png";
    for (int i = 2; GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES && i < 100; ++i)
        path = dir + L"\\" + base + L" (" + std::to_wstring(i) + L").png";
    return path;
}

// ---- Steam screenshot library (steam_api64 flat exports; old SDKs export SteamScreenshots, newer ones the _v003 one)
using SteamShots_t = void*(__cdecl*)();
using AddToLibrary_t = uint32_t(__cdecl*)(void*, const char*, const char*, int, int);
using WriteShot_t = uint32_t(__cdecl*)(void*, void*, uint32_t, int, int);

// SEH only (no C++ objects): 0 = Steam returned no handle; -1 = exception.
int64_t CallAdd(AddToLibrary_t add, void* shots, const char* path, int w, int h) {
    __try {
        return add(shots, path, nullptr, w, h);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
int64_t CallWrite(WriteShot_t write, void* shots, uint8_t* rgb, uint32_t size, int w, int h) {
    __try {
        return write(shots, rgb, size, w, h);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
void* CallShots(SteamShots_t get) {
    __try {
        return get();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// Worker thread, after the PNG is written: "added to Steam screenshots" or why not. bgr is turned into RGB for the
// WriteScreenshot fallback.
std::string AddToSteam(const std::string& path, int w, int h, std::vector<uint8_t>& bgr) {
    if (!config::GetBool(L"Photo", L"SteamScreenshots", true)) return "not added to Steam screenshots (setting off)";
    HMODULE m = GetModuleHandleW(L"steam_api64.dll");
    if (!m) return "not added to Steam screenshots (steam_api64.dll not loaded)";
    auto get = reinterpret_cast<SteamShots_t>(GetProcAddress(m, "SteamAPI_SteamScreenshots_v003"));
    if (!get) get = reinterpret_cast<SteamShots_t>(GetProcAddress(m, "SteamScreenshots"));
    auto add = reinterpret_cast<AddToLibrary_t>(GetProcAddress(m, "SteamAPI_ISteamScreenshots_AddScreenshotToLibrary"));
    auto write = reinterpret_cast<WriteShot_t>(GetProcAddress(m, "SteamAPI_ISteamScreenshots_WriteScreenshot"));
    if (!get || (!add && !write)) return "not added to Steam screenshots (steam_api64 exports missing)";
    void* shots = CallShots(get);
    if (!shots) return "not added to Steam screenshots (Steam not running)";
    if (add) {
        int64_t r = CallAdd(add, shots, path.c_str(), w, h);
        if (r > 0) return "added to Steam screenshots";
        if (r < 0) return "not added to Steam screenshots (exception in AddScreenshotToLibrary)";
        if (!write) return "not added to Steam screenshots (Steam refused it)";
    }
    for (size_t i = 0; i + 2 < bgr.size(); i += 3) std::swap(bgr[i], bgr[i + 2]);
    int64_t r = CallWrite(write, shots, bgr.data(), static_cast<uint32_t>(bgr.size()), w, h);
    if (r > 0) return "added to Steam screenshots (WriteScreenshot)";
    return r < 0 ? "not added to Steam screenshots (exception in WriteScreenshot)"
                 : "not added to Steam screenshots (Steam refused it)";
}

// Worker thread: 24-bit BGR rows (bottom-up = false) to PNG.
void SavePng(std::wstring path, int w, int h, std::vector<uint8_t> bgr) {
    HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HRESULT hr = E_FAIL;
    IWICImagingFactory* factory = nullptr;
    IWICStream* stream = nullptr;
    IWICBitmapEncoder* enc = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    do {
        if (FAILED(hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))))
            break;
        if (FAILED(hr = factory->CreateStream(&stream))) break;
        if (FAILED(hr = stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE))) break;
        if (FAILED(hr = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc))) break;
        if (FAILED(hr = enc->Initialize(stream, WICBitmapEncoderNoCache))) break;
        if (FAILED(hr = enc->CreateNewFrame(&frame, nullptr))) break;
        if (FAILED(hr = frame->Initialize(nullptr))) break;
        if (FAILED(hr = frame->SetSize(w, h))) break;
        WICPixelFormatGUID fmt = GUID_WICPixelFormat24bppBGR;
        if (FAILED(hr = frame->SetPixelFormat(&fmt))) break;
        if (!IsEqualGUID(fmt, GUID_WICPixelFormat24bppBGR)) {
            hr = E_FAIL;
            break;
        }
        UINT stride = static_cast<UINT>(w) * 3;
        if (FAILED(hr = frame->WritePixels(h, stride, stride * h, bgr.data()))) break;
        if (FAILED(hr = frame->Commit())) break;
        hr = enc->Commit();
    } while (false);
    if (frame) frame->Release();
    if (enc) enc->Release();
    if (stream) stream->Release();
    if (factory) factory->Release();
    if (SUCCEEDED(init)) CoUninitialize();
    std::string narrow = Utf8(path);
    if (SUCCEEDED(hr)) {
        std::string steam = AddToSteam(narrow, w, h, bgr);
        {
            std::lock_guard lock(g_shotMx);
            g_lastShot = narrow;
            g_lastSteam = steam;
        }
        g_shots.fetch_add(1);
        logger::Info("PhotoMode: saved {} ({}x{}), {}", narrow, w, h, steam);
    } else {
        DeleteFileW(path.c_str());
        g_shotErrors.fetch_add(1);
        logger::Info("PhotoMode: screenshot {} could not be written ({:#x})", narrow, static_cast<uint32_t>(hr));
    }
}

struct CapCtx {
    IDirect3DDevice9* dev;
    int w = 0, h = 0;
    std::vector<uint8_t>* out;
    const char* error = nullptr;
};

void DoCapture(CapCtx& c) {
    IDirect3DSurface9 *back = nullptr, *resolved = nullptr, *sys = nullptr;
    D3DSURFACE_DESC d{};
    auto release = [&] {
        if (sys) sys->Release();
        if (resolved) resolved->Release();
        if (back) back->Release();
    };
    if (FAILED(c.dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || !back || FAILED(back->GetDesc(&d))) {
        c.error = "no back buffer";
        return release();
    }
    if (d.Format != D3DFMT_X8R8G8B8 && d.Format != D3DFMT_A8R8G8B8) {
        c.error = "back buffer format not 8-bit RGB";
        return release();
    }
    IDirect3DSurface9* src = back;
    if (d.MultiSampleType != D3DMULTISAMPLE_NONE) {
        if (FAILED(c.dev->CreateRenderTarget(d.Width, d.Height, d.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &resolved, nullptr)) ||
            FAILED(c.dev->StretchRect(back, nullptr, resolved, nullptr, D3DTEXF_NONE))) {
            c.error = "resolve";
            return release();
        }
        src = resolved;
    }
    if (FAILED(c.dev->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr)) ||
        FAILED(c.dev->GetRenderTargetData(src, sys))) {
        c.error = "GetRenderTargetData";
        return release();
    }
    D3DLOCKED_RECT r;
    if (FAILED(sys->LockRect(&r, nullptr, D3DLOCK_READONLY))) {
        c.error = "LockRect";
        return release();
    }
    c.w = static_cast<int>(d.Width);
    c.h = static_cast<int>(d.Height);
    c.out->resize(static_cast<size_t>(c.w) * c.h * 3);
    for (int y = 0; y < c.h; ++y) {
        const uint8_t* s = static_cast<const uint8_t*>(r.pBits) + static_cast<size_t>(y) * r.Pitch;
        uint8_t* o = c.out->data() + static_cast<size_t>(y) * c.w * 3;
        for (int x = 0; x < c.w; ++x, s += 4, o += 3) {
            o[0] = s[0];
            o[1] = s[1];
            o[2] = s[2];
        }
    }
    sys->UnlockRect();
    release();
}

bool GuardCapture(CapCtx* c) {
    __try {
        DoCapture(*c);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void TakeShot(IDirect3DDevice9* dev, double now) {
    std::vector<uint8_t> px;
    CapCtx c{dev, 0, 0, &px, nullptr};
    if (!GuardCapture(&c)) c.error = "exception during capture";
    std::wstring path = c.error ? std::wstring() : NewPhotoPath();
    if (!c.error && path.empty()) c.error = "no Pictures folder";
    if (c.error) {
        g_shotErrors.fetch_add(1);
        g_savedName = std::string("Screenshot failed: ") + c.error;
        g_savedUntil = now + 3.0;
        logger::Info("PhotoMode: screenshot failed ({})", c.error);
        return;
    }
    std::wstring name = path.substr(path.find_last_of(L'\\') + 1);
    g_savedName = "Saved " + Utf8(name) + " (Pictures\\DS2Fix photos)";
    g_savedUntil = now + 3.0;
    std::thread(SavePng, path, c.w, c.h, std::move(px)).detach();
}

// The check: the back buffer as a screenshot would get it; the one before is kept to compare with.
void GrabFrame(IDirect3DDevice9* dev) {
    std::vector<uint8_t> px;
    CapCtx c{dev, 0, 0, &px, nullptr};
    if (!GuardCapture(&c) || c.error) {
        logger::Info("PhotoMode: check frame read failed ({})", c.error ? c.error : "exception");
        return;
    }
    g_grabPrev = std::move(g_grabLast);
    g_grabPrevW = g_grabW;
    g_grabPrevH = g_grabH;
    g_grabLast = std::move(px);
    g_grabW = c.w;
    g_grabH = c.h;
    ++g_grabs;
}

// ---- enter / leave
void Enter(double now) {
    float pos[3], yaw = 0, pitch = 0;
    if (!cam::RenderedCamera(pos, yaw, pitch)) {
        logger::Write("PhotoMode: NOT opened, the gameplay camera was not seen");
        input::SetBlocked(menu::IsOpen());
        SetState(St::Idle);
        return;
    }
    g_cam = {};
    std::memcpy(g_cam.pos, pos, sizeof pos);
    g_cam.yaw = yaw;
    g_cam.pitch = pitch;
    g_start = g_cam;
    if (!cam::FocusPoint(g_anchor) || Dist(g_anchor, pos) > 3000.0f) std::memcpy(g_anchor, pos, sizeof pos);
    g_fov0 = g_fov = fixes::fov::Scale();
    g_filter = g_vig = g_grain = 0;
    g_bright = g_contrast = g_sat = 1;
    g_unfocused = false;
    g_hideDeath = false;
    g_panel = true;
    g_shotWant = false;
    g_savedUntil = 0;
    g_last = now;
    SyncKeys();
    input::SetBlocked(true);
    input::TakeMouse();
    fixes::framelimiter::SetFreeze(true);
    fixes::hud::SetEditorOverride(1);
    ApplyLook();
    SetState(St::Active);
    logger::Info("PhotoMode: opened: camera at ({:.0f}, {:.0f}, {:.0f}) yaw {:.1f} pitch {:.1f}, FOV x{:.2f}; "
                 "world frozen, HUD hidden",
                 pos[0], pos[1], pos[2], yaw, pitch, g_fov0);
}

void Leave(const char* why, bool reopen) {
    if (g_st != St::Active) return;
    cam::SetFreeCam(false);
    fixes::fov::SetScaleLive(g_fov0);
    fixes::postfx::SetPhoto({});
    g_wantHide = false;  // the game thread puts Death back at its next tick
    fixes::hud::SetEditorOverride(-1);
    fixes::framelimiter::SetFreeze(false);
    g_reopen = reopen;
    g_reopenTapped = false;
    g_leaveWhy = why;
    g_t0 = timing::Seconds();
    SetState(St::Releasing);
    logger::Info("PhotoMode: closed ({}): camera, FOV x{:.2f}, HUD, filters, Death and the world back{}", why, g_fov0,
                 reopen ? "; the pause menu opens again" : "");
}

bool PadDown(const XINPUT_STATE& p, WORD b) { return g_padConnected && (p.Gamepad.wButtons & b); }

void Forward(const cam::FreeCam& c, float* f, float* r) {
    float y = c.yaw * 0.017453293f, p = c.pitch * 0.017453293f;
    f[0] = std::cos(p) * std::cos(y);
    f[1] = std::cos(p) * std::sin(y);
    f[2] = std::sin(p);
    r[0] = std::sin(y);
    r[1] = -std::cos(y);
    r[2] = 0;
}

void Move(float fwd, float right, float up) {
    float f[3], r[3];
    Forward(g_cam, f, r);
    for (int i = 0; i < 3; ++i) g_cam.pos[i] += f[i] * fwd + r[i] * right;
    g_cam.pos[2] += up;
    float d = Dist(g_cam.pos, g_anchor);
    if (d > kRange)
        for (int i = 0; i < 3; ++i) g_cam.pos[i] = g_anchor[i] + (g_cam.pos[i] - g_anchor[i]) * (kRange / d);
}

void Turn(float yaw, float pitch, float roll) {
    g_cam.yaw = std::remainder(g_cam.yaw + yaw, 360.0f);
    g_cam.pitch = std::clamp(g_cam.pitch + pitch, -89.0f, 89.0f);
    g_cam.roll = std::clamp(g_cam.roll + roll, -90.0f, 90.0f);
}

void HandleInput(double now) {
    ++g_inputFrames;
    float dt = static_cast<float>(std::clamp(now - g_last, 0.0, 0.1));
    g_last = now;
    XINPUT_STATE pad{};
    if (g_padConnected || now >= g_padRetry) {
        g_padConnected = input::ReadPad(0, &pad) == ERROR_SUCCESS;
        if (!g_padConnected) g_padRetry = now + 1.0;
    }
    auto key = [](int vk) { return input::KeyDown(vk); };
    auto stick = [](SHORT v) {
        float f = v / 32767.0f;
        return std::fabs(f) < 0.24f ? 0.0f : f;
    };
    float speed = kSpeed * (key(VK_SHIFT) || PadDown(pad, XINPUT_GAMEPAD_LEFT_THUMB) ? 4.0f : 1.0f) *
                  (key(VK_CONTROL) ? 0.25f : 1.0f) * dt;
    float fwd = (key('W') ? 1.0f : 0.0f) - (key('S') ? 1.0f : 0.0f);
    float right = (key('D') ? 1.0f : 0.0f) - (key('A') ? 1.0f : 0.0f);
    float up = (key('Q') ? 1.0f : 0.0f) - (key('E') ? 1.0f : 0.0f);
    float roll = (key('C') ? 1.0f : 0.0f) - (key('Z') ? 1.0f : 0.0f);
    float lookYaw = 0, lookPitch = 0;
    if (g_padConnected) {
        fwd += stick(pad.Gamepad.sThumbLY);
        right += stick(pad.Gamepad.sThumbLX);
        up += (pad.Gamepad.bRightTrigger - pad.Gamepad.bLeftTrigger) / 255.0f;
        roll += (PadDown(pad, XINPUT_GAMEPAD_RIGHT_SHOULDER) ? 1.0f : 0.0f) -
                (PadDown(pad, XINPUT_GAMEPAD_LEFT_SHOULDER) ? 1.0f : 0.0f);
        lookYaw -= stick(pad.Gamepad.sThumbRX) * 90.0f * dt;
        lookPitch += stick(pad.Gamepad.sThumbRY) * 60.0f * dt;
        if (PadDown(pad, XINPUT_GAMEPAD_DPAD_UP)) g_fov = std::max(kFovMin, g_fov - 0.5f * dt);
        if (PadDown(pad, XINPUT_GAMEPAD_DPAD_DOWN)) g_fov = std::min(kFovMax, g_fov + 0.5f * dt);
    }
    auto mouse = input::TakeMouse();
    lookYaw -= mouse.dx * kMouseDeg;
    lookPitch -= mouse.dy * kMouseDeg;
    if (mouse.wheel) {
        float notches = mouse.wheel / 120.0f;
        if (key('B')) g_bright = std::clamp(g_bright + notches * kAdjustStep, kAdjustMin, kAdjustMax);
        else if (key('N')) g_contrast = std::clamp(g_contrast + notches * kAdjustStep, kAdjustMin, kAdjustMax);
        else if (key('M')) g_sat = std::clamp(g_sat + notches * kAdjustStep, 0.0f, kSatMax);
        else g_fov = std::clamp(g_fov - notches * 0.05f, kFovMin, kFovMax);  // away: zoom in
    }
    Move(fwd * speed, right * speed, up * speed);
    Turn(lookYaw, lookPitch, roll * kRollRate * dt);

    if (g_r.Update(key('R'))) {
        g_cam = g_start;
        g_fov = g_fov0;
    }
    if (g_f.Update(key('F')) | g_padX.Update(PadDown(pad, XINPUT_GAMEPAD_X)))
        g_filter = (g_filter + 1) % fixes::postfx::kPhotoFilterCount;
    if (g_v.Update(key('V'))) g_vig = (g_vig + 1) % 3;
    if (g_t.Update(key('T'))) g_grain = (g_grain + 1) % 5;
    if (g_x.Update(key('X'))) g_bright = g_contrast = g_sat = 1;
    if (g_g.Update(key('G')) | g_padY.Update(PadDown(pad, XINPUT_GAMEPAD_Y))) g_hideDeath = !g_hideDeath;
    if (g_h.Update(key('H')) | g_padBack.Update(PadDown(pad, XINPUT_GAMEPAD_BACK))) g_panel = !g_panel;
    if (g_enter.Update(key(VK_RETURN)) | g_padA.Update(PadDown(pad, XINPUT_GAMEPAD_A))) g_shotWant = true;
    ApplyLook();
    if (g_esc.Update(key(VK_ESCAPE)) | g_padB.Update(PadDown(pad, XINPUT_GAMEPAD_B))) {
        g_eatEsc = key(VK_ESCAPE);
        Leave("Esc", true);
    }
}

bool PadBack() {
    XINPUT_STATE p{};
    return g_padConnected && input::ReadPad(0, &p) == ERROR_SUCCESS &&
           (p.Gamepad.wButtons & (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B));
}

void KeyFilter(RAWKEYBOARD& k) {
    if (!(k.Flags & RI_KEY_BREAK)) return;
    bool open = g_pub.load() == St::Active;
    if ((k.VKey == VK_ESCAPE && (open || g_eatEsc.exchange(false))) ||
        (k.VKey == VK_RETURN && (open || g_eatEnter.exchange(false)))) {
        k.VKey = 0xFF;
        k.MakeCode = 0;
    }
}

// Game thread: Death hidden while photo mode is up and G is on, put back (exactly) otherwise.
void OnTick() {
    static bool hiding = false;
    bool want = g_wantHide.load() && g_pub.load() == St::Active;
    if (want) {
        bool ok = fixes::appearance::SetDeathHidden(true, fixes::gun::HeldGun());  // every frame: keeps him out
        g_visualFound = ok;
        if (!hiding) {
            hiding = true;
            auto h = fixes::appearance::GetHideState();
            if (ok)
                logger::Info("PhotoMode: Death hidden ({} mesh parts of his, {} of his weapons and {} of a held gun out "
                             "of the scene)",
                             h.bodyParts, h.weaponParts, h.gunParts);
            else
                logger::Write(h.available ? "PhotoMode: Death's visual not found, Death stays shown"
                                          : "PhotoMode: hiding Death is not available (scene calls not found)");
        }
    } else if (hiding) {
        hiding = false;
        g_visualFound = false;
        fixes::appearance::SetDeathHidden(false);
        auto h = fixes::appearance::GetHideState();
        logger::Info("PhotoMode: Death shown again ({} of {} mesh parts back in their scene{})", h.restored,
                     h.restoredParts, h.gone ? ", the rest dropped by the game meanwhile" : "");
    }
}

void UpdateLocked(IDirect3DDevice9* dev, double now) {
    switch (g_st) {
        case St::Idle: {
            if (!g_request.exchange(false)) return;
            if (!Available()) {
                logger::Write("PhotoMode: not opened (no game loaded, a cutscene / loading screen, or the camera "
                              "editor is open)");
                return;
            }
            if (menu::IsOpen()) menu::Close();
            g_t0 = now;
            g_settle.Reset();
            input::SetBlocked(true);  // the row resumed the game: nothing reaches Death meanwhile
            SetState(St::Entering);
            logger::Write("PhotoMode: requested (pause menu row, the game resumes), waiting for gameplay");
            return;
        }
        case St::Entering: {
            if (fixes::framelimiter::Loading() || cam::ScriptedCameraActive()) {
                input::SetBlocked(menu::IsOpen());
                SetState(St::Idle);
                logger::Write("PhotoMode: NOT opened (a loading screen or a cutscene / dialogue camera came up)");
                return;
            }
            bool gameplay = fixes::gamestate::InGameplay() && cam::GameplayCameraActive();
            if (g_settle.Update(gameplay, now, 2, 0.03)) return Enter(now);
            if (now - g_t0 > kOpenTimeout) {
                input::SetBlocked(menu::IsOpen());
                SetState(St::Idle);
                logger::Info("PhotoMode: NOT opened, the game did not get back to gameplay within {:.0f} s (paused {})",
                             kOpenTimeout, fixes::framelimiter::Paused() ? 1 : 0);
                return;
            }
            return;
        }
        case St::Active: {
            if (!input::Blocked()) input::SetBlocked(true);
            if (fixes::framelimiter::Loading()) return Leave("loading screen", false);
            if (cam::ScriptedCameraActive()) return Leave("a cutscene or dialogue camera started", false);
            if (g_grabWant) {  // the check's frame read, before the overlay draws
                g_grabWant = false;
                GrabFrame(dev);
            }
            if (!input::IsGameActive() || g_testUnfocused) {
                // Away (alt-tab, the Windows key): everything stays as it is; nothing is read until the window is back.
                if (!g_unfocused) {
                    g_unfocused = true;
                    g_shotWant = false;
                    logger::Write("PhotoMode: the game window lost focus: photo mode stays, input paused");
                }
                input::TakeMouse();  // what moved meanwhile is dropped
                g_last = now;
                return;
            }
            if (g_unfocused) {
                g_unfocused = false;
                SyncKeys();  // keys held as the window comes back act only after a release
                input::TakeMouse();
                g_last = now;
                logger::Write("PhotoMode: the game window is active again: input read again");
                return;
            }
            if (g_shotWant) {  // before the overlay draws: no panel in the picture
                g_shotWant = false;
                TakeShot(dev, now);
            }
            HandleInput(now);
            return;
        }
        case St::Releasing:
            if (input::KeyDown(VK_ESCAPE) || input::KeyDown(VK_RETURN) || PadBack()) return;
            if (!g_reopen) {
                input::SetBlocked(menu::IsOpen());
                SetState(St::Idle);
                return;
            }
            if (!input::IsGameActive()) return;  // alt-tabbed away: wait for the window to come back
            input::SetBlocked(menu::IsOpen());
            g_t0 = now;
            g_settle.Reset();
            SetState(St::Reopen);
            return;
        case St::Reopen: {
            ReleaseEsc(now);
            if (g_escHeld) return;  // nothing else until Esc is up again
            if (fixes::framelimiter::Paused() && g_reopenTapped) {
                SetState(St::Idle);
                logger::Write("PhotoMode: pause menu open again");
                return;
            }
            bool gameplay = fixes::gamestate::InGameplay() && !fixes::framelimiter::Frozen();
            if (!g_reopenTapped && g_settle.Update(gameplay, now, 2, 0.05) && input::IsGameActive() && !input::Blocked()) {
                PressEsc(now);
                g_reopenTapped = g_escHeld;
                g_lastEsc = now;
            } else if (g_reopenTapped && !fixes::framelimiter::Paused() && now - g_lastEsc > 2.0 && gameplay &&
                       input::IsGameActive() && !input::Blocked()) {
                g_reopenTapped = false;  // the press got lost: once more
                g_settle.Reset();
            }
            if (now - g_t0 > kReopenTimeout || fixes::framelimiter::Loading()) {
                ReleaseEsc(now, true);
                SetState(St::Idle);
                logger::Write("PhotoMode: the pause menu did not open again (left in gameplay)");
            }
            return;
        }
    }
}

// ---- panel
void DrawLocked() {
    double now = timing::Seconds();
    bool saved = now < g_savedUntil;
    if (!g_panel && !saved) return;
    auto& io = ImGui::GetIO();
    float scale = std::max(1.0f, io.DisplaySize.y / 1080.0f);
    float margin = 24.0f * scale;
    ImGui::SetNextWindowPos(ImVec2(margin, io.DisplaySize.y - margin), ImGuiCond_Always, ImVec2(0, 1));
    ImGui::SetNextWindowBgAlpha(0.7f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                   ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoMove;
    if (!ImGui::Begin("Photo mode##ds2fix", nullptr, flags)) {
        ImGui::End();
        return;
    }
    if (g_panel) {
        ImGui::TextColored(ImVec4(1, 0.85f, 0.45f, 1), "Photo mode");
        ImGui::TextDisabled("Mouse look   WASD move   Q / E up / down   Shift fast   Ctrl slow");
        ImGui::TextDisabled("Wheel FOV (x%.2f)   Z / C roll (%+.0f)   R reset view", g_fov, g_cam.roll);
        ImGui::TextColored(ImVec4(1, 1, 1, 1), "F filter: %s", fixes::postfx::PhotoFilterName(g_filter));
        ImGui::TextDisabled("V vignette: %s   T grain: %s", g_vig ? (g_vig == 1 ? "light" : "strong") : "off",
                            kGrainNames[g_grain]);
        ImGui::TextDisabled("Hold B / N / M + wheel: brightness %.0f%%  contrast %.0f%%  saturation %.0f%%   X reset",
                            g_bright * 100.0f, g_contrast * 100.0f, g_sat * 100.0f);
        ImGui::TextDisabled("G Death: %s   H hide this panel", g_hideDeath ? "hidden" : "shown");
        if (g_padConnected)
            ImGui::TextDisabled("Pad: sticks, LT / RT, LB / RB roll, D-pad FOV, X filter, Y Death, Back panel");
        ImGui::TextColored(ImVec4(1, 0.85f, 0.45f, 1), "Enter / A screenshot   Esc / B back");
    }
    if (saved) ImGui::TextUnformatted(g_savedName.c_str());
    ImGui::End();
}
}  // namespace

void InstallEarly() {
    input::AddKeyFilter(&KeyFilter);
    fixes::framelimiter::AddTickListener(&OnTick);
}

void Open() {
    g_request = true;
}

bool Available() {
    return g_pub.load() == St::Idle && cam::GameplayCameraActive() && !fixes::framelimiter::Loading() &&
           !cam::ScriptedCameraActive() && !menu::cameditor::Busy();
}

bool Active() { return g_pub.load() == St::Active; }

bool Busy() { return g_pub.load() != St::Idle; }

bool Update(IDirect3DDevice9* device) {
    std::lock_guard lock(g_mx);
    UpdateLocked(device, timing::Seconds());
    return g_st == St::Active;
}

void Draw() {
    std::lock_guard lock(g_mx);
    if (g_st == St::Active) DrawLocked();
}

Status GetStatus() {
    std::lock_guard lock(g_mx);
    Status s;
    s.active = g_st == St::Active;
    s.busy = g_st != St::Idle;
    std::memcpy(s.pos, g_cam.pos, sizeof s.pos);
    s.yaw = g_cam.yaw;
    s.pitch = g_cam.pitch;
    s.roll = g_cam.roll;
    s.fovScale = g_fov;
    s.filter = g_filter;
    s.vignette = kVignettes[g_vig];
    s.grain = kGrains[g_grain];
    s.brightness = g_bright;
    s.contrast = g_contrast;
    s.saturation = g_sat;
    s.unfocused = g_unfocused;
    s.inputFrames = g_inputFrames;
    s.grabs = g_grabs;
    s.deathHidden = g_hideDeath;
    s.deathVisualFound = g_visualFound.load();
    s.shots = g_shots.load();
    s.shotErrors = g_shotErrors.load();
    std::lock_guard shot(g_shotMx);
    std::snprintf(s.lastShot, sizeof s.lastShot, "%s", g_lastShot.c_str());
    std::snprintf(s.lastSteam, sizeof s.lastSteam, "%s", g_lastSteam.c_str());
    return s;
}

void TestMove(float forward, float right, float up, float yaw, float pitch, float roll) {
    std::lock_guard lock(g_mx);
    if (g_st != St::Active) return;
    Move(forward, right, up);
    Turn(yaw, pitch, roll);
    ApplyLook();
}

void TestSetLook(float fovScale, int filter, float vignette, bool hideDeath) {
    std::lock_guard lock(g_mx);
    if (g_st != St::Active) return;
    g_fov = std::clamp(fovScale, kFovMin, kFovMax);
    g_filter = std::clamp(filter, 0, fixes::postfx::kPhotoFilterCount - 1);
    g_vig = vignette <= 0 ? 0 : vignette < 0.5f ? 1 : 2;
    g_hideDeath = hideDeath;
    ApplyLook();
}

void TestSetAdjust(float brightness, float contrast, float saturation, int grain) {
    std::lock_guard lock(g_mx);
    if (g_st != St::Active) return;
    g_bright = std::clamp(brightness, kAdjustMin, kAdjustMax);
    g_contrast = std::clamp(contrast, kAdjustMin, kAdjustMax);
    g_sat = std::clamp(saturation, 0.0f, kSatMax);
    g_grain = std::clamp(grain, 0, 4);
    ApplyLook();
}

void TestGrab() {
    std::lock_guard lock(g_mx);
    if (g_st == St::Active) g_grabWant = true;
}

bool TestFrameDiff(FrameDiff& out) {
    std::lock_guard lock(g_mx);
    out = {};
    if (g_grabPrev.empty() || g_grabPrev.size() != g_grabLast.size() || g_grabPrevW != g_grabW || g_grabPrevH != g_grabH)
        return false;
    out.w = g_grabW;
    out.h = g_grabH;
    uint64_t sum = 0, changed = 0;
    const size_t n = g_grabLast.size() / 3;
    for (size_t i = 0; i < n; ++i) {
        const uint8_t* a = &g_grabPrev[i * 3];
        const uint8_t* b = &g_grabLast[i * 3];
        int d = 0;
        for (int k = 0; k < 3; ++k) {
            int e = std::abs(a[k] - b[k]);
            sum += e;
            d = std::max(d, e);
        }
        changed += d > 0;
        out.over8 += d > 8;
        out.maxDiff = std::max(out.maxDiff, d);
    }
    out.pixels = n;
    out.changed = changed;
    out.meanAbs = n ? static_cast<double>(sum) / (n * 3.0) : 0.0;
    return true;
}

void TestShot() {
    std::lock_guard lock(g_mx);
    if (g_st == St::Active) g_shotWant = true;
}

void TestExit() {
    std::lock_guard lock(g_mx);
    Leave("Esc (check)", true);
}

void TestFocusLoss(bool lost) {
    std::lock_guard lock(g_mx);
    g_testUnfocused = lost;
}
}  // namespace menu::photomode
