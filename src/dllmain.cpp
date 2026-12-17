#include <windows.h>
#include <string>

#include "config.h"
#include "crashlog.h"
#include "d3d9hook.h"
#include "diag/diag.h"
#include "diag/recent.h"
#include "diag/traversal.h"
#include "diagtest.h"
#include "appearancetest.h"
#include "headpiecetest.h"
#include "arenatest.h"
#include "bloodlesstest.h"
#include "balltest.h"
#include "minimaptest.h"
#include "statsbartest.h"
#include "dialogwidetest.h"
#include "foundrytest.h"
#include "leveldefertest.h"
#include "climbtest.h"
#include "swingtest.h"
#include "portaltest.h"
#include "randomizertest.h"
#include "scalingtest.h"
#include "bgtest.h"
#include "aimpitchtest.h"
#include "camedtest.h"
#include "phototest.h"
#include "combotest.h"
#include "cheattest.h"
#include "earthguntest.h"
#include "griptest.h"
#include "splitaimtest.h"
#include "gfxtest.h"
#include "horsetest.h"
#include "dusttest.h"
#include "hudalwaystest.h"
#include "hudhidetest.h"
#include "enemyinfotest.h"
#include "hudtest.h"
#include "invtest.h"
#include "itemhelptest.h"
#include "shoptest.h"
#include "itemtexttest.h"
#include "jumptest.h"
#include "jumpcamtest.h"
#include "lifttest.h"
#include "movetest.h"
#include "possessedtest.h"
#include "renametest.h"
#include "sacrificetest.h"
#include "gnomadtest.h"
#include "ngplustest.h"
#include "chestbandstest.h"
#include "bindsavetest.h"
#include "dialogexittest.h"
#include "padbindstest.h"
#include "cutweaponstest.h"
#include "scriptfixtest.h"
#include "cutscenetest.h"
#include "videokeystest.h"
#include "ridetest.h"
#include "pausetest.h"
#include "stilltest.h"
#include "cursortest.h"
#include "restest.h"
#include "dxvktest.h"
#include "soundtest.h"
#include "idletest.h"
#include "splitsteptest.h"
#include "cputest.h"
#include "loadfaulttest.h"
#include "backuptest.h"
#include "collecttest.h"
#include "loadtest.h"
#include "titletest.h"
#include "barstest.h"
#include "input.h"
#include "testinput.h"
#include "menu/menu.h"
#include "menu/native.h"
#include "fixes/appearance.h"
#include "fixes/appearancemenu.h"
#include "fixes/arena.h"
#include "fixes/displaymode.h"
#include "fixes/renderer.h"
#include "fixes/bloodless.h"
#include "fixes/collectibles.h"
#include "fixes/climb.h"
#include "fixes/polejump.h"
#include "fixes/animwindow.h"
#include "fixes/rolleyball.h"
#include "fixes/leveldefer.h"
#include "fixes/randomizer.h"
#include "fixes/background.h"
#include "fixes/borderless.h"
#include "fixes/camera.h"
#include "fixes/cursor.h"
#include "fixes/keymove.h"
#include "fixes/gun.h"
#include "fixes/cheats.h"
#include "fixes/foundry.h"
#include "fixes/barrier.h"
#include "fixes/devtools.h"
#include "fixes/inventory.h"
#include "fixes/inventorygrid.h"
#include "fixes/dollrotate.h"
#include "fixes/shop.h"
#include "fixes/possessedframe.h"
#include "fixes/cutsceneskip.h"
#include "fixes/damagenumbers.h"
#include "fixes/uimemory.h"
#include "fixes/drawdistance.h"
#include "fixes/fov.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gametiming.h"
#include "fixes/hud.h"
#include "fixes/introvideos.h"
#include "fixes/keybinds.h"
#include "fixes/padbinds.h"
#include "fixes/enemyinfo.h"
#include "fixes/accessinput.h"
#include "fixes/levelscaling.h"
#include "fixes/loadtimes.h"
#include "fixes/fastunpack.h"
#include "fixes/title.h"
#include "fixes/postfx.h"
#include "fixes/pausestill.h"
#include "fixes/radialmenu.h"
#include "fixes/sacrifice.h"
#include "fixes/rename.h"
#include "fixes/savebackup.h"
#include "fixes/sacrificefire.h"
#include "fixes/sacrificescript.h"
#include "fixes/gnomad.h"
#include "fixes/transition.h"
#include "fixes/ngplus.h"
#include "fixes/chestbands.h"
#include "fixes/cutweapons.h"
#include "fixes/dust.h"
#include "fixes/drawdiff.h"
#include "fixes/envvolume.h"
#include "fixes/dialogskip.h"
#include "fixes/exitwait.h"
#include "fixes/menustuck.h"
#include "fixes/resolution.h"
#include "fixes/shadows.h"
#include "fixes/lightfade.h"
#include "fixes/actorlight.h"
#include "fixes/tpslash.h"
#include "fixes/splitstore.h"
#include "fixes/stringtable.h"
#include "fixes/blackbars.h"
#include "fixes/audio.h"
#include "fixes/captions.h"
#include "fixes/narration.h"
#include "fixes/gearscroll.h"
#include "fixes/itemhelp.h"
#include "fixes/menuscroll.h"
#include "fixes/navbar.h"
#include "fixes/dialogexit.h"
#include "fixes/menutext.h"
#include "fixes/subtitles.h"
#include "fixes/waypoint.h"
#include "fixes/minimap.h"
#include "fixes/worldmap.h"
#include "fixes/workers.h"
#include "fixes/achievements.h"
#include "log.h"

static std::wstring GameDir(HMODULE self) {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(self, path, MAX_PATH);
    std::wstring s(path);
    return s.substr(0, s.find_last_of(L"\\/") + 1);
}

static std::wstring g_dir;

// Code hooks (safetyhook allocates trampolines and suspends threads) run off the loader lock.
static DWORD WINAPI InitHooks(LPVOID) {
    crashlog::Install(g_dir);
    // First: the first logo video opens ~1.5 s after launch; one that opens before the video hooks shows frames.
    fixes::introvideos::InstallHooks();
    // Next: a focus loss before this hook pauses the game (logos, title) until the window is active again; the window
    // exists ~0.4 s after launch. Its tick also lifts such a pause taken before.
    fixes::background::Install();
    fixes::resolution::Install();  // if SteamAPI_Init didn't already
    fixes::displaymode::Install();  // live Fullscreen / VSync (Options > Video)
    fixes::audio::Install();  // after background: finds the sound manager through the window suspend's code
    fixes::captions::Install();  // after audio: listens to its sound event hook
    fixes::worldmap::Install(g_dir);
    fixes::waypoint::Install();
    fixes::minimap::Install();  // markers on the minimap at any aspect ratio (#20)
    fixes::damagenumbers::Install(g_dir);
    fixes::uimemory::Install();  // after damagenumbers (test switch)
    fixes::framelimiter::Install();
    fixes::gamestate::Install();  // right after framelimiter: its frame listener runs before the features asking it
    fixes::gametiming::Install();
    fixes::loadtimes::Install();  // after gamestate and gametiming: its frame listener reads both
    fixes::fastunpack::Install();  // zlib-ng behind the game's inflate (loads)
    fixes::cursor::Install();  // after gamestate and background: its state log reads them
    fixes::fov::Install();
    fixes::camera::Install();  // after fov: uses its cinematic camera check
    fixes::blackbars::Install();  // [Camera] NoLockOnBars / NoCutsceneBars
    fixes::drawdistance::Install();
    fixes::hud::Install();
    fixes::radialmenu::Install();
    fixes::gearscroll::Install();
    fixes::menuscroll::Install(g_dir);
    fixes::keybinds::Install();
    fixes::gearscroll::InstallInputFilters();  // after keybinds (keycombos' filters first)
    fixes::keymove::Install();
    fixes::gun::Install();
    fixes::navbar::Install(g_dir);  // after keybinds: reads its input map
    fixes::dialogexit::Install();
    fixes::subtitles::Install();  // after audio (voice events) and hud (draw listener)
    fixes::lightfade::Install();
    fixes::actorlight::Install();  // an actor's omni light released twice (exit crash)
    fixes::tpslash::Install();  // Teleport Slash on the lock-on target
    fixes::splitstore::Install();  // Soul Splitter: Death's data copied once per split
    fixes::stringtable::Install();  // the interned-string table with more buckets
    fixes::shadows::Install();  // no-op if the CreateDevice hook already installed it
    fixes::envvolume::Install();  // zones seen through a doorway
    menu::native::Install(g_dir);
    fixes::narration::Install();  // after native (marks the list movies it reads) and hud (draw listener)
    fixes::title::Install();  // after native (gfx hooks), hud (draw listener) and loadtimes (tick listener order)
    fixes::postfx::Install();
    fixes::pausestill::Install();  // after postfx (its view render detour), framelimiter and gamestate
    fixes::leveldefer::Install();  // after camera / gamestate, before cheats hooks addExperience
    fixes::cheats::Install();
    fixes::collectibles::Install();  // after waypoint, worldmap and cheats (player data)
    fixes::foundry::Install();
    fixes::arena::Install();
    fixes::rolleyball::Install();
    fixes::polejump::Install();  // pole jump help: Jump alone / stick away + Jump jump off poles
    fixes::animwindow::Install();  // move windows crossed in one frame (low FPS): the Deathgrip hook swing release
    fixes::climb::Install();  // before climbtest: the probe listens through its climb update hook
    fixes::achievements::Install();
    fixes::bloodless::Install();  // before itemhelp: resolves the item list entry pattern before that is hooked
    fixes::inventory::Install();
    fixes::cutsceneskip::Install();
    fixes::barrier::Install(g_dir);  // after cutsceneskip (its walk-scene listener); DS2Fix_barriertest probe
    fixes::randomizer::Install(g_dir);  // after arena: shares its encounter spawn step hook
    fixes::enemyinfo::Install();  // after hud (update listener)
    fixes::accessinput::Install();  // after gamestate, gearscroll, keymove and enemyinfo
    fixes::padbinds::Install();     // after keybinds, gearscroll and accessinput
    diag::traversal::Install();     // traversal log: after framelimiter, gearscroll, keybinds, padbinds, cutsceneskip
    diag::recent::Install();        // the report's last 30 s (after the traversal log, which hands it the move state)
    fixes::levelscaling::Install(g_dir);  // before itemhelp: resolves its item list entry pattern before that is hooked
    fixes::menutext::Install();  // before itemhelp: the item name tags and text size it reads
    fixes::itemhelp::Install();
    fixes::sacrifice::Install();  // after itemhelp: its details hook and window tracking feed the panel note
    fixes::sacrificescript::Install();  // after sacrifice: runs carried-over script abilities
    fixes::sacrificefire::Install();    // after sacrificescript: logs carried-over abilities firing in combat
    fixes::gnomad::Install();  // lost GnoMAD scythe (#53)
    fixes::transition::Install(g_dir);  // menu-close transition call lost at high FPS (#17); F2 Testing, off
    fixes::ngplus::Install();  // the end-game NG+ pop-up on an NG+ save too; after itemhelp (window names)
    fixes::dust::Install();  // Dust with no wander waypoint in range: kept on Death (or sent back to him)
    fixes::chestbands::Install();  // chests from level 21 roll their 17-20 band (loaded loot tables, in memory)
    fixes::cutweapons::Install();  // cut weapons in chests ([Loot] CutWeapons, off by default; item roll hooks)
    fixes::dialogskip::Install();  // Space line skip lost after a talk (game bug)
    fixes::exitwait::Install();    // close hang while Steam leaderboard lookups are out (game bug)
    fixes::appearance::Install();
    fixes::appearancemenu::Install();  // after itemhelp and appearance
    fixes::inventorygrid::Install();   // after appearancemenu: pads the grid list after the catalog filled it
    fixes::rename::Install();  // after itemhelp, sacrifice and appearancemenu (popup rows): possessed weapon names
    fixes::dollrotate::Install();      // turn Death in the inventory (drag / right stick)
    fixes::menustuck::Install();  // after gamestate and hud: an invisible menu holding the input (#18)
    fixes::shop::Install();  // after itemhelp (window lookups feed gamestate) and gamestate
    fixes::possessedframe::Install();  // after itemhelp and shop: the movies whose item tiles it tints
    fixes::devtools::Install(g_dir);   // dev toolkit (F2 Dev tab, DS2Fix_devtest); after cheats, hud and worldmap
    gfxtest::Install(g_dir);  // after postfx: its capture must see the film grain; nothing without the flag file
    bgtest::Install(g_dir);   // background-running test probe; nothing without the flag file
    horsetest::Install(g_dir);  // horse / Redemption test; nothing without the flag file
    dusttest::Install(g_dir);   // Dust while riding Despair; nothing without the flag file
    combotest::Install(g_dir);  // key combo modifier test; nothing without the flag file
    jumptest::Install(g_dir);   // jump camera hold test; nothing without the flag file
    jumpcamtest::Install(g_dir);  // jump camera measuring probe; nothing without the flag file
    lifttest::Install(g_dir);   // moving platform camera test; nothing without the flag file
    cheattest::Install(g_dir);  // cheats test; nothing without the flag file
    earthguntest::Install(g_dir);  // pickup gun (Earth) probe; nothing without the flag file
    griptest::Install(g_dir);  // Deathgrip target / prompt probe; nothing without the flag file
    splitaimtest::Install(g_dir);  // Soul Splitter + aim probe; nothing without the flag file
    arenatest::Install(g_dir);  // arena stuck-enemy test; nothing without the flag file
    climbtest::Install(g_dir);  // climbing frame-rate measurement; nothing (no hook) without the flag file
    swingtest::Install(g_dir);  // Deathgrip swing points at low frame rates; nothing without the flag file
    portaltest::Install(g_dir);  // portal flight measurement (Ivory Citadel statue); hooks only with the flag file
    leveldefertest::Install(g_dir);  // level-up hold check; nothing without the flag file
    minimaptest::Install(g_dir);  // minimap markers against the minimap; nothing without the flag file
    statsbartest::Install(g_dir);  // character menu health block on wide screens; nothing without the flag file
    dialogwidetest::Install(g_dir);  // pause menu / popup on wide screens; nothing without the flag file
    balltest::Install(g_dir);  // push ball put-back check; nothing without the flag file
    foundrytest::Install(g_dir);  // Foundry third heartstone retry check; nothing without the flag file
    bloodlesstest::Install(g_dir);  // Bloodless kill credit check; nothing without the flag file
    movetest::Install(g_dir);   // smooth keyboard movement test; nothing without the flag file
    sacrificetest::Install(g_dir);  // sacrifice carry-over test; nothing without the flag file
    renametest::Install(g_dir);  // possessed weapon renaming check; nothing without the flag file
    possessedtest::Install(g_dir);  // possessed level through drop and pickup test; nothing without the flag file
    gnomadtest::Install(g_dir);  // GnoMAD lost-scythe check; nothing without the flag file
    ngplustest::Install(g_dir);  // NG+ again check (end-game pop-up on an NG+ save); nothing without the flag file
    chestbandstest::Install(g_dir);  // chest loot bands check (tables in memory); nothing without the flag file
    padbindstest::Install(g_dir);  // lock-on toggle / gear buttons / remapping on the virtual pad; nothing without the flag file
    bindsavetest::Install(g_dir);  // key bindings saved after a change; nothing without the flag file
    dialogexittest::Install(g_dir);  // right click leaves a conversation; nothing without the flag file
    cutweaponstest::Install(g_dir);  // cut weapons check (chest rolls, item panels, equip); nothing without the flag file
    scriptfixtest::Install(g_dir);  // gear swap / stuck scene / hidden menu checks; nothing without the flag files
    invtest::Install(g_dir);    // inventory size test; nothing without the flag file
    cutscenetest::Install(g_dir);  // in-game scene skip test; nothing without the flag file
    videokeystest::Install(g_dir);  // keys in story videos; nothing without the flag file
    ridetest::Install(g_dir);      // ride skip test (and the ride skip itself until confirmed); flag file only
    randomizertest::Install(g_dir);  // enemy randomizer test; nothing without the flag file
    scalingtest::Install(g_dir);  // enemy level scaling check; nothing without the flag file
    appearancetest::Install(g_dir);  // armor appearance test; nothing without the flag file
    headpiecetest::Install(g_dir);   // hide head piece check; nothing without the flag file
    cursortest::Install(g_dir);  // mouse cursor check; nothing without the flag file
    restest::Install(g_dir);  // resolution / borderless scaling check; nothing without the flag file
    camedtest::Install(g_dir);  // live camera editor check; nothing without the flag file
    aimpitchtest::Install(g_dir);  // aim pitch limit probe; nothing without the flag file
    phototest::Install(g_dir);  // photo mode check; nothing without the flag file
    itemhelptest::Install(g_dir);  // item help text check; nothing without the flag file
    shoptest::Install(g_dir);  // shop item popup check; nothing without the flag file
    itemtexttest::Install(g_dir);  // item panel / skill description text check; nothing without the flag file
    soundtest::Install(g_dir);  // roll sound check; nothing without the flag file
    idletest::Install(g_dir);   // idle footstep check; nothing without the flag file
    splitsteptest::Install(g_dir);  // middle-click split footstep check; nothing without the flag file
    stilltest::Install(g_dir);  // pause menu still picture check; nothing without the flag file
    cputest::Install(g_dir);    // CPU per thread and the limiter wait; nothing without the flag file
    loadfaulttest::Install(g_dir);  // page faults of the first frames after a load; nothing without the flag file
    hudtest::Install(g_dir);    // HUD layout preset check; nothing without the flag file
    hudalwaystest::Install(g_dir);  // HUD always-show check; nothing without the flag file
    hudhidetest::Install(g_dir);  // the HUD stays hidden (regression suite); nothing without the flag file
    enemyinfotest::Install(g_dir);  // enemy name / level check; nothing without the flag file
    backuptest::Install(g_dir);  // save backup check; nothing without the flag file
    collecttest::Install(g_dir);  // collectibles on the map check; nothing without the flag file
    pausetest::Install(g_dir);  // pause menu flicker check (DS2Fix_pausetest "delay=<s>"); after menu::native
    loadtest::Install(g_dir);  // load time comparison (Restart from checkpoint); nothing without the flag file
    titletest::Install();  // launch -> title -> gameplay timing; nothing without the flag file
    barstest::Install(g_dir);  // black bars check; nothing without the flag file
    diag::Install(g_dir);  // last: the patch summary covers every hook above; watchdog / health thread
    diagtest::Install(g_dir);  // diagnostics check (export, fake freeze); nothing without the flag file
    fixes::title::NoteHooksDone();  // Start in your last save picks the save once this is over
    return 0;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        g_dir = GameDir(module);
        logger::Init(g_dir + L"DS2Fix.log");
        config::Init(g_dir + L"DS2Fix.ini");
        logger::SetVerbose(config::GetBool(L"Debug", L"VerboseLog", false));
        diag::WriteHeader(g_dir);  // version, PC, game, settings: the top of the log
        logger::Info("DS2Fix loaded");
        // A launch the test driver gave up on (tools/session/drv.py: Steam started the game only after its wait): quit
        // at once instead of running unattended. Only while the file is under 5 minutes old, so a later real launch
        // is never affected; it is deleted either way.
        {
            std::wstring cancel = g_dir + L"DS2Fix_cancelledlaunch";
            WIN32_FILE_ATTRIBUTE_DATA fa;
            if (GetFileAttributesExW(cancel.c_str(), GetFileExInfoStandard, &fa)) {
                FILETIME nowFt;
                GetSystemTimeAsFileTime(&nowFt);
                ULARGE_INTEGER now{{nowFt.dwLowDateTime, nowFt.dwHighDateTime}},
                    at{{fa.ftLastWriteTime.dwLowDateTime, fa.ftLastWriteTime.dwHighDateTime}};
                double age = (static_cast<double>(now.QuadPart) - static_cast<double>(at.QuadPart)) / 1e7;
                DeleteFileW(cancel.c_str());
                if (age >= 0 && age < 300) {
                    logger::Info("DS2Fix: a test launch that was given up {:.0f} s ago started late: quitting", age);
                    logger::Commit();
                    TerminateProcess(GetCurrentProcess(), 0);
                }
                logger::Info("DS2Fix: an old DS2Fix_cancelledlaunch ({:.0f} s) removed", age);
            }
        }

        // Import-table hooks must be in place before the game creates its window, D3D9 device and first video, so they're
        // installed here, synchronously. They only rewrite pointers, which is safe under the loader lock.
        testinput::InstallEarly(g_dir);    // test session only (a probe flag file): input from inside DS2Fix, background
        fixes::borderless::Install();      // window hooks (over testinput's); asks d3d9hook for a windowed device
        fixes::resolution::InstallEarly(g_dir);  // the Video Resolution from the options file at startup
        dxvktest::InstallEarly(g_dir);     // renderer probe; its renderer= override before the setting is read
        fixes::renderer::InstallEarly(g_dir);  // [Graphics] Renderer: Vulkan hands Direct3DCreate9 to DXVK
        d3d9hook::InstallEarly();          // Direct3DCreate9 -> CreateDevice/Reset/Present
        fixes::envvolume::InstallEarly();  // draw filter: ambient volume around the camera (before the device)
        if (testinput::Active()) fixes::drawdiff::Install();  // diagnostic draw observer (dev drawdiff), test sessions only
        gfxtest::InstallEarly(g_dir);      // DS2Fix_gfxtest "watch": sun atlas draw counting (test only)
        // The shadow maps are created right after the device, possibly before InitHooks gets to it.
        d3d9hook::SetBeforeCreateDevice(&fixes::shadows::Install);
        input::InstallEarly();             // XInput; DirectInput is wrapped by the dinput8 proxy
        swingtest::InstallEarly(g_dir);    // its virtual pad, before the game looks for pads
        testinput::InstallPad(g_dir);      // DS2Fix_padtest: the session tools' virtual pad, the same way
        diag::InstallEarly();              // Present listener: frame statistics, the adapter line
        menu::InstallEarly();              // overlay draws at Present
        fixes::postfx::InstallEarly();     // CreateTexture listener: finds the engine's depth buffer
        fixes::introvideos::InstallEarly(g_dir);  // and the startup probe (DS2Fix_introtest)
        fixes::savebackup::Install();      // file imports: copies a save slot before the game overwrites it
        fixes::devtools::InstallEarly(g_dir);  // DS2Fix_devtest that changes the game: save guard on before the title
        fixes::loadtimes::InstallEarly(g_dir);  // file / Sleep imports (load times, buffered archive reads)
        titletest::InstallEarly(g_dir);  // title timing probe options, before anything title-related starts
        // Data only (no hook), before the game starts its sound engine.
        fixes::audio::InstallEarly();
        fixes::workers::InstallEarly(g_dir);  // before WinMain starts the job system

        if (HANDLE t = CreateThread(nullptr, 0, InitHooks, nullptr, 0, nullptr)) CloseHandle(t);
    } else if (reason == DLL_PROCESS_DETACH) {
        diag::OnExit();  // run length and the warning / error summary
    }
    return TRUE;
}
