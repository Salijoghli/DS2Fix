// Subtitle size, background box and speaker names (subtitlelogic.h): the text stays inside the movie's visible area at
// every size, the game's own layout is kept at 100 %, and voice event names give the right speaker (or none).
#include <doctest/doctest.h>

#include <string>

#include "subtitlelogic.h"

using namespace subtitlelogic;

namespace {
// Text height (field units) of `lines` lines of the game's 22 px subtitle font (about 25 units a line).
double Lines(int lines) { return lines * 25.3; }
}  // namespace

TEST_CASE("subtitles: at 100 % the game's own layout is kept") {
    Rect vis = Visible(false, 0, 0, 0, 0);
    CHECK(vis.r == kStageW);
    CHECK(vis.b == kStageH);
    for (int lines = 1; lines <= 3; ++lines) {
        Placement p = Place(vis, 1.0, FieldWidth(vis, 1.0), Lines(lines));
        CHECK(p.k == doctest::Approx(1.0));
        CHECK(p.fieldW == doctest::Approx(kBoxW));
        CHECK(p.fieldH == doctest::Approx(kBoxH));
        CHECK(p.x == doctest::Approx(kClipX));
        CHECK(p.y == doctest::Approx(kClipY));
        CHECK(p.xscale == doctest::Approx(100 * kClipXScale));
        CHECK(p.yscale == doctest::Approx(100 * kClipYScale));
    }
}

TEST_CASE("subtitles: every size keeps the text inside the visible area, centred, never below the game's size") {
    Rect areas[] = {Visible(false, 0, 0, 0, 0), Visible(true, 0, 0, 1280, 150), Visible(true, 0, -40, 1280, 190),
                    Visible(true, 160, 0, 960, 150)};
    for (const Rect& vis : areas)
        for (double k : {1.0, 1.25, 1.5, 1.75, 2.0})
            for (int lines = 1; lines <= 6; ++lines) {
                CAPTURE(vis.l);
                CAPTURE(vis.t);
                CAPTURE(k);
                CAPTURE(lines);
                double w = FieldWidth(vis, k);
                CHECK(w <= kBoxW);
                CHECK(w * k * kClipXScale <= vis.w() - 2 * kMargin + 0.01);  // the box fits the width
                Placement p = Place(vis, k, w, Lines(lines));
                CHECK(p.k >= 1.0);
                CHECK(p.k <= k + 1e-9);
                CHECK(p.text.l >= vis.l + kMargin - 0.01);
                CHECK(p.text.r <= vis.r - kMargin + 0.01);
                CHECK((p.text.l + p.text.r) / 2 == doctest::Approx((vis.l + vis.r) / 2).epsilon(0.02));
                if (p.text.h() <= vis.h() - 2 * kMargin) {  // fits: inside top and bottom
                    CHECK(p.text.t >= vis.t + kMargin - 0.01);
                    CHECK(p.text.b <= vis.b - kMargin + 0.01);
                } else {
                    CHECK(p.k == doctest::Approx(1.0));  // shrunk all the way back: as the game, from the top
                    CHECK(p.text.t >= vis.t + kMargin - 0.01);
                }
                CHECK(p.fieldH >= Lines(lines));  // no line cut by the field
                // The clip's place gives the text where Place says.
                CHECK(p.y + (kBoxTop + kGutter) * p.yscale / 100 == doctest::Approx(p.text.t));
                CHECK(p.x == doctest::Approx(p.text.l));
            }
}

TEST_CASE("subtitles: a short line at 200 % is twice as big and starts where the game's first line does") {
    Rect vis = Visible(false, 0, 0, 0, 0);
    double w = FieldWidth(vis, 2.0);
    Placement p = Place(vis, 2.0, w, Lines(1));
    CHECK(p.k == doctest::Approx(2.0));
    CHECK(p.text.t == doctest::Approx(kClipY + (kBoxTop + kGutter) * kClipYScale));
    CHECK(p.text.h() == doctest::Approx(Lines(1) * 2 * kClipYScale));
    // Four lines don't fit 150 units at 200 %: smaller, inside.
    Placement big = Place(vis, 2.0, w, Lines(4));
    CHECK(big.k < 2.0);
    CHECK(big.text.b <= vis.b - kMargin + 0.01);
}

TEST_CASE("subtitles: the background box surrounds the text block") {
    Rect r = BackgroundBox(1000, 400, 50, 2, 9.7, 8);
    CHECK(r.l == doctest::Approx(2 + 500 - 202 - 8));
    CHECK(r.r == doctest::Approx(2 + 500 + 202 + 8));
    CHECK(r.t == doctest::Approx(9.7 + kGutter - 8));
    CHECK(r.b == doctest::Approx(9.7 + kGutter + 50 + 8));
    Rect wide = BackgroundBox(600, 900, 50, 2, 9.7, 8);  // text wider than the field: the field's width
    CHECK(wide.w() == doctest::Approx(600 + 16));
}

TEST_CASE("subtitles: the speaker comes from the voice event's last part") {
    CHECK(std::string(SpeakerOf("vo_z1_mq1_dlg04_line01_death")) == "Death");
    CHECK(std::string(SpeakerOf("vo_z1_mq1_dlg04_line02_maker_eld")) == "Eideard");
    CHECK(std::string(SpeakerOf("vo_z1_mq1_pri_death_03")) == "Death");
    CHECK(std::string(SpeakerOf("Vo_Cut_9a_Death_02")) == "Death");
    CHECK(std::string(SpeakerOf("vo_greet_uriel_01_b")) == "Uriel");
    CHECK(std::string(SpeakerOf("vo_low_health_crow_father_02_a")) == "Crowfather");
    CHECK(std::string(SpeakerOf("vo_z2_mq5_dlg06_line04_ostegoth")) == "Ostegoth");
    CHECK(std::string(SpeakerOf("vo_z1_sq5_dlg02_line02_forge_sis")) == "Alya");
    CHECK(std::string(SpeakerOf("vo_warning_uriel_01_ap")) == "Uriel");
    CHECK(std::string(SpeakerOf("Play_vo_z1_mq1_dlg04_line01_death")) == "Death");
    // Someone else's line about Death (Wicked K's when Death dies), unknown speakers, not a voice.
    CHECK(std::string(SpeakerOf("vo_player_death_wicked_killington_03_a")) == "Wicked K");
    CHECK(SpeakerOf("vo_player_death_skeleton_general_03") == nullptr);
    CHECK(SpeakerOf("vo_combat_legion_04") == nullptr);
    CHECK(SpeakerOf("UI_item_select") == nullptr);
    CHECK(SpeakerOf("play_deathgrip") == nullptr);
    CHECK(SpeakerOf("") == nullptr);
    CHECK(IsVoice("vo_greet_uriel_01_b"));
    CHECK_FALSE(IsVoice("Play_Footstep_Stone"));
}

TEST_CASE("subtitles: every speaker part of the game's dialogue lines has a name") {
    struct Case {
        const char* event;
        const char* name;
    };
    // One line event per speaker part after "lineNN_" in scripts.obsp.
    const Case lines[] = {
        {"vo_z1_mq1_dlg13_line01_death", "Death"},
        {"vo_z1_mq3_dlg01_line01_deathbod", "Death"},
        {"vo_z2_mq5_dlg06_line04_ostegoth", "Ostegoth"},
        {"vo_z1_sq5_dlg02_line02_forge_sis", "Alya"},
        {"vo_z1_sq12_dlg01_line02_maker_sha", "Muria"},
        {"vo_z1_sq9_dlg01_line02_maker_you", "Karn"},
        {"vo_z2_sq1_dlg01_line02_chancellor", "Chancellor"},
        {"vo_z3_mq1_dlg09c_line02_uriel", "Uriel"},
        {"vo_z1_mq1_dlg12_line02_maker_war", "Thane"},
        {"vo_z2_mq5_dlg01_line02_crowfather", "Crowfather"},
        {"vo_z1_mq1_dlg04_line02_maker_eld", "Eideard"},
        {"vo_z3_sq3_dlg01_line02_angel_guard", "Nathaniel"},
        {"vo_dlc_90_dlg01_line02_hunter", "Hunter"},
        {"vo_z2_sq6_dlg01_line02_blade_mas", "Draven"},
        {"vo_z1_sq6_dlg01_line02_shattered_con", "Shattered Guardian"},
        {"vo_dlc_60_dlg01_line02_mad_smith", "Mad Smith"},
        {"vo_z3_mq1_dlg08b_line02_archon", "Archon"},
        {"vo_z2_mq3_dlg02b_line03_dead_king", "Dead King"},
        {"vo_z1_sq11_dlg01_line02_crunch", "Blackroot"},
        {"vo_z2_mq3_dlg01_line02_judicator", "Judicator"},
        {"vo_z4_mq2_dlg01_line02_lilith", "Lilith"},
        {"vo_zx_sq1_dlg01_line02_vulgrim", "Vulgrim"},
        {"vo_z3_mqx_dlg40_line02_scribe", "Scribe"},
        {"vo_z1_mq6_dlg01_line02_sleep_war", "Warden"},
        {"vo_dlc_60_dlg08_line01_forge", "Forge"},
        {"vo_z1_sq6_dlg01_line02_sleeping_war", "Warden"},
        {"vo_z2_mq3_dlg01_line02_phariseer", "Phariseer"},
        {"vo_z2_mq1_dlg01_line02_throne_gua", "Throne Guard"},
    };
    for (const Case& c : lines) {
        INFO(c.event);
        const char* who = SpeakerOf(c.event);
        REQUIRE(who != nullptr);
        CHECK(std::string(who) == c.name);
    }
    // The barks and cutscene events of the same characters.
    const Case barks[] = {
        {"vo_pickup_heartstone_youngin_03_a", "Karn"},
        {"vo_combat_maker_warrior_02", "Thane"},
        {"vo_task_incomplete_warrior_01_b", "Thane"},
        {"Vo_Cut_05_Maker_Elder_05", "Eideard"},
        {"vo_greet_elder_01", "Eideard"},
        {"vo_farewell_forge_brother_01", "Valus"},
        {"vo_greet_blade_master_01_a", "Draven"},
        {"vo_greet_sleep_war_01", "Warden"},
        {"vo_cut_07_1_sleeping_warden_04", "Warden"},
        {"vo_attention_throne_guard_1_01_a", "Throne Guard"},
        {"vo_greet_throne_guard_2_02", "Throne Guard"},
        {"vo_greet_shattered_con_01", "Shattered Guardian"},
        {"vo_task_accept_crunch_01", "Blackroot"},
        {"vo_buy_angel_guard_02_b", "Nathaniel"},
        {"vo_welcome_crucible_champion_12", "Kargon"},
        {"vo_combat_samael_03", "Samael"},
        {"vo_summon_judicator_01_a", "Judicator"},
        {"vo_combat_phariseer_02", "Phariseer"},
        {"vo_cut_9a_absalom_01", "Absalom"},
        {"vo_greet_dead_king_01", "Dead King"},
        {"vo_combat_forge_03", "Forge"},
        {"vo_player_maker_02_b", "Thane"},
        {"vo_onsight_wicked_killington_05_a", "Wicked K"},
        {"CR_Killington_VO_TeaTime", "Wicked K"},
        {"CR_kargon_vo_fight_from_start", "Kargon"},
        {"vo_combat_belial_01", "Belial"},
        {"vo_pound_fail_ghorn_01", "Ghorn"},
        {"vo_low_health_ghorn_01", "Ghorn"},
        {"vo_combat_construct_boss_01", "The Guardian"},
        {"vo_combat_cotd_boss_01", "The Wailing Host"},
        {"vo_combat_dragon_01", "Ice Dragon"},
        // Vulgrim's lines named after him at the front (one about Samael is his, not Samael's).
        {"vo_vulgrim_samael_01", "Vulgrim"},
        {"Vo_Vulgrim_Artifact_Return_02", "Vulgrim"},
        {"vo_Vulgrim_Straga", "Vulgrim"},
        // A take number with a letter.
        {"Vo_Cut_03_Death_10a", "Death"},
        {"vo_bag_full_sha", "Muria"},
    };
    for (const Case& c : barks) {
        INFO(c.event);
        const char* who = SpeakerOf(c.event);
        REQUIRE(who != nullptr);
        CHECK(std::string(who) == c.name);
    }
    // Barks two characters share (the Mad Smith's shop, the Hunter's fight): no name. Generic markers: none.
    CHECK(SpeakerOf("vo_buy_maker_warrior_01") == nullptr);
    CHECK(SpeakerOf("vo_no_info_warrior_02_a") == nullptr);
    CHECK(SpeakerOf("vo_combat_absalom_03_a") == nullptr);
    CHECK(SpeakerOf("vo_player_ko_absalom_02_b") == nullptr);
    CHECK(SpeakerOf("VO_Maker_Warrior_Start") == nullptr);
    CHECK(SpeakerOf("VO_Maker_Warrior_End") == nullptr);
    CHECK(SpeakerOf("vo_maker_youngin_stop") == nullptr);
    // Generic enemies' taunts stay unnamed (many creatures share them).
    CHECK(SpeakerOf("vo_combat_undead_rider_01") == nullptr);
    CHECK(SpeakerOf("vo_reaper_form_litch") == nullptr);
    CHECK(SpeakerOf("Quest_Z2_MQ1_Chamberlain_VO_01") == nullptr);
    // The game's text keys for the names it has.
    CHECK(std::string(FindSpeaker("vo_combat_belial_01")->key) == "$Creature.Belial.Name");
    CHECK(std::string(FindSpeaker("vo_z1_mq1_dlg12_line02_maker_war")->key) == "$Character.Thane.Name");
    CHECK(std::string(FindSpeaker("vo_greet_youngin_01")->key) == "$UI.Karn");
    CHECK(FindSpeaker("vo_z1_mq1_dlg04_line02_maker_eld")->key == nullptr);
}

TEST_CASE("subtitles: a bark two characters share is named by the world Death is in") {
    auto name = [](const char* event, const char* world) {
        const Speaker* s = SpeakerIn(event, world);
        return std::string(s && s->name ? s->name : "");
    };
    // Absalom's fight lines: the Hunter's in the Demon Lord Belial DLC, Absalom's in his fight, the Crucible and World.
    for (const char* ev : {"vo_combat_absalom_03_a", "vo_low_health_absalom_02", "vo_player_death_absalom_01_b",
                           "vo_player_ko_absalom_02_b", "vo_reaper_form_absalom_03"}) {
        INFO(ev);
        CHECK(name(ev, "Z5_World") == "Absalom");
        CHECK(name(ev, "Z7_World") == "Absalom");
        CHECK(name(ev, "World") == "Absalom");
        CHECK(name(ev, "DLC3_World") == "Hunter");
        CHECK(name(ev, "dlc3_world") == "Hunter");  // any case
        CHECK(name(ev, "Z2_World") == "");          // neither is there
        CHECK(name(ev, "") == "");                  // world not known
    }
    CHECK(std::string(SpeakerIn("vo_combat_absalom_01", "Z5_World")->key) == "$Boss.Z5_WS_Absolom.Name");
    CHECK(std::string(SpeakerIn("vo_combat_absalom_01", "DLC3_World")->key) == "$Creature.Hunter.Name");
    // Thane's shop lines: the Mad Smith's in the Abyssal Forge DLC.
    CHECK(name("vo_buy_maker_warrior_01", "World") == "Thane");
    CHECK(name("vo_attention_warrior_01_a", "DLC2_World") == "Mad Smith");
    CHECK(name("vo_no_info_warrior_02_a", "Z3_World") == "");
    // Not shared: the world doesn't matter.
    CHECK(name("vo_combat_samael_03", "DLC3_World") == "Samael");
    CHECK(name("vo_dlc_90_dlg01_line02_hunter", "") == "Hunter");
    CHECK(SpeakerIn("UI_item_select", "World") == nullptr);
    // Every shared group's worlds name an entry of the table, and every shared entry has worlds.
    for (auto& w : kSharedWorlds) {
        INFO(w.token);
        REQUIRE(ByToken(w.token) != nullptr);
        CHECK(ByToken(w.token)->name != nullptr);
    }
    for (auto& s : kSpeakers) {
        if (!s.shared) continue;
        INFO(s.token);
        bool any = false;
        for (auto& w : kSharedWorlds) any = any || std::string_view(w.group) == s.shared;
        CHECK(any);
    }
    for (auto& p : kPrefixes) CHECK(ByToken(p.token) != nullptr);
}

TEST_CASE("subtitles: the line's own voice event wins over the markers around it") {
    CHECK(IsLineEvent("vo_z1_mq1_dlg12_line02_maker_war"));
    CHECK(IsLineEvent("vo_z1_mq1_dlg08_line02a_forge_sis"));
    CHECK_FALSE(IsLineEvent("VO_Maker_Warrior_Start"));
    CHECK_FALSE(IsLineEvent("vo_greet_uriel_01_b"));
    CHECK_FALSE(IsLineEvent("vo_lineup_x"));
    // As the game posts them (DS2Fix.log): the previous line's end markers, the line, its start marker, all at once.
    VoiceEvent ev[8] = {
        {"VO_Maker_Warrior_End", 1000, 1},
        {"VO_Maker_Warrior_End", 1000, 2},
        {"vo_z1_mq1_dlg12_line02_maker_war", 1000, 3},
        {"VO_Maker_Warrior_Start", 1000, 4},
    };
    int at = PickVoice(ev, 8, 0, 0);
    REQUIRE(at == 2);
    CHECK(std::string(SpeakerOf(ev[at].name)) == "Thane");
    // Used events don't count again; a newer line event is taken.
    ev[4] = {"VO_Maker_Warrior_End", 5000, 5};
    ev[5] = {"vo_z1_mq1_dlg13_line01_death", 5000, 6};
    ev[6] = {"VO_Maker_Warrior_Start", 5010, 7};
    CHECK(PickVoice(ev, 8, 4, 1000) == 5);
    // Too old (before the window): none. Only markers: the newest.
    CHECK(PickVoice(ev, 8, 4, 6000) == -1);
    CHECK(PickVoice(ev, 8, 6, 1000) == 6);
    // No line event: a known speaker beats a newer marker.
    VoiceEvent barks[3] = {{"vo_greet_uriel_01_b", 100, 1}, {"VO_Uriel_Start", 110, 2}, {}};
    CHECK(PickVoice(barks, 3, 0, 0) == 0);
    // A line event beats a newer bark with a known speaker.
    VoiceEvent mixed[3] = {{"vo_z3_mq1_dlg09c_line02_uriel", 100, 1}, {"vo_ko_death_02", 120, 2}, {}};
    CHECK(PickVoice(mixed, 3, 0, 0) == 0);
    // Two line events: the newest.
    VoiceEvent two[2] = {{"vo_z1_mq1_dlg13_line01_death", 100, 1}, {"vo_z1_mq1_dlg13_line02_maker_war", 120, 2}};
    CHECK(PickVoice(two, 2, 0, 0) == 1);
    VoiceEvent none[1] = {};
    CHECK(PickVoice(none, 1, 0, 0) == -1);
}

TEST_CASE("subtitles: the name goes in front of the first word, inside the line's tags") {
    std::string html = "<p align=\"center\"><font face=\"$MenuFontMedium\" size=\"22\">Hello there.</font></p>";
    std::string out = WithSpeaker(html, "Death", 0xEDE27C);
    CHECK(out == "<p align=\"center\"><font face=\"$MenuFontMedium\" size=\"22\"><font color=\"#EDE27C\">Death:</font> "
                 "Hello there.</font></p>");
    CHECK(WithSpeaker("Plain text", "Uriel", 0xFF0000) == "<font color=\"#FF0000\">Uriel:</font> Plain text");
    CHECK(WithSpeaker(html, "", 0) == html);
    CHECK(WithSpeaker("x", "A<B", 0).find("A&lt;B:") != std::string::npos);
    CHECK(HasSpeaker("Death: Hello", "Death"));
    CHECK_FALSE(HasSpeaker("Deathly quiet", "Death"));
    CHECK_FALSE(HasSpeaker("Hello", ""));
}

TEST_CASE("subtitles: a viewport reaching below the screen counts only its on-screen part (200 %, 2560x1440)") {
    // Session 2026-12-08-4: the subtitle movie's viewport ran from y ~1192 to ~1491 on a 1440 px screen.
    Rect vis = Visible(true, -2, 0, 1284, 150);
    Rect on = OnScreen(vis, 0, 1192, 2560, 299, 2560, 1440);
    CHECK(on.l == doctest::Approx(vis.l));
    CHECK(on.r == doctest::Approx(vis.r));
    CHECK(on.t == doctest::Approx(vis.t));
    CHECK(on.b == doctest::Approx((1440.0 - 1192) * 150 / 299));  // ~124 of 150 stage units are on screen
    for (int lines = 1; lines <= 4; ++lines) {
        CAPTURE(lines);
        double w = FieldWidth(on, 2.0);
        Placement p = Place(on, 2.0, w, Lines(lines));
        Rect px = StageToPixels(p.text, vis, 0, 1192, 2560, 299);
        CHECK(px.b <= 1440.0 + 0.5);  // no line below the screen
    }
    // A viewport inside the screen: unchanged.
    Rect same = OnScreen(vis, 0, 1000, 2560, 299, 2560, 1440);
    CHECK(same.b == doctest::Approx(vis.b));
}

TEST_CASE("subtitles: the dark shade's visible flag is cleared while hidden and given back once the setting is off") {
    // Setting off, never touched: nothing written, whatever the game does with the flag.
    for (uint32_t f : {0u, 1u, 0x13u, 0x12u}) {
        ShadeStep s = Shade(f, false, false);
        CHECK_FALSE(s.write);
        CHECK_FALSE(s.weHid);
    }
    // Setting on: a visible shade is hidden, other flag bits kept.
    ShadeStep on = Shade(0x13u, true, false);
    CHECK(on.write);
    CHECK(on.flags == 0x12u);
    CHECK(on.weHid);
    // Already hidden: nothing to write, the "we hid it" mark stays.
    ShadeStep again = Shade(0x12u, true, true);
    CHECK_FALSE(again.write);
    CHECK(again.weHid);
    // Setting off again: the flag DS2Fix cleared comes back once.
    ShadeStep off = Shade(0x12u, false, true);
    CHECK(off.write);
    CHECK(off.flags == 0x13u);
    CHECK_FALSE(off.weHid);
    CHECK_FALSE(Shade(off.flags, false, off.weHid).write);
    // Hidden by the game itself (never by DS2Fix): left hidden when the setting is off.
    CHECK_FALSE(Shade(0x12u, false, false).write);
}
