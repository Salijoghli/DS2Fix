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

#include "config.h"
#include "diag/diag.h"
#include "devplaces_list.h"
#include "fixes/arena.h"
#include "fixes/minimap.h"
#include "fixes/camera.h"
#include "fixes/climb.h"
#include "fixes/cutsceneskip.h"
#include "fixes/devtools.h"
#include "fixes/gearscroll.h"
#include "fixes/gun.h"
#include "fixes/sacrifice.h"
#include "fixes/enemyinfo.h"
#include "fixes/foundry.h"
#include "fixes/hud.h"
#include "fixes/menustuck.h"
#include "fixes/postfx.h"
#include "fixes/rolleyball.h"
#include "fixes/savebackup.h"
#include "fixes/shop.h"
#include "fixes/worldmap.h"
#include "log.h"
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

    // Bosses: travel there and start the fight as the level does (boss=, see devtools.h)
    ImGui::TextDisabled("Bosses (travels, resets the boss's save flags, starts the fight; Skip also skips scenes)");
    ImGui::BeginChild("bosses", ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 5), true);
    for (auto& b : devplaces::kBosses) {
        if (!Match(b.key, g_sceneFilter) && !Match(b.label, g_sceneFilter)) continue;
        ImGui::PushID(&b);
        if (ImGui::SmallButton("Fight")) Send(std::string("boss=") + b.key);
        ImGui::SameLine();
        if (ImGui::SmallButton("Skip")) Send(std::string("boss=") + b.key + "/skip");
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
    bool bossRow = fixes::enemyinfo::AlignToRow();
    if (ImGui::Checkbox("Boss name: on the HUD row", &bossRow)) fixes::enemyinfo::SetAlignToRow(bossRow);
    ImGui::SameLine();
    ImGui::TextDisabled("on: lined up with the health bars / gear icon; off (default): plain top centre");
    bool minimapFix = fixes::minimap::MarkerFix();
    if (ImGui::Checkbox("Minimap: markers on wide screens", &minimapFix)) fixes::minimap::SetMarkerFix(minimapFix);
    ImGui::SameLine();
    ImGui::TextDisabled("on: wider than 16:9, quest markers / Dust / waypoint stay on the minimap; off: the game's places");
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
    // The game's own pickup guns (recoil kick, movement spread, aim circle, drop on a tap): for comparing with
    // DS2Fix's changes in game. Session only, starts off.
    static bool s_gunsGame = false;
    if (ImGui::Checkbox("Guns: the game's own behaviour", &s_gunsGame)) fixes::gun::test::ForceGame(s_gunsGame);
    ImGui::SameLine();
    ImGui::TextDisabled("on: DS2Fix's pickup gun changes off (tap drops, recoil, spread, aim circle); this session only");
    bool holdAll = fixes::gun::HoldAllGuns();
    if (ImGui::Checkbox("Hold to drop: every gun", &holdAll)) fixes::gun::SetHoldAllGuns(holdAll);
    ImGui::SameLine();
    ImGui::TextDisabled("on: the interact press is held back from its start (DLC demon gun too); off: handler only");
    bool splitGun = fixes::gun::SplitBodyGun();
    if (ImGui::Checkbox("Gun on a split body: gun keys", &splitGun)) fixes::gun::SetSplitBodyGun(splitGun);
    ImGui::SameLine();
    ImGui::TextDisabled("on: a Soul Splitter body with a pickup gun gets the gun keys; off: on-foot keys");
    bool endGuard = fixes::cutsceneskip::EndGuard();
    if (ImGui::Checkbox("Esc / Start after a scene", &endGuard)) fixes::cutsceneskip::SetEndGuard(endGuard);
    ImGui::SameLine();
    ImGui::TextDisabled("on: Esc / Start pressed in any scene and let go after it ended don't open the pause menu");
    bool delaysRunOn = fixes::cutsceneskip::DelaysRunOn();
    if (ImGui::Checkbox("Skip runs the scene's script delays", &delaysRunOn))
        fixes::cutsceneskip::SetDelaysRunOn(delaysRunOn);
    ImGui::SameLine();
    ImGui::TextDisabled("on: scenes with timed script steps skip at once, the steps run in the skip; off: held until then");
    bool controlBack = fixes::cutsceneskip::ControlBack();
    if (ImGui::Checkbox("Control back after a skip", &controlBack)) fixes::cutsceneskip::SetControlBack(controlBack);
    ImGui::SameLine();
    ImGui::TextDisabled("on: a scripted walk / cinematic idle the skipped scene's script starts late is ended at once");
    bool stuckScene = fixes::cutsceneskip::StuckFinish();
    if (ImGui::Checkbox("Stuck scene: finish it", &stuckScene)) fixes::cutsceneskip::SetStuckFinish(stuckScene);
    ImGui::SameLine();
    ImGui::TextDisabled("on: a scene sitting at its end for 5 s (no popup up) gets a normal finish (#19, Guardian)");
    bool gearRefresh = fixes::gearscroll::GearRefresh();
    if (ImGui::Checkbox("Gear refresh after a story swap", &gearRefresh)) fixes::gearscroll::SetGearRefresh(gearRefresh);
    ImGui::SameLine();
    ImGui::TextDisabled("on: gear a script swaps (Voidwalker -> Phasewalker) is equipped and selected as a load does (#48)");
    bool hiddenMenu = fixes::menustuck::On();
    if (ImGui::Checkbox("Hidden menu: close it", &hiddenMenu)) fixes::menustuck::SetOn(hiddenMenu);
    ImGui::SameLine();
    ImGui::TextDisabled("on: a menu drawing nothing for 1 s while the HUD shows is closed (popWindow) (#18)");
    bool shopFocus = fixes::shop::FocusFix();
    if (ImGui::Checkbox("Shop: list focus back after a dialog", &shopFocus)) fixes::shop::SetFocusFix(shopFocus);
    ImGui::SameLine();
    ImGui::TextDisabled("on: a merchant list that lost its focus to a Buy? / Sell? question gets it back (wheel, arrows)");
    bool splitStill = fixes::gearscroll::SplitStill();
    if (ImGui::Checkbox("Middle-click split: stop first", &splitStill)) fixes::gearscroll::SetSplitStill(splitStill);
    ImGui::SameLine();
    ImGui::TextDisabled("on: movement is held at rest for 3 frames before middle click splits; off: splits at once");
    bool focusGear = fixes::gearscroll::FocusWheelGear();
    if (ImGui::Checkbox("Gear wheel with one focus target", &focusGear)) fixes::gearscroll::SetFocusWheelGear(focusGear);
    ImGui::SameLine();
    ImGui::TextDisabled("on: in lock-on, a wheel notch that switches no target (only one) switches gear");
    bool unfaded = menu::photomode::KeepUnfaded();
    if (ImGui::Checkbox("Photo: keep Death unfaded", &unfaded)) menu::photomode::SetKeepUnfaded(unfaded);
    ImGui::SameLine();
    ImGui::TextDisabled("on: characters don't fade out near the photo camera; off: the game's near fade");
    bool nearPlane = menu::photomode::CloseNear();
    if (ImGui::Checkbox("Photo: close-up near plane", &nearPlane)) menu::photomode::SetCloseNear(nearPlane);
    ImGui::SameLine();
    ImGui::TextDisabled("on: near plane 3 in photo mode (close-ups don't cut into Death); off: the game's own");
    bool hideFx = menu::photomode::HideEffects();
    if (ImGui::Checkbox("Photo: hide Death's effects too", &hideFx)) menu::photomode::SetHideEffects(hideFx);
    ImGui::SameLine();
    ImGui::TextDisabled("on: G also hides gear hand effects, trails and glows on Death; off: only his body and weapons");
    bool medallion = fixes::hud::KeepMedallion();
    if (ImGui::Checkbox("Right side: medallion unflipped", &medallion)) fixes::hud::SetKeepMedallion(medallion);
    ImGui::SameLine();
    ImGui::TextDisabled("on: the medallion glyph reads as in the game (its frame stays mirrored); off: all mirrored");
    bool horseAim = fixes::camera::HorseGameAimOn();
    if (ImGui::Checkbox("Horse: the game's aim camera", &horseAim)) fixes::camera::SetHorseGameAim(horseAim);
    ImGui::SameLine();
    ImGui::TextDisabled("on: horse aim is the game's camera (zoomed in); off: the riding view, over the shoulder");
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
    bool keepPoints = fixes::arena::RememberSpawnPoints();
    if (ImGui::Checkbox("Arena: keep the spawn points", &keepPoints)) fixes::arena::SetRememberSpawnPoints(keepPoints);
    ImGui::SameLine();
    ImGui::TextDisabled("on: a stuck last enemy is still brought back after the fight's last wave; off: only while spawning");
    bool bloomLimit = fixes::postfx::BloomLimit();
    if (ImGui::Checkbox("Bloom above 1: soft limit", &bloomLimit)) fixes::postfx::SetBloomLimit(bloomLimit);
    ImGui::SameLine();
    ImGui::TextDisabled("on: Bloom 1-3 grows halos but wide bright areas (lava) don't wash out; off: a plain scale");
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
    // [HUD] BossName, switched for this session only (an in-memory override; DS2Fix.ini is not written).
    bool bossTop = _wcsicmp(config::GetString(L"HUD", L"BossName").c_str(), L"Top") == 0;
    if (ImGui::Checkbox("Boss name at the top", &bossTop)) {
        config::SetOverride(L"HUD", L"BossName", bossTop ? L"Top" : L"Game");
        fixes::enemyinfo::Reload();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("on: the boss's name at the top centre while its health bar is up (reticle name style)");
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
    // Also on the Mod Settings page (General > Stability); here for when the page isn't available.
    if (ImGui::Button("Export problem report")) diag::ExportAction();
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
    if (!busy.empty() || pending) ImGui::Text("Running: %s  (%zu queued)", busy.empty() ? "-" : busy.c_str(), pending);
    for (auto& line : dt::Recent()) ImGui::TextDisabled("%s", line.c_str());
    ImGui::EndChild();
    ImGui::TextDisabled("Dev only. Actions run while the gameplay HUD is up; each is logged as \"Dev:\".");
}
}  // namespace menu::devmenu
