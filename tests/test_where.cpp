#include <doctest/doctest.h>

#include <string>

#include "wherelogic.h"

using namespace wherelogic;

namespace {
int RegionNamed(const char* name) {
    int i = 0;
    for (auto& r : devplaces::kRegions) {
        if (IEq(r.name, name)) return i;
        ++i;
    }
    return -1;
}
Snapshot At(const char* world, float x, float y, float z) {
    Snapshot w;
    w.ok = true;
    w.world = world;
    w.pos[0] = x, w.pos[1] = y, w.pos[2] = z;
    return w;
}
}  // namespace

TEST_CASE("Where: walk= moves Death in steps along a straight line") {
    float to[3];
    double secs = 0;
    REQUIRE(WalkArg("5,5608,3460", to, secs));
    CHECK(to[1] == 5608.0f);
    CHECK(secs == kWalkSeconds);
    REQUIRE(WalkArg("5,5608,3460/2.5", to, secs));
    CHECK(secs == 2.5);
    CHECK_FALSE(WalkArg("5,5608", to, secs));
    CHECK_FALSE(WalkArg("5,5608,3460/0", to, secs));
    CHECK_FALSE(WalkArg("5,5608,3460/99", to, secs));
    float from[3] = {5, 6900, 3470}, p[3];
    WalkPoint(from, to, 0.0, 2.0, p);
    CHECK(p[1] == 6900.0f);
    WalkPoint(from, to, 1.0, 2.0, p);
    CHECK(p[1] == doctest::Approx(6254.0f));
    CHECK(p[2] == doctest::Approx(3465.0f));
    WalkPoint(from, to, 5.0, 2.0, p);
    CHECK(p[1] == 5608.0f);
    WalkPoint(from, to, 1.0, 0.0, p);
    CHECK(p[1] == 5608.0f);
}

TEST_CASE("Where: nearest waypoint gives the region, in Death's world only") {
    // Z1_OS_01_Respawn_Wpt (Z1_OS_01, World) at 20066.6, -1169.8, 13034.2
    float p[3] = {20100.f, -1170.f, 13034.f};
    Spot s = Locate("World", p);
    REQUIRE(s.waypoint >= 0);
    CHECK(std::string(devplaces::kWaypoints[s.waypoint].name) == "Z1_OS_01_Respawn_Wpt");
    CHECK(s.region == RegionNamed("Z1_OS_01"));
    CHECK(s.waypointDist == doctest::Approx(33.4).epsilon(0.01));
    // Its fast travel point (spawn Z1_OS_01_Respawn_Wpt) is the nearest one, as far away as the waypoint.
    REQUIRE(s.fastTravel >= 0);
    CHECK(std::string(devplaces::kFastTravel[s.fastTravel].spawn) == "Z1_OS_01_Respawn_Wpt");
    CHECK(s.fastTravelDist == doctest::Approx(s.waypointDist));
    // World names compare without case (scripts say "World", the save "world").
    CHECK(Locate("world", p).waypoint == s.waypoint);
    // The same spot in another world: never a waypoint of World.
    Spot o = Locate("Z2_World", p);
    if (o.waypoint >= 0) CHECK(InWorld(devplaces::kWaypoints[o.waypoint].region, "Z2_World"));
    // An unknown world: nothing.
    Spot none = Locate("NoSuchWorld", p);
    CHECK(none.region == -1);
    CHECK(none.waypoint == -1);
    CHECK(none.fastTravel == -1);
}

TEST_CASE("Where: every region is found from its own spawn point") {
    // A spot right at a region's spawn / centre resolves to a region of the same world.
    int i = 0, checked = 0;
    for (auto& r : devplaces::kRegions) {
        if (r.hasPos) {
            Spot s = Locate(devplaces::kWorlds[r.world].script, r.pos);
            CHECK(s.region >= 0);
            if (s.region >= 0) CHECK(devplaces::kRegions[s.region].world == r.world);
            ++checked;
        }
        ++i;
    }
    CHECK(checked > 100);
}

TEST_CASE("Where: goto command, log line and summary block") {
    Snapshot w = At("World", 20100.4f, -1170.6f, 13034.f);
    w.mapArea = "Z1_OS";
    w.level = 12;
    w.gear = {"deathgrip", "voidwalker"};
    w.gearKnown = true;
    w.equipped = {"Primary: held: Scythe (look)"};
    Spot s = Locate(w.world, w.pos);
    CHECK(GotoCommand(w, s) == "goto=Z1_OS_01/20100,-1171,13034");
    std::string line = LogLine(w, s);
    CHECK(line == "Where: World Z1_OS_01 (map Z1_OS) at 20100,-1171,13034, level 12, 34 from waypoint "
                  "Z1_OS_01_Respawn_Wpt; goto=Z1_OS_01/20100,-1171,13034");
    auto block = Block(w, s);
    std::string all;
    for (auto& l : block) all += l + "\n";
    CHECK(all.find("  World:      World\n") != std::string::npos);
    CHECK(all.find("  Region:     Z1_OS_01   map area Z1_OS\n") != std::string::npos);
    CHECK(all.find("  Position:   20100,-1171,13034\n") != std::string::npos);
    CHECK(all.find("  Waypoint:   Z1_OS_01_Respawn_Wpt (Z1_OS_01), 34 away\n") != std::string::npos);
    CHECK(all.find("  Fast travel: ") != std::string::npos);
    CHECK(all.find("  Level:      12\n") != std::string::npos);
    CHECK(all.find("  Gear:       deathgrip, voidwalker\n") != std::string::npos);
    CHECK(all.find("  Primary: held: Scythe (look)\n") != std::string::npos);
    CHECK(all.find("  Go there:   goto=Z1_OS_01/20100,-1171,13034") != std::string::npos);
    CHECK(all.find("as of") == std::string::npos);  // fresh
    CHECK(all.find("Camera:") == std::string::npos);  // not read: no line
    w.camOk = true;
    w.camPos[0] = 20000.4f, w.camPos[1] = -1300.f, w.camPos[2] = 13200.f;
    w.camYaw = 135.4f, w.camPitch = -12.6f;
    CHECK(CameraText(w) == "at 20000,-1300,13200, yaw 135, pitch -13 (degrees)");
    all.clear();
    for (auto& l : Block(w, s)) all += l + "\n";
    CHECK(all.find("  Position:   20100,-1171,13034\n  Camera:     at 20000,-1300,13200, yaw 135, pitch -13 (degrees)\n") !=
          std::string::npos);
    w.camOk = false;
    w.age = 40;
    CHECK(Block(w, s)[0] == "  World:      World (as of 40 s before the export)");
    // Negative zero prints as 0.
    Snapshot z = At("World", -0.2f, 0.f, 1.f);
    CHECK(Coords(z.pos) == "0,0,1");
}

TEST_CASE("Where: unknown spot") {
    Snapshot none;
    Spot s;
    CHECK(GotoCommand(none, s).empty());
    CHECK(LogLine(none, s) == "Where: no player");
    CHECK(Block(none, s).size() == 1);
    CHECK(DevtestFile(none, s).empty());
    CHECK(Key(none, s).empty());
    Snapshot lost = At("NoSuchWorld", 1, 2, 3);
    Spot ls = Locate(lost.world, lost.pos);
    CHECK(GotoCommand(lost, ls).empty());
    CHECK(DevtestFile(lost, ls).empty());
    CHECK(LogLine(lost, ls) == "Where: NoSuchWorld (no known region) at 1,2,3");
    lost.gearKnown = false;
    std::string all;
    for (auto& l : Block(lost, ls)) all += l + "\n";
    CHECK(all.find("(none known in this world)") != std::string::npos);
    CHECK(all.find("  Gear:       ?\n") != std::string::npos);
    CHECK(all.find("Go there") == std::string::npos);
}

TEST_CASE("Where: DS2Fix_devtest file the toolkit can run") {
    Snapshot w = At("World", 20100.f, -1170.f, 13034.f);
    w.level = 9;
    w.gear = {"deathgrip"};
    Spot s = Locate(w.world, w.pos);
    std::string f = DevtestFile(w, s);
    // Commands in order: level and gear first, the travel last.
    size_t lv = f.find("\nlevel=9\n"), gr = f.find("\ngear=deathgrip\n"), go = f.find("\ngoto=Z1_OS_01/20100,-1170,13034\n");
    CHECK(f.find("\ndelay=3\n") != std::string::npos);
    REQUIRE(lv != std::string::npos);
    REQUIRE(gr != std::string::npos);
    REQUIRE(go != std::string::npos);
    CHECK(lv < gr);
    CHECK(gr < go);
    CHECK(f.ends_with("goto=Z1_OS_01/20100,-1170,13034\n"));
    // Every non-command line is a comment, and no line has a ';' (the toolkit splits commands on it).
    size_t at = 0;
    while (at < f.size()) {
        size_t end = f.find('\n', at);
        std::string line = f.substr(at, end - at);
        at = end + 1;
        CHECK(line.find(';') == std::string::npos);
        bool cmd = line.starts_with("delay=") || line.starts_with("level=") || line.starts_with("gear=") ||
                   line.starts_with("goto=");
        CHECK((cmd || line.starts_with("#")));
    }
    // No level line when the level is unknown.
    w.level = -1;
    CHECK(DevtestFile(w, s).find("level=") == std::string::npos);
}

TEST_CASE("Where: gear keys are the toolkit's") {
    for (auto& g : kGear) CHECK(std::string(g.cls).find('/') != std::string::npos);
    CHECK(std::size(kGear) == 5);
}

TEST_CASE("Where: one log line per change, after it settles") {
    ChangeTracker t;
    CHECK_FALSE(t.Update("", 0));     // no player: never
    CHECK_FALSE(t.Update("A", 1));    // new: waits
    CHECK_FALSE(t.Update("A", 3.9));
    CHECK(t.Update("A", 4.0));        // held 3 s
    CHECK_FALSE(t.Update("A", 10));   // logged once
    // A border: A / B flapping logs nothing.
    CHECK_FALSE(t.Update("B", 11));
    CHECK_FALSE(t.Update("A", 12));
    CHECK_FALSE(t.Update("B", 13));
    CHECK_FALSE(t.Update("A", 17));   // back to the logged one
    // A real move to B.
    CHECK_FALSE(t.Update("B", 20));
    CHECK(t.Update("B", 23.5));
    // Back to A later: logged again.
    CHECK_FALSE(t.Update("A", 30));
    CHECK(t.Update("A", 33));
    // A load (no player for a while) and back in the same place: not logged again.
    CHECK_FALSE(t.Update("", 40));
    CHECK_FALSE(t.Update("A", 45));
    CHECK_FALSE(t.Update("A", 50));
}

TEST_CASE("Travel: the Psychameron rooms once reported as refused have what goto passes") {
    for (const char* name : {"Z3_LD_Rm12", "Z3_LD_Rm14", "z3_ld_rm12"}) {
        int r = RegionByName(name);
        REQUIRE(r >= 0);
        auto& reg = devplaces::kRegions[r];
        CHECK(std::string(devplaces::kWorlds[reg.world].script) == "Z3_World");
        CHECK(std::string(reg.spawn) == "Start");
        CHECK(std::string(reg.load) == "StartLoadRegion");
        float t[3];
        REQUIRE(TravelTarget(r, -1, t));  // the region's own spawn point is checked on arrival
        CHECK(t[0] == reg.pos[0]);
    }
    CHECK(RegionByName("Z3_LD_Rm99") == -1);
    int rm12 = RegionByName("Z3_LD_Rm12");
    int w = WaypointIn(rm12, "z3_ld_rm12_killregion_spwn_12");
    REQUIRE(w >= 0);
    float t[3];
    REQUIRE(TravelTarget(rm12, w, t));
    CHECK(t[0] == doctest::Approx(26486.1f));
    CHECK(t[2] == doctest::Approx(862.0f));
    // A waypoint is looked up in its own region only.
    CHECK(WaypointIn(RegionByName("Z3_LD_Rm14"), "Z3_LD_Rm12_KillRegion_Spwn_12") == -1);
}

TEST_CASE("Travel: a load is the level loader or the loading screen; refused only without either and without a move") {
    CHECK(TravelProgress(false, 2.0, 0) == TravelStep::Waiting);
    CHECK(TravelProgress(true, 2.0, 0) == TravelStep::Loaded);    // loading screen of a same-world warp
    CHECK(TravelProgress(true, 20.0, 0) == TravelStep::Loaded);   // same region again: Death may not move at all
    CHECK(TravelProgress(false, 3.0, 5000) == TravelStep::MovedWithoutLoad);
    CHECK(TravelProgress(false, 16.0, 50) == TravelStep::Refused);
    CHECK(TravelProgress(false, 14.9, 50) == TravelStep::Waiting);
    // A goto with coordinates always places him (run28: a report's spot 162 units from the region's spawn was kept).
    CHECK(ArrivalSlack(TargetKind::Position) < 10);
    CHECK(ArrivalSlack(TargetKind::Position) < ArrivalSlack(TargetKind::Waypoint));
    CHECK(ArrivalSlack(TargetKind::Waypoint) < ArrivalSlack(TargetKind::RegionSpawn));
}

TEST_CASE("Travel: the fallback fast travel point is in the region's world") {
    int r = RegionByName("Z3_LD_Rm12");
    float t[3];
    REQUIRE(TravelTarget(r, -1, t));
    int ft = FallbackFastTravel(r, t);
    REQUIRE(ft >= 0);
    CHECK(std::string(devplaces::kFastTravel[ft].world) == "Z3_World");
    CHECK(FallbackFastTravel(-1, t) == -1);
}

TEST_CASE("Dev toolkit: every command that changes the game arms the save guard") {
    for (const char* c : {"god", "GOD", "level", "xp", "give", "gear", "heal", "goto", "fasttravel", "travel", "pos",
                          "mapcursor", "loadpos", "placepos", "scene", "event", "script", "somethingnew"})
        CHECK(DevChangesGame(c, "1"));
    CHECK(DevChangesGame("flag", "Z1/Flag=1"));
    CHECK_FALSE(DevChangesGame("flag", "Z1/Flag"));  // a read
    CHECK(DevChangesGame("objective", "q/o=done"));
    CHECK_FALSE(DevChangesGame("objective", "q/o"));
    for (const char* c : {"quest", "savepos", "wait", "saves"}) CHECK_FALSE(DevChangesGame(c, "x"));
    CHECK_FALSE(DevChangesGame("", ""));
}

TEST_CASE("Dev toolkit: set= parses Section/Key[=value] and never arms the save guard") {
    SetArg a;
    REQUIRE(ParseSetArg("PostFX/Bloom=3", a));
    CHECK(a.section == "PostFX");
    CHECK(a.key == "Bloom");
    CHECK(a.value == "3");
    CHECK(a.hasValue);
    REQUIRE(ParseSetArg(" HUD / HideAll ", a));  // a read
    CHECK(a.section == "HUD");
    CHECK(a.key == "HideAll");
    CHECK_FALSE(a.hasValue);
    REQUIRE(ParseSetArg("Menu/Key = PageDown ", a));
    CHECK(a.value == "PageDown");
    REQUIRE(ParseSetArg("X/Y=a=b/c", a));  // the value keeps '=' and '/'
    CHECK(a.value == "a=b/c");
    REQUIRE(ParseSetArg("X/Y=", a));  // an empty value is still a write
    CHECK(a.hasValue);
    CHECK(a.value.empty());
    CHECK_FALSE(ParseSetArg("Bloom=3", a));       // no section
    CHECK_FALSE(ParseSetArg("/Bloom=3", a));      // empty section
    CHECK_FALSE(ParseSetArg("PostFX/=3", a));     // empty key
    CHECK_FALSE(ParseSetArg("A/B/C=1", a));       // a second '/' before '='
    CHECK_FALSE(ParseSetArg("", a));
    CHECK_FALSE(DevChangesGame("set", "PostFX/Bloom=3"));
    CHECK_FALSE(DevChangesGame("SET", "PostFX/Bloom"));
}
