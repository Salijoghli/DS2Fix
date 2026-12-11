#pragma once
// The game build and the features that are off on it (logic and texts: buildchecklogic.h). The Mod Settings page
// greys out the rows of a feature that is off (kRowHint), shows a "Game version" notice row at the top of the General
// tab, the F2 menu a line above its tabs, the title / pause menu a toast once per session, the problem report a line
// in summary.txt.
//
// Test: a flag file DS2Fix_buildtest in the game folder at launch pretends the exe is Steam's publicbeta branch and
// makes memory::Resolve report patterns as missing: the names in the file (whitespace, ',' or ';' separated), or the
// 16 of the publicbeta player report when it lists none; the Steam branch reads as "publicbeta" ("branch=<name>" in the
// file sets another).
#include <cstdint>
#include <string>

#include "buildchecklogic.h"

namespace buildcheck {
// diag::WriteHeader (DllMain): the exe's size and PE time stamp.
void SetExe(uint64_t size, uint32_t stamp);
void LogSimulation();  // after the log header: says the test is on
Build GetBuild();   // DS2Fix_buildtest: PublicBeta
bool Simulated();   // DS2Fix_buildtest is there
// memory::Resolve: whether the test pretends `name` is missing.
bool SimulateMissing(const char* name);
// A feature's Install found it can't work (also when its patterns were found but a lookup inside them failed).
void MarkOff(Feature f);
// Features off now (missing patterns + MarkOff).
Mask Off();
bool NoticeActive();
std::string NoticeText();
std::string ReportText();  // summary.txt's "Game build:" line (with the exe's file version, size, time stamp)
std::string BranchText();  // summary.txt's "Steam branch:" line (from the app manifest; only the branch name)
const SteamBranch& Branch();
// A Mod Settings row of a feature that is off (shown disabled with kRowHint).
bool RowUnavailable(const wchar_t* section, const wchar_t* key);
// Title / pause menu shown: the toast, once per session, if NoticeActive.
void ToastOnce();
// The notice row's action: the notice as a toast.
void ShowNotice();
}  // namespace buildcheck
