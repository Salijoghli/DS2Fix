#pragma once
// Pure logic of the sound captions (src/fixes/captions.cpp), unit-tested: which Wwise sound events get a caption, the
// side a sound comes from, and the lines on screen.
//
// Every sound the game makes is a Wwise event it posts by name (fixes::audio). The names below come from the game's
// own data: the UI sound list and the SoundDesc tables in media/scripts.obsp (UI_*, Pickup_*, Puzzle_*), and event
// names seen in DS2Fix.log (Barrier_On / Barrier_Off, ball_switch_activate). Enemy sounds live in the actors' data
// (media.upak, compressed), so the enemy rules match parts of a name (`*anticipation*`, `*_roar*`) rather than whole
// names, and only names that are not Death's own, the UI's, music or voice-over.
//
// To add a caption: one line in kRules (first match wins, so put specific names before general patterns). Event names
// for a sound can be found in game with F2 > Dev > Testing > "Captions: log sound event names" (every event name, once
// each, in DS2Fix.log as `Captions: event '<name>'`).
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>

namespace captionlogic {
// Case-insensitive glob: '*' matches any run of characters (also none), everything else itself.
constexpr char Lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }
constexpr bool Glob(const char* p, const char* s) {
    const char* star = nullptr;
    const char* mark = nullptr;
    while (*s) {
        if (*p == '*') {
            star = p++;
            mark = s;
        } else if (*p && Lower(*p) == Lower(*s)) {
            ++p;
            ++s;
        } else if (star) {
            p = star + 1;
            s = ++mark;
        } else {
            return false;
        }
    }
    while (*p == '*') ++p;
    return *p == 0;
}

enum class Group : uint8_t { Ui, World, Enemy };

struct Rule {
    const char* pattern;  // event name or glob (case-insensitive)
    const char* text;     // the caption
    Group group;          // World / Enemy: placed (left / right / behind) when the sound has a place
    float cooldown = 0;   // seconds before the rule shows again for the same side (sounds that repeat); 0 = none
};

// clang-format off
inline constexpr Rule kRules[] = {
    // Health, wrath, level (UI sound list)
    {"UI_Death_low_health_heartbeat", "Heartbeat (low health)", Group::Ui},
    {"UI_Death_low_health_ping", "Low health", Group::Ui},
    {"UI_HUD_Reaper_Mode_Ready", "Reaper form ready", Group::Ui},
    {"UI_HUD_Wrath_Meter_Full", "Wrath full", Group::Ui},
    {"UI_level_up", "Level up", Group::Ui},
    {"UI_possessed_weapon_level_up", "Possessed weapon levelled up", Group::Ui},
    {"UI_health_healthstone_shatter", "Health stone shattered", Group::Ui},
    // Quests
    {"UI_quest_objective_complete", "Objective complete", Group::Ui},
    {"UI_quest_complete", "Quest complete", Group::Ui},
    {"UI_subquest_completed", "Side quest complete", Group::Ui},
    {"UI_HUD_Quest_Info_Updated", "Quest updated", Group::Ui},
    {"UI_quest_fail", "Quest failed", Group::Ui},
    // Pickups
    {"Pickup_Relic", "Relic found", Group::Ui},
    {"Pickup_Book_Of_The_Dead*", "Book of the Dead page", Group::Ui},
    {"UI_HUD_Currency_Increase_Boatmans_Coins", "Boatman coin", Group::Ui},
    {"UI_gui_gun_pickup", "Gun picked up", Group::Ui},
    // Puzzles and the world
    {"Puzzle_Correct", "Puzzle: right", Group::World},
    {"Puzzle_Incorrect", "Puzzle: wrong", Group::World},
    {"MUS_Puzzle_Progress", "Puzzle progress", Group::Ui},
    {"Music_Puzzle_Progress", "Puzzle progress", Group::Ui},
    {"ball_switch_activate*", "Switch activated", Group::World},
    {"Barrier_On", "Barrier up", Group::World},
    {"Barrier_Off", "Barrier down", Group::World},
    // Dust (Death's crow) caws when enemies are near.
    {"voc_dust_caw_angry*", "Dust caws (enemies near)", Group::Ui, 5},
    // Enemies (parts of names, see the top)
    {"*_warning*", "Attack warning", Group::Enemy},
    {"*_warn", "Attack warning", Group::Enemy},
    {"*anticipation*", "Heavy attack coming", Group::Enemy},
    {"*buildup*", "Attack charging", Group::Enemy},
    {"*charge_up*", "Attack charging", Group::Enemy},
    {"*_roar*", "Roar", Group::Enemy},
    {"*scream*", "Scream", Group::Enemy},
    {"*_summon_start*", "Summoning", Group::Enemy},
    {"*atk_summon*", "Summoning", Group::Enemy},
    {"*spawn_emerge*", "Enemy emerging", Group::Enemy},
    // From a construct fight in the Forge Lands (session 2026-12-06-6): the sounds enemies really play there.
    {"*_spawn_portal*", "Enemies appearing", Group::Enemy, 3},
    {"*_spawnportal*", "Enemies appearing", Group::Enemy, 3},
    {"*_spawn", "Enemies appearing", Group::Enemy, 3},
    {"*_spawn_*", "Enemies appearing", Group::Enemy, 3},
    {"*_impact_hard_ground*", "Heavy impact", Group::Enemy, 1},
    {"voc_*_idle*", "Enemy nearby", Group::Enemy, 5},
    {"footstep_creature_large_*", "Large enemy moving", Group::Enemy, 5},
    {"*_alert", "Enemy alerted", Group::Enemy},
    {"*_charge_start*", "Attack charging", Group::Enemy},
    // An enemy's attack starting (its wind-up sound, e.g. Construct_Melee_Atk_Chop_Start, Construct_Boss_Attack_Start;
    // the swing itself is a *_Whoosh and the hit a *_Strike, both left out).
    {"*_atk_*start*", "Enemy attack", Group::Enemy},
    {"*_attack_*start*", "Enemy attack", Group::Enemy},
};
// Names the Enemy rules never match: Death's own sounds, menus, music, voice-over, weapons and impacts.
inline constexpr const char* kNotEnemy[] = {
    "ui_", "gui_", "death_", "d_", "voc_death", "vo_", "mus_", "music_", "amb", "gear_", "weapon_", "impact_", "ifx_",
    "armor_", "cutscene", "global_", "footstep_player", "itemactors", "chest", "dust_", "voc_dust", "melee_",
    "throw_", "scythe_", "sde_", "hit_",
};
// ... nor names containing these anywhere (the player's and Dust's sounds under other prefixes).
inline constexpr const char* kNotEnemyAnywhere[] = {"player", "_death_", "dust", "despair"};
// clang-format on

inline const Rule* Match(const char* name) {
    if (!name || !*name) return nullptr;
    bool enemyOk = true;
    for (const char* x : kNotEnemy) {
        size_t n = std::strlen(x);
        bool prefix = true;
        for (size_t i = 0; i < n && prefix; ++i) prefix = name[i] && Lower(name[i]) == x[i];
        if (prefix) enemyOk = false;
    }
    for (const char* x : kNotEnemyAnywhere)
        for (const char* p = name; *p && enemyOk; ++p) {
            size_t i = 0;
            while (x[i] && p[i] && Lower(p[i]) == x[i]) ++i;
            if (!x[i]) enemyOk = false;
        }
    for (const Rule& r : kRules)
        if ((r.group != Group::Enemy || enemyOk) && Glob(r.pattern, name)) return &r;
    return nullptr;
}

// ---- Test aid: the sound event names heard in fights, for a log line when no caption came (to fix the rules from the
// names the game really posts). A fight = gameplay with a combat-like sound (CombatSound) in the last kFightGap seconds.
inline bool CombatSound(const char* name) {
    for (const char* p : {"*atk*", "*attack*", "*impact*", "*whoosh*", "*strike*", "*swing*", "*_hit*"})
        if (Glob(p, name)) return true;
    return false;
}

struct FightNames {
    static constexpr int kMax = 50;
    static constexpr double kFightSeconds = 120, kFightGap = 5;
    std::string names[kMax];
    int n = 0;
    double fought = 0, lastCombat = -1e9;
    bool matched = false, reported = false;

    // Every sound event (`caption`: a rule matched it).
    void Event(const char* name, bool caption, double now) {
        if (caption) matched = true;
        if (reported || matched || !name) return;
        if (CombatSound(name)) lastCombat = now;
        if (now - lastCombat > kFightGap || n == kMax) return;
        for (int i = 0; i < n; ++i)
            if (names[i] == name) return;
        names[n++] = name;
    }
    // Every frame: true once, when kFightSeconds of fighting went by without a caption (then log `names`).
    bool Tick(double dt, double now, bool gameplay) {
        if (reported || matched) return false;
        if (gameplay && now - lastCombat <= kFightGap) fought += dt;
        if (fought < kFightSeconds) return false;
        reported = true;
        return true;
    }
};

// ---- Where a sound comes from, in Wwise's terms: listener front / top vectors and positions as the game gave them
// to Wwise (left-handed: right = top x front). Whatever axes the game uses, this is what Wwise pans by.
struct Vec {
    float x = 0, y = 0, z = 0;
};
constexpr Vec Sub(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
constexpr float Dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr Vec Cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

enum class Side : uint8_t { None, Left, Right, Behind };

// None for a sound in front (or at the listener: Death's own, a 2D sound). Behind wins over left / right from 45
// degrees behind the side; left / right from about 22 degrees off the front.
inline Side SideOf(Vec front, Vec top, Vec listener, Vec sound) {
    Vec rel = Sub(sound, listener);
    Vec right = Cross(top, front);
    float lr = std::sqrt(Dot(rel, rel)), lf = std::sqrt(Dot(front, front)), lright = std::sqrt(Dot(right, right));
    if (!(lr > 1e-3f) || !(lf > 1e-6f) || !(lright > 1e-6f) || !std::isfinite(lr)) return Side::None;
    float f = Dot(rel, front) / (lr * lf), r = Dot(rel, right) / (lr * lright);
    if (f < -0.7071f) return Side::Behind;
    if (r > 0.38f) return Side::Right;
    if (r < -0.38f) return Side::Left;
    return f < 0 ? Side::Behind : Side::None;
}

// Rules with a cooldown show at most once per cooldown and side (a creature's idle voice repeats every few seconds).
struct Cooldowns {
    double last[std::size(kRules)][4] = {};
    bool Allow(const Rule* r, Side side, double now) {
        if (!r || r->cooldown <= 0) return true;
        size_t k = static_cast<size_t>(r - kRules);
        if (k >= std::size(kRules)) return true;
        double& t = last[k][static_cast<int>(side)];
        if (t > 0 && now - t < r->cooldown) return false;
        t = now;
        return true;
    }
};

// ---- The lines on screen: newest at the bottom, at most kMax; the same caption again refreshes its line (time and
// side) instead of adding one. A line fades in over kFadeIn and out over the last kFadeOut seconds.
struct Board {
    static constexpr int kMax = 4;
    static constexpr double kHold = 2.5, kFadeIn = 0.15, kFadeOut = 0.5;
    struct Line {
        const char* text = nullptr;  // a kRules text (static)
        Side side = Side::None;
        double shown = 0, until = 0;
    };
    Line lines[kMax] = {};
    int n = 0;

    void Add(const char* text, Side side, double now) {
        for (int i = 0; i < n; ++i)
            if (lines[i].text == text || std::strcmp(lines[i].text, text) == 0) {
                lines[i].side = side;
                lines[i].until = now + kHold;
                return;
            }
        if (n == kMax) {
            for (int i = 1; i < n; ++i) lines[i - 1] = lines[i];
            --n;
        }
        lines[n++] = Line{text, side, now, now + kHold};
    }
    void Expire(double now) {
        int k = 0;
        for (int i = 0; i < n; ++i)
            if (now < lines[i].until + kFadeOut) lines[k++] = lines[i];
        n = k;
    }
    static float Alpha(const Line& l, double now) {
        double in = (now - l.shown) / kFadeIn, out = (l.until + kFadeOut - now) / kFadeOut;
        double a = in < out ? in : out;
        return a <= 0 ? 0.0f : a >= 1 ? 1.0f : static_cast<float>(a);
    }
};
}  // namespace captionlogic
