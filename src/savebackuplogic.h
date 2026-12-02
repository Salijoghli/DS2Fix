#pragma once
// Save backup naming, ordering and pruning (fixes::savebackup). No Windows or game dependencies: unit-tested.
//
// Backups are named "dssave<slot> YYYY-MM-DD HH-MM-SS lvl<level>.dsav" (local time of the backup; " lvl.." left out
// when the save's level can't be read; " (2)", " (3)", ... before ".dsav" if that name is taken). Per slot the newest
// `keep` are kept: newest = latest time stamp in the name, then latest file creation time, then name.
#include <algorithm>
#include <cstdint>
#include <cwchar>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace savebackuplogic {
constexpr int kKeep = 20, kKeepMin = 1, kKeepMax = 100;  // backups kept per slot (fixed; the probe sets others)
constexpr uint32_t kVersion = 0x8000000D;
constexpr size_t kLevelOffset = 0x23;  // tools/savelevel.py: header+0x2C, Death's level

inline wchar_t Lower(wchar_t c) { return (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c - L'A' + L'a') : c; }

inline bool IEquals(std::wstring_view a, std::wstring_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (Lower(a[i]) != Lower(b[i])) return false;
    return true;
}

// Last path component ('\' or '/').
inline std::wstring_view FileName(std::wstring_view path) {
    size_t p = path.find_last_of(L"\\/");
    return p == std::wstring_view::npos ? path : path.substr(p + 1);
}

// Folder part without the trailing separator ("" if none).
inline std::wstring_view Parent(std::wstring_view path) {
    size_t p = path.find_last_of(L"\\/");
    return p == std::wstring_view::npos ? std::wstring_view{} : path.substr(0, p);
}

// Slot number of a save file ("dssave0.dsav", any case, path allowed), -1 for anything else (Debug Saves names, temp
// files, backups).
inline int SlotOf(std::wstring_view path) {
    std::wstring_view n = FileName(path);
    constexpr std::wstring_view kPre = L"dssave", kExt = L".dsav";
    if (n.size() <= kPre.size() + kExt.size() || !IEquals(n.substr(0, kPre.size()), kPre) ||
        !IEquals(n.substr(n.size() - kExt.size()), kExt))
        return -1;
    std::wstring_view digits = n.substr(kPre.size(), n.size() - kPre.size() - kExt.size());
    if (digits.size() > 3) return -1;
    int v = 0;
    for (wchar_t c : digits) {
        if (c < L'0' || c > L'9') return -1;
        v = v * 10 + (c - L'0');
    }
    return v;
}

// Death's level from a save's header, 0 if the data isn't a known save (magic, byte order, version, sane range).
inline int LevelOf(const uint8_t* d, size_t n) {
    if (!d || n < kLevelOffset + 4 || d[0] != 'D' || d[1] != 'S' || d[2] != 'A' || d[3] != 'V' || d[4] != 0) return 0;
    auto u32 = [d](size_t o) {
        return static_cast<uint32_t>(d[o]) | static_cast<uint32_t>(d[o + 1]) << 8 | static_cast<uint32_t>(d[o + 2]) << 16 |
               static_cast<uint32_t>(d[o + 3]) << 24;
    };
    if (u32(5) != kVersion) return 0;
    uint32_t lv = u32(kLevelOffset);
    return lv >= 1 && lv <= 200 ? static_cast<int>(lv) : 0;
}

// True for an fopen mode that writes (w, a or +).
template <class Ch>
bool IsWriteMode(const Ch* mode) {
    if (!mode) return false;
    for (; *mode; ++mode)
        if (*mode == 'w' || *mode == 'a' || *mode == '+') return true;
    return false;
}

struct Stamp {
    int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
};

inline std::wstring StampText(const Stamp& t) {
    return std::format(L"{:04}-{:02}-{:02} {:02}-{:02}-{:02}", t.year, t.month, t.day, t.hour, t.minute, t.second);
}

// "dssave0 2026-11-30 21-15-07 lvl24.dsav"; dup > 1 adds " (dup)".
inline std::wstring BackupName(int slot, const Stamp& t, int level, int dup = 1) {
    std::wstring s = std::format(L"dssave{} {}", slot, StampText(t));
    if (level > 0) s += std::format(L" lvl{}", level);
    if (dup > 1) s += std::format(L" ({})", dup);
    return s + L".dsav";
}

// A backup's slot and time stamp text ("2026-11-30 21-15-07") from its file name; false for other files.
inline bool ParseBackupName(std::wstring_view name, int* slot, std::wstring* stamp) {
    constexpr std::wstring_view kPre = L"dssave", kExt = L".dsav";
    if (name.size() < kPre.size() + kExt.size() || !IEquals(name.substr(0, kPre.size()), kPre) ||
        !IEquals(name.substr(name.size() - kExt.size()), kExt))
        return false;
    size_t i = kPre.size();
    int v = 0, nd = 0;
    while (i < name.size() && name[i] >= L'0' && name[i] <= L'9' && nd < 3) v = v * 10 + (name[i++] - L'0'), ++nd;
    if (!nd || i >= name.size() || name[i] != L' ') return false;
    ++i;
    // YYYY-MM-DD HH-MM-SS
    constexpr std::wstring_view kShape = L"0000-00-00 00-00-00";
    if (name.size() < i + kShape.size() + kExt.size()) return false;
    for (size_t k = 0; k < kShape.size(); ++k) {
        wchar_t c = name[i + k];
        if (kShape[k] == L'0' ? (c < L'0' || c > L'9') : c != kShape[k]) return false;
    }
    if (slot) *slot = v;
    if (stamp) *stamp = std::wstring(name.substr(i, kShape.size()));
    return true;
}

struct Entry {
    std::wstring name;     // file name in the backup folder
    uint64_t created = 0;  // file creation time (FILETIME ticks), tie-breaker within one second
};

// Backups of one slot, newest first. Names that don't parse sort last.
inline void SortNewestFirst(std::vector<Entry>& v) {
    auto key = [](const Entry& e) {
        std::wstring st;
        ParseBackupName(e.name, nullptr, &st);
        return st;
    };
    std::stable_sort(v.begin(), v.end(), [&](const Entry& a, const Entry& b) {
        std::wstring ka = key(a), kb = key(b);
        if (ka != kb) return ka > kb;
        if (a.created != b.created) return a.created > b.created;
        return a.name > b.name;
    });
}

// Names to delete so that `keep` (clamped to kKeepMin..kKeepMax) of one slot's backups remain, oldest first.
inline std::vector<std::wstring> ToPrune(std::vector<Entry> v, int keep) {
    keep = std::clamp(keep, kKeepMin, kKeepMax);
    SortNewestFirst(v);
    std::vector<std::wstring> out;
    for (size_t i = v.size(); i > static_cast<size_t>(keep); --i) out.push_back(v[i - 1].name);
    return out;
}

// Backup folder for a save at `savePath`: "<...>\Darksiders2\DS2Fix backups" for the game's layout
// "<...>\Darksiders2\<steam id>\dssave0.dsav" (one level above the account folder, so they never end up in a folder
// Steam Cloud syncs); a save directly in a "Darksiders2" folder gets a subfolder there.
inline std::wstring BackupDirFor(std::wstring_view savePath) {
    constexpr std::wstring_view kName = L"DS2Fix backups";
    std::wstring_view dir = Parent(savePath);
    if (IEquals(FileName(dir), L"Darksiders2")) return std::wstring(dir) + L"\\" + std::wstring(kName);
    std::wstring_view up = Parent(dir);
    if (up.empty()) return std::wstring(dir) + L"\\" + std::wstring(kName);
    return std::wstring(up) + L"\\" + std::wstring(kName);
}
}  // namespace savebackuplogic
