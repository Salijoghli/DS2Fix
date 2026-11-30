#pragma once
#include <cstdint>

namespace fixes::hud {
void Install();
void Reload();  // re-read settings (menu)
// Camera editor: -1 = the HUD follows [HUD] HideAll and the toggle key again, 1 = hidden, 0 = shown, whatever those
// say (the toggle key is ignored meanwhile). Applied at the next HUD update. Any thread.
void SetEditorOverride(int mode);
// DS2Fix holds the game's "hide UI" flag (HideAll, the toggle key or the camera editor), as of the last HUD update.
bool HiddenNow();
// Movie root of the top-right active gear display (HudActiveGear), as of the last HUD update; game thread.
// nullptr while the HUD is not updating (out of the world, loading, menus that replace the HUD) or once that movie
// was released, so non-null also means "the gameplay HUD is up".
void* ActiveGearRoot();
// fn(root) runs whenever a UI control draws its Scaleform movie (MovieImpl::SetViewport, every frame for every
// visible control), with that movie's AS2 root, before the movie is drawn. Up to 8. Runs on whatever thread draws:
// listeners check the thread themselves.
void AddDrawListener(void (*fn)(void* root));
// fn(hud, movie) runs on the game thread at the end of every HUD update, with the HUD control and the main HUD
// movie (hudcanvas, a GFx::MovieImpl; nullptr if not found). Both are alive for the duration of the call. Up to 4.
void AddUpdateListener(void (*fn)(void* hud, void* movie));

// HUD layout presets (hudpresetlogic.h): X / Y / Scale per part (rows in hudpresets::kPartKeys order) of preset
// `level` on the current screen, from where the game last drew each part (measured on the game thread about once a
// second while the gameplay HUD is up). False until the parts were measured once since the game started (Health and
// the gear icon at least); a part that could not be measured keeps its current values. Any thread.
bool PresetLayout(int level, float (*out)[3]);

// For the hudtest probe: each movable part's visible content on screen as last measured (pixels), and the parts that
// follow the gear icon (ammo pips, Soul Splitter prompt). RequestMeasure: measure at the next HUD update.
struct MeasuredRect {
    const char* name = "";
    bool valid = false;    // measured
    bool visible = false;  // the clip's _visible
    double l = 0, t = 0, r = 0, b = 0;      // as drawn now
    double dl = 0, dt = 0, dr = 0, db = 0;  // where the game puts it (no DS2Fix move); movable parts only
    double px = 0, py = 0, unit = 0;        // scale origin and pixels per HUD unit (movable parts)
    float x = 0, y = 0, scale = 100;        // the [HUDLayout] values in effect when measured (movable parts)
};
constexpr int kMeasuredRects = 8;  // 6 movable parts, then ammo pips and Soul Splitter prompt
// Copies the last measurement; false if there is none. `frame`: framelimiter frame it was taken at.
bool Measured(MeasuredRect (&out)[kMeasuredRects], int& screenW, int& screenH, uint64_t& frame);
void RequestMeasure();

// [HUD] AlwaysShow*: parts the game fades out when nothing happens, kept on screen in gameplay.
enum AlwaysPart { kAlwaysHealth, kAlwaysPotions, kAlwaysGilt, kAlwaysParts };
// For the hudalwaystest probe: each part's clip as of the last HUD update.
struct AlwaysShowPart {
    bool found = false;    // clip read
    bool visible = false;  // _visible
    double alpha = 0;      // _alpha, 0-100
    int state = -1;        // health: bar state (0 off, 1 fading on, 2 on, 3 fading off); potions: gearStayAlive;
                           // gilt: the movie's currentState (DSConst)
    int extra = -1;        // potions: forceGearHide (the game hides them); gilt: forceShow
};
struct AlwaysShowSample {
    uint64_t frame = 0;   // framelimiter frame of the sample (0 = none yet)
    bool gate = false;    // always-show could act (gameplay, HUD not hidden)
    int gearForced = 0;   // potion slot updates given the "show" reason so far
    int giltId = 0;           // Hud's HudSoulsID
    uintptr_t giltVtbl = 0;   // vtable of the control with that id (as in the exe, 0x14...; 0 = no control)
    AlwaysShowPart parts[kAlwaysParts];
};
void SetAlwaysShowSampling(bool on);           // sample after every HUD update while on; any thread
bool AlwaysShowLast(AlwaysShowSample& out);    // last sample; false if none; any thread
}
