// The F2 menu's "Dev" tab (see devmenu.h). Every button runs a dev toolkit command (fixes/devtools.h), so what the
// tab does is exactly what a DS2Fix_devtest line does, and it is logged the same way. A click ends the one running.
#include "menu/devmenu.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <imgui.h>

#include "config.h"
#include "diag/diag.h"
#include "devplaces_list.h"
#include "fixes/camera.h"
#include "fixes/captions.h"
#include "fixes/climb.h"
#include "fixes/polejump.h"
#include "fixes/animwindow.h"
#include "fixes/fastunpack.h"
#include "fixes/loadtimes.h"
#include "fixes/cutsceneskip.h"
#include "fixes/devtools.h"
#include "fixes/dollrotate.h"
#include "fixes/gearscroll.h"
#include "fixes/splitstore.h"
#include "fixes/stringtable.h"
#include "fixes/gun.h"
#include "fixes/sacrifice.h"
#include "fixes/shop.h"
#include "fixes/foundry.h"
#include "fixes/framelimiter.h"
#include "fixes/pausestill.h"
#include "input.h"
#include "menu/cameditor.h"
#include "fixes/appearancemenu.h"
#include "fixes/hud.h"
#include "fixes/ngplus.h"
#include "fixes/chestbands.h"
#include "fixes/dust.h"
#include "fixes/envvolume.h"
#include "fixes/itemhelp.h"
#include "fixes/rename.h"
#include "fixes/rolleyball.h"
#include "fixes/savebackup.h"
#include "fixes/subtitles.h"
#include "fixes/worldmap.h"
#include "log.h"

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

// A click replaces whatever runs (no queue: clicks used to pile up and run one after the other).
bool Send(const std::string& cmd) {
    dt::RunNow(cmd);
    return true;
}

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

    // Bosses: travel there and start the fight as the level does (boss=, see devtools.h)
    ImGui::TextDisabled("Bosses (travels, resets the boss's save flags, starts the fight, skipping its scenes; Death ends up at the boss)");
    ImGui::BeginChild("bosses", ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 5), true);
    for (auto& b : devplaces::kBosses) {
        if (!Match(b.key, g_sceneFilter) && !Match(b.label, g_sceneFilter)) continue;
        ImGui::PushID(&b);
        if (ImGui::SmallButton("Fight")) Send(std::string("boss=") + b.key + "/skip");
        ImGui::SameLine();
        ImGui::Text("%s  %s  (%s)", b.key, b.label, devplaces::kRegions[b.region].name);
        ImGui::PopID();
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
    bool captionLog = fixes::captions::LogEvents();
    if (ImGui::Checkbox("Captions: log sound event names", &captionLog)) fixes::captions::SetLogEvents(captionLog);
    ImGui::SameLine();
    ImGui::TextDisabled("every sound event name once in DS2Fix.log (Captions: event ...), to add captions (captionlogic.h)");
    bool timerWait = fixes::framelimiter::TimerWait();
    if (ImGui::Checkbox("Frame limiter: timer wait", &timerWait)) fixes::framelimiter::SetTimerWait(timerWait);
    ImGui::SameLine();
    ImGui::TextDisabled(fixes::framelimiter::TimerAvailable()
                            ? "on: waits for the next frame on a high-resolution timer; off: Sleep(1) steps and a 2 ms busy spin"
                            : "no high-resolution timer on this Windows (before 10 1803): always Sleep(1) + spin");
    bool shortPresses = input::ShortPresses();
    if (ImGui::Checkbox("Input: keep short presses", &shortPresses)) input::SetShortPresses(shortPresses);
    ImGui::SameLine();
    ImGui::TextDisabled("on: a key / button / trigger let go before the game's next frame still counts (low FPS taps, "
                        "Deathgrip in a swing); off: the game's once-per-frame read");
    bool pauseCap = fixes::framelimiter::PauseMenuCap();
    if (ImGui::Checkbox("Frame limiter: pause menu at 30 FPS", &pauseCap)) fixes::framelimiter::SetPauseMenuCap(pauseCap);
    ImGui::SameLine();
    ImGui::TextDisabled("on: the pause menu (the frozen world behind it is drawn every frame) at 30 FPS, less heat; off: 60");
    bool still = fixes::pausestill::Enabled();
    if (ImGui::Checkbox("Pause menu: still picture", &still)) fixes::pausestill::SetEnabled(still);
    ImGui::SameLine();
    ImGui::TextDisabled("on: the world behind the pause menu drawn once and shown as a picture (GPU / CPU near idle); off: drawn every frame");
    bool hudStart = fixes::hud::StartFix();
    if (ImGui::Checkbox("HUD: layout from the first frame", &hudStart)) fixes::hud::SetStartFix(hudStart);
    ImGui::SameLine();
    ImGui::TextDisabled("on: the HUD drawn off screen until its layout is known (loads, resolution); off: as in 0.7.0");
    bool sharedBarks = fixes::subtitles::SharedByWorld();
    if (ImGui::Checkbox("Subtitles: shared lines named by area", &sharedBarks)) fixes::subtitles::SetSharedByWorld(sharedBarks);
    ImGui::SameLine();
    ImGui::TextDisabled("on: Absalom's / the Hunter's and Thane's / the Mad Smith's shared lines named by the world; off: no name");
    bool ngAgain = fixes::ngplus::Enabled();
    if (ImGui::Checkbox("New Game Plus again", &ngAgain)) fixes::ngplus::SetEnabled(ngAgain);
    ImGui::SameLine();
    ImGui::TextDisabled("on: the end-game pop-up offers New Game Plus after an NG+ run too; off: only after a first run");
    bool camDirect = menu::cameditor::DirectClose();
    if (ImGui::Checkbox("Camera editor: no pause menu on the way", &camDirect)) menu::cameditor::SetDirectClose(camDirect);
    ImGui::SameLine();
    ImGui::TextDisabled("on: from Mod Settings the menus close by their own Back, the pause menu never drawn; off: Esc "
                        "presses (the pause menu shows for a moment)");
    bool appDirect = fixes::appearancemenu::DirectClose();
    if (ImGui::Checkbox("Appearance: no pause menu on the way", &appDirect)) fixes::appearancemenu::SetDirectClose(appDirect);
    ImGui::SameLine();
    ImGui::TextDisabled("on: \"Appearance...\" from Mod Settings closes the menus by their own Back, the pause menu never "
                        "drawn; off: Esc presses (the pause menu shows for a moment)");
    bool chestBands = fixes::chestbands::Enabled();
    if (ImGui::Checkbox("Chests: 17-20 odds from level 21", &chestBands)) fixes::chestbands::SetEnabled(chestBands);
    ImGui::SameLine();
    ImGui::TextDisabled("on: from level 21 chests roll their 17-20 band's rarities; off: the shipped (early-game) bands");
    bool fastStart = fixes::loadtimes::StartBoost();
    if (ImGui::Checkbox("Loads: fast start (240 FPS until unpacking)", &fastStart)) fixes::loadtimes::SetStartBoost(fastStart);
    ImGui::SameLine();
    ImGui::TextDisabled("on: a load's first ~110 loading screen frames (the loader waits for them) at 240 FPS; off: at 60");
    bool unpack = fixes::fastunpack::Enabled();
    if (ImGui::Checkbox("Loads: faster unpacking (zlib-ng)", &unpack)) fixes::fastunpack::SetEnabled(unpack);
    ImGui::SameLine();
    ImGui::TextDisabled(fixes::fastunpack::Installed()
                            ? "on: the game's archives unpacked by zlib-ng (same data, ~1.7x as fast); off: the game's zlib"
                            : "not installed (see FastUnpack in DS2Fix.log)");
    bool dustFix = fixes::dust::Enabled();
    if (ImGui::Checkbox("Dust: back to Death when frozen", &dustFix)) fixes::dust::SetEnabled(dustFix);
    ImGui::SameLine();
    ImGui::TextDisabled("on: Dust stays on Death while no wander perch is in range (and flies back if frozen in the air); off: he hangs there");
    bool envFix = fixes::envvolume::Enabled();
    if (ImGui::Checkbox("Shadows: ambient volume around the camera", &envFix)) fixes::envvolume::SetEnabled(envFix);
    ImGui::SameLine();
    ImGui::TextDisabled("on: an area's ambient light drawn whole while the camera is inside it (no 1 s darkening); off: the game's");
    bool doorFix = fixes::envvolume::DoorEnabled();
    if (ImGui::Checkbox("Shadows: zones seen through a doorway", &doorFix)) fixes::envvolume::SetDoorEnabled(doorFix);
    ImGui::SameLine();
    ImGui::TextDisabled("on: an interior seen through its doorway (or the outside from inside) doesn't switch the whole view's "
                        "lighting as the camera turns; off: the game's");
    bool animWin = fixes::animwindow::Enabled();
    if (ImGui::Checkbox("Moves: windows crossed in one frame count", &animWin)) fixes::animwindow::SetEnabled(animWin);
    ImGui::SameLine();
    ImGui::TextDisabled("on: a move's transition timed to a few frames of its animation is still taken when one long "
                        "frame steps over it (Death Grip hook swings at low FPS); off: the game's once-per-frame check");
    bool poleBlock = fixes::polejump::BlockEnabled();
    if (ImGui::Checkbox("Pole jump: stick away + Jump jumps", &poleBlock)) fixes::polejump::SetBlockEnabled(poleBlock);
    ImGui::SameLine();
    ImGui::TextDisabled("on: on a pole, stick away from it + Jump jumps off anywhere (no climb); off: the game's (climbs)");
    bool poleFeed = fixes::polejump::FeedEnabled();
    if (ImGui::Checkbox("Pole jump: Jump alone jumps off", &poleFeed)) fixes::polejump::SetFeedEnabled(poleFeed);
    ImGui::SameLine();
    ImGui::TextDisabled("on: on a pole, Jump with the stick at rest jumps off backwards; off: the game's (nothing)");
    bool climbFix = fixes::climb::ClimbFix();
    if (ImGui::Checkbox("Climb: stuck check per time", &climbFix)) fixes::climb::SetClimbFix(climbFix);
    ImGui::SameLine();
    ImGui::TextDisabled("on: climbing walls (vines) work above 60 FPS; off: the game's per-frame check (#32, #33)");
    bool moveFix = fixes::climb::MoveFix();
    if (ImGui::Checkbox("Move: stuck check per time", &moveFix)) fixes::climb::SetMoveFix(moveFix);
    ImGui::SameLine();
    ImGui::TextDisabled("on: walking / falling / ledges / portal flights the same at any FPS; off: the game's per-frame check");
    bool carry = fixes::sacrifice::AlwaysCarry();
    if (ImGui::Checkbox("Sacrifice: always carry over", &carry)) fixes::sacrifice::SetAlwaysCarry(carry);
    ImGui::SameLine();
    ImGui::TextDisabled("on: every sacrificed special ability carries over unless the weapon has 4 attributes; off: 10%% chance");
    bool warn = fixes::sacrifice::WarnLegendary();
    if (ImGui::Checkbox("Sacrifice: ask before a legendary", &warn)) fixes::sacrifice::SetWarnLegendary(warn);
    ImGui::SameLine();
    ImGui::TextDisabled("on: the game's sacrifice question (as for possessed weapons) also for legendaries; off: none");
    bool targetScale = fixes::gun::AimTargetScaleFix();
    if (ImGui::Checkbox("Aim: target name at lock-on size", &targetScale)) fixes::gun::SetAimTargetScaleFix(targetScale);
    ImGui::SameLine();
    ImGui::TextDisabled("on: while aiming, the target's name / level keep their lock-on size; off: the game's aim scale");
    // Jump camera changes: off by default (the game's jump camera) until they are finished.
    bool jumpHold = fixes::camera::JumpHoldEnabled();
    if (ImGui::Checkbox("Jump camera: hold through jumps", &jumpHold)) fixes::camera::SetJumpHold(jumpHold);
    ImGui::SameLine();
    ImGui::TextDisabled("on: the view stays still in a jump and catches up after the landing; off: the game's camera");
    bool shakeSkip = fixes::camera::LandingShakeSkip();
    if (ImGui::Checkbox("Jump camera: skip the landing shake", &shakeSkip)) fixes::camera::SetLandingShakeSkip(shakeSkip);
    ImGui::SameLine();
    ImGui::TextDisabled("on: a normal jump landing doesn't shake the camera (falls, heavy landings still do)");
    bool endGuard = fixes::cutsceneskip::EndGuard();
    if (ImGui::Checkbox("Esc / Start after a scene", &endGuard)) fixes::cutsceneskip::SetEndGuard(endGuard);
    ImGui::SameLine();
    ImGui::TextDisabled("on: Esc / Start pressed in any scene and let go after it ended don't open the pause menu");
    bool controlBack = fixes::cutsceneskip::ControlBack();
    if (ImGui::Checkbox("Control back after a skip", &controlBack)) fixes::cutsceneskip::SetControlBack(controlBack);
    ImGui::SameLine();
    ImGui::TextDisabled("on: a scripted walk / cinematic idle the skipped scene's script starts late is ended at once");
    bool gearRefresh = fixes::gearscroll::GearRefresh();
    if (ImGui::Checkbox("Gear refresh after a story swap", &gearRefresh)) fixes::gearscroll::SetGearRefresh(gearRefresh);
    ImGui::SameLine();
    ImGui::TextDisabled("on: gear a script swaps (Voidwalker -> Phasewalker) is equipped and selected as a load does (#48)");
    bool enemyWins = fixes::gearscroll::EnemyWins();
    if (ImGui::Checkbox("Splitter: Deathgrip enemy targets win", &enemyWins)) fixes::gearscroll::SetEnemyWins(enemyWins);
    ImGui::SameLine();
    ImGui::TextDisabled("on: Deathgrip under Soul Splitter and an enemy in its reach: middle click Deathgrips");
    bool padSplit = fixes::gearscroll::PadSplitter();
    if (ImGui::Checkbox("Controller gear button: Soul Splitter", &padSplit)) fixes::gearscroll::SetPadSplitter(padSplit);
    ImGui::SameLine();
    ImGui::TextDisabled("on: Soul Splitter selected (D-pad), RT splits / rejoins as middle click does; off: RT goes to the game");
    bool anyGearKey = fixes::gearscroll::AnyGearKey();
    if (ImGui::Checkbox("Gear keys follow Key Bindings", &anyGearKey)) fixes::gearscroll::SetAnyGearKey(anyGearKey);
    ImGui::SameLine();
    ImGui::TextDisabled("on: Soul Splitter splits / rejoins on the Use Gear binding, the wheel steps gear only if no game command is on it; off: middle click / wheel always");
    bool splitStill = fixes::gearscroll::SplitStill();
    if (ImGui::Checkbox("Middle-click split: stop first", &splitStill)) fixes::gearscroll::SetSplitStill(splitStill);
    ImGui::SameLine();
    ImGui::TextDisabled("on: movement is held at rest for 3 frames before middle click splits; off: splits at once");
    bool splitAfter = fixes::splitstore::DeferEnabled();
    if (ImGui::Checkbox("Soul Splitter: Death's data stored after the split", &splitAfter))
        fixes::splitstore::SetDeferEnabled(splitAfter);
    ImGui::SameLine();
    ImGui::TextDisabled("on: no copy of Death's inventory into the player record inside the split (~8 ms less); off: the switch below");
    bool splitOnce = fixes::splitstore::Enabled();
    if (ImGui::Checkbox("Soul Splitter: Death's data stored once per split", &splitOnce))
        fixes::splitstore::SetEnabled(splitOnce);
    ImGui::SameLine();
    ImGui::TextDisabled("on: a split copies Death's inventory into the player record once (~5 ms less); off: once per soul");
    bool strings = fixes::stringtable::Enabled();
    if (ImGui::Checkbox("Interned-string table: more buckets", &strings)) fixes::stringtable::SetEnabled(strings);
    ImGui::SameLine();
    ImGui::TextDisabled("on: the game's name table grows past its fixed 3,001 buckets (shorter lookups); off: rebuilt at 3,001");
    bool focusGear = fixes::gearscroll::FocusWheelGear();
    if (ImGui::Checkbox("Gear wheel with one focus target", &focusGear)) fixes::gearscroll::SetFocusWheelGear(focusGear);
    ImGui::SameLine();
    ImGui::TextDisabled("on: in lock-on, a wheel notch that switches no target (only one) switches gear");
    bool medallion = fixes::hud::KeepMedallion();
    if (ImGui::Checkbox("Right side: medallion unflipped", &medallion)) fixes::hud::SetKeepMedallion(medallion);
    ImGui::SameLine();
    ImGui::TextDisabled("on: the medallion glyph reads as in the game (its frame stays mirrored); off: all mirrored");
    bool liftRide = fixes::camera::LiftRide();
    if (ImGui::Checkbox("Lift: camera rides along", &liftRide)) fixes::camera::SetLiftRide(liftRide);
    ImGui::SameLine();
    ImGui::TextDisabled("on: on a moving lift the camera moves with it; off: the game's (drifts with Camera Autocenter off)");
    bool liftJump = fixes::camera::LiftJumpGame();
    if (ImGui::Checkbox("Lift: jumps keep the game's camera", &liftJump)) fixes::camera::SetLiftJumpGame(liftJump);
    ImGui::SameLine();
    ImGui::TextDisabled("on: no jump camera hold for a jump on a moving lift; off: held like any jump");
    bool railOffset = fixes::camera::RailNoOffset();
    if (ImGui::Checkbox("Rail cameras: no height/side offset", &railOffset)) fixes::camera::SetRailNoOffset(railOffset);
    ImGui::SameLine();
    ImGui::TextDisabled("on: elevator ride cameras (TrackCameraState) get no [Camera] Height / Side; off: they do");
    bool helmBall = fixes::rolleyball::ShadowHelmFix();
    if (ImGui::Checkbox("Ball: Shadow Helm bridge", &helmBall)) fixes::rolleyball::SetShadowHelmFix(helmBall);
    ImGui::SameLine();
    ImGui::TextDisabled("on: the ball wedged on the rotating bridge for 60 s goes back onto its ledge (plate drops it again)");
    bool forgeBall = fixes::rolleyball::AbyssalForgeFix();
    if (ImGui::Checkbox("Ball: Abyssal Forge stuck balls", &forgeBall)) fixes::rolleyball::SetAbyssalForgeFix(forgeBall);
    ImGui::SameLine();
    ImGui::TextDisabled("on: a DLC ball that won't move while Death tries at it (90 s) or fell out goes back to its spot");
    bool thirdStone = fixes::foundry::ThirdStoneFix();
    if (ImGui::Checkbox("Foundry: third heartstone", &thirdStone)) fixes::foundry::SetThirdStoneFix(thirdStone);
    ImGui::SameLine();
    ImGui::TextDisabled("on: Karn is asked again when the third heartstone lies in Rm12 and he never picked it up");
    bool hideUpgrade = fixes::rename::HideUpgrade();
    if (ImGui::Checkbox("Rename: no greyed Upgrade on a named maxed weapon", &hideUpgrade))
        fixes::rename::SetHideUpgrade(hideUpgrade);
    ImGui::SameLine();
    ImGui::TextDisabled("on: a named possessed weapon at its cap has no greyed Upgrade row in its popup; off: it stays");
    bool possRed = fixes::itemhelp::PossessedRed();
    if (ImGui::Checkbox("Items: possessed names in red", &possRed)) fixes::itemhelp::SetPossessedRed(possRed);
    ImGui::SameLine();
    ImGui::TextDisabled("on: possessed weapons' names in the possessed red (reopen the menu); off: the game's cream gold");
    bool dollTurn = fixes::dollrotate::Enabled();
    if (ImGui::Checkbox("Inventory: turn Death", &dollTurn)) fixes::dollrotate::SetEnabled(dollTurn);
    ImGui::SameLine();
    ImGui::TextDisabled("on: drag Death with the left button, or the right stick left / right, turns him; off: the game's");
    bool dollRoom = fixes::dollrotate::Headroom();
    if (ImGui::Checkbox("Inventory: room above Death's head", &dollRoom)) fixes::dollrotate::SetHeadroom(dollRoom);
    ImGui::SameLine();
    ImGui::TextDisabled("on: the inventory picture shows the tips of his horns (camera a little back); off: the game's framing");
}
// Developer switches kept in DS2Fix.ini but not on the Mod Settings page or the player tabs ([CrashLog] Enabled,
// [Debug] VerboseLog; missing keys read as the defaults). Saved to the ini.
void Diagnostics() {
    bool crashLog = config::GetBool(L"CrashLog", L"Enabled", true);
    if (ImGui::Checkbox("Crash log (restart)", &crashLog)) config::SetBool(L"CrashLog", L"Enabled", crashLog);
    ImGui::SameLine();
    ImGui::TextDisabled("[CrashLog] Enabled: crash location in DS2Fix.log and a dump; read at startup");
    bool verbose = config::GetBool(L"Debug", L"VerboseLog", false);
    if (ImGui::Checkbox("Verbose log", &verbose)) {
        config::SetBool(L"Debug", L"VerboseLog", verbose);
        logger::SetVerbose(verbose);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("[Debug] VerboseLog: chatty lines (every render target the game creates, ...)");
    // Also on the Mod Settings page (General > Stability); here for when the page isn't available. The note (optional)
    // goes to the top of summary.txt.
    static char note[200] = "";
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 22);
    ImGui::InputTextWithHint("##reportnote", "what happened (optional, one line)", note, sizeof note);
    ImGui::SameLine();
    if (ImGui::Button("Export problem report")) {
        diag::ExportAction(note);
        note[0] = 0;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", diag::ExportStatus());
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
    if (ImGui::CollapsingHeader("Diagnostics")) Diagnostics();
    ImGui::SeparatorText("Command");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.7f);
    bool enter = ImGui::InputTextWithHint("##cmd", "any DS2Fix_devtest line, e.g. goto=Z1_OS_05 or set=PostFX/Bloom=3", g_command,
                                          sizeof g_command, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if ((ImGui::Button("Run") || enter) && g_command[0]) {
        Send(g_command);
    }
    std::string busy = dt::Busy();
    size_t pending = dt::Pending();
    if (!busy.empty() || pending) {
        ImGui::Text("Running: %s  (%zu queued)", busy.empty() ? "-" : busy.c_str(), pending);
        ImGui::SameLine();
        if (ImGui::SmallButton("Stop")) dt::Stop();
    }
    for (auto& line : dt::Recent()) ImGui::TextDisabled("%s", line.c_str());
    ImGui::EndChild();
    ImGui::TextDisabled("Dev only. Actions run while the gameplay HUD is up; each is logged as \"Dev:\".");
}
}  // namespace menu::devmenu
