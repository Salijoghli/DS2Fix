#pragma once
// Title screen logic with no Windows or game dependencies (unit-tested in tests/test_title.cpp): which title screen a
// movie is, and the skip-title steps (fixes/title.cpp). Times are seconds on any one clock.
#include <string>

namespace titlelogic {

// ---- The title movies

enum class Screen { None, PressAnyKey, SaveList, AutosavePopup, MainMenu };

// Which title screen a movie is, from its _root._url decoded and in lower case (textscroll::UrlKey): its file name
// without folder and extension: startmenu, startmenu_gamedata / dlc_startmenu_gamedata, autosavenotification,
// mainmenu / dlc_mainmenu.
inline Screen ScreenOfUrl(const std::string& url) {
    size_t from = url.find_last_of("/\\:");
    std::string name = url.substr(from == std::string::npos ? 0 : from + 1);
    size_t cut = name.find_first_of(".?#");
    if (cut != std::string::npos) name.resize(cut);
    if (name.rfind("dlc_", 0) == 0) name.erase(0, 4);
    if (name == "startmenu") return Screen::PressAnyKey;
    if (name == "startmenu_gamedata") return Screen::SaveList;
    if (name == "autosavenotification") return Screen::AutosavePopup;
    if (name == "mainmenu") return Screen::MainMenu;
    return Screen::None;
}

// ---- Skip title ([IntroVideos] SkipTitle)

// A save list row (StartMenu_GameData's data provider item) as the movie sees it.
struct SaveRow {
    bool exists = false;  // the list has a row at that index
    bool empty = false, corrupted = false, recovered = false, dlcRestricted = false, downloadRestricted = false;
};

// Why the row can't be continued straight away ("" = it can): the other kinds open the game's own popups or a new
// game, which is the player's choice to make.
inline std::string RowProblem(const SaveRow& r) {
    if (!r.exists) return "no such row in the save list";
    if (r.empty) return "the slot is empty";
    if (r.corrupted) return "the save is damaged";
    if (r.recovered) return "the save was recovered (the game asks first)";
    if (r.dlcRestricted || r.downloadRestricted) return "the save needs content that is not installed";
    return "";
}
inline bool Continuable(const SaveRow& r) { return RowProblem(r).empty(); }

// The main menu's first row continues the loaded save (Continue / Continue New Game Plus).
inline bool IsContinueAction(const std::string& action) {
    return action == "continuegame" || action == "continuegameplus";
}

// The steps DS2Fix takes for the player, in order.
enum class Skip { Off, Armed, KeySent, Picked, ContinueSent, Done, Stopped };

inline const char* SkipName(Skip s) {
    switch (s) {
        case Skip::Off: return "off";
        case Skip::Armed: return "waiting for the press-any-key screen";
        case Skip::KeySent: return "key sent, waiting for the save list";
        case Skip::Picked: return "save picked, waiting for the main menu";
        case Skip::ContinueSent: return "Continue chosen, waiting for gameplay";
        case Skip::Done: return "in gameplay";
        case Skip::Stopped: return "stopped";
    }
    return "?";
}

// Shift or Esc held while the game starts: the normal title. Only before DS2Fix acted, and until gameplay (a key
// held later stops the remaining steps, the player takes over).
inline bool SkipCancels(Skip s, bool shift, bool esc) {
    return (shift || esc) && (s == Skip::Armed || s == Skip::KeySent || s == Skip::Picked);
}

// A step waits at most this long for the next screen before DS2Fix stops and leaves the title to the player.
constexpr double kSkipStepTimeout = 90;
// At the press-any-key screen: wait this long for the save manager to list a save in the active slot before pressing
// anyway (the saves may only be read after the key; the save list's row decides then).
constexpr double kSkipSaveWait = 1.5;

}  // namespace titlelogic
