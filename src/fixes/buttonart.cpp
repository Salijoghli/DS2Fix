// The game's menus, HUD prompts and tutorials take their controller buttons from one texture package (ui_buttons_x360),
// by name. Its textures are ordinary managed Direct3D textures, so their content can be written again at any time: every
// place that shows the button follows. A few times a second the pictures of buttonartlogic.h are looked up the way the game
// does it (texture manager, vtable +0x80: package, name); one that still has the game's own data is repainted, or gets that
// data back when the setting asks for Xbox. While the package isn't loaded (keyboard prompts) the lookup gives the engine's
// 1 x 1 stand-in, which is left alone; a package loaded again comes with the game's data and is repainted at the next look.

#include "fixes/buttonart.h"

#include <windows.h>
#include <d3d9.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <format>
#include <string>
#include <vector>

#include "accessinputlogic.h"
#include "buttonartlogic.h"
#include "config.h"
#include "fixes/framelimiter.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::buttonart {
namespace {
namespace bl = buttonartlogic;
using Name = uint64_t;
using NameCtor_t = void*(__fastcall*)(Name*, const char*, bool);
using Manager_t = void*(__fastcall*)();
using Lookup_t = void*(__fastcall*)(void* manager, const Name* package, const Name* texture);
using GetD3D_t = IDirect3DTexture9*(__fastcall*)(void* texture);
constexpr const char* kPackage = "ui_buttons_x360";
constexpr int kPictureManagerCall = -0x11;  // from kButtonPicture: the `call` that gets the texture manager
constexpr int kLookupSlot = 0x80 / 8, kD3DSlot = 0xA0 / 8;
constexpr uint64_t kEveryMs = 250;

NameCtor_t g_nameCtor = nullptr;
Manager_t g_manager = nullptr;
std::atomic<bl::Choice> g_choice{bl::Choice::Auto};

struct State {
    Name name = 0;
    IDirect3DTexture9* seen = nullptr;  // looked at last (compared only, never used later) ...
    bool playStation = false;           // ... and what it was left as
    std::vector<uint8_t> xbox, ps;
};
State g_state[bl::kPictureCount];
Name g_package = 0;
bool g_named = false, g_failed = false;

bool MakeNames() {
    __try {
        g_nameCtor(&g_package, kPackage, false);
        for (int i = 0; i < bl::kPictureCount; ++i) g_nameCtor(&g_state[i].name, bl::kPictures[i].name, false);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

IDirect3DTexture9* Find(const Name* texture, bool& fault) {
    __try {
        void* m = g_manager();
        if (!m) return nullptr;
        void* t = (*reinterpret_cast<Lookup_t**>(m))[kLookupSlot](m, &g_package, texture);
        return t ? (*reinterpret_cast<GetD3D_t**>(t))[kD3DSlot](t) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        fault = true;
        return nullptr;
    }
}

// The texture made to show PlayStation or Xbox. 1 written, 0 nothing to do, -1 not the game's picture or no access.
int Apply(IDirect3DTexture9* t, const bl::Picture& p, State& s, bool playStation) {
    D3DSURFACE_DESC d{};
    if (FAILED(t->GetLevelDesc(0, &d)) || d.Format != D3DFMT_DXT5 || d.Width != static_cast<UINT>(p.size) || d.Height != d.Width) return -1;
    D3DLOCKED_RECT r{};
    if (FAILED(t->LockRect(0, &r, nullptr, D3DLOCK_READONLY))) return -1;
    const size_t row = static_cast<size_t>(p.size) * 4, rows = static_cast<size_t>(p.size) / 4;
    std::vector<uint8_t> now(row * rows);
    for (size_t y = 0; y < rows; ++y) std::memcpy(&now[y * row], static_cast<uint8_t*>(r.pBits) + y * r.Pitch, row);
    t->UnlockRect(0);
    if (s.xbox.empty() && bl::Hash(now.data(), now.size()) == p.hash) s.xbox = now, s.ps = bl::Repaint(now, p);
    if (s.xbox.empty() || (now != s.xbox && now != s.ps)) return -1;
    const auto& want = playStation ? s.ps : s.xbox;
    if (now == want) return 0;
    if (FAILED(t->LockRect(0, &r, nullptr, 0))) return -1;
    for (size_t y = 0; y < rows; ++y) std::memcpy(static_cast<uint8_t*>(r.pBits) + y * r.Pitch, &want[y * row], row);
    t->UnlockRect(0);
    return 1;
}

void Tick() {
    static uint64_t next = 0;
    static bool everPlayStation = false;
    const uint64_t now = GetTickCount64();
    if (g_failed || now < next) return;
    next = now + kEveryMs;
    const bl::Choice choice = g_choice;
    const bool want = bl::WantPlayStation(choice, choice == bl::Choice::Auto && input::PlayStationPad());
    accessinput::padremap::g_playStationNames = want;  // DS2Fix's own texts follow
    if (!want && !everPlayStation) return;  // nothing was ever repainted
    everPlayStation = true;
    if (!g_named && !(g_named = MakeNames())) {
        g_failed = true;
        logger::Info("ButtonArt: the game's names can't be made; its Xbox pictures stay");
        return;
    }
    int written = 0, other = 0;
    for (int i = 0; i < bl::kPictureCount; ++i) {
        State& s = g_state[i];
        bool fault = false;
        IDirect3DTexture9* t = Find(&s.name, fault);
        if (fault) {
            g_failed = true;
            logger::Info("ButtonArt: the texture lookup failed; no more pictures are changed");
            return;
        }
        if (!t) {
            s.seen = nullptr;
            continue;
        }
        D3DSURFACE_DESC d{};
        if (FAILED(t->GetLevelDesc(0, &d)) || d.Width < 4) {  // the stand-in: the package isn't loaded
            s.seen = nullptr;
            continue;
        }
        if (t == s.seen && s.playStation == want && now % 2000 >= kEveryMs) continue;  // the content itself every 2 s
        int r = Apply(t, bl::kPictures[i], s, want);
        if (r > 0) ++written;
        if (r < 0 && t != s.seen) ++other;
        s.seen = t;
        s.playStation = want;
    }
    if (written || other)
        logger::Info("ButtonArt: {} button pictures now {}{}", written, want ? "PlayStation" : "Xbox",
                     other ? std::format(", {} left alone (not the game's own picture)", other) : std::string());
}
}  // namespace

void Reload() {
    const bl::Choice c = bl::ParseChoice(config::GetString(L"Controller", L"ButtonPrompts").c_str());
    g_choice = c;
    if (c != bl::Choice::Auto) accessinput::padremap::g_playStationNames = c == bl::Choice::PlayStation;  // Auto: the next tick
}

void Install() {
    g_nameCtor = reinterpret_cast<NameCtor_t>(memory::Resolve(patches::kNameCtor));
    if (uintptr_t at = memory::Resolve(patches::kButtonPicture))
        if (*reinterpret_cast<const uint8_t*>(at + kPictureManagerCall) == 0xE8)
            g_manager = reinterpret_cast<Manager_t>(memory::RelTarget(at + kPictureManagerCall, 1, 5));
    Reload();
    if (g_nameCtor && g_manager) framelimiter::AddTickListener(&Tick);
    logger::Info("ButtonArt: {}", g_nameCtor && g_manager ? "ready" : "NOT found: the game's Xbox pictures stay");
}
}  // namespace fixes::buttonart
