#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "buildchecklogic.h"
#include "patches.h"

using namespace buildcheck;

namespace {
// The 16 patterns missing on Steam's publicbeta branch (player report 2026-12-11).
const std::vector<std::string> kPublicBetaMissing = {
    "appearance.loadRequest", "arena.spawnStep",        "cheats.creatureApplyDamage", "cheats.inventoryAdd",
    "cheats.itemCreate",      "cheats.objectiveLookup", "cheats.playerClassRef",      "cheats.questLookup",
    "damagenumbers._parent",  "damagenumbers.value",    "gear.classIsAName",          "itemhelp.localize",
    "rename.nameAssign",      "resolution.startup",     "sacrificefire.eventRaise",   "script.callArgs"};
}  // namespace

TEST_CASE("BuildCheck: the exe is classified by size and PE time stamp") {
    CHECK(Classify(kSupportedSize, kSupportedStamp) == Build::Supported);
    CHECK(Classify(kPublicBetaSize, kPublicBetaStamp) == Build::PublicBeta);
    CHECK(Classify(kSupportedSize, kPublicBetaStamp) == Build::Other);
    CHECK(Classify(12345, kSupportedStamp) == Build::Other);
}

TEST_CASE("BuildCheck: every pattern a feature needs is in the patch table") {
    for (auto& f : kFeatures)
        for (const char* n : f.needs) {
            if (!n) break;
            bool found = false;
            for (auto& p : patches::kAll) found |= std::string(p.name) == n;
            CAPTURE(f.name);
            CAPTURE(n);
            CHECK(found);
        }
}

TEST_CASE("BuildCheck: the publicbeta report's missing patterns turn off what its log said") {
    Mask m = FromMissing(kPublicBetaMissing);
    for (Feature f : {Feature::Appearance, Feature::ItemHelp, Feature::Rename, Feature::CutsceneSkip,
                      Feature::GearScroll, Feature::Collectibles, Feature::ScriptAbilities, Feature::Gnomad,
                      Feature::Bloodless, Feature::Arena, Feature::Dust, Feature::StartupResolution}) {
        CAPTURE(static_cast<int>(f));
        CHECK((m & Bit(f)) != 0);
    }
    CHECK(FromMissing({}) == 0);
    CHECK(FromMissing({"damagenumbers._parent", "cheats.playerClassRef"}) == 0);  // fallbacks: nothing off
    CHECK(FromMissing({"script.callArgs"}) == Bit(Feature::Dust));
    CHECK(FromMissing({"gear.classIsAName"}) ==
          (Bit(Feature::CutsceneSkip) | Bit(Feature::GearScroll) | Bit(Feature::Bloodless)));
}

TEST_CASE("BuildCheck: setting rows map to their feature") {
    CHECK(ForSetting(L"Appearance", L"Catalog") == Feature::Appearance);
    CHECK(ForSetting(L"Appearance", L"Primary") == Feature::Appearance);
    CHECK(ForSetting(L"CutsceneSkip", L"ShowPrompt") == Feature::CutsceneSkip);
    CHECK(ForSetting(L"Gear", L"ControllerNext") == Feature::GearScroll);
    CHECK(ForSetting(L"Cheats", L"CollectGnomes") == Feature::Collectibles);
    CHECK_FALSE(ForSetting(L"Cheats", L"GodMode").has_value());
    CHECK_FALSE(ForSetting(L"Graphics", L"Preset").has_value());
    CHECK_FALSE(ForSetting(nullptr, L"x").has_value());
    Mask m = Bit(Feature::Appearance);
    CHECK(RowOff(m, L"Appearance", L"Catalog"));
    CHECK_FALSE(RowOff(m, L"CutsceneSkip", L"Enabled"));
    CHECK_FALSE(RowOff(0, L"Appearance", L"Catalog"));
}

TEST_CASE("BuildCheck: notice, toast and report texts") {
    Mask m = Bit(Feature::Appearance) | Bit(Feature::ItemHelp);
    CHECK(FeatureList(m) == "Appearance, item ability help");
    CHECK(FeatureList(0).empty());
    CHECK_FALSE(NoticeNeeded(Build::Supported, 0));
    CHECK(NoticeNeeded(Build::Supported, m));
    CHECK(NoticeNeeded(Build::Other, 0));

    std::string beta = Notice(Build::PublicBeta, m);
    CHECK(beta.find("\"publicbeta\" beta branch") != std::string::npos);
    CHECK(beta.find("Betas, select None") != std::string::npos);
    CHECK(beta.ends_with("Features off: Appearance, item ability help."));
    std::string other = Notice(Build::Other, m);
    CHECK(other.starts_with("Your game version isn't the one DS2Fix is made for."));
    CHECK(other.find("switch it to None; otherwise Verify integrity of game files") != std::string::npos);
    CHECK(Toast(Build::PublicBeta).find("publicbeta") != std::string::npos);

    CHECK(ReportLine(Build::Supported, "1.0.0.1", kSupportedSize, kSupportedStamp, 0, 0) ==
          "Game build: supported (Steam's default branch; file version 1.0.0.1, 33637376 bytes, PE time stamp "
          "0x56414237)");
    CHECK(ReportLine(Build::PublicBeta, "", kPublicBetaSize, kPublicBetaStamp, m, 16) ==
          "Game build: NOT supported (Steam's publicbeta branch; file version none, 32141312 bytes, PE time stamp "
          "0x564b4fba) -> features off: Appearance, item ability help (16 patterns missing)");
    CHECK(ReportLine(Build::Other, "2.0.0.0", 1, 2, 0, 0) ==
          "Game build: NOT supported (unknown exe; file version 2.0.0.0, 1 bytes, PE time stamp 0x2) -> features off: "
          "none");
}

TEST_CASE("BuildCheck: Wrap breaks at spaces") {
    CHECK(Wrap("aaa bbb ccc", 7) == "aaa bbb\nccc");
    CHECK(Wrap("short", 80) == "short");
    CHECK(Wrap("", 10).empty());
}

TEST_CASE("BuildCheck: Steam branch from the app manifest") {
    const char* beta = R"("AppState"
{
	"appid"		"388410"
	"LauncherPath"		"C:\\Program Files (x86)\\Steam\\steam.exe"
	"buildid"		"123456"
	"LastOwner"		"76561190000000000"
	"InstalledDepots"
	{
		"388411"
		{
			"manifest"		"1"
		}
	}
	"UserConfig"
	{
		"language"		"english"
		"BetaKey"		"publicbeta"
	}
	"MountedConfig"
	{
		"language"		"english"
		"BetaKey"		"publicbeta"
	}
}
)";
    SteamBranch b = ParseManifest(beta);
    CHECK(b.manifest);
    CHECK(b.selected == "publicbeta");
    CHECK(b.mounted == "publicbeta");
    CHECK(b.buildId == "123456");
    CHECK(BranchLine(Build::PublicBeta, b) == "Steam branch: publicbeta (not supported, Steam build id 123456)");
    CHECK(Notice(Build::PublicBeta, Bit(Feature::Dust), b).starts_with("Your game is on Steam's \"publicbeta\" beta"));
    CHECK(Toast(Build::Other, b).find("\"publicbeta\"") != std::string::npos);

    const char* def = R"("AppState" { "buildid" "852291" "UserConfig" { "language" "english" } "MountedConfig" { "language" "english" } })";
    SteamBranch d = ParseManifest(def);
    CHECK(d.manifest);
    CHECK(d.Name().empty());
    CHECK(BranchLine(Build::Supported, d) == "Steam branch: default, Steam build id 852291");
    // The exe says publicbeta although the manifest has no beta: still named.
    CHECK(Notice(Build::PublicBeta, 0, d).find("\"publicbeta\" beta branch") != std::string::npos);
    CHECK(Notice(Build::Other, 0, d).starts_with("Your game version isn't"));

    // Picked but not installed yet; odd characters never leave the manifest.
    SteamBranch p = ParseManifest(R"("AppState" { "UserConfig" { "BetaKey" "my beta/<x>" } "MountedConfig" { } })");
    CHECK(p.selected == "mybetax");
    CHECK(p.Name() == "mybetax");
    CHECK_FALSE(ParseManifest("").manifest);
    CHECK_FALSE(ParseManifest("garbage").manifest);
    CHECK(BranchLine(Build::Other, SteamBranch{}) == "Steam branch: unknown (no Steam app manifest found)");
}
