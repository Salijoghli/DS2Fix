#pragma once
// Dev toolkit (development / testing only; the F2 Dev tab, src/menu/devmenu.cpp, and the flag file DS2Fix_devtest).
// Sets up a place, a scene or a player state without needing a save that has it. Every action is a text command,
// queued from any thread and run in order on the game thread while the gameplay HUD is up; each one is logged
// ("Dev: ..."). See devtools.cpp for the game calls.
//
// Commands (one per line; names are matched without case):
//   goto=<region>[/<waypoint>]   travel with the game's own fast travel (TeleportHelper.warpToMap) to a level region
//                                (src/devplaces_list.h), arriving at its spawn waypoint or at <waypoint>
//   goto=<region>/<x>,<y>,<z>    the same, then Death is put at that position
//   fasttravel=<map icon>        a fast travel point of the world map, exactly as the map passes it
//   travel=<World>/<region>/<spawn>/<loadregion>   raw warpToMap arguments
//   pos=<x>,<y>,<z>              put Death there now (setPosition, as script Actor.setPosition)
//   walk=<x>,<y>,<z>[/<seconds>] move Death there in a straight line, a small step every frame (default 1.5 s), so a
//                                trigger region on the way sees him come in (a pos= jump into Z4_LD_08's boss intro
//                                trigger didn't start it)
//   mapcursor                    travel to the waypoint nearest the world map's centre (cursor) in Death's world
//   savepos=<name> / loadpos=<name> / placepos=<name>   named positions (DS2Fix_devpositions.txt): loadpos travels to
//                                the nearest region first, placepos only moves Death
//   scene=<name>                 play a scene (cinematic object) through its CinematicComponent, as a CinematicModule
//                                does; the level script's follow-up of that module does not run
//   event=<object>/<event>       WorldObject::executeEvent on an object of Death's world (the objects' scripts and
//                                their VisScript listeners run)
//   objpos=<object>/<x>,<y>,<z>  test only: the game's setPosition on an object of Death's world
//   flag=<level>/<flag>=<value>  set a save flag (SaveDataModule); flag=<level>/<flag> reads it
//   objective=<quest>/<objective>=<locked|active|done|complete>   (complete = quantity, as quest scripts count);
//                                objective=<quest>/<objective> reads it; quest=<quest> reads the quest's status
//   give=<item class>[*<n>]      e.g. give=gear_ghosthook/death_ghosthook
//   equip=<item class>           test only: equip that item (its equipExclusive), given first if not held, e.g.
//                                equip=weapons/weapon_hammer_hell_maul (a heavy secondary for air slams)
//   gear=<deathgrip|voidwalker|redemption|interdiction|soulsplitter|all>
//   level=<n> / xp=<n> / heal / god=<0|1>
//   script=<Object>.<function>(<arg>, ...)   a global script object's function, as the movies call them ("#n" = number, "#true" / "#false"); "called" is logged for an unknown object too
//   boss=<name>[/skip]           start a boss fight the way its level script does (src/devplaces_list.h kBosses; name =
//                                key, a key's start or part of the label): sets the save flags the start checks and
//                                the ones the boss's death set, travels to the fight's region with Death at a spot
//                                outside its trigger, then walks him into the trigger (walk=) / fires the object's event /
//                                waits for the region's load to spawn it; with no boss after a while, calls the level
//                                script's next external call (visScriptCall). Done at "boss registered: <name>" (the
//                                boss manager has a new live boss). /skip skips the scenes DS2Fix may skip on the way.
//                                boss=list lists them. Objectives the start checks are logged, not changed.
//   shop=open                    Vulgrim's shop, anywhere (the merchant camera and his stock; an in-game check)
//   wait=<seconds>               gameplay seconds before the next command
//   set=<Section>/<Key>=<value>  a DS2Fix setting (DS2Fix.ini section and key), applied live through the settings
//                                registry like F2 / Mod Settings, in memory only: DS2Fix.ini is not written, the value
//                                lasts until the game closes (or the player changes it in a menu). set=<Section>/<Key>
//                                reads it; for a button (Action) it runs it. Not game state: no save guard.
//   hudget=<path>                read a number of the hudcanvas movie, e.g. hudget=_root.wrathmenu._visible
//   hudcall=<path>(<arg>, ...)   call a function of the hudcanvas movie, e.g. hudcall=_root.wrathmenu.gotoAndStop(on)
//                                (numbers pass as numbers, the rest as strings). UI only: no save guard.
//   res=<w>x<h>                  the Video Resolution, live like the options slider, not saved (resolution.cpp); also in menus and on
//                                the title
//   moviecall=<swf>|<path>(<arg>, ...)   call a function of a drawn movie (e.g. moviecall=movelist|_root.x())
//   movies                       log every Scaleform movie drawn lately: its SWF (_root._url) and viewport
//                                (movies / movieget / movieset / moviecall also run in menus, the pause menu and
//                                conversations: a DS2Fix_devcmd of only these is run from the frame tick there)
//   movieget=<swf>|<path>        read a number / string of a drawn movie whose SWF name contains <swf>
//   movieset=<swf>|<path>=<n>    set a number there (e.g. movieset=npcdialog|_root.m_PageMC._alpha=0). UI only.
//   saves=allow                  switch the save guard off again (menu only; logged)
//   report=prompt                Mod Settings' Export problem report: the note prompt, then the export (diag.h)
//   polejump=<AB>                the F2 Testing switches "Pole jump: stick away + Jump jumps" (A) and "Jump alone jumps off" (B), 0/1 each, /<ms>: the stick may leave rest that long before Jump (A; default 0 = the press frame)
//   animwindow=0|1               the F2 Testing switch "Moves: windows crossed in one frame count" (and its counts)
//   envvolume=<0|1>              the F2 Testing switch "Shadows: ambient volume around the camera" (darkening checks)
//   possframe=<0|1>              the F2 Testing switch "Inventory: possessed frames in red" (runs in menus too)
//   possct=<rm>,<gm>,<bm>[,<ro>,<go>,<bo>]  the possessed tile frame's colour transform, live (empty: built-in; menus too)
//   transfix=<0|1>               test only: the hold of the menu transition call (#17) and its counts
//   climbsim=<fps>               test only: the climb / move stuck checks as they weigh at that frame rate (0 = off)
//   sw=<name>=<0|1>              test only: the middle-click split's stop first (splitstill, on by default), "Captions: log sound event
//                                names" (captionlog); and always-on fixes off for comparisons:
//                                climbfix, movefix, railoffset, splitcam, constructaim, tpslash (lock-on target first),
//                                shortpresses (short-press latch), dust, liftride (lift camera ride), enemywins (Deathgrip enemy targets win over Soul
//                                Splitter), splitgrip ("Split: Deathgrip target wins"), aimscale (aim target name at lock-on size), sacwarn (question before a
//                                legendary is sacrificed), cubeless ("Shadows: ambient volumes without cube
//                                maps"), volbox (the volume round the camera as its box, on by default), portalclip (0: the
//                                zone behind a doorway in view is
//                                combined with the whole frustum, not the one narrowed to the doorway; diagnosis only)
//   envlog=<n>                   test only: log, whenever they change between frames, the ambient volumes drawn (centre,
//                                size, camera), the zones combined in the view update and the objects it adds to the
//                                view (box); n lines at most each, 0 = off
//   face=<x>,<y>,<z>             test only: turn Death toward that point (e.g. a crystal switch before an attack)
//   cutlate=<0|1>                test only: scene skips without the delay run or hold, so a script step timed after the
//                                skip still comes (Samael's intro walk; checks the control-back watch)
//   selgear=<0-3>                test only: select the gear of a radial slot with the game's own setter (logs the active radial
//                                slot afterwards: 0 Redemption, 1 Deathgrip, 2 Interdiction / Soul Splitter, 3 Voidwalker)
//   skill=<class|name>[,<0-7>]  test only: learn a skill as the skill tree does (inventory addItem if not held; name =
//                                death/skill_<name>, e.g. teleport_slash) and put it on ability hotkey n (default 3 =
//                                HOTKEY_ABILITY4) with the Tab radial's setter, which equips it
//   skills[=<class|name>]        test only: log what ability hotkeys 0-7 hold (class, Level, equipped), their keys, the
//                                skill held or not, wrath now / max, the active gear's radial slot and the gear
//   transearly=<0|1>            test only: the menu transition call comes before the movie defined its function (#17)
//   rndwhole=<0|1|2>[/<class>]  test only (needs the probe file DS2Fix_randomizertest): the enemy randomizer draws from every
//                               listed type of the game (2: also for enemies with an NPCName; with a class: always that one)
//   classload[=<class>]         test only: loads an enemy type as a spawn would and times it; without one: the list
//   pkgload=<name>[,<name>...]  test only: the game's package manager loads these resource packages (models, animations)
//   lightwatch[=1]              test only: lights whose brightness jumped (0.25 or more) between two frames since the last
//                               lightwatch=1, which starts a new count (#67)
//   safecap=<fps>                test only: loading / paused frames capped at fps instead of 60 / 30 / the fast start
//                                (0 = uncapped, -1 = back); for the high-FPS menu / loading freeze (#17)
// Probe (flag file DS2Fix_devtest, read once at launch): its commands run after `delay=<s>` of gameplay, then
// "DevTest: RESULT PASS|FAIL". `bosscases=1` adds god mode and a few bosses (Archon, Gharn, Wailing Host, Bheithir,
// scenes skipped), each until it is registered, then travels back. `travelcases=1` adds every kind of travel (another world, a dungeon room in the same
// world, the same region again, a waypoint, back). A travel counts as done when a level load or a loading screen was
// seen (a warp inside Death's world shows only the loading screen) or Death moved far; refused for a region, the
// nearest fast travel point of its world is used and Death is put at the target.
// `listen=1` in DS2Fix_devtest: during the session, a file DS2Fix_devcmd in the game folder (commands as in
// DS2Fix_devtest) is read every 0.5 s of HUD updates, deleted, and its commands queued; "Dev: DS2Fix_devcmd done (N
// command(s), M failure(s))" once they have run (tools/session/dev.py writes it: no clicking in F2).
// Save guard: the first command that changes the game (anything but reads and wait) switches on
// savebackup::SetDevGuard: from then on, for the rest of the session, the game's save writes go to a temp folder and its
// Steam Cloud writes are dropped, so an autosave after a dev jump never replaces the real save.
#include <cstdint>
#include <string>
#include <vector>

#include "wherelogic.h"

namespace fixes::devtools {
void Install(const std::wstring& gameDir);  // gameDir: flag file DS2Fix_devtest, DS2Fix_devpositions.txt
// DllMain, after savebackup::Install: a DS2Fix_devtest whose commands change the game turns the save guard on at once
// (before the title can load and autosave a slot). The file is read, not deleted; Install's probe takes it.
void InstallEarly(const std::wstring& gameDir);

// Queues a command (any thread). False if the queue is full (64).
bool Queue(const std::string& command);
// The toolkit installed (commands run). Failed commands so far (counts up; the graphics test's places check it). Any
// thread.
bool Ready();
unsigned FailCount();
// The DS2Fix_devtest commands given at launch have not all run yet (false without that file). Game thread.
bool ProbeRunning();
// The last log lines of the toolkit (newest last) and what runs now ("" = idle). Any thread.
std::vector<std::string> Recent();
std::string Busy();
size_t Pending();
// F2 Dev tab: end the running action, drop the queued ones and run this one (clicks don't queue up). Stop = the
// same with nothing to run. Any thread; done on the next step.
void RunNow(const std::string& command);
void Stop();
// Death's world (script name, e.g. "World") and position as of the last HUD update; false with no player.
bool Where(std::string& world, float pos[3]);
// Where Death is for problem reports and the log (always on, also when the toolkit itself could not install): taken
// once a second during the HUD update; a "Where:" line (wherelogic::LogLine) is logged once per change of world /
// region / map area. WhereNow: the last snapshot with its age (ok = false before any); WhereLine: that line ("" if
// none or the cache is busy; never blocks, the crash handler and the hang watchdog call it). Any thread.
wherelogic::Snapshot WhereNow();
std::string WhereLine();
// Named positions from DS2Fix_devpositions.txt.
std::vector<std::string> PositionNames();
// The world map's centre (the cursor) is known (map open now or seen).
bool MapCursor(float& x, float& y);
// boss= has made its start (travel, flags, the walk into the trigger) and waits for the boss. Game thread.
bool BossWaiting();
// ... and makes the level script's external call now instead of after 12 s without a boss. Game thread.
void BossCallNow();
// ... and asks the boss's own spawn point at once instead of after 6 s without him. Game thread.
void BossSpawnNow();
// Puts Death at a point of his world. Game thread.
bool PlaceDeath(const float at[3]);
// Any object of the world: where it is, the game's own setPosition, whether it is in a world, and out of it. Game thread.
bool Position(void* obj, float out[4]);
bool MoveObject(void* obj, const float to[3]);
bool InWorld(void* obj);
bool TakeOut(void* obj);
// Local test tools. Any thread.
bool Idle();                                 // nothing queued or running
bool Unqueue(const std::string& command);    // drops the last queued copy that has not started
uint64_t NoteSerial();                       // the newest toolkit line's serial
std::vector<std::string> NotesSince(uint64_t serial);  // the lines after it (the newest 200 are kept)
}  // namespace fixes::devtools
