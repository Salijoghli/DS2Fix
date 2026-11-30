// Collectibles on the world map probe (see collecttest.h). Keys are sent with SendInput like a real keyboard, from
// the frame tick on the game thread (as cursortest).

#include "collecttest.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "fixes/appearancemenu.h"
#include "fixes/collectibles.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/keybinds.h"
#include "fixes/worldmap.h"
#include "input.h"
#include "log.h"
#include "navprompts.h"
#include "timing.h"

namespace collecttest {
namespace {
namespace col = fixes::collectibles;
constexpr const char* kTypeNames[6] = {"pages", "relics", "stonebites", "gnomes", "chests", "coins"};

enum class Phase { WaitGameplay, OpenMap, WaitOpen, Settle, Snapshot, Toggle, ToggleWait, Glide, GlideWait, Close,
                   CloseWait, Done };
Phase g_phase = Phase::WaitGameplay;
double g_delay = 0, g_at = 0;
timing::Sustain g_steady;
int g_mapKey = 0;
int g_tabClicks = 0;    // map tab clicks while waiting for the map
double g_tabAt = -1;
bool g_toggled = false;
int g_fails = 0;
std::string g_failText, g_groupName;

void SendVk(int vk, bool up) {
    INPUT in{};
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

// A key press of 80 ms (the game reads key state once per frame); `step` 0 = not pressed yet, 1 = held. True when
// released.
bool Tap(int vk, int& step, double now) {
    if (step == 0) {
        SendVk(vk, false);
        step = 1;
        g_at = now + 0.08;
        return false;
    }
    if (now < g_at) return false;
    SendVk(vk, true);
    step = 0;
    return true;
}

void Fail(const std::string& why) {
    ++g_fails;
    g_failText += (g_failText.empty() ? "" : "; ") + why;
}

std::string PerType(const int* v) {
    std::string s;
    for (int t = 0; t < 6; ++t) {
        char b[32];
        std::snprintf(b, sizeof(b), "%s%s %d", t ? ", " : "", kTypeNames[t], v[t]);
        s += b;
    }
    return s;
}

col::test::Stats LogStats(const char* when) {
    auto s = col::test::Read();
    int drawn = 0, vis = 0;
    for (int t = 0; t < 6; ++t) {
        drawn += s.drawn[t];
        vis += s.visible[t];
    }
    logger::Info("CollectTest: [{}] map {} floor {} (icon pass {}): {} icons drawn, {} in view; drawn: {}", when,
                 s.map.empty() ? "UNKNOWN" : s.map, s.level, s.mapSeen ? "seen" : "NOT SEEN", drawn, vis,
                 PerType(s.drawn));
    logger::Info("CollectTest: [{}] in view: {}; dimmed (found): {}; hidden (found): {}", when, PerType(s.visible),
                 PerType(s.dimmed), PerType(s.hidden));
    logger::Info("CollectTest: [{}] dungeon groups on this map: {} ({} collectibles); legend rows {}, {} with an "
                 "icon{}{}{}",
                 when, s.groups, s.groupSpots, s.legendRows, s.legendIcons,
                 s.legendNoIcon.empty() ? "" : "; NO ICON: ", s.legendNoIcon,
                 s.legendFallback.empty() ? std::string() : "; fallback quest circle: " + s.legendFallback);
    std::string found;
    for (int t = 0; t < 6; ++t) {
        char b[48];
        std::snprintf(b, sizeof(b), "%s%s %d/%d", t ? ", " : "", kTypeNames[t], s.found[t], s.total[t]);
        found += b;
    }
    logger::Info("CollectTest: [{}] found (save values {}): {}; save worlds: {}; icon textures {}/{}", when,
                 s.saveRead ? "read" : "NOT READ", found, s.saveWorlds.empty() ? "none" : s.saveWorlds, s.iconsLoaded,
                 s.iconCount);
    return s;
}

// Every legend row shows an icon (its own or the fallback circle); `when` names the check.
void CheckLegendIcons(const col::test::Stats& s, const char* when) {
    if (s.legendRows > 0 && (!s.legendNoIcon.empty() || s.legendIcons < s.legendRows))
        Fail(std::string("legend rows without an icon (") + when + "): " +
             (s.legendNoIcon.empty() ? std::to_string(s.legendRows - s.legendIcons) + " rows" : s.legendNoIcon));
    if (!s.legendFallback.empty())
        logger::Info("CollectTest: note: legend icon texture missing for {} (fallback circle shown)", s.legendFallback);
}

// The Chronicle menu reopens on the page it was last on (another probe may have left it on Inventory): once it is in
// front without the map, click its map tab (the world map is the "quest" page; "map" first should a tab be named so),
// as the tab row does. Up to 3 clicks, 2 s apart.
void SwitchToMapTab(double now) {
    const char* win = fixes::gamestate::ActiveWindowName();
    if (!win || _strnicmp(win, "ui_inventory/", 13) != 0) return;
    if (g_tabClicks >= 3 || (g_tabAt >= 0 && now - g_tabAt < 2.0)) return;
    static const char* const kMapTabs[] = {"map", "quest"};
    char tabs[256];
    int index = -1;
    int r = fixes::appearancemenu::ClickMenuTab(kMapTabs, 2, tabs, sizeof tabs, &index);
    if (r == 0) return;  // the tab row not drawn yet
    g_tabAt = now;
    ++g_tabClicks;
    if (r == 2) return;  // the map page is selected already: its map is still coming up
    logger::Info("CollectTest: the menu opened on {}: map tab {} {} (tabs: {})", win, index + 1,
                 r == 1 ? "clicked" : r == -1 ? "NOT FOUND" : "click FAILED", tabs);
    if (r == -1) g_tabClicks = 3;
    if (r == 1 && g_at < now + 8) g_at = now + 8;  // the map page loads
}

void Finish() {
    logger::Info("CollectTest: RESULT {}{}{}", g_fails ? "FAIL" : "PASS", g_fails ? " - " : "", g_failText);
    g_phase = Phase::Done;
}

void OnTick() {
    if (g_phase == Phase::Done) return;
    static int step = 0;
    double now = timing::Seconds();
    switch (g_phase) {
        case Phase::WaitGameplay:
            if (fixes::worldmap::IsOpen()) {  // already on the map
                col::test::Reset();
                g_phase = Phase::Settle;
                g_at = now + 2.5;
                return;
            }
            if (!g_steady.Update(fixes::gamestate::InGameplay() && input::IsGameActive(), now, 30, 2.0 + g_delay))
                return;
            g_mapKey = fixes::keybinds::BoundKey(navprompts::kCmdChronicleMenu);
            if (!g_mapKey || navprompts::IsMouseVk(g_mapKey)) {
                Fail("no keyboard key bound to the Chronicle menu (map)");
                return Finish();
            }
            logger::Info("CollectTest: in gameplay, opening the map (key {:#x})", g_mapKey);
            col::test::Reset();
            g_phase = Phase::OpenMap;
            return;
        case Phase::OpenMap:
            if (Tap(g_mapKey, step, now)) {
                g_phase = Phase::WaitOpen;
                g_at = now + 8;
            }
            return;
        case Phase::WaitOpen:
            if (fixes::worldmap::IsOpen()) {
                g_phase = Phase::Settle;
                g_at = now + 2.5;
            } else if (now > g_at) {
                Fail("the map did not open");
                return Finish();
            } else {
                SwitchToMapTab(now);
            }
            return;
        case Phase::Settle:
            if (now >= g_at) g_phase = Phase::Snapshot;
            return;
        case Phase::Snapshot: {
            auto s = LogStats(g_toggled ? "overworld" : "map");
            CheckLegendIcons(s, g_toggled ? "overworld" : "map");
            if (!g_toggled) {
                if (!s.mapSeen) Fail("no icon pass on the full map");
                if (s.map.empty()) Fail("map region shown not in the table");
                if (!s.saveRead) Fail("save values not readable");
                if (s.iconsLoaded == 0) Fail("no icon texture loaded");
                int drawn = 0;
                for (int t = 0; t < 6; ++t) drawn += s.drawn[t] + s.hidden[t];
                if (!s.map.empty() && drawn == 0 && s.groups == 0)
                    logger::Write("CollectTest: note: no collectibles on this map and no dungeon groups");
                if (s.groups == 0) {
                    g_phase = Phase::Toggle;
                    return;
                }
            }
            g_phase = Phase::Glide;
            return;
        }
        case Phase::Toggle:
            if (Tap(VK_SPACE, step, now)) {
                g_toggled = true;
                g_phase = Phase::ToggleWait;
                g_at = now + 2.0;
            }
            return;
        case Phase::ToggleWait:
            if (now >= g_at) g_phase = Phase::Snapshot;
            return;
        case Phase::Glide: {
            float x = 0, y = 0;
            if (!col::test::FirstGroup(x, y, g_groupName)) {
                logger::Write("CollectTest: no dungeon group on the shown map, panel check skipped");
                g_phase = Phase::Close;
                return;
            }
            logger::Info("CollectTest: gliding to the dungeon group {} at ({:.0f}, {:.0f})", g_groupName, x, y);
            fixes::worldmap::GlideTo(x, y);
            g_phase = Phase::GlideWait;
            g_at = now + 2.0;
            return;
        }
        case Phase::GlideWait: {
            if (now < g_at) return;
            float cx = 0, cy = 0;
            fixes::worldmap::ViewCenter(cx, cy);
            auto s = col::test::Read();
            std::string flat = s.panel;
            for (auto& c : flat)
                if (c == '\n') c = ';';
            logger::Info("CollectTest: view center ({:.0f}, {:.0f}); panel for {}: {}", cx, cy, g_groupName,
                         flat.empty() ? "EMPTY" : flat);
            if (flat.empty()) Fail("hover panel empty on the dungeon group " + g_groupName);
            logger::Info("CollectTest: legend at the dungeon group: {} rows, {} with an icon{}{}", s.legendRows,
                         s.legendIcons, s.legendNoIcon.empty() ? "" : "; NO ICON: ", s.legendNoIcon);
            CheckLegendIcons(s, "at the dungeon group");
            g_phase = Phase::Close;
            return;
        }
        case Phase::Close:
            if (g_toggled) {
                if (Tap(VK_SPACE, step, now)) {
                    g_toggled = false;
                    g_at = now + 0.5;
                }
                return;
            }
            if (now < g_at) return;
            if (Tap(VK_ESCAPE, step, now)) {
                g_phase = Phase::CloseWait;
                g_at = now + 1.5;
            }
            return;
        case Phase::CloseWait:
            if (now < g_at) return;
            logger::Info("CollectTest: map {} after Esc", fixes::worldmap::IsOpen() ? "STILL OPEN" : "closed");
            return Finish();
        case Phase::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_collecttest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[64]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "delay=")) {
        double d = std::atof(s + 6);
        if (d >= 0 && d <= 1200) g_delay = d;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("CollectTest: probe on (opens the world map, logs the collectible icons and found counts){}",
                 g_delay > 0 ? " after the delay" : "");
}
}  // namespace collecttest
