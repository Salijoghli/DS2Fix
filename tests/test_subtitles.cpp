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
    // Someone else's line about Death, unknown speakers, not a voice.
    CHECK(SpeakerOf("vo_player_death_wicked_killington_03_a") == nullptr);
    CHECK(SpeakerOf("vo_player_death_skeleton_general_03") == nullptr);
    CHECK(SpeakerOf("vo_z3_mqx_dlg40_line02_scribe") == nullptr);
    CHECK(SpeakerOf("vo_combat_legion_04") == nullptr);
    CHECK(SpeakerOf("UI_item_select") == nullptr);
    CHECK(SpeakerOf("play_deathgrip") == nullptr);
    CHECK(SpeakerOf("") == nullptr);
    CHECK(IsVoice("vo_greet_uriel_01_b"));
    CHECK_FALSE(IsVoice("Play_Footstep_Stone"));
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
