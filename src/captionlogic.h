#pragma once
// Pure logic of the sound captions (src/fixes/captions.cpp), unit-tested (tests/test_captions.cpp): which game events
// and sound events get a caption, the side they come from, the lines on screen and where they go.
//
// Two sources:
//  - Combat (the game's own AI, every enemy and boss): an enemy starting an AI action on Death (attacks, roars and
//    taunts, summons), an enemy acquiring Death as its target (alerted) and an encounter spawning an enemy. Which kind
//    of action it is comes from the action itself: its AttackType (the combat manager's melee / ranged attack, set in
//    the action's data) and the words of its ID and MoveState names (data names such as "AttackSwipe",
//    "Atk_Summon_Start", "Taunt_A"), see ClassifyAction.
//  - Sound names (kRules) only for the world and the UI: puzzles, switches, barriers, pickups, level-ups, quests, low
//    health. No enemy sound names at all: a sound can't be tied to the creature that made it (allies, NPCs, Death's
//    summons and Despair play the same footsteps and voices), so enemy captions come only from actors the game itself
//    counts as hostile to Death (CombatShown). The names come from the game's data (UI sound list and SoundDesc tables
//    in media/scripts.obsp) and from DS2Fix.log.
//
// To add a sound caption: one line in kRules (first match wins, so put specific names before general patterns). Event
// names for a sound can be found in game with F2 > Dev > Testing > "Captions: log sound event names". The coverage of
// every sound event name the game data has: tools/soundcoverage.py, docs/sound-coverage.md.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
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

// Priority on the board: a full board drops its lowest line for a new one of the same or a higher priority.
enum class Prio : uint8_t { Movement = 1, World = 2, Alert = 3, Attack = 4 };

enum class Group : uint8_t { Ui, World };

struct Rule {
    const char* pattern;     // event name or glob (case-insensitive)
    const char* text;        // the caption
    Group group;             // World: placed (left / right / behind) when the sound has a place
    Prio prio = Prio::World;
    float quiet = 0;         // > 0: shown once while the sound goes on; again after this many seconds without it
};

// clang-format off
inline constexpr Rule kRules[] = {
    // Health, wrath, level (UI sound list)
    {"UI_Death_low_health_heartbeat", "Heartbeat (low health)", Group::Ui, Prio::Alert, 4},
    {"UI_Death_low_health_ping", "Low health", Group::Ui, Prio::Alert, 4},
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
};
// clang-format on

inline const Rule* Match(const char* name) {
    if (!name || !*name) return nullptr;
    for (const Rule& r : kRules)
        if (Glob(r.pattern, name)) return &r;
    return nullptr;
}

// Rules with `quiet`: shown once while the sound goes on (the low-health heartbeat), again only after
// `quiet` seconds without it.
struct Quiet {
    double last[std::size(kRules)] = {};
    bool Allow(const Rule* r, double now) {
        if (!r || r->quiet <= 0) return true;
        size_t k = static_cast<size_t>(r - kRules);
        if (k >= std::size(kRules)) return true;
        double& t = last[k];
        bool ok = t <= 0 || now - t > r->quiet;
        t = now;
        return ok;
    }
};

// ---- Combat captions from the game's AI

enum class Combat : uint8_t { None, Attack, Heavy, Roar, Summon, Appear, Alert };

// The words of a data name: split at '_', '-', ' ', digits and lower-to-upper case changes, lower case
// ("AttackSwipe2_End" -> attack, swipe, end; "Atk_TSlam" -> atk, tslam; "DL_Champ_Summon_Start" -> dl, champ, summon,
// start). Calls fn(word) for each; stops early when fn returns true and returns true then.
template <class Fn>
bool ForEachWord(const char* s, Fn fn) {
    if (!s) return false;
    char w[40];
    int n = 0;
    auto flush = [&]() {
        if (!n) return false;
        w[n] = 0;
        n = 0;
        return fn(static_cast<const char*>(w));
    };
    for (const char* p = s; *p; ++p) {
        char c = *p;
        bool alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if (!alpha) {
            if (flush()) return true;
            continue;
        }
        bool upper = c >= 'A' && c <= 'Z';
        if (upper && n > 0 && p > s) {
            char prev = p[-1];
            bool prevLower = prev >= 'a' && prev <= 'z';
            bool nextLower = p[1] >= 'a' && p[1] <= 'z';
            bool prevUpper = prev >= 'A' && prev <= 'Z';
            if (prevLower || (prevUpper && nextLower)) {  // "attackSwipe" -> attack|Swipe; "HTMLText" -> HTML|Text
                if (flush()) return true;
            }
        }
        if (n < static_cast<int>(sizeof w) - 1) w[n++] = Lower(c);
    }
    return flush();
}

inline bool WordIs(const char* w, std::initializer_list<const char*> list) {
    for (const char* x : list)
        if (std::strcmp(w, x) == 0) return true;
    return false;
}

// What an AI action the enemy begins on Death is, from its ID / MoveState names and its AttackType (0 = none; the
// combat manager's melee / ranged attack types 1..4). Words that mean the end or a non-attack part of a move
// (end, recover, idle, evade, block, stunned, turn, move, strafe, ...) make it None, so "AttackSwipeEnd" (the follow-up
// action of "AttackSwipe") or a "Strafe" approach get no line of their own.
inline Combat ClassifyName(const char* name) {
    if (!name || !*name) return Combat::None;
    bool skip = false, attack = false, heavy = false, roar = false, summon = false, appear = false;
    ForEachWord(name, [&](const char* w) {
        if (WordIs(w, {"end", "ending", "recover", "recovery", "return", "idle", "evade", "dodge", "block", "parry",
                       "stun", "stunned", "flinch", "turn", "move", "moveto", "strafe", "walk", "run", "jog", "death",
                       "die", "dead", "hit", "impact", "knockback", "knockdown", "fall", "land", "loop", "exit",
                       "retreat", "backoff", "wander", "patrol", "follow", "approach", "close", "reposition", "dash",
                       "teleport", "fly", "hover", "climb", "flee", "pain", "react", "reaction", "stagger", "despawn",
                       "desummon", "sleep", "dormant", "wait", "pause", "look", "glance"}))
            skip = true;
        else if (WordIs(w, {"summon", "summons", "spawner", "call", "calls", "reinforce", "reinforcements"}))
            summon = true;
        else if (WordIs(w, {"spawn", "emerge", "appear", "reveal", "rise", "arrive"}))
            appear = true;
        else if (WordIs(w, {"roar", "taunt", "scream", "howl", "shout", "bellow", "screech", "yell", "warcry", "rage",
                            "enrage", "enraged", "battlecry"}))
            roar = true;
        else if (WordIs(w, {"heavy", "slam", "smash", "unblockable", "power", "super", "special", "stomp", "ground",
                            "leap", "jump", "pounce", "crush", "quake", "earthquake", "shockwave", "nova", "charge",
                            "charged", "overhead", "uppercut", "explode", "explosion", "ultimate"}))
            heavy = true;
        else if (WordIs(w, {"attack", "atk", "swipe", "strike", "shoot", "shot", "throw", "toss", "bite", "lunge",
                            "stab", "slash", "spin", "grab", "projectile", "fire", "cast", "blast", "punch", "kick",
                            "combo", "sweep", "jab", "breath", "spit", "melee", "ranged", "claw", "chop", "swing",
                            "thrust", "backhand", "headbutt", "tail", "beam", "barrage", "volley", "bomb", "spray"}))
            attack = true;
        return false;
    });
    if (skip) return Combat::None;
    if (summon) return Combat::Summon;
    if (roar) return Combat::Roar;
    if (appear) return Combat::Appear;
    if (heavy) return Combat::Heavy;
    if (attack) return Combat::Attack;
    return Combat::None;
}

// The action: its ID first (the designer's name for the move), else its MoveState (the state it plays). A non-zero
// AttackType makes an action with no telling name an attack (the combat manager counts it as one), unless a name says
// it is something else (a move, the end of a move).
inline Combat ClassifyAction(const char* id, const char* moveState, int attackType) {
    Combat c = ClassifyName(id);
    if (c == Combat::None) c = ClassifyName(moveState);
    if (c != Combat::None) return c;
    if (attackType >= 1 && attackType <= 4) {
        bool skip = false;  // an approach / end action registered as an attack
        for (const char* n : {id, moveState})
            if (n && *n)
                ForEachWord(n, [&](const char* w) {
                    if (WordIs(w, {"end", "recover", "idle", "evade", "block", "stunned", "turn", "move", "moveto",
                                   "strafe", "walk", "run", "jog", "retreat", "approach", "follow", "close"}))
                        skip = true;
                    return skip;
                });
        return skip ? Combat::None : Combat::Attack;
    }
    return Combat::None;
}

inline const char* CombatText(Combat c) {
    switch (c) {
        case Combat::Attack: return "Enemy attack";
        case Combat::Heavy: return "Heavy attack coming";
        case Combat::Roar: return "Roar";
        case Combat::Summon: return "Summoning";
        case Combat::Appear: return "Enemies appearing";
        case Combat::Alert: return "Enemy alerted";
        default: return "";
    }
}
inline Prio CombatPrio(Combat c) {
    return c == Combat::Attack || c == Combat::Heavy ? Prio::Attack : Prio::Alert;
}
// With the boss's name (the boss manager's registered boss): "Absalom: attack", "Absalom: heavy attack", ...
inline std::string CombatCaption(Combat c, const char* boss) {
    if (!boss || !*boss || c == Combat::None) return CombatText(c);
    const char* what = c == Combat::Attack   ? "attack"
                       : c == Combat::Heavy  ? "heavy attack"
                       : c == Combat::Roar   ? "roar"
                       : c == Combat::Summon ? "summoning"
                       : c == Combat::Appear ? "appearing"
                                             : "alerted";
    std::string s(boss);
    if (s.size() > 32) s.resize(32);
    return s + ": " + what;
}

// Where a combat event comes from (captions.cpp's hooks).
enum class Source : uint8_t { Action, ScriptAttack, Alert, Spawn };

// A combat caption only for an actor the game counts as hostile to Death (`hostile`: the game's isEnemy(actor, Death),
// faction IDs; false for NPCs, allies, Death's summons, Despair, the Soul Splitter body and the dead), and for an
// action / attack / alert only when Death is its target (`targetsDeath`). An encounter spawn has no target yet.
inline bool CombatShown(Source s, bool hostile, bool targetsDeath) {
    if (!hostile) return false;
    return s == Source::Spawn || targetsDeath;
}

// ---- Where a source is, relative to the view

enum class Side : uint8_t { None, Left, Right, Behind };  // None = ahead (or no place)

struct Vec {
    float x = 0, y = 0, z = 0;
};
constexpr Vec Sub(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
constexpr float Dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr Vec Cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

// A source in the game world seen from the rendered camera (game units, Z up): only the horizontal angle counts.
// `forward` and `right` are the camera's axes (the view matrix's -back and right rows). Ahead within 35 degrees of
// the view direction (no direction shown), behind from 125 degrees, else left / right.
inline Side SideOnScreen(Vec cam, Vec forward, Vec right, Vec at) {
    Vec rel = Sub(at, cam);
    rel.z = 0;
    forward.z = 0;
    right.z = 0;
    float lr = std::sqrt(Dot(rel, rel)), lf = std::sqrt(Dot(forward, forward)), lright = std::sqrt(Dot(right, right));
    if (!(lr > 1.0f) || !(lf > 1e-4f) || !(lright > 1e-4f) || !std::isfinite(lr)) return Side::None;
    float f = Dot(rel, forward) / (lr * lf), r = Dot(rel, right) / (lr * lright);
    float deg = std::atan2(r, f) * 57.29578f;
    float a = std::fabs(deg);
    if (a <= 35) return Side::None;
    if (a >= 125) return Side::Behind;
    return deg > 0 ? Side::Right : Side::Left;
}

// Where a sound is in Wwise's terms (world sounds): listener front / top vectors and positions as the game gave them
// to Wwise (left-handed: right = top x front). None for a sound in front (or at the listener, or a 2D sound).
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

// The line as shown: the side as an arrow in front (left) or behind (right) the text when the font has the arrow
// glyphs (U+25C4 / U+25BA, UTF-8), else "<" / ">"; ", behind" after the text for behind; nothing for ahead. In square
// brackets, as sounds are written in subtitles: "[Roar] >", "[Roar, behind]".
inline std::string LineText(const char* text, Side side, bool arrows) {
    std::string t = "[" + std::string(text ? text : "") + (side == Side::Behind ? ", behind]" : "]");
    switch (side) {
        case Side::Left: return (arrows ? "\xE2\x97\x84 " : "< ") + t;
        case Side::Right: return t + (arrows ? " \xE2\x96\xBA" : " >");
        default: return t;
    }
}

// ---- The lines on screen: at most kMax, newest at the bottom. The same caption again refreshes its line (time, side,
// priority) in place instead of adding one. A full board drops its lowest-priority line (the oldest of those) for a
// new line of the same or a higher priority; a lower one is not shown. Lines hold kHold seconds, fade in over kFadeIn
// and out over kFadeOut.
struct Board {
    static constexpr int kMax = 3;
    static constexpr double kHold = 2.0, kFadeIn = 0.15, kFadeOut = 0.5;
    struct Line {
        char text[64] = {};
        Side side = Side::None;
        Prio prio = Prio::World;
        double shown = 0, until = 0;
    };
    Line lines[kMax] = {};
    int n = 0;

    // False if the line was not shown (a full board of higher-priority lines).
    bool Add(const char* text, Side side, Prio prio, double now) {
        if (!text || !*text) return false;
        for (int i = 0; i < n; ++i)
            if (std::strcmp(lines[i].text, text) == 0) {
                lines[i].side = side;
                if (prio > lines[i].prio) lines[i].prio = prio;
                if (now >= lines[i].until) lines[i].shown = now - kFadeIn;  // fading out: back up at once
                lines[i].until = now + kHold;
                return true;
            }
        if (n == kMax) {
            int low = 0;
            for (int i = 1; i < n; ++i)
                if (lines[i].prio < lines[low].prio) low = i;
            if (lines[low].prio > prio) return false;
            for (int i = low + 1; i < n; ++i) lines[i - 1] = lines[i];
            --n;
        }
        Line& l = lines[n++];
        l = Line{};
        std::snprintf(l.text, sizeof l.text, "%s", text);
        l.side = side;
        l.prio = prio;
        l.shown = now;
        l.until = now + kHold;
        return true;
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

// ---- Where the lines go: the subtitles' place at the bottom centre. The bottom of the lowest line starts at
// kDefaultBottom of the screen height and, while lines are up, only moves up, to clear what is drawn there (the subtitle
// line, the boss health bar): obstacles are the rects (pixels) that overlap the caption column horizontally and reach
// above the lines' bottom while their own bottom is below the top of the caption area. It never goes above kHighest.
// A new screen size and an empty board (Reset) start over.
struct Rect {
    double l = 0, t = 0, r = 0, b = 0;
};
struct Anchor {
    // Of the screen height. kDefaultBottom: where the first subtitle line ends (its movie is the bottom 150 of 720 stage
    // units, the text in it at 44 to 71). The button prompts keep off the lines (fixes/hud.cpp).
    static constexpr double kDefaultBottom = 0.89, kHighest = 0.5, kGap = 0.012;
    static constexpr double kColumn = 0.5;  // the caption column: this share of the screen width, centred
    int w = 0, h = 0;
    double bottom = 0;  // pixels
    void Size(int sw, int sh) {
        if (sw == w && sh == h) return;
        w = sw;
        h = sh;
        bottom = sh * kDefaultBottom;
    }
    void Reset() { bottom = h * kDefaultBottom; }
    // `area`: the height the lines take (pixels). True if the place moved.
    bool Clear(const Rect& o, double area) {
        if (w <= 0 || h <= 0 || !(o.r > o.l) || !(o.b > o.t)) return false;
        double cl = w * (1 - kColumn) / 2, cr = w - cl;
        if (o.r <= cl || o.l >= cr) return false;  // beside the column
        double gap = h * kGap;
        if (o.t >= bottom + gap * 0.5) return false;   // below the lines (with room)
        if (o.b <= bottom - area) return false;        // above the caption area
        double want = std::fmax(o.t - gap, h * kHighest);
        if (want >= bottom) return false;
        bottom = want;
        return true;
    }
};

// Line i (0 = top) of n lines, each `lineH` high with `gap` between them, ending at `bottom`: its top (pixels).
inline double LineTop(int i, int n, double bottom, double lineH, double gap) {
    return bottom - (n - i) * lineH - (n - 1 - i) * gap;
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

    // Every sound event (`caption`: a caption came, from a rule or the combat captions).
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
}  // namespace captionlogic
