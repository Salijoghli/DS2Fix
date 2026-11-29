#pragma once
// Pure logic of the sound fixes (src/fixes/audio.cpp) and the roll sound probe (src/soundtest.cpp), unit-tested.
#include <cstdint>
#include <cstring>

namespace audiologic {
// Wwise memory pools DS2Fix gives the sound engine at least (the game asks for 8 MB each, half of Wwise's own 16 MB
// defaults). Different sizes, so the pool list in DS2Fix.log can tell them apart.
inline constexpr uint32_t kDefaultPoolBytes = 32u << 20;  // events, playing instances, game objects, ...
inline constexpr uint32_t kLowerPoolBytes = 48u << 20;    // voices: decoders, mixing and stream buffers

// Never shrink what the game asks for.
constexpr uint32_t RaisedPool(uint32_t game, uint32_t want) { return game < want ? want : game; }

// [Audio] VoiceLimit: "Game" keeps the Wwise project's limit, a number raises it to at least that many voices.
// 0 = the limit stays as it is.
inline constexpr const wchar_t* kVoiceChoices[] = {L"Game", L"256", L"512"};
constexpr int VoiceChoiceValue(int index) { return index == 1 ? 256 : index == 2 ? 512 : 0; }
constexpr uint16_t VoiceLimitFor(int want, uint16_t project) {
    return want > 0 && project < want ? static_cast<uint16_t>(want) : project;
}

// A pool counts as nearly full from this share of its size on.
constexpr bool PoolNearlyFull(uint32_t used, uint32_t reserved) {
    return reserved > 0 && static_cast<uint64_t>(used) * 100 >= static_cast<uint64_t>(reserved) * 95;
}

// Roll probe: which sound events (by name) were posted in which roll, so the summary can say "event X in 9 of 10
// rolls". Rolls are numbered 0..63 per phase.
struct Tally {
    static constexpr int kMaxNames = 48;
    struct Entry {
        char name[64];
        uint64_t rolls;  // bit r = posted at least once in roll r
        int posts;
    };
    Entry e[kMaxNames] = {};
    int n = 0;
    int dropped = 0;  // posts of names past kMaxNames

    void Add(const char* name, int roll) {
        if (!name || roll < 0 || roll >= 64) return;
        for (int i = 0; i < n; ++i)
            if (std::strncmp(e[i].name, name, sizeof e[i].name - 1) == 0) {
                e[i].rolls |= 1ull << roll;
                ++e[i].posts;
                return;
            }
        if (n == kMaxNames) {
            ++dropped;
            return;
        }
        Entry& x = e[n++];
        std::strncpy(x.name, name, sizeof x.name - 1);
        x.name[sizeof x.name - 1] = 0;
        x.rolls = 1ull << roll;
        x.posts = 1;
    }
    static int Bits(uint64_t v) {
        int c = 0;
        for (; v; v &= v - 1) ++c;
        return c;
    }
    int RollsWith(int i) const { return Bits(e[i].rolls); }
    void Clear() { *this = Tally{}; }
};

// The roll probe's verdict for one event seen in a phase: it belongs to the roll when it came in most rolls (a sound
// that comes with every roll); missing in some of those rolls = a dropped roll sound.
constexpr bool RollEvent(int rollsWith, int rolls) { return rolls > 0 && rollsWith * 2 > rolls; }
}  // namespace audiologic
