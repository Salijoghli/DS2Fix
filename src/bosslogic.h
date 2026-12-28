#pragma once
// The dev toolkit's boss command (boss=<name>, src/fixes/devtools.cpp): the table lookup and when to fall back or give
// up. Pure (unit tested). The table is devplaces::kBosses (tools/devplaces.py, bosses).
#include <cctype>
#include <string>
#include <vector>

#include "devplaces_list.h"
#include "wherelogic.h"

namespace bosslogic {
// Gameplay seconds the start (Death inside the trigger, the event, the region's load) gets before the external call is
// made / the command gives up; a scene playing or a loading screen doesn't count (only gameplay time does).
inline double StartWait(const devplaces::Boss& b) {
    std::string k = b.kind;
    return k == "call" ? 0.0 : k == "load" ? 30.0 : 12.0;
}
// Gameplay seconds without him before his spawn point is asked itself (after a call the level script's own intro comes first, after an event its
// delays: Wicked K. comes 25 s after his call, asked for as well by then there were two).
inline double SpawnWait(const devplaces::Boss& b) {
    const std::string kind = b.kind;
    return kind == "call" ? 35.0 : kind == "event" ? 12.0 : 6.0;
}
inline constexpr double kWakeWait = 2.5;   // ... with him there, but not registered, before he is woken
inline constexpr double kCallWait = 45;    // gameplay seconds after the external call
inline constexpr double kTimeout = 600;    // real seconds from the start: scenes and videos included

// The boss for `name`: its key (no case), else the only key that starts with it, else the only label that contains it.
// -1 if none or several match (*ambiguous true when several).
inline int Find(const std::string& name, bool* ambiguous = nullptr) {
    if (ambiguous) *ambiguous = false;
    if (name.empty()) return -1;
    auto lower = [](std::string s) {
        for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    std::string n = lower(name);
    int i = 0, prefix = -1, prefixes = 0, label = -1, labels = 0;
    for (auto& b : devplaces::kBosses) {
        std::string k = lower(b.key);
        if (k == n) return i;
        if (k.rfind(n, 0) == 0) prefix = i, ++prefixes;
        if (lower(b.label).find(n) != std::string::npos) label = i, ++labels;
        ++i;
    }
    if (prefixes == 1) return prefix;
    if (prefixes == 0 && labels == 1) return label;
    if (ambiguous) *ambiguous = prefixes > 1 || (prefixes == 0 && labels > 1);
    return -1;
}

// "archon/skip" -> name "archon", skip true (skip the scenes DS2Fix may skip on the way).
inline std::string ParseArg(const std::string& arg, bool& skip) {
    skip = false;
    size_t slash = arg.find('/');
    if (slash == std::string::npos) return arg;
    std::string opt = arg.substr(slash + 1);
    skip = wherelogic::IEq(opt.c_str(), "skip");
    return arg.substr(0, slash);
}

// One line per boss for boss=list.
inline std::vector<std::string> ListLines() {
    std::vector<std::string> out;
    for (auto& b : devplaces::kBosses) {
        std::string s = std::string(b.key) + ": " + b.label + " (" + devplaces::kRegions[b.region].name + ", " + b.kind;
        if (b.object[0]) s += std::string(" ") + b.object;
        if (b.event[0]) s += std::string("/") + b.event;
        if (b.callScript[0]) s += std::string("; call ") + b.callScript + "/" + b.callName;
        out.push_back(s + ")");
    }
    return out;
}

// The flags of boss `boss` (indices into kBossFlags).
inline std::vector<int> Flags(int boss) {
    std::vector<int> out;
    int i = 0;
    for (auto& f : devplaces::kBossFlags) {
        if (f.boss == boss) out.push_back(i);
        ++i;
    }
    return out;
}
inline std::vector<int> Objectives(int boss) {
    std::vector<int> out;
    int i = 0;
    for (auto& o : devplaces::kBossObjectives) {
        if (o.boss == boss) out.push_back(i);
        ++i;
    }
    return out;
}

// The world name a flag is written under before the travel, while Death is in `current` (Death's world's own name,
// "" if none): the live name when the flag is in Death's world (the save keys flags by that name), "Global" as is,
// else the boss world's file name (the game's world names are the lower-case file names: "z3_world").
inline std::string FlagWorld(const devplaces::BossFlag& f, const devplaces::Boss& b, const std::string& current) {
    const auto& w = devplaces::kWorlds[b.world];
    if (!wherelogic::IEq(f.world, w.script)) return f.world;
    if (!current.empty() && wherelogic::IEq(current.c_str(), w.script)) return current;
    return w.file;
}

// What the waiting boss command does next.
enum class Step { Wait, Call, Done, Fail };
struct Progress {
    bool bossNew = false;      // a live boss is registered that wasn't when the command started
    double played = 0;         // gameplay seconds since the start
    double total = 0;          // real seconds since the start
    bool hasCall = false;      // the boss has an external call
    bool called = false;       // ... made
    double playedSinceCall = 0;
};
inline Step Next(const devplaces::Boss& b, const Progress& p) {
    if (p.bossNew) return Step::Done;
    if (p.total > kTimeout) return Step::Fail;
    if (!p.called) {
        if (p.played < StartWait(b)) return Step::Wait;
        return p.hasCall ? Step::Call : Step::Fail;
    }
    return p.playedSinceCall < kCallWait ? Step::Wait : Step::Fail;
}
}  // namespace bosslogic
