// Key bindings saved after a change (see bindsavetest.h).
#include "bindsavetest.h"

#include <windows.h>
#include <shlobj.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <fstream>
#include <iterator>
#include <string>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/keybinds.h"
#include "log.h"
#include "navprompts.h"
#include "timing.h"

namespace bindsavetest {
namespace {
namespace kb = fixes::keybinds;
constexpr double kSaveWait = 3.0;
// Gameplay commands to try (GameplayCommandId): Dust, secondary weapon switch, wrath, aim, gear up / left / right.
constexpr int kCommands[] = {navprompts::kCmdWatcher, 0x0E, 0x09, 0x17, 0x15, 0x14, 0x16};
constexpr int kFreeKeys[] = {VK_F9, VK_F8, VK_F7, VK_F6, VK_F11};

int g_step = 0;  // 0 delay, 1 saved?, 2 restored saved?, 9 done
double g_delay = 3, g_first = -1, g_stepAt = 0;
std::wstring g_path;
std::string g_before;
int g_cmd = -1, g_oldKey = 0, g_newKey = 0;
unsigned g_saves0 = 0;

void Result(const char* r, const std::string& why) {
    logger::Info("BindSaveTest: RESULT {} {}", r, why);
    g_step = 9;
}

bool ReadFile(std::string& out) {
    std::ifstream f(g_path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

bool IsMouse(int vk) { return vk == VK_LBUTTON || vk == VK_RBUTTON || (vk >= VK_MBUTTON && vk <= VK_XBUTTON2); }

void Start() {
    wchar_t buf[MAX_PATH];
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, buf)))
        return Result("SKIP", "no local app data folder");
    g_path = std::wstring(buf) + L"\\Darksiders2\\controls.dcon";
    if (!ReadFile(g_before) || g_before.empty()) return Result("SKIP", "no controls.dcon yet");
    for (int c : kCommands) {
        int keys[8];
        int n = kb::ContextInputs(c, 0, keys, 8);
        if (n == 1 && !IsMouse(keys[0]) && keys[0]) {
            g_cmd = c;
            g_oldKey = keys[0];
            break;
        }
    }
    if (g_cmd < 0) return Result("SKIP", "no gameplay command with exactly one keyboard key (input map unreadable?)");
    for (int k : kFreeKeys) {
        int cmds[8];
        if (kb::CommandsOn(1, k, 0, cmds, 8) == 0) {
            g_newKey = k;
            break;
        }
    }
    if (!g_newKey) return Result("SKIP", "no free key among F9 F8 F7 F6 F11");
    logger::Info("BindSaveTest: controls.dcon {} bytes; command {:#x} on key {:#x} -> {:#x}", g_before.size(), g_cmd,
                 g_oldKey, g_newKey);
    if (!kb::TestSetBinding(g_cmd, 0, 1, g_newKey)) return Result("FAIL", "the game's SetBinding could not be called");
    if (kb::ContextInput(g_cmd, 0) != g_newKey)
        return Result("FAIL", std::format("bound, but the command reads back key {:#x}", kb::ContextInput(g_cmd, 0)));
    g_saves0 = kb::Saves();
    kb::TestRequestSave();
    g_step = 1;
    g_stepAt = timing::Seconds();
}

void OnTick() {
    if (g_step == 9) return;
    double now = timing::Seconds();
    if (g_step == 0) {
        bool play = !fixes::framelimiter::Loading() && fixes::gamestate::InGameplay();
        if (g_first < 0) {  // delay= counts wall time from the first gameplay frame (as shoptest / renametest)
            if (!play) return;
            g_first = now;
        }
        if (play && now - g_first >= g_delay) Start();
        return;
    }
    bool saved = kb::Saves() > g_saves0;
    if (!saved) {
        if (now - g_stepAt > kSaveWait) {
            if (g_step == 1) kb::TestSetBinding(g_cmd, 0, 1, g_oldKey);  // put it back in memory at least
            Result("FAIL", std::format("DS2Fix did not save the bindings within {:.0f} s of the {}", kSaveWait,
                                       g_step == 1 ? "change" : "change back"));
        }
        return;
    }
    std::string now_;
    if (!ReadFile(now_)) return Result("FAIL", "controls.dcon unreadable after the save");
    if (g_step == 1) {
        bool changed = now_ != g_before;
        logger::Info("BindSaveTest: saved after the change: controls.dcon {} bytes, {}", now_.size(),
                     changed ? "changed" : "UNCHANGED");
        kb::TestSetBinding(g_cmd, 0, 1, g_oldKey);
        if (!changed) {
            kb::TestRequestSave();
            return Result("FAIL", "saved, but controls.dcon did not change with the new key");
        }
        if (kb::ContextInput(g_cmd, 0) != g_oldKey)
            return Result("FAIL", std::format("the old key {:#x} did not read back ({:#x})", g_oldKey, kb::ContextInput(g_cmd, 0)));
        g_saves0 = kb::Saves();
        kb::TestRequestSave();
        g_step = 2;
        g_stepAt = now;
        return;
    }
    if (now_ != g_before)
        return Result("FAIL", std::format("changed back and saved, but controls.dcon differs from before ({} vs {} bytes)",
                                          now_.size(), g_before.size()));
    Result("PASS", std::format("a binding change (command {:#x}: key {:#x} -> {:#x}) was saved to controls.dcon at once, "
                               "and the change back left it byte for byte as before",
                               g_cmd, g_oldKey, g_newKey));
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_bindsavetest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[128]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* p = std::strstr(buf, "delay=")) {
        double d = std::atof(p + 6);
        if (d >= 0 && d <= 600) g_delay = d;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("BindSaveTest: probe on: delay {:.0f} s after the first gameplay", g_delay);
}
}  // namespace bindsavetest
