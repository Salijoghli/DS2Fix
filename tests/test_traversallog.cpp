// Traversal log (src/traversallogic.h): state names, formatting, rate limits, backwards / after hook marks.
#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "traversallogic.h"

using namespace traversallog;

namespace {
struct FakeSampler : Sampler {
    float face = 90, cam = 92;
    bool haveTarget = false;
    float target[3] = {};
    bool Face(float& y) override { return y = face, true; }
    bool Cam(float& y) override { return y = cam, true; }
    bool Target(float p[3]) override {
        if (!haveTarget) return false;
        p[0] = target[0], p[1] = target[1], p[2] = target[2];
        return true;
    }
};

// Drives a tracker frame by frame at a fixed dt, moving Death by a velocity.
struct Run {
    Tracker tr;
    FakeSampler smp;
    double now = 100, dt = 1.0 / 30;
    float pos[3] = {0, 0, 1000};
    std::vector<std::string> lines;
    void Frames(const char* state, int n, float vx = 0, float vy = 0, float vz = 0, int gear = 0, int gearKept = 0) {
        for (int i = 0; i < n; ++i) {
            now += dt;
            pos[0] += vx * static_cast<float>(dt), pos[1] += vy * static_cast<float>(dt), pos[2] += vz * static_cast<float>(dt);
            Input in;
            in.now = now, in.dt = dt, in.state = state, in.posOk = true;
            in.pos[0] = pos[0], in.pos[1] = pos[1], in.pos[2] = pos[2];
            in.gear = i == 0 ? gear : 0, in.gearKept = i == 0 ? gearKept : 0;
            tr.Frame(in, smp, lines);
        }
    }
    int Count(const char* text) const {
        int n = 0;
        for (auto& l : lines) n += l.find(text) != std::string::npos;
        return n;
    }
    std::string Find(const char* text) const {
        for (auto& l : lines)
            if (l.find(text) != std::string::npos) return l;
        return {};
    }
};
}  // namespace

TEST_CASE("traversallog: state names") {
    CHECK((Classify("GhostHook - Zip") & kZip));
    CHECK((Classify("GhostHook - Grab Air") & kGrabAir));
    CHECK_FALSE((Classify("GhostHook - Grab Air Miss") & kGrabAir));
    CHECK((Classify("GhostHook - Grab Air Miss") & kMiss));
    CHECK((Classify("Traversal BeamNub Grab Ceiling") & kNubGrab));
    CHECK((Classify("Traversal BeamNub Grab From WallRunV") & kWallHook));
    CHECK_FALSE((Classify("Traversal BeamNub Grab From WallRunV") & kWall));
    CHECK((Classify("Traversal BeamNub - CeilingJump") & kCeilJump));
    CHECK((Classify("Traversal WallRunV Reach") & kWallV));
    CHECK((Classify("WallRunL") & kWallH));
    CHECK((Classify("Traversal PoleClimb From Jump") & kPole));
    CHECK_FALSE((Classify("Traversal PoleClimb From Jump") & kJump));
    CHECK((Classify("KillRegion - Death ReaperSave Fall") & kKill));
    CHECK_FALSE((Classify("KillRegion - Death ReaperSave Fall") & kFall));
    CHECK((Classify("Fall") & kFall));
    CHECK((Classify("Ghosthook - Fall") & kFall));
    CHECK((Classify("Jump - Double - No Speed") & kJump));
    CHECK(Classify("Idle - Move") == 0);
    CHECK(Classify("Land") == 0);
    CHECK(Abbrev("GhostHook - Grab Air") == "GA");
    CHECK(Abbrev("Traversal BeamNub Grab Ceiling") == "GC");
    CHECK(Abbrev("KillRegion - Death ReaperSave Fall") == "KILL");
    CHECK(Abbrev("KillRegion - Respawn ReaperSave") == "");
}

TEST_CASE("traversallog: heading to yaw") {
    // The game's heading 0 = +Y, 90 = -X (as measured: facing +Y gives 0); both senses work.
    CHECK(YawFromHeading(0, 270, 0) == doctest::Approx(90));
    CHECK(YawFromHeading(270, 270, 0) == doctest::Approx(0));
    CHECK(YawFromHeading(90, 270, 0) == doctest::Approx(180));
    CHECK(YawFromHeading(90, 90, 0) == doctest::Approx(0));
    CHECK(std::isnan(YawFromHeading(0, 0, 0)));
    CHECK(AngleDiff(350, 10) == doctest::Approx(-20));
    CHECK(YawOf(0, -1) == doctest::Approx(270));
}

TEST_CASE("traversallog: fps over the last second") {
    FpsWindow w;
    for (int i = 0; i < 20; ++i) w.Add(0.05f);
    CHECK(w.Full());
    CHECK(w.Fps() == doctest::Approx(20).epsilon(0.06));
    for (int i = 0; i < 60; ++i) w.Add(1.0f / 60);
    CHECK(w.Fps() == doctest::Approx(60).epsilon(0.06));
}

TEST_CASE("traversallog: a hook chain gives lines and a summary") {
    Run r;
    r.Frames("Idle - Move", 40);
    CHECK(r.lines.empty());
    r.smp.haveTarget = true;
    r.smp.target[0] = 0, r.smp.target[1] = 400, r.smp.target[2] = 1200;
    r.Frames("GhostHook - Grab Air", 5, 0, 0, 0, 1, 1);
    r.Frames("GhostHook - Zip", 10, 0, 1100, 200);
    r.Frames("Traversal BeamNub Grab Ceiling", 10);
    r.smp.haveTarget = false;
    r.Frames("Traversal BeamNub - CeilingJump", 20, 0, 375, -50);
    r.Frames("Idle - Move", 60);
    REQUIRE(r.lines.size() == 6);
    std::string first = r.lines[0];
    CHECK(first.find("#1 +") == 0);
    CHECK(first.find("'GhostHook - Grab Air' from 'Idle - Move'") != std::string::npos);
    CHECK(first.find(" face 90 cam 92") != std::string::npos);
    CHECK(first.find(" nub (0, 400, 1200) dist") != std::string::npos);
    CHECK(first.find(" gear kept") != std::string::npos);
    CHECK(first.find(" fps") != std::string::npos);
    std::string zip = r.Find("'GhostHook - Zip'");
    CHECK(zip.find("from") == std::string::npos);
    std::string jump = r.Find("CeilingJump");
    CHECK(jump.find("vel 375 u/s yaw 90 up -50") != std::string::npos);
    std::string end = r.lines.back();
    CHECK(end.find("chain #1 ended after") == 0);
    CHECK(end.find("hooks 1 (zips 1), misses 0") != std::string::npos);
    CHECK(end.find("gear 1 (1 kept)") != std::string::npos);
    CHECK(end.find("path GA Z GC CJ Idle") != std::string::npos);
    CHECK(end.find("fps lowest 30") != std::string::npos);
    CHECK(r.Count("BACKWARDS (") == 0);
}

TEST_CASE("traversallog: backwards against the zip, once per state") {
    Run r;
    r.Frames("Idle - Move", 40);
    r.smp.haveTarget = true;
    r.smp.target[0] = 0, r.smp.target[1] = 500, r.smp.target[2] = 1000;
    r.Frames("GhostHook - Zip", 10, 0, 1100);
    r.smp.haveTarget = false;
    r.Frames("Traversal BeamNub Grab Ceiling", 5);
    r.Frames("Traversal BeamNub - CeilingJump", 20, 0, -400);  // flying back the way he came
    CHECK(r.Count("BACKWARDS (moving 270, swing 90)") == 1);
    r.Frames("Fall", 20, 30, 0, -500);  // straight down: no direction
    CHECK(r.Count("BACKWARDS (") == 1);
    r.Frames("Idle - Move", 60);
    CHECK(r.lines.back().find("BACKWARDS 1;") != std::string::npos);
    CHECK(r.lines.back().find("falls 1") != std::string::npos);
}

TEST_CASE("traversallog: sideways and a single frame are not backwards") {
    Reversal b;
    b.SetRef(0, 100);
    CHECK_FALSE(b.Update(400, 0, 0.05, true));  // sideways
    CHECK_FALSE(b.Update(0, -400, 0.2, true));   // one long frame: two frames needed
    CHECK(b.Update(0, -400, 0.05, true));
    CHECK_FALSE(b.Update(0, -400, 0.05, true));  // once per state
    b.NewState();
    CHECK_FALSE(b.Update(0, -100, 0.05, true));  // too slow
    CHECK_FALSE(b.Update(0, -400, 0.05, false)); // not a swing state
    Reversal none;
    none.SetRef(10, 10);  // a hook straight overhead: no direction
    CHECK_FALSE(none.haveRef);
}

TEST_CASE("traversallog: a wall run right after a hook is marked") {
    Run r;
    r.Frames("Idle - Move", 40);
    r.smp.haveTarget = true;
    r.smp.target[1] = 600;
    r.Frames("GhostHook - Zip", 10, 0, 1100);
    r.smp.haveTarget = false;
    r.Frames("Traversal BeamNub - CeilingJump", 10, 0, 375);
    r.Frames("Traversal WallRunV", 15, 0, 0, 400);
    r.Frames("Fall", 10, 0, 0, -400);
    std::string w = r.Find("'Traversal WallRunV'");
    CHECK(w.find("| after hook (0.03 s)") != std::string::npos);
    CHECK(r.Find("'Fall'").find("wall run ended after 0.50 s") != std::string::npos);
    r.Frames("Idle - Move", 60);
    CHECK(r.lines.back().find("wall runs 1 (1 after hook)") != std::string::npos);

    Run g;  // a wall run long after the last hook: no mark
    g.Frames("Jump", 5, 0, 200);
    g.Frames("Traversal WallRunV", 10, 0, 0, 400);
    CHECK(g.Find("WallRunV").find("after hook") == std::string::npos);
}

TEST_CASE("traversallog: a miss and a kill region") {
    Run r;
    r.Frames("Traversal BeamNub - CeilingJump", 10, 0, 300);
    r.Frames("GhostHook - Grab Air", 5, 0, 0, 0, 1);
    r.Frames("GhostHook - Grab Air Miss", 5);
    r.Frames("Fall", 30, 0, 0, -600);
    r.Frames("KillRegion - Death ReaperSave Fall", 10);
    r.Frames("KillRegion - Respawn ReaperSave", 10);
    r.Frames("KillRegion - Recover ReaperSave", 10);
    r.Frames("Idle - Move", 60);
    std::string end = r.lines.back();
    CHECK(end.find("misses 1, falls 1, kills 1") != std::string::npos);
    CHECK(end.find("path CJ GA MISS F KILL Idle") != std::string::npos);
}

TEST_CASE("traversallog: chains stay open over short ground touches and through pauses") {
    Run r;
    r.Frames("Traversal PoleClimb Idle", 10);
    r.Frames("Land", 20);  // 0.67 s
    r.Frames("Traversal PoleClimb From Jump", 10);
    r.tr.Pause();
    r.Frames("Idle - Move", 30);  // 1.0 s
    CHECK(r.tr.Open());
    r.Frames("Idle - Move", 20);
    CHECK_FALSE(r.tr.Open());
    CHECK(r.tr.Chains() == 1);
    CHECK(r.lines.back().find("poles 2") != std::string::npos);
}

TEST_CASE("traversallog: per-chain detail cap keeps the notable lines") {
    Run r;
    for (int i = 0; i < 60; ++i) {  // 120 changes in one chain
        r.Frames("GhostHook - Zip", 2, 0, 900);
        r.Frames("Traversal BeamNub Grab Ceiling", 2);
    }
    r.Frames("GhostHook - Grab Air Miss", 2);
    r.Frames("Idle - Move", 60);
    CHECK(r.Count("'GhostHook - Zip'") + r.Count("'Traversal BeamNub Grab Ceiling'") == kChainDetail);
    CHECK(r.Count("'GhostHook - Grab Air Miss'") == 1);  // notable: past the cap
    std::string end = r.lines.back();
    CHECK(end.find("left out)") != std::string::npos);
    CHECK(end.find(" ...") != std::string::npos);  // the path is cut
    CHECK(end.size() < 600);
}

TEST_CASE("traversallog: at most kPerMinute lines a minute") {
    RateCap c;
    int left = 0, ok = 0;
    for (int i = 0; i < 300; ++i) ok += c.Take(10 + i * 0.1, left);
    CHECK(ok == kPerMinute);
    CHECK(c.Take(10 + 29.0, left, true));  // summaries always
    CHECK(c.Take(71, left));                // next minute
    CHECK(left == 100);
}

TEST_CASE("traversallog: the report keeps two minutes and shows the open chain") {
    Run r;
    r.Frames("Traversal PoleClimb Idle", 5);
    r.Frames("Idle - Move", 60);
    CHECK(r.tr.Recent(r.now).size() == 3);  // pole, idle, the chain line
    r.now += 200;
    auto old = r.tr.Recent(r.now);  // only the last chain's summary stays
    REQUIRE(old.size() == 1);
    CHECK(old[0].find("chain #1 ended after") != std::string::npos);
    r.Frames("Traversal WallRunV", 5, 0, 0, 300);
    auto rec = r.tr.Recent(r.now);
    REQUIRE(rec.size() == 3);
    CHECK(rec[1].find("-  0.1 s  #2 ") == 0);
    CHECK(rec[2].find("now      chain #2 still going") == 0);
}

TEST_CASE("traversallog: a load ends the chain") {
    Run r;
    r.Frames("Fall", 5);  // a fall alone doesn't start a chain
    CHECK_FALSE(r.tr.Open());
    r.Frames("KillRegion - Death ReaperSave Fall", 5);
    CHECK(r.tr.Open());
    r.tr.Break(r.now, r.lines);
    CHECK_FALSE(r.tr.Open());
    CHECK(r.lines.back().find("cut by a load") != std::string::npos);
}

TEST_CASE("traversallog: a zip against the last one (pole jump back, as in RN02a)") {
    Run r;
    r.Frames("Idle - Move", 40);
    r.smp.haveTarget = true;
    r.smp.target[0] = 0, r.smp.target[1] = 400, r.smp.target[2] = 1250;
    r.Frames("GhostHook - Zip", 10, 0, 1100);
    r.smp.haveTarget = false;
    r.Frames("Traversal BeamNub Grab Ceiling", 5);
    r.Frames("Traversal BeamNub - CeilingJump", 20, 0, 375);
    r.Frames("Traversal PoleClimb From Jump", 20);
    r.Frames("Traversal PoleClimb JumpBack Launch", 5);
    r.Frames("GhostHook - Grab Air", 5);
    r.smp.haveTarget = true;
    r.smp.target[1] = 0;  // the hook behind him
    r.Frames("GhostHook - Zip", 10, 0, -1100);
    CHECK(r.Find("'GhostHook - Zip'").find("zip back") == std::string::npos);  // the first zip
    CHECK(r.Count("| zip back (toward 270, the last zip 90)") == 1);
    r.smp.haveTarget = false;
    r.Frames("Idle - Move", 60);
    CHECK(r.lines.back().find("BACKWARDS 0, zips back 1;") != std::string::npos);
}
