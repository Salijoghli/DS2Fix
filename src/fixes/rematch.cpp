// Boss rematch (General > Enemies and bosses > Fight a boss again...).
//
// Start: savebackup's guard goes on first (the game's save writes go to a temp folder, its Steam Cloud writes are
// dropped, loads still read the real slot) and achievements are held. Then the dev toolkit's boss=<key>/skip sets the
// flags the fight starts with, travels there and starts it as the level script does. The boss is the object its spawn
// point made (randomizer::AddSpawnWatch), or the one the boss manager has: some bosses never get a boss bar.
//
// The clock runs in gameplay only. When the boss is dead the time is shown and the last save is loaded the way "Restart
// from checkpoint" does it; dying loads it anyway. Only once a save was loaded (native::SaveLoads) and Death is back in
// gameplay, or the title is up, do the guard and the achievement hold go off: nothing of the rematch reaches the save.
#include "fixes/rematch.h"

#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <format>
#include <iterator>
#include <mutex>
#include <utility>

#include "devplaces_list.h"
#include "fixes/achievements.h"
#include "fixes/cheats.h"
#include "fixes/cutsceneskip.h"
#include "fixes/devtools.h"
#include "fixes/enemyinfo.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/levelscaling.h"
#include "fixes/randomizer.h"
#include "fixes/savebackup.h"
#include "log.h"
#include "menu/menu.h"
#include "menu/native.h"
#include "rematchlogic.h"
#include "scriptvm.h"
#include "timing.h"

namespace fixes::rematch {
namespace {
namespace rl = rematchlogic;
using rl::Step;

// The fights whose start was seen to work in the game: the story in its order, then the side fights and the DLCs. `place` (all 0: none): floor
// in the arena where Death is put when the fight begins, for the bosses whose trigger or whose spot next to the boss is over an edge: without it
// he fell to his death at the Scribe's and into the lava at Samael's. `early`: already when the trigger has fired. `up`: once the
// scene is over (it leaves Death at the bottom of the Crucible; stepping onto the platform brings Wicked K). `call`: the trigger alone does
// nothing in a save past the boss, so the level script's own next step is called at once. `alone`: his level script doesn't start this fight in a
// save past it: his own spawn point is asked, and he is woken (`setBehaviorCombat`) if he stands there asleep. `stage3`: his health is never 0; beaten when his script says so (War: `Stage` 3, as Death has sent him into the ground).
// `wake`: his level script brings him, but he stands there (Ghorn: asked for as well, he came twice). `over`: script states he ends the fight
// in, with less than half his health: Thane gives up and talks, the Mad Smith leaves.
struct Offer {
    const char *key, *name;
    float place[3];
    bool early, call, alone;
    bool stage3 = false, wake = false;
    const char* over = "";
    bool up = false;
};
constexpr Offer kOffers[] = {
    {"bumble", "Ice Giant", {}, false, false, false},
    {"war", "War", {}, false, false, false, true},
    {"gharn", "Gharn", {}, false, false, false},
    {"mossnoss", "Karkinos", {}, false, false, true},
    {"hulk", "Construct Hulk", {}, false, false, true},
    {"foundry", "Corrupted Custodian", {}, false, false, false},
    {"guardian", "The Guardian", {}, false, false, true},
    {"gnashor", "Gnashor", {}, false, false, true},
    {"deadlord", "Phariseer", {}, false, false, true},
    {"tormentor", "Tormentor", {14600, -28736, -2685}, false, false, true},
    {"bonegiant", "Bone Giant", {}, false, false, true},
    {"achidna", "Basileus", {}, false, false, false},
    {"wailinghost", "The Wailing Host", {}, false, false, true},
    {"nhoss", "The Noss", {}, false, false, true},
    {"scribe", "Jamaerah the Scribe", {26945, 51188, 2440}, true, false, false},
    {"archon", "The Archon", {}, false, false, true},
    {"samael", "Samael", {43, 5867, 7550}, false, true, false},
    {"absalom", "Avatar of Chaos", {}, false, false, false},
    {"thane", "Thane", {}, false, false, true, false, false, "Ambient Dialog"},
    {"gorewood", "Gorewood", {}, false, false, false},
    {"bheithir", "Bheithir", {}, false, false, false},
    {"ghorn", "Ghorn", {}, false, false, false, false, true},
    {"arbiter", "The Soul Arbiter", {}, false, false, false},
    {"argul", "Argul, the Deposed King", {}, false, false, true},
    {"frostjuggernaut", "Frost Juggernaut (Argul's Tomb)", {}, false, false, true},
    {"icedragon", "Frostbane (Argul's Tomb)", {49860, 150, -2045}, false, false, false},  // else he stands outside the gate
    {"madsmith", "Mad Smith (Abyssal Forge)", {}, false, false, true, false, false, "Kill"},
    {"forge", "The Forge (Abyssal Forge)", {}, false, false, true},
    {"warmaster", "Warmaster (Demon Lord Belial)", {}, false, false, false},
    {"belial", "Belial (Demon Lord Belial)", {}, false, false, false},
    {"wickedk", "Wicked K (Crucible)", {2944, 1792, 3500}, false, false, false, false, false, "", true},
};
bool HasPlace(const Offer& o) { return o.place[0] != 0 || o.place[1] != 0; }

std::mutex g_m;  // g_times, g_request
rl::Times g_times;
std::string g_request;
std::wstring g_file;
std::atomic<bool> g_active{false};

// Game thread.
Step g_step = Step::Idle;
const Offer* g_offer = nullptr;
std::string g_class;     // the boss's class, lower case
void* g_boss = nullptr;  // a reference is held
void* g_newest = nullptr;  // the newest object of that class (a reference is held)
bool g_ourGuard = false, g_reloading = false, g_placed = false;
double g_sceneAt = 0;  // a scene ran last
double g_called = 0, g_spawnedAt = 0, g_bossSince = 0;  // the newest one's time, and since when g_boss is the boss
unsigned g_loads = 0, g_scene = 0;
double g_since = 0, g_clock = 0, g_last = 0, g_ready = 0, g_dead = 0, g_deadClock = 0, g_noPlayer = 0, g_retry = 0;

std::string Lower(std::string s) {
    for (char& c : s) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    return s;
}

void Hold(void*& slot, void* obj) {
    if (slot == obj) return;
    if (obj) levelscaling::test::AddRef(obj);
    void* old = slot;
    slot = obj;
    if (old) levelscaling::test::Release(old);
}
bool Alive(void* obj) { return obj && levelscaling::test::Health(obj) > 0; }

bool GaveUp(void* obj, const char* states) {
    std::string state;
    if (levelscaling::test::Health(obj) > levelscaling::test::MaxHealth(obj) * 0.5f || scriptvm::Call0(obj, "getScriptState", &state) != 0) return false;
    return !state.empty() && std::strstr(states, state.c_str());
}

void OnSpawn(const char* cls, void* monster) {
    if (g_step == Step::Idle || !monster || g_class != cls) return;
    Hold(g_newest, monster);
    g_spawnedAt = timing::Seconds();
    logger::Info("Rematch: {} spawned", cls);
}

void SaveTimes() {
    std::string text;
    {
        std::lock_guard lk(g_m);
        text = g_times.Text();
    }
    if (FILE* f = _wfopen(g_file.c_str(), L"wb")) {
        std::fwrite(text.data(), 1, text.size(), f);
        std::fclose(f);
    } else {
        logger::Write("Rematch: DS2Fix_rematch.txt could not be written; the times last until the game closes");
    }
}

void Go(Step s, double now) {
    if (s == g_step) return;
    static const char* kNames[] = {"idle", "start", "fight", "won", "reload"};
    logger::Info("Rematch: {} -> {} ({})", kNames[static_cast<int>(g_step)], kNames[static_cast<int>(s)],
                 g_offer ? g_offer->key : "");
    g_step = s;
    g_since = now;
    cutsceneskip::SkipGameScenes(s == Step::Start);
    if (s != Step::Idle) return;
    Hold(g_boss, nullptr);
    Hold(g_newest, nullptr);
    devtools::Stop();
    if (g_ourGuard) savebackup::SetDevGuard(false, "the boss rematch is over, the save is loaded again");
    achievements::Hold(false);
    g_ourGuard = g_reloading = false;
    g_offer = nullptr;
    g_active = false;
}

void Begin(const Offer& o, double now) {
    for (auto& b : devplaces::kBosses)
        if (std::string(b.key) == o.key) g_class = Lower(b.cls);
    g_ourGuard = !savebackup::DevGuard();
    if (g_ourGuard) savebackup::SetDevGuard(true, "boss rematch");
    achievements::Hold(true);
    g_offer = &o;
    g_loads = ::menu::native::SaveLoads();
    g_clock = g_ready = g_dead = g_noPlayer = g_retry = 0;
    g_reloading = g_placed = false;
    g_called = g_sceneAt = 0;
    g_active = true;
    Go(Step::Start, now);
    devtools::Queue(std::string("boss=") + o.key);  // without /skip: OnTick skips the scenes, once the boss is there
}

// Death is dying, or the death menu is up: the game loads the save itself then. A second load asked for in the same moment (Give up
// just as the Warmaster killed him) hung the game and crashed it.
bool Dying() {
    void* p = cheats::dev::Player();
    const float health = p ? levelscaling::test::Health(p) : -1;  // -1: not readable
    const char* window = gamestate::ActiveWindowName();
    return (health > -0.5f && health <= 0) || (window && std::strstr(window, "DeathMenu"));
}

bool Back() {  // a save was loaded since the start and Death is in the game again
    return ::menu::native::SaveLoads() != g_loads && cheats::dev::Player() && !framelimiter::Loading() &&
           gamestate::InGameplay();
}

// Every frame (also without a HUD): the ends that don't need it.
void OnTick() {
    if (g_step == Step::Idle) return;
    double now = timing::Seconds();
    if (g_step == Step::Start) {  // every scene on the way, also one that starts with the arrival
        const auto c = cutsceneskip::Now();
        if (c.active) g_sceneAt = now;
        // The intro wakes the boss, so he has to be there first: skipped at its start, Gorewood and Gharn stood asleep. A scene that
        // brings no boss is skipped after 2.5 s, at once where the scene has nothing to do with him (`call`).
        const bool ready = Alive(g_newest) ? now - g_spawnedAt > 0.8 : c.time > 2.5 || (g_offer && g_offer->call);
        if (c.active && c.serial != g_scene && ready) {
            g_scene = c.serial;
            cutsceneskip::RequestSkip();
            logger::Info("Rematch: scene {} skipped", c.name[0] ? c.name : "(unnamed)");
        }
    }
    rl::Seen w;
    w.newPlayer = Back();
    if (cheats::dev::Player() || framelimiter::Loading()) g_noPlayer = 0;
    else if (g_noPlayer == 0) g_noPlayer = now;
    // The title: its window (a player object is still there), or no player for a while. A new game begun there has to be saved.
    const char* window = gamestate::ActiveWindowName();
    w.title = (window && _strnicmp(window, "ui_shell/", 9) == 0) || (g_noPlayer > 0 && now - g_noPlayer > 5);
    if (!w.newPlayer && !w.title) return;
    if (g_step == Step::Fight) ::menu::Notify("You are back at your last save.", 6);
    Go(Step::Idle, now);
}

void Won() {
    const std::string time = rl::Clock(g_clock);
    double before;
    bool best;
    {
        std::lock_guard lk(g_m);
        before = g_times.Best(g_offer->key);
        best = g_times.Add(g_offer->key, g_clock);
    }
    if (best) SaveTimes();
    std::string text = std::format("{} beaten in {}", g_offer->name, time);
    if (best && before > 0) text += std::format("\nNew best time (before: {})", rl::Clock(before));
    else if (before > 0) text += std::format("\nBest time: {}", rl::Clock(before));
    logger::Info("Rematch: {} beaten in {} (best before {})", g_offer->key, time, rl::Clock(before));
    ::menu::Notify(text, rl::kWonWait + 2);
}

void OnHudUpdate(void*, void* movie) {
    double now = timing::Seconds();
    if (g_step == Step::Idle) {
        std::string key;
        {
            std::lock_guard lk(g_m);
            if (g_request.empty() || !gamestate::InGameplay()) return;
            key.swap(g_request);
        }
        for (auto& o : kOffers)
            if (key == o.key) return Begin(o, now);
        return;
    }
    const bool playing = gamestate::InGameplay() && !framelimiter::Loading();
    rl::Seen w;
    w.inStep = now - g_since;
    if (g_step == Step::Start) {
        void* reg = nullptr;
        bool regAlive = false;
        std::string regName;
        enemyinfo::RegisteredBoss(reg, regAlive, regName);
        void* boss = Alive(g_newest) ? g_newest : nullptr;
        if (!playing || !boss || !devtools::BossWaiting()) g_ready = 0;
        else if (g_ready == 0) g_ready = now;
        w.boss = boss != nullptr;
        if (devtools::BossWaiting()) {
            if (g_called == 0) g_called = now;
            if (g_offer->early && !g_placed) g_placed = devtools::PlaceDeath(g_offer->place);
            if (g_offer->up && !g_placed && playing && g_sceneAt > 0 && now - g_sceneAt > 1) g_placed = devtools::PlaceDeath(g_offer->place);
            if (g_offer->call && now - g_called > 1.5) devtools::BossCallNow();
            if (g_offer->alone && !boss && now - g_called > 2) devtools::BossSpawnNow();
        }
        // The toolkit's own way to the end (it may still put Death next to the boss), or 2 s of gameplay with him there after its
        // start: some bosses stand in their arena, asleep, before Death walks into the trigger.
        w.started = w.inStep > 3 && ((devtools::BossWaiting() && g_ready > 0 && now - g_ready > 2) || devtools::Idle());
        w.failed = w.started && !boss;
        if (rl::Next(g_step, w) == Step::Fight) {
            Hold(g_boss, regAlive && reg ? reg : boss);
            g_bossSince = now;
            devtools::Stop();  // no second start for a boss without a boss bar
            if ((g_offer->alone || g_offer->wake) && !regAlive) logger::Info("Rematch: woken -> {}", scriptvm::Call0(g_boss, "setBehaviorCombat", nullptr));
            if (HasPlace(*g_offer) && !g_placed) devtools::PlaceDeath(g_offer->place);
            g_last = now;
        }
    } else if (g_step == Step::Fight) {
        if (playing) g_clock += std::min(now - g_last, 0.25);
        g_last = now;
        w.boss = true;
        // The one the game itself calls the boss now counts: the Crowfather sends War, Gnashor's skull gets a body.
        void* reg = nullptr;
        bool regAlive = false;
        std::string regName;
        enemyinfo::RegisteredBoss(reg, regAlive, regName);
        if (regAlive && reg != g_boss) {
            logger::Info("Rematch: the boss is {} now", regName);
            Hold(g_boss, reg);
            g_bossSince = now;
        }
        static std::string stage;
        const std::string isStage = g_offer->stage3 ? scriptvm::MemberText(g_boss, "Stage") : "";
        if (isStage != stage) logger::Info("Rematch: stage '{}' -> '{}'", std::exchange(stage, isStage), isStage);
        w.bossAlive = Alive(g_boss) && isStage != "3" && !(*g_offer->over && GaveUp(g_boss, g_offer->over));
        // The next phase may be another object: one that came after him (Gnashor's skull was there before his body: with that he is beaten).
        if (!w.bossAlive && g_newest != g_boss && g_spawnedAt > g_bossSince && Alive(g_newest)) Hold(g_boss, g_newest), g_bossSince = now, w.bossAlive = true;
        if (w.bossAlive) g_dead = 0;
        else if (g_dead == 0) g_dead = now, g_deadClock = g_clock;
        w.bossAlive = w.bossAlive || now - g_dead < 1;  // the next phase may be another object
        if (rl::Next(g_step, w) == Step::Won) g_clock = g_deadClock;  // when he fell, not when that was certain
    }
    const Step was = g_step, next = rl::Next(g_step, w);
    if (next != was) {
        Go(next, now);
        if (next == Step::Won) Won();
        if (next == Step::Reload && was == Step::Start)
            ::menu::Notify("This fight could not be started. Back to your last save.", 6);
    }
    if (g_step == Step::Reload && now >= g_retry && !framelimiter::Loading() && ::menu::native::SaveLoads() == g_loads && !Dying()) {
        g_retry = now + 5;
        devtools::Stop();
        if (!::menu::native::ReloadLastSave(movie)) logger::Write("Rematch: the save could not be loaded yet, trying again");
    }
}
}  // namespace

std::vector<Row> Rows() {
    std::vector<Row> out;
    std::lock_guard lk(g_m);
    for (auto& o : kOffers) out.push_back({o.key, o.name, g_times.Best(o.key)});
    return out;
}

bool Active() { return g_active; }

void Start(const std::string& key) {
    if (g_active) return;
    std::lock_guard lk(g_m);
    g_request = key;
}

void Install(const std::wstring& gameDir) {
    g_file = gameDir + L"DS2Fix_rematch.txt";
    if (FILE* f = _wfopen(g_file.c_str(), L"rb")) {
        std::string text(1 << 14, '\0');
        text.resize(std::fread(text.data(), 1, text.size(), f));
        std::fclose(f);
        g_times.Load(text);
    }
    randomizer::AddSpawnWatch(&OnSpawn);
    framelimiter::AddTickListener(&OnTick);
    hud::AddUpdateListener(&OnHudUpdate);
    logger::Info("Rematch: installed, {} bosses", std::size(kOffers));
}
}  // namespace fixes::rematch
