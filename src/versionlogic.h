#pragma once
// The DS2Fix version as players see it in game (the Mod Settings page's bottom bar and the F2 window's title), from
// what tools/version.cmake writes at build time: `git describe --tags --always --dirty` and the newest release tag.
//   a release build (the tag itself, as CI builds it):  "v0.7.4"                -> "0.7.4"
//   a build after a release:                           "v0.7.4-3-g8f3f433a"    -> "0.7.4 dev 8f3f433a"
//   a working tree with changes:                       "...-dirty"             -> "... modified"
// The base of a dev build is the newest release tag (`newest`) when it is newer than the one git describe found: the
// releases are tagged on main, so on a branch that never had them describe finds an old tag (test/v05 said
// "v0.6.1-312-g8f3f433a" after v0.7.4). No tag at all (describe gives the bare hash): "dev <hash>".
#include <string>
#include <string_view>
#include <vector>

namespace versionlogic {

// "v0.7.4" / "0.7.4" -> {0, 7, 4}; empty when it isn't a version.
inline std::vector<int> Parts(std::string_view tag) {
    if (!tag.empty() && (tag[0] == 'v' || tag[0] == 'V')) tag.remove_prefix(1);
    std::vector<int> out;
    int n = 0;
    bool digit = false;
    for (char c : tag) {
        if (c >= '0' && c <= '9') {
            n = n * 10 + (c - '0');
            digit = true;
        } else if (c == '.' && digit) {
            out.push_back(n);
            n = 0;
            digit = false;
        } else {
            return {};
        }
    }
    if (!digit || out.empty()) return {};  // at least "major.minor" (a bare hash of digits is no version)
    out.push_back(n);
    return out;
}

inline std::string Bare(std::string_view tag) {
    if (!tag.empty() && (tag[0] == 'v' || tag[0] == 'V')) tag.remove_prefix(1);
    return std::string(tag);
}

inline std::string Display(std::string_view describe, std::string_view newest = {}) {
    bool dirty = false;
    constexpr std::string_view kDirty = "-dirty";
    if (describe.size() > kDirty.size() && describe.substr(describe.size() - kDirty.size()) == kDirty) {
        dirty = true;
        describe.remove_suffix(kDirty.size());
    }
    const char* mod = dirty ? " modified" : "";
    if (describe.empty() || describe == "unknown") return std::string("unknown") + mod;
    // <tag>-<n>-g<hash>
    std::string_view tag = describe, hash;
    size_t g = describe.rfind("-g");
    if (g != std::string_view::npos) {
        size_t dash = describe.rfind('-', g - 1);
        if (dash != std::string_view::npos && dash < g) {
            std::string_view count = describe.substr(dash + 1, g - dash - 1);
            bool num = !count.empty();
            for (char c : count) num = num && c >= '0' && c <= '9';
            if (num) {
                tag = describe.substr(0, dash);
                hash = describe.substr(g + 2);
            }
        }
    }
    std::vector<int> have = Parts(tag);
    if (have.empty()) return "dev " + std::string(describe) + mod;  // no tag: the bare hash
    if (hash.empty()) return Bare(tag) + mod;                      // a release build
    std::string base = Bare(tag);
    std::vector<int> nv = Parts(newest);
    if (!nv.empty() && nv > have) base = Bare(newest);
    return base + " dev " + std::string(hash) + mod;
}

}  // namespace versionlogic
