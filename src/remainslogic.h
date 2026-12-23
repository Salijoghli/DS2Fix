#pragma once
// Which bodies Death walks through (src/fixes/remains.cpp): the loose bones of a killed skeleton.
#include <string_view>

namespace remainslogic {
constexpr int kCharacterBody = 2;  // the game body's type byte: characters (1 and 7 are level geometry, 3 objects)

// Every skeleton type has it in its class name (skeleton/skeleton, skeleton_soldier/..., ice_skeleton/...,
// iceskeleton_dlc/...). Names compare without case.
inline bool IsSkeletonClass(std::string_view cls) {
    constexpr std::string_view kPart = "skeleton";
    for (size_t at = 0; at + kPart.size() <= cls.size(); ++at) {
        size_t i = 0;
        for (; i < kPart.size(); ++i) {
            char a = cls[at + i];
            if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
            if (a != kPart[i]) break;
        }
        if (i == kPart.size()) return true;
    }
    return false;
}

// `hitPoints`: whether the object has that member, and its value.
inline bool IsRemains(int bodyType, std::string_view cls, bool hasHitPoints, double hitPoints) {
    return bodyType == kCharacterBody && hasHitPoints && hitPoints <= 0 && IsSkeletonClass(cls);
}
}  // namespace remainslogic
