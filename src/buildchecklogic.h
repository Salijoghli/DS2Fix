#pragma once
// Which game build runs and which DS2Fix features are off because their code locations weren't found (a game exe
// other than the one DS2Fix is made for, e.g. Steam's "publicbeta" branch). Pure logic (unit tested); the runtime part
// is buildcheck.cpp.
//
// A feature is off when one of the patterns it can't work without is missing (kFeatures[].needs: the patches.h names
// its Install refuses to go on without) or when its Install reported itself off (buildcheck::MarkOff: lookups that
// come from inside a found pattern). Features with Mod Settings rows name them (kSettingLinks): those rows are greyed
// out with kRowHint instead of their usual hint.
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <cwchar>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace buildcheck {
// The exe DS2Fix is made for: Steam's default branch (v1.0 Deathinitive Edition).
constexpr uint64_t kSupportedSize = 33637376;
constexpr uint32_t kSupportedStamp = 0x56414237;
// Steam's "publicbeta" branch (Update Test Branch): another exe, 16 patterns missing (player report 2026-12-11).
constexpr uint64_t kPublicBetaSize = 32141312;
constexpr uint32_t kPublicBetaStamp = 0x564b4fba;

enum class Build { Supported, PublicBeta, Other };

inline Build Classify(uint64_t size, uint32_t stamp) {
    if (size == kSupportedSize && stamp == kSupportedStamp) return Build::Supported;
    if (size == kPublicBetaSize && stamp == kPublicBetaStamp) return Build::PublicBeta;
    return Build::Other;
}

enum class Feature : int {
    Appearance,
    ItemHelp,
    Rename,
    CutsceneSkip,
    GearScroll,
    Collectibles,
    ScriptAbilities,
    Gnomad,
    Bloodless,
    Arena,
    Dust,
    StartupResolution,
    Count
};
using Mask = uint32_t;
constexpr Mask Bit(Feature f) { return Mask(1) << static_cast<int>(f); }

struct FeatureInfo {
    Feature id;
    const char* name;            // as the player reads it in the notice ("Features off: ...")
    const char* needs[8];        // patches.h names the feature can't work without (nullptr-terminated)
};

// In the order the notice lists them (what players notice first).
inline constexpr FeatureInfo kFeatures[] = {
    {Feature::Appearance, "Appearance",
     {"appearance.createVisual", "appearance.loadRequest", "cheats.getPlayer", "cheats.inventoryFind"}},
    {Feature::ItemHelp, "item ability help", {"itemhelp.listEntry", "itemhelp.localize"}},
    {Feature::Rename, "weapon renaming",
     {"rename.nameAssign", "rename.itemGetName", "cheats.inventoryFind", "cheats.getPlayer"}},
    {Feature::CutsceneSkip, "cutscene skip",
     {"gear.classIsAName", "cutsceneskip.instanceUpdate", "cutsceneskip.instanceStop"}},
    {Feature::GearScroll, "gear switching (mouse wheel, controller buttons)",
     {"gear.getActiveGear", "gear.getGearByHotKey", "gear.setActiveGear", "gear.canSetActiveGear", "gear.lookup",
      "gear.find", "gear.classIsAName"}},
    {Feature::Collectibles, "the Collect cheats", {"cheats.itemCreate", "cheats.inventoryAdd", "cheats.inventoryFind"}},
    {Feature::ScriptAbilities, "possessed weapon script abilities",
     {"cheats.getPlayer", "cheats.inventoryFind", "cheats.itemCreate", "sacrifice.possessedLevelUp",
      "sacrifice.descCall", "sacrifice.cstrCall", "sacrifice.modifierCreate", "cheats.containerRemove"}},
    {Feature::Gnomad, "the Gnomad scythe fix",
     {"cheats.getPlayer", "cheats.inventoryFind", "cheats.itemCreate", "cheats.inventoryAdd", "cheats.questLookup",
      "cheats.objectiveLookup"}},
    {Feature::Bloodless, "the Bloodless kill fix",
     {"gear.classIsAName", "cheats.getPlayer", "itemhelp.listEntry", "bloodless.killCredit"}},
    {Feature::Arena, "the arena stuck-enemy fix",
     {"itemhelp.listEntry", "cheats.getPlayer", "arena.monsterWarp", "arena.monsterClassRef", "arena.spawnStep"}},
    {Feature::Dust, "the Dust fix", {"script.externalA", "script.callArgs"}},
    {Feature::StartupResolution, "starting at your resolution", {"resolution.startup"}},
};
static_assert(std::size(kFeatures) == static_cast<size_t>(Feature::Count));

// Mod Settings rows of a feature: every key of `section` that starts with `keyPrefix` (nullptr = the whole section).
struct SettingLink {
    const wchar_t* section;
    const wchar_t* keyPrefix;
    Feature feature;
};
inline constexpr SettingLink kSettingLinks[] = {
    {L"Appearance", nullptr, Feature::Appearance},
    {L"LookSets", nullptr, Feature::Appearance},
    {L"CutsceneSkip", nullptr, Feature::CutsceneSkip},
    {L"Gear", L"Controller", Feature::GearScroll},
    {L"Cheats", L"Collect", Feature::Collectibles},
};

// The greyed-out row's hint (the Mod Settings tooltip adds a full stop).
constexpr const char* kRowHint = "Not available in this game version";

// Features off because of the missing patterns.
inline Mask FromMissing(const std::vector<std::string>& missing) {
    Mask m = 0;
    for (auto& f : kFeatures)
        for (const char* const* n = f.needs; n < f.needs + std::size(f.needs) && *n; ++n)
            for (auto& x : missing)
                if (x == *n) m |= Bit(f.id);
    return m;
}

// The feature a setting row belongs to, if any.
inline std::optional<Feature> ForSetting(const wchar_t* section, const wchar_t* key) {
    if (!section || !key) return std::nullopt;
    for (auto& l : kSettingLinks) {
        if (std::wcscmp(section, l.section) != 0) continue;
        if (!l.keyPrefix || std::wcsncmp(key, l.keyPrefix, std::wcslen(l.keyPrefix)) == 0) return l.feature;
    }
    return std::nullopt;
}

inline bool RowOff(Mask off, const wchar_t* section, const wchar_t* key) {
    auto f = ForSetting(section, key);
    return f && (off & Bit(*f));
}

// "Appearance, item ability help, ..." (kFeatures order); empty for none.
inline std::string FeatureList(Mask off) {
    std::string s;
    for (auto& f : kFeatures)
        if (off & Bit(f.id)) s += (s.empty() ? "" : ", ") + std::string(f.name);
    return s;
}

// Whether the player should be told: another exe, or any feature off.
inline bool NoticeNeeded(Build b, Mask off) { return b != Build::Supported || off != 0; }

// ---- Steam's branch, from <library>\steamapps\appmanifest_388410.acf (a Valve KeyValues text file). A beta branch adds
// "BetaKey" "<name>" to the "UserConfig" block (the branch picked in Properties > Betas) and to "MountedConfig" (the
// branch whose files are installed); without the key the default branch is selected.
struct SteamBranch {
    bool manifest = false;  // the app manifest was found and read
    std::string selected;   // UserConfig BetaKey ("" = default)
    std::string mounted;    // MountedConfig BetaKey ("" = default)
    std::string buildId;    // "buildid"
    // The branch the files come from: the mounted one, else the selected one.
    const std::string& Name() const { return mounted.empty() ? selected : mounted; }
};

// A branch or build id as it may be shown: letters, digits, '.', '_', '-' only, at most 40 characters (anything else
// is dropped: nothing but the branch name leaves the manifest).
inline std::string SafeToken(std::string_view v) {
    std::string out;
    for (char c : v)
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
            c == '-')
            if (out.size() < 40) out += c;
    return out;
}

namespace detail {
// The quoted tokens and braces of a KeyValues text, in order ("{" / "}" as tokens of their own).
inline std::vector<std::string> VdfTokens(std::string_view t) {
    std::vector<std::string> out;
    for (size_t i = 0; i < t.size(); ++i) {
        char c = t[i];
        if (c == '{' || c == '}') {
            out.emplace_back(1, c);
        } else if (c == '"') {
            std::string v;
            for (++i; i < t.size() && t[i] != '"'; ++i) {
                if (t[i] == '\\' && i + 1 < t.size()) ++i;
                v += t[i];
            }
            out.push_back(std::move(v));
        } else if (c == '/' && i + 1 < t.size() && t[i + 1] == '/') {
            while (i < t.size() && t[i] != '\n') ++i;
        }
    }
    return out;
}
inline bool IEq(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if ((a[i] | 0x20) != (b[i] | 0x20)) return false;
    return true;
}
}  // namespace detail

inline SteamBranch ParseManifest(std::string_view acf) {
    SteamBranch b;
    auto tok = detail::VdfTokens(acf);
    if (tok.size() < 2 || !detail::IEq(tok[0], "AppState")) return b;
    b.manifest = true;
    // Walk with a path of block names: AppState / UserConfig / BetaKey etc.
    std::vector<std::string> path;
    for (size_t i = 0; i < tok.size(); ++i) {
        if (tok[i] == "}") {
            if (!path.empty()) path.pop_back();
            continue;
        }
        if (i + 1 < tok.size() && tok[i + 1] == "{") {
            path.push_back(tok[i]);
            ++i;
            continue;
        }
        if (i + 1 >= tok.size()) break;
        const std::string &key = tok[i], &val = tok[i + 1];
        ++i;
        if (path.size() == 1 && detail::IEq(key, "buildid")) b.buildId = SafeToken(val);
        if (path.size() == 2 && detail::IEq(key, "BetaKey")) {
            if (detail::IEq(path[1], "UserConfig")) b.selected = SafeToken(val);
            if (detail::IEq(path[1], "MountedConfig")) b.mounted = SafeToken(val);
        }
    }
    return b;
}

// The beta branch to name in the texts: the manifest's, else "publicbeta" when the exe is the publicbeta one.
inline std::string BranchToName(Build b, const SteamBranch& br) {
    if (!br.Name().empty()) return br.Name();
    return b == Build::PublicBeta ? "publicbeta" : "";
}

// summary.txt: "Steam branch: publicbeta (not supported)" / "default" / unknown.
inline std::string BranchLine(Build b, const SteamBranch& br) {
    if (!br.manifest) return "Steam branch: unknown (no Steam app manifest found)";
    std::string build = br.buildId.empty() ? "" : ", Steam build id " + br.buildId;
    if (br.Name().empty()) return "Steam branch: default" + build;
    std::string s = "Steam branch: " + br.Name() + " (not supported";
    if (!br.selected.empty() && !br.mounted.empty() && br.selected != br.mounted)
        s += "; selected " + br.selected + ", installed " + br.mounted;
    return s + build + ")" + (b == Build::Supported ? " - its exe is the supported one" : "");
}

// The notice (Mod Settings row tooltip, F2 menu). Plain, no blame; says how to get the right version back.
inline std::string Notice(Build b, Mask off, const SteamBranch& br = {}) {
    std::string branch = BranchToName(b, br);
    std::string s =
        !branch.empty()
            ? "Your game is on Steam's \"" + branch +
                  "\" beta branch, not the version DS2Fix is made for. Switch it back: in Steam, Darksiders II "
                  "Deathinitive Edition > Properties > Betas, select None."
            : "Your game version isn't the one DS2Fix is made for. If a Steam beta branch is selected (Properties > "
              "Betas, e.g. \"publicbeta\"), switch it to None; otherwise Verify integrity of game files.";
    std::string list = FeatureList(off);
    s += list.empty() ? " All DS2Fix features found their game code." : " Features off: " + list + ".";
    return s;
}

// The short toast once per session.
inline std::string Toast(Build b, const SteamBranch& br = {}) {
    std::string branch = BranchToName(b, br);
    return std::string("DS2Fix: ") +
           (!branch.empty() ? "Steam's \"" + branch + "\" beta branch isn't the game version DS2Fix is made for"
                            : std::string("your game version isn't the one DS2Fix is made for")) +
           "; some features are off.\nSee Mod Settings > General > Game version.";
}

// Breaks `text` into lines of at most `width` characters at spaces (the toast box doesn't wrap).
inline std::string Wrap(std::string_view text, size_t width) {
    std::string out, line;
    size_t i = 0;
    while (i < text.size()) {
        size_t j = text.find(' ', i);
        if (j == std::string_view::npos) j = text.size();
        std::string_view word = text.substr(i, j - i);
        if (!line.empty() && line.size() + 1 + word.size() > width) {
            out += line + "\n";
            line.clear();
        }
        line += (line.empty() ? "" : " ") + std::string(word);
        i = j + 1;
    }
    return out + line;
}

// summary.txt's line near the top. `fileVersion`: the exe's file version ("" = none).
inline std::string ReportLine(Build b, std::string_view fileVersion, uint64_t size, uint32_t stamp, Mask off,
                              size_t missingPatterns) {
    char id[96];
    std::snprintf(id, sizeof id, "file version %s, %llu bytes, PE time stamp 0x%x",
                  fileVersion.empty() ? "none" : std::string(fileVersion).c_str(),
                  static_cast<unsigned long long>(size), stamp);
    std::string what = b == Build::Supported    ? "supported (Steam's default branch"
                       : b == Build::PublicBeta ? "NOT supported (Steam's publicbeta branch"
                                                : "NOT supported (unknown exe";
    what += std::string("; ") + id + ")";
    if (b == Build::Supported && !off) return "Game build: " + what;
    std::string list = FeatureList(off);
    return "Game build: " + what + " -> features off: " + (list.empty() ? "none" : list) +
           (missingPatterns ? " (" + std::to_string(missingPatterns) + " patterns missing)" : "");
}
}  // namespace buildcheck
