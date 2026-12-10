// Collectibles on the world map probe (see collecttest.h). Keys are sent with input::Send like a real keyboard, from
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

enum class Phase { WaitGameplay, OpenMap, WaitOpen, Settle, Snapshot, Zoom, ZoomWait, ZoomShot, Textures, Toggle,
                   ToggleWait, Glide, GlideWait, Close, CloseWait, Done };
Phase g_phase = Phase::WaitGameplay;
double g_delay = 0, g_at = 0;
timing::Sustain g_steady;
int g_mapKey = 0;
int g_tabClicks = 0;    // map tab clicks while waiting for the map
double g_tabAt = -1;
bool g_toggled = false;
int g_fails = 0;
std::string g_failText, g_groupName;
// Zoom steps (DS2Fix's zoom: 1 = the game's, below 1 zoomed in): the badge size is logged at each, with a SHOT.
constexpr float kZooms[] = {1.0f, 0.5f, 0.25f, 2.0f};
int g_zoomStep = 0;
float g_zoom0 = 1;      // the zoom before the probe (restored)
bool g_zoomed = false;  // the zoom steps ran (once)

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
    logger::Info("CollectTest: [{}] not drawn: {} on other floors, {} in rooms not revealed, {} in rooms the map "
                 "doesn't list; map rooms {} ({} revealed)",
                 when, s.skipFloor, s.skipHidden, s.skipNoRoom, s.rooms < 0 ? std::string("NOT READABLE")
                                                                          : std::to_string(s.rooms),
                 s.roomsRevealed);
    logger::Info("CollectTest: [{}] map icon sources: {}", when, s.mapSources.empty() ? "none" : s.mapSources);
    logger::Info("CollectTest: [{}] legend icon sources: {}; panel rows {} ({} with an icon)", when,
                 s.legendSources.empty() ? "none loaded" : s.legendSources, s.panelRows, s.panelIcons);
    return s;
}

// Every legend row shows an icon (its own or the fallback circle) and its text (read back from its field); `when`
// names the check.
void CheckLegendIcons(const col::test::Stats& s, const char* when) {
    if (!s.legendNoText.empty()) Fail(std::string("legend rows without text (") + when + "): " + s.legendNoText);
    if (!s.panelNoText.empty()) Fail(std::string("panel rows without text (") + when + "): " + s.panelNoText);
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
                if (s.drawn[0] + s.drawn[1] + s.drawn[2] + s.drawn[3] + s.drawn[4] + s.drawn[5] > 0 &&
                    s.skipFloor + s.skipHidden + s.skipNoRoom == 0 && s.rooms < 0)
                    logger::Write("CollectTest: note: map rooms not readable, only the floor filter applies");
            }
            if (!g_zoomed) {
                g_zoomed = true;
                g_zoom0 = fixes::worldmap::Zoom();
                g_zoomStep = 0;
                col::test::ProbeTextures();
                float x = 0, y = 0;
                if (col::test::NearestSpot(x, y)) {
                    logger::Info("CollectTest: centring the nearest drawn collectible ({:.0f}, {:.0f}) for the zoom "
                                 "shots", x, y);
                    fixes::worldmap::GlideTo(x, y);
                }
                g_phase = Phase::Zoom;
                return;
            }
            g_phase = s.groups == 0 && !g_toggled ? Phase::Toggle : Phase::Glide;
            return;
        }
        case Phase::Zoom:
            fixes::worldmap::SetZoom(kZooms[g_zoomStep]);
            g_phase = Phase::ZoomWait;
            g_at = now + 1.2;
            return;
        case Phase::ZoomWait: {
            if (now < g_at) return;
            auto s = col::test::Read();
            int drawn = 0, vis = 0;
            for (int t = 0; t < 6; ++t) {
                drawn += s.drawn[t];
                vis += s.visible[t];
            }
            // Map badge in the game's map icon units (scaled to the screen like its quest marker); the icon inside
            // at iconFill of it; legend / panel badges in movie (stage) units.
            logger::Info("CollectTest: zoom {:.2f}: map badge {:.1f} units = {:.2f} x the game's quest marker ({:.0f}), "
                         "icon {:.1f} units; {} drawn, {} in view; legend / panel badge {:.0f} stage units",
                         s.zoom, s.badge, s.marker > 0 ? s.badge / s.marker : 0.0f, s.marker, s.badge * s.iconFill,
                         drawn, vis, s.uiBadge);
            if (!(s.badge >= s.marker * 0.75f && s.badge <= s.marker * 1.45f))
                Fail("map badge size out of range at zoom " + std::to_string(s.zoom));
            char shot[32];
            std::snprintf(shot, sizeof(shot), "zoom_%03d", static_cast<int>(kZooms[g_zoomStep] * 100 + 0.5f));
            logger::Info("CollectTest: SHOT {}", shot);
            g_phase = Phase::ZoomShot;
            g_at = now + 1.5;  // the session script takes the screenshot
            return;
        }
        case Phase::ZoomShot:
            if (now < g_at) return;
            if (++g_zoomStep < static_cast<int>(sizeof(kZooms) / sizeof(kZooms[0]))) {
                g_phase = Phase::Zoom;
                return;
            }
            fixes::worldmap::SetZoom(g_zoom0);
            g_phase = Phase::Textures;
            g_at = now + 6;
            return;
        case Phase::Textures: {
            std::string report;
            if (!col::test::TextureReport(report)) {
                if (now < g_at) return;
                logger::Write("CollectTest: texture sizes: NO REPORT (the map screen's probe clips didn't finish)");
            } else {
                size_t a = 0;
                while (a <= report.size()) {
                    size_t b = report.find('\n', a);
                    if (b == std::string::npos) b = report.size();
                    if (b > a) logger::Info("CollectTest: texture {}", report.substr(a, b - a));
                    a = b + 1;
                }
            }
            auto s = col::test::Read();
            g_phase = s.groups == 0 && !g_toggled ? Phase::Toggle : Phase::Glide;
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
            logger::Info("CollectTest: legend at the dungeon group: {} rows, {} with an icon{}{}; panel rows {} ({} "
                         "with an icon)", s.legendRows, s.legendIcons, s.legendNoIcon.empty() ? "" : "; NO ICON: ",
                         s.legendNoIcon, s.panelRows, s.panelIcons);
            if (s.panelRows > 0 && s.panelIcons < s.panelRows) Fail("panel rows without an icon");
            logger::Write("CollectTest: SHOT dungeon_panel");
            CheckLegendIcons(s, "at the dungeon group");
            g_phase = Phase::Close;
            g_at = now + 1.5;  // the panel screenshot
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
