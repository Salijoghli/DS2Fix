#pragma once
#include <vector>
#include <cstdint>
#include <source_location>

namespace fixes::hud {
void Install();
void Reload();  // re-read settings (menu)
// The preset just changed to Custom from one that has the minimap in the corner of a wide screen: the MinimapX that keeps
// it there (else 0). Once per change; the settings write it.
float TakeMinimapCorner();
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
void AddDrawListener(void (*fn)(void* root), std::source_location at = std::source_location::current());
// Inside a draw listener: the viewport (pixels) the movie is about to be drawn into, on a bufferWidth x bufferHeight
// screen. False outside a listener call.
bool DrawViewport(int& left, int& top, int& width, int& height, int& bufferWidth, int& bufferHeight);
// Dev toolkit: the Scaleform movies (any, not only the HUD's) given a viewport in the last `frames` frames, with their
// root and that viewport. Game thread. Only movies that still exist (one is dropped from the list as the game destroys
// it); don't keep them past the current frame. MoviesForgotten: how many were dropped that way (the `movies` command).
struct MovieSeen {
    void* movie = nullptr;
    void* root = nullptr;
    int l = 0, t = 0, w = 0, h = 0;
};
std::vector<MovieSeen> RecentMovies(int frames);
unsigned MoviesForgotten();
// For the statsbartest probe: the character menu's copy of the health movie (menuhealthlogic.h) as last drawn: the
// viewport the game gave it and the one used. False if none was drawn since the start. Game thread.
struct MenuHealthSeen {
    void* movie = nullptr;
    uint64_t frame = 0;
    int gameL = 0, gameT = 0, gameW = 0, gameH = 0;
    int l = 0, t = 0, w = 0, h = 0;
    int bufferW = 0, bufferH = 0;
};
bool MenuHealth(MenuHealthSeen& out);
// fn(hud, movie) runs on the game thread at the end of every HUD update, with the HUD control and the main HUD
// movie (hudcanvas, a GFx::MovieImpl; nullptr if not found). Both are alive for the duration of the call. Up to 8.
void AddUpdateListener(void (*fn)(void* hud, void* movie), std::source_location at = std::source_location::current());
// A hudcanvas clip's MovieClip.getBounds(_root) (stage units), e.g. "_root.hudminimap", for a movie an update
// listener got. Game thread.
bool ClipStageBounds(void* movie, const char* clip, double& l, double& t, double& r, double& b);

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
    double dl = 0, dt = 0, dr = 0, db = 0;  // where the game puts it (no DS2Fix move); movable parts and the
                                            // pips, prompt, combo counter, minimap (0 = not known)
    double px = 0, py = 0, unit = 0;        // scale anchor (hudpresets::ScaleAnchor of d*) and pixels per HUD unit
    float x = 0, y = 0, scale = 100;        // the [HUDLayout] values in effect when measured (movable parts)
    bool mirrored = false;  // placed as the mirror image of d* (HealthSide = Right: hudpresets::PlaceSide)
    double artC = 0;        // the gear icon only: its art's centre x where the game puts it (pixels; 0 = not measured).
                            // The pips and the overheat meter are placed beside the art, not the movie's lopsided content.
};
// 6 movable parts, then ammo pips, Soul Splitter prompt (its text), and the two pieces of Souls on their own: the gilt
// counter and the gem / Boatman coin counter (Souls = both; they move and scale as one row), the health medallion as
// drawn (inside Health; for the screenshot comparison of both sides), the combo counter (follows the health bars) and
// the minimap, the health / wrath / XP bars inside the health part (HealthControl_mc.HealthBar_mc +
// wrathBar_mc, with d*: the bottom corners dock the potion slots and the gilt row to them) and the gun overheat meter
// (follows the gear icon).
constexpr int kMeasuredRects = 15;
constexpr int kAmmoRect = 6, kPromptRect = 7, kGiltRect = 8, kBoatmanRect = 9, kMedallionRect = 10, kComboRect = 11,
              kMinimapRect = 12, kBarsRect = 13, kOverheatRect = 14;
// Copies the last measurement; false if there is none. `frame`: framelimiter frame it was taken at.
bool Measured(MeasuredRect (&out)[kMeasuredRects], int& screenW, int& screenH, uint64_t& frame);
void RequestMeasure();

// For the hudtest probe (first frames after a world entry or a screen change, hudstartlogic.h): every draw of the HUD
// movies the layout handles: the six parts' own movies (0-5, kPartKeys order; only Health 0, Gear 2 and Souls 5 have
// one), the hudcanvas movie (kTraceMain: potions, boss health, prompts, pips, minimap) and the gem counter (kTraceGem).
// left..height: where the layout puts it; def*: the game's viewport; held: drawn off screen instead (layout not known).
// fn runs on the drawing thread inside the draw; nullptr stops it.
struct DrawTrace {
    uint64_t frame;
    int movie;
    bool held;
    int left, top, width, height;
    int defLeft, defTop, defWidth, defHeight;
    int bufferWidth, bufferHeight;
    unsigned long thread;
};
// How far (pixels) the potion slots and combo counter are from their 16:9 distance to the health bars on this screen
// (hudpresets::HealthDrift; hudtest).
double HealthDrift(int w, int h);
constexpr int kTraceMain = 6, kTraceGem = 7;
void SetDrawTrace(void (*fn)(const DrawTrace&));
// The last HUD update wants the HUD held off screen (game thread).
bool HoldWanted();
// The Soul Splitter prompt is to be hidden now: its setting, the gear icon's or the whole HUD (game thread).
bool SplitterPromptHidden();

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
// hudtest showall: every HUD part forced on screen at once (health bars, potions, gilt and gem counters, boss health
// bar, ammo pips and overheat meter, Soul Splitter prompt, combo count, button prompts); off puts it back. Any thread.
void SetShowAll(bool on);
// The CPU probe's `hudab=`: the draw listeners that use probeskip::MissCache (subtitles, dialogexit) read on every
// draw again (the old way), to compare. Any thread.
void SetTestNoProbeSkip(bool on);
bool TestNoProbeSkip();
void SetAlwaysShowSampling(bool on);           // sample after every HUD update while on; any thread
bool AlwaysShowLast(AlwaysShowSample& out);    // last sample; false if none; any thread
}
