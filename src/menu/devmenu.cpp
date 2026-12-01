// The F2 menu's "Dev" tab (see devmenu.h). Every button queues a dev toolkit command (fixes/devtools.h), so what the
// tab does is exactly what a DS2Fix_devtest line does, and it is logged the same way.
#include "menu/devmenu.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <imgui.h>

#include "aimpitchlogic.h"
#include "config.h"
#include "hudpresetlogic.h"
#include "devplaces_list.h"
#include "fixes/camera.h"
#include "fixes/devtools.h"
#include "fixes/gearscroll.h"
#include "fixes/enemyinfo.h"
#include "fixes/gun.h"
#include "fixes/hud.h"
#include "fixes/introvideos.h"
#include "fixes/keymove.h"
#include "fixes/savebackup.h"
#include "fixes/worldmap.h"
#include "menu/photomode.h"

namespace menu::devmenu {
namespace {
namespace dt = fixes::devtools;

char g_placeFilter[64] = "";
char g_sceneFilter[64] = "";
char g_posName[48] = "";
char g_eventObj[96] = "", g_eventName[96] = "";
char g_flagLevel[64] = "", g_flagName[96] = "", g_flagValue[48] = "True";
char g_quest[96] = "", g_objective[96] = "";
char g_item[128] = "";
int g_itemCount = 1, g_level = 30, g_xp = 1000;
char g_command[256] = "";
bool g_god = false;

bool Match(const char* hay, const char* needle) {
    if (!needle[0]) return true;
    std::string h = hay, n = needle;
    auto low = [](std::string& s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    };
    low(h);
    low(n);
    return h.find(n) != std::string::npos;
}

bool Send(const std::string& cmd) { return dt::Queue(cmd); }

void Places() {
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.5f);
    ImGui::InputTextWithHint("##placefilter", "search regions, waypoints, fast travel points", g_placeFilter,
                             sizeof g_placeFilter);
    ImGui::SameLine();
    bool mapOpen = fixes::worldmap::IsOpen();
    float mx = 0, my = 0;
    bool haveCursor = dt::MapCursor(mx, my);
    if (!haveCursor) ImGui::BeginDisabled();
    if (ImGui::Button("Teleport to map cursor")) Send("mapcursor");
    if (!haveCursor) ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Travels to the known waypoint nearest the world map's centre (%s).",
                          mapOpen ? "map open now" : haveCursor ? "where the map was last centred" : "open the map once");
    ImGui::BeginChild("places", ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 9), true);
    int shown = 0;
    const size_t len = std::strlen(g_placeFilter);
    for (auto& f : devplaces::kFastTravel) {
        if (shown >= 150) break;
        if (!Match(f.icon, g_placeFilter) && !Match(f.region, g_placeFilter)) continue;
        ImGui::PushID(f.icon);
        if (ImGui::SmallButton("Go")) Send(std::string("fasttravel=") + f.icon);
        ImGui::SameLine();
        ImGui::Text("fast travel  %s  (%s / %s)", f.icon, f.world, f.region);
        ImGui::PopID();
        ++shown;
    }
    for (auto& r : devplaces::kRegions) {
        if (shown >= 150) break;
        if (!Match(r.name, g_placeFilter)) continue;
        ImGui::PushID(&r);
        if (ImGui::SmallButton("Go")) Send(std::string("goto=") + r.name);
        ImGui::SameLine();
        ImGui::Text("%s  (%s, spawn %s)", r.name, devplaces::kWorlds[r.world].script, r.spawn[0] ? r.spawn : "-");
        ImGui::PopID();
        ++shown;
    }
    if (len >= 3)
        for (auto& w : devplaces::kWaypoints) {
            if (shown >= 150) break;
            if (!Match(w.name, g_placeFilter)) continue;
            auto& r = devplaces::kRegions[w.region];
            ImGui::PushID(&w);
            if (ImGui::SmallButton("Go")) Send(std::string("goto=") + r.name + "/" + w.name);
            ImGui::SameLine();
            ImGui::Text("waypoint  %s  (%s)", w.name, r.name);
            ImGui::PopID();
            ++shown;
        }
    if (shown >= 150) ImGui::TextDisabled("... more; narrow the search");
    if (len < 3) ImGui::TextDisabled("(type 3+ letters to list waypoints too)");
    ImGui::EndChild();

    // Named positions
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.3f);
    ImGui::InputTextWithHint("##posname", "position name", g_posName, sizeof g_posName);
    ImGui::SameLine();
    if (ImGui::Button("Save position") && g_posName[0]) Send(std::string("savepos=") + g_posName);
    static std::vector<std::string> names;
    static ULONGLONG namesAt = 0;
    if (GetTickCount64() - namesAt > 1000) {  // the file is re-read once a second at most
        names = dt::PositionNames();
        namesAt = GetTickCount64();
    }
    for (auto& n : names) {
        ImGui::PushID(n.c_str());
        if (ImGui::SmallButton("Restore")) Send("loadpos=" + n);
        ImGui::SameLine();
        if (ImGui::SmallButton("Place")) Send("placepos=" + n);
        ImGui::SameLine();
        ImGui::TextUnformatted(n.c_str());
        ImGui::PopID();
    }
}

void Scenes() {
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.5f);
    ImGui::InputTextWithHint("##scenefilter", "search scenes", g_sceneFilter, sizeof g_sceneFilter);
    ImGui::SameLine();
    ImGui::TextDisabled("(plays the scene only; its level script's follow-up does not run)");
    ImGui::BeginChild("scenes", ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 7), true);
    int shown = 0;
    for (auto& s : devplaces::kScenes) {
        if (shown >= 150) break;
        if (!Match(s.name, g_sceneFilter) && !Match(s.script, g_sceneFilter)) continue;
        ImGui::PushID(&s);
        if (ImGui::SmallButton("Play")) Send(std::string("scene=") + s.name);
        ImGui::SameLine();
        ImGui::Text("%s  %.1f s  (%s%s%s)", s.name, s.length, devplaces::kRegions[s.region].name, s.script[0] ? ", " : "",
                    s.script);
        ImGui::PopID();
        ++shown;
    }
    ImGui::EndChild();

    float w = ImGui::GetContentRegionAvail().x * 0.25f;
    ImGui::SetNextItemWidth(w);
    ImGui::InputTextWithHint("##evobj", "object", g_eventObj, sizeof g_eventObj);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(w);
    ImGui::InputTextWithHint("##evname", "event", g_eventName, sizeof g_eventName);
    ImGui::SameLine();
    if (ImGui::Button("Fire event") && g_eventObj[0] && g_eventName[0])
        Send(std::string("event=") + g_eventObj + "/" + g_eventName);

    ImGui::SetNextItemWidth(w);
    ImGui::InputTextWithHint("##flvl", "level (e.g. Z1_LD)", g_flagLevel, sizeof g_flagLevel);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(w);
    ImGui::InputTextWithHint("##fname", "save flag", g_flagName, sizeof g_flagName);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(w * 0.5f);
    ImGui::InputText("##fval", g_flagValue, sizeof g_flagValue);
    ImGui::SameLine();
    std::string flag = std::string(g_flagLevel) + "/" + g_flagName;
    if (ImGui::Button("Set##flag") && g_flagLevel[0] && g_flagName[0]) Send("flag=" + flag + "=" + g_flagValue);
    ImGui::SameLine();
    if (ImGui::Button("Read##flag") && g_flagLevel[0] && g_flagName[0]) Send("flag=" + flag);

    ImGui::SetNextItemWidth(w);
    ImGui::InputTextWithHint("##quest", "quest", g_quest, sizeof g_quest);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(w);
    ImGui::InputTextWithHint("##obj", "objective", g_objective, sizeof g_objective);
    std::string obj = std::string("objective=") + g_quest + "/" + g_objective;
    bool haveObj = g_quest[0] && g_objective[0];
    ImGui::SameLine();
    if (ImGui::Button("Read##obj") && haveObj) Send(obj);
    ImGui::SameLine();
    if (ImGui::Button("Lock") && haveObj) Send(obj + "=locked");
    ImGui::SameLine();
    if (ImGui::Button("Activate") && haveObj) Send(obj + "=active");
    ImGui::SameLine();
    if (ImGui::Button("Complete") && haveObj) Send(obj + "=complete");
    ImGui::SameLine();
    if (ImGui::Button("Quest status") && g_quest[0]) Send(std::string("quest=") + g_quest);
}

void Player() {
    float w = ImGui::GetContentRegionAvail().x * 0.35f;
    ImGui::SetNextItemWidth(w);
    ImGui::InputTextWithHint("##item", "item class (e.g. gear_ghosthook/death_ghosthook)", g_item, sizeof g_item);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
    ImGui::InputInt("##count", &g_itemCount);
    g_itemCount = std::clamp(g_itemCount, 1, 99);
    ImGui::SameLine();
    if (ImGui::Button("Give") && g_item[0]) Send(std::string("give=") + g_item + "*" + std::to_string(g_itemCount));
    static const char* kGear[] = {"deathgrip", "voidwalker", "redemption", "interdiction", "soulsplitter", "all"};
    ImGui::TextUnformatted("Gear:");
    for (auto* g : kGear) {
        ImGui::SameLine();
        if (ImGui::SmallButton(g)) Send(std::string("gear=") + g);
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    ImGui::InputInt("##level", &g_level);
    ImGui::SameLine();
    if (ImGui::Button("Level up to")) Send("level=" + std::to_string(g_level));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    ImGui::InputInt("##xp", &g_xp, 1000);
    ImGui::SameLine();
    if (ImGui::Button("Add XP")) Send("xp=" + std::to_string(g_xp));
    ImGui::SameLine();
    if (ImGui::Button("Heal")) Send("heal");
    ImGui::SameLine();
    if (ImGui::Checkbox("God mode", &g_god)) Send(g_god ? "god=1" : "god=0");
}
// Switches for changes still being tried out in game (compare on / off; not saved, not on the Mod Settings page). Each
// goes once the change is confirmed.
void Testing() {
    bool introBlack = fixes::introvideos::BlackoutEnabled();
    if (ImGui::Checkbox("Intro: black while logos are skipped", &introBlack))
        fixes::introvideos::SetBlackout(introBlack);
    ImGui::SameLine();
    ImGui::TextDisabled("next game start ([Debug] IntroBlackout); off: the game's own frames between the skipped logos");
    bool smooth = fixes::keymove::SmoothEnabled();
    if (ImGui::Checkbox("Smooth keyboard movement", &smooth)) fixes::keymove::SetSmoothForTest(smooth);
    ImGui::SameLine();
    ImGui::TextDisabled("on: W A S D turns ease round (always on); off: the game's 45 / 90 degree steps");
    bool hold = fixes::camera::JumpHoldEnabled();
    if (ImGui::Checkbox("Jump camera hold", &hold)) fixes::camera::SetJumpHold(hold);
    ImGui::SameLine();
    ImGui::TextDisabled("on: jumps and air attacks keep the take-off height and angle; off: the game's camera");
    bool aimHigh = fixes::camera::AimHighEnabled();
    float aimUp = fixes::camera::AimHighDegrees();
    if (ImGui::Checkbox("Aim higher", &aimHigh)) fixes::camera::SetAimHigh(aimHigh, aimUp);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(160);
    if (ImGui::SliderFloat("degrees up##aimup", &aimUp, aimpitch::kMinUp, aimpitch::kMaxUp, "%.0f"))
        fixes::camera::SetAimHigh(aimHigh, aimUp);
    ImGui::SameLine();
    ImGui::TextDisabled("aiming looks up to this far (the game: 35); past its own limit only the view turns");
    bool drop = fixes::gun::HoldToDrop();
    if (ImGui::Checkbox("Hold to drop gun", &drop)) fixes::gun::SetHoldToDrop(drop);
    ImGui::SameLine();
    ImGui::TextDisabled("(pickup guns: tap interact keeps the gun and uses chests / items; hold 0.3 s drops it)");
    bool circleAll = fixes::gun::CircleAll();
    if (ImGui::Checkbox("Aim circle for all gear", &circleAll)) fixes::gun::SetCircleAll(circleAll);
    ImGui::SameLine();
    ImGui::TextDisabled("on: AimCircleScale for Deathgrip, Voidwalker and every aimed item; off: guns and Redemption");
    bool splitStill = fixes::gearscroll::SplitStill();
    if (ImGui::Checkbox("Middle-click split: stop first", &splitStill)) fixes::gearscroll::SetSplitStill(splitStill);
    ImGui::SameLine();
    ImGui::TextDisabled("on: movement is held at rest for 3 frames before middle click splits; off: splits at once");
    bool focusGear = fixes::gearscroll::FocusWheelGear();
    if (ImGui::Checkbox("Gear wheel with one focus target", &focusGear)) fixes::gearscroll::SetFocusWheelGear(focusGear);
    ImGui::SameLine();
    ImGui::TextDisabled("on: in lock-on, a wheel notch that switches no target (only one) switches gear");
    bool noSplitterAim = fixes::gun::NoSplitterAim();
    if (ImGui::Checkbox("No aim with Soul Splitter", &noSplitterAim)) fixes::gun::SetNoSplitterAim(noSplitterAim);
    ImGui::SameLine();
    ImGui::TextDisabled("on: the aim key does nothing while Soul Splitter is selected; off: it aims the gear under it");
    bool unfaded = menu::photomode::KeepUnfaded();
    if (ImGui::Checkbox("Photo: keep Death unfaded", &unfaded)) menu::photomode::SetKeepUnfaded(unfaded);
    ImGui::SameLine();
    ImGui::TextDisabled("on: characters don't fade out near the photo camera; off: the game's near fade");
    bool nearPlane = menu::photomode::CloseNear();
    if (ImGui::Checkbox("Photo: close-up near plane", &nearPlane)) menu::photomode::SetCloseNear(nearPlane);
    ImGui::SameLine();
    ImGui::TextDisabled("on: near plane 3 in photo mode (close-ups don't cut into Death); off: the game's own");
    // [HUDLayout] HealthSide ("HUD corner"), switched for this session only (an in-memory override; DS2Fix.ini is not
    // written). The HUD works the preset out again for the new corner within a second.
    int corner = std::max(0, hudpresets::CornerIndex(config::GetString(L"HUDLayout", L"HealthSide").c_str()));
    ImGui::TextUnformatted("HUD corner:");
    for (int c = 0; c < hudpresets::kCorners; ++c) {
        ImGui::SameLine();
        if (ImGui::RadioButton(hudpresets::kCornerTags[c], corner == c) && corner != c) {
            config::SetOverride(L"HUDLayout", L"HealthSide", hudpresets::kCornerNames[c]);
            fixes::hud::Reload();
        }
    }
    ImGui::SameLine();
    ImGui::TextDisabled("bottom: health bottom, potions above, gilt beside; prompts / boss bar top, gear top left");
    bool medallion = fixes::hud::KeepMedallion();
    if (ImGui::Checkbox("Right side: medallion unflipped", &medallion)) fixes::hud::SetKeepMedallion(medallion);
    ImGui::SameLine();
    ImGui::TextDisabled("on: the medallion glyph reads as in the game (its frame stays mirrored); off: all mirrored");
    // [HUD] BossName / BossLevel, switched for this session only (in-memory overrides; DS2Fix.ini is not written).
    {
        static const wchar_t* kName[] = {L"Game", L"Top"};
        static const wchar_t* kLevel[] = {L"Game", L"Looking", L"Never"};
        auto narrow = [](const wchar_t* w) {  // ASCII choice names
            std::string n;
            for (; *w; ++w) n += static_cast<char>(*w);
            return n;
        };
        auto pick = [&narrow](const char* label, const wchar_t* key, const wchar_t* const* values, int count) {
            std::wstring cur = config::GetString(L"HUD", key);
            int sel = 0;
            for (int i = 0; i < count; ++i)
                if (_wcsicmp(cur.c_str(), values[i]) == 0) sel = i;
            ImGui::SetNextItemWidth(110);
            if (ImGui::BeginCombo(label, narrow(values[sel]).c_str())) {
                for (int i = 0; i < count; ++i)
                    if (ImGui::Selectable(narrow(values[i]).c_str(), i == sel)) {
                        config::SetOverride(L"HUD", key, values[i]);
                        fixes::enemyinfo::Reload();
                    }
                ImGui::EndCombo();
            }
        };
        pick("Boss name##devname", L"BossName", kName, 2);
        ImGui::SameLine();
        pick("Boss level##devlevel", L"BossLevel", kLevel, 3);
        ImGui::SameLine();
        ImGui::TextDisabled("Top: the boss's name at the top while its bar is up; Looking: level when it's near the middle");
        float deg = fixes::enemyinfo::LookDegrees();
        ImGui::SetNextItemWidth(220);
        if (ImGui::SliderFloat("Looking: degrees off centre", &deg, 2.f, 45.f, "%.0f"))
            fixes::enemyinfo::SetLookDegrees(deg);
    }
}
}  // namespace

void Draw() {
    ImGui::BeginChild("devscroll", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() * 1.4f));
    std::string world;
    float pos[3] = {};
    if (dt::Where(world, pos)) ImGui::Text("Death: %s (%.0f, %.0f, %.0f)", world.c_str(), pos[0], pos[1], pos[2]);
    else ImGui::TextDisabled("No player (load a save first).");
    if (fixes::savebackup::DevGuard()) {
        ImGui::TextColored(ImVec4(0.4f, 1.f, 0.4f, 1.f), "Save guard ON: the game's saves go to %%TEMP%%\\DS2Fix dev saves, "
                                                         "Steam Cloud writes are dropped.");
        ImGui::SameLine();
        if (ImGui::SmallButton("Allow real saves again")) Send("saves=allow");
    } else {
        ImGui::TextColored(ImVec4(1.f, 0.8f, 0.3f, 1.f), "Save guard off: it comes on with the first dev action.");
    }
    // The menu stays open after Go / Play / Run (the game runs on behind it, the travel's loading screen included);
    // the Running line and the log lines below show what happened.
    if (ImGui::CollapsingHeader("Go to a place", ImGuiTreeNodeFlags_DefaultOpen)) Places();
    if (ImGui::CollapsingHeader("Scenes, events, flags, quests")) Scenes();
    if (ImGui::CollapsingHeader("Player")) Player();
    if (ImGui::CollapsingHeader("Testing", ImGuiTreeNodeFlags_DefaultOpen)) Testing();
    ImGui::SeparatorText("Command");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.7f);
    bool enter = ImGui::InputTextWithHint("##cmd", "any DS2Fix_devtest line, e.g. goto=Z1_OS_05", g_command,
                                          sizeof g_command, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if ((ImGui::Button("Run") || enter) && g_command[0]) {
        Send(g_command);
    }
    std::string busy = dt::Busy();
    size_t pending = dt::Pending();
    if (!busy.empty() || pending) ImGui::Text("Running: %s  (%zu queued)", busy.empty() ? "-" : busy.c_str(), pending);
    for (auto& line : dt::Recent()) ImGui::TextDisabled("%s", line.c_str());
    ImGui::EndChild();
    ImGui::TextDisabled("Dev only. Actions run while the gameplay HUD is up; each is logged as \"Dev:\".");
}
}  // namespace menu::devmenu
