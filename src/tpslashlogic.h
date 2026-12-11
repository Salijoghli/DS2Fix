#pragma once
// Teleport Slash on the lock-on target (fixes/tpslash.cpp). Pure logic, unit tested in tests/test_tpslash.cpp.
#include <algorithm>
#include <cmath>

namespace tpslash {

// The skill's target search (death/skill_teleport_slash, mTargetEffect in scripts.obsp): an AOESelectorCEffect with
// Radius 1200, Height 60 and one child effect (an EventCEffect 'onTeleportSlashFound'). No other selector in the
// game's scripts has these values; the hook only touches a selector that matches all three.
inline constexpr float kRadius = 1200.0f, kHeight = 60.0f;

inline bool IsTeleportSlashSearch(float radius, float height, int childEffects) {
    return std::fabs(radius - kRadius) < 0.5f && std::fabs(height - kHeight) < 0.5f && childEffects == 1;
}

// The search's found list in the order its event goes to the script, which keeps the first target with the best
// score. Moves `target` to the front (the others keep their order). Returns its old index, -1 if it isn't in the list
// (or the list / target is empty): then nothing changes.
template <class T>
int MoveToFront(T* list, int count, T target) {
    if (!list || count <= 0 || !target) return -1;
    for (int i = 0; i < count; ++i) {
        if (list[i] != target) continue;
        if (i > 0) std::rotate(list, list + i, list + i + 1);
        return i;
    }
    return -1;
}

}  // namespace tpslash
