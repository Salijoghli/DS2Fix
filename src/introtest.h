#pragma once
// Startup probe: what is on screen from launch to the Start Game screen and when each startup phase happens
// (fixes/introvideos.cpp: logo skip and the black frames while it runs).
// Inactive unless the flag file DS2Fix_introtest exists at launch (contents optional: "secs=<n>", how long it keeps
// watching after the last logo finished, default 12). The file is deleted when read. From DllMain on it logs, with
// t = seconds since the process started:
//   "IntroTest: present <n> t <t> game rgb <r>,<g>,<b> peak <p> lit <l>% shown <game|black>[ logo phase]"
//     the game's picture at every Present, read back before DS2Fix's overlay (and before the black fill while logos
//     are skipped): back buffer -> 320x180 (linear) -> system memory; rgb = average 0-255, peak = brightest of 8x8
//     cells' average luma (a small logo on black), lit = pixels with luma > 32. Every Present of the logo phase is
//     logged; elsewhere a run of the same picture is one line ("same picture x<k>") until it changes, an event
//     happens or 2 s pass.
//   "IntroTest: video open|finish|first draw <name> t <t>" (every Bink video; finish = a skipped logo), "reset",
//   "window <x>,<y> <w>x<h> client <w>x<h> foreground <0|1> iconic <0|1>" on a change, "loading <0|1>", "menu window
//   '<name>'", "PHASE <name> t <t>" (first present, first logo, logos done, loading screen, Start Game screen = the
//   title map loaded and waiting for a key, title = the save list after that key).
//   "IntroTest: RESULT PASS|FAIL Start Game screen at <t> s; logos <n> (first opened at <t>, hooks in before it:
//   yes|no); logo phase <k> presents, <j> showed a lit picture, logo frames drawn <d>; picture changes <c>; resets
//   <r>; window changes <w>". Logo phase = first logo open to 0.3 s after the last one finished. FAIL: a lit picture
//   (peak > 24) shown in the logo phase, a logo frame drawn, or no logo seen.
// Note: LoadTimes' "startup ... to the title screen" includes the time the Start Game screen waits for a key.
// Run: create an empty DS2Fix_introtest in the game folder, start the game and leave it ~15 s (no key needed), quit;
// read the IntroTest lines in DS2Fix.log. With F2 > Testing "Intro: black while logos are skipped" off ([Debug]
// IntroBlackout = 0) the same run shows the game's own frames between the skipped logos.
#include <string>

struct IDirect3DDevice9;

namespace introtest {
// From DllMain (introvideos::InstallEarly). Zero cost without the flag file.
void InstallEarly(const std::wstring& gameDir);
bool On();
// From introvideos' hooks.
void NoteOpen(void* bink, const char* name, bool logo);
void NoteFinish(void* bink);  // a skipped logo sent down the player's finish path
void NoteDraw(void* bink);    // a video frame about to be drawn (not logos: they never get there)
void NoteHooksIn();
// Present listener (introvideos): `black` = DS2Fix fills this frame black.
void OnPresent(IDirect3DDevice9* device, bool black);
void OnBeforeReset();
}  // namespace introtest
