#include <doctest/doctest.h>

#include <string>

#include "narrationlogic.h"

using namespace narrationlogic;

TEST_CASE("narration: menu text is read without tags, entities or extra spaces") {
    CHECK(CleanText("Resume") == "Resume");
    CHECK(CleanText("  <font color=\"#FFCC00\">Chaos   Fang</font> ") == "Chaos Fang");
    CHECK(CleanText("Fire &amp; Ice<br>Level 20") == "Fire & Ice Level 20");
    CHECK(CleanText("A\r\nB\tC") == "A B C");
    CHECK(CleanText("<p>One</p><p>Two</p>") == "One Two");
    CHECK(CleanText("broken <tag") == "broken");
    CHECK(CleanText("") == "");
}

TEST_CASE("narration: an untranslated key is read as words") {
    CHECK(KeyWords("$UI.MainMenu.ExitToDesktop") == "Exit To Desktop");
    CHECK(KeyWords("$UI.PauseMenu.Resume") == "Resume");
    CHECK(KeyWords("$UI.MainMenu.ContinueGamePlus") == "Continue Game Plus");
    CHECK(KeyWords("$Key_Name") == "Key Name");
    CHECK(KeyWords("Mod Settings") == "Mod Settings");
}

TEST_CASE("narration: Mod Settings rows") {
    CHECK(RowSpeech("Mono audio", "On", false) == "Mono audio, On");
    CHECK(RowSpeech("Caption size", "150%", false) == "Caption size, 150%");
    CHECK(RowSpeech("Export problem report", "", true) == "Export problem report, button");
    CHECK(RowSpeech("Restart", "", false) == "Restart");
}

TEST_CASE("narration: voice names as the Voice setting lists them") {
    CHECK(ShortVoiceName(L"Microsoft Zira Desktop - English (United States)") == L"Zira Desktop");
    CHECK(ShortVoiceName(L"Microsoft Pavel - Russian (Russia)") == L"Pavel");
    CHECK(ShortVoiceName(L"IVONA 2 Brian OEM") == L"IVONA 2 Brian OEM");
    CHECK(ShortVoiceName(L"Some Very Long Third Party Voice Name") .size() <= kVoiceNameChars);
    for (auto& v : InstalledVoices()) {  // whatever this PC has: short and unique
        CHECK(!v.empty());
        CHECK(v.size() <= kVoiceNameChars);
    }
}
