#pragma once
// Diagnostics helpers with no Windows or game dependencies (unit-tested): log rotation and dump naming / pruning,
// warning classification of log lines, anonymisation of text files for the problem report, and a store-only zip
// writer / reader for that report.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace diaglogic {
constexpr int kKeepLogs = 5;   // DS2Fix.log + DS2Fix.1.log .. DS2Fix.4.log
constexpr int kKeepDumps = 5;  // per kind (crash, hang)

struct DateTime {
    int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
};

// "2026-11-30_15-20-21": sorts by time as text.
inline std::string Stamp(const DateTime& t) {
    char b[32];
    std::snprintf(b, sizeof b, "%04d-%02d-%02d_%02d-%02d-%02d", t.year, t.month, t.day, t.hour, t.minute, t.second);
    return b;
}
inline std::wstring WStamp(const DateTime& t) {
    std::string s = Stamp(t);
    return std::wstring(s.begin(), s.end());
}

// ---- log rotation
// The renames that keep the last `keep` runs, run at startup before the new log is opened: DS2Fix.<keep-1>.log is
// removed (`remove`), then DS2Fix.<keep-2>.log -> DS2Fix.<keep-1>.log, ..., DS2Fix.log -> DS2Fix.1.log (in this order,
// so no rename overwrites a file that is still to be moved). `stem` is the path without ".log".
struct Rotation {
    std::wstring remove;
    std::vector<std::pair<std::wstring, std::wstring>> renames;  // from, to
};
inline std::wstring RotatedName(const std::wstring& stem, const std::wstring& ext, int n) {
    return n == 0 ? stem + ext : stem + L"." + std::to_wstring(n) + ext;
}
inline Rotation RotationPlan(const std::wstring& stem, const std::wstring& ext, int keep) {
    Rotation r;
    if (keep < 1) keep = 1;
    if (keep == 1) {
        r.remove = RotatedName(stem, ext, 0);
        return r;
    }
    r.remove = RotatedName(stem, ext, keep - 1);
    for (int n = keep - 2; n >= 0; --n) r.renames.push_back({RotatedName(stem, ext, n), RotatedName(stem, ext, n + 1)});
    return r;
}

// ---- dumps: "<prefix><stamp><suffix>", e.g. DS2Fix_crash_2026-11-30_15-20-21.dmp
inline bool IsDigit(wchar_t c) { return c >= L'0' && c <= L'9'; }
// Whether `s` is a stamp as Stamp() writes it (digits in place, '-' and '_' separators).
inline bool IsStamp(std::wstring_view s) {
    constexpr std::wstring_view kShape = L"0000-00-00_00-00-00";
    if (s.size() != kShape.size()) return false;
    for (size_t i = 0; i < s.size(); ++i)
        if (kShape[i] == L'0' ? !IsDigit(s[i]) : s[i] != kShape[i]) return false;
    return true;
}
// A name "<prefix><stamp><suffix>" (optionally " (2)" etc. before the suffix is not produced; exact shape only).
inline bool IsStampedName(std::wstring_view name, std::wstring_view prefix, std::wstring_view suffix) {
    if (name.size() < prefix.size() + suffix.size()) return false;
    if (name.substr(0, prefix.size()) != prefix || name.substr(name.size() - suffix.size()) != suffix) return false;
    return IsStamp(name.substr(prefix.size(), name.size() - prefix.size() - suffix.size()));
}
// The names (of `names`, file names only) to delete so that at most `keep` stamped names remain: the oldest ones.
inline std::vector<std::wstring> PruneOldest(std::vector<std::wstring> names, std::wstring_view prefix,
                                             std::wstring_view suffix, int keep) {
    std::erase_if(names, [&](const std::wstring& n) { return !IsStampedName(n, prefix, suffix); });
    std::sort(names.begin(), names.end());
    if (keep < 0) keep = 0;
    if (names.size() <= static_cast<size_t>(keep)) return {};
    names.resize(names.size() - static_cast<size_t>(keep));
    return names;
}
// The newest `count` stamped names, newest first.
inline std::vector<std::wstring> Newest(std::vector<std::wstring> names, std::wstring_view prefix,
                                        std::wstring_view suffix, size_t count) {
    std::erase_if(names, [&](const std::wstring& n) { return !IsStampedName(n, prefix, suffix); });
    std::sort(names.begin(), names.end(), std::greater<>());
    if (names.size() > count) names.resize(count);
    return names;
}

// ---- log line classification
inline char LowerA(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }
inline size_t IFind(std::string_view hay, std::string_view needle, size_t from = 0) {
    if (needle.empty()) return from <= hay.size() ? from : std::string_view::npos;
    for (size_t i = from; i + needle.size() <= hay.size(); ++i) {
        size_t k = 0;
        while (k < needle.size() && LowerA(hay[i + k]) == LowerA(needle[k])) ++k;
        if (k == needle.size()) return i;
    }
    return std::string_view::npos;
}

enum class Level { Info, Warning, Error };
// Lines written with plain logger::Info that report something not working ("failed to hook", "not found", "could not
// ...", "NOT applied", an exception) count as warnings in the run summary. Test probe lines ("XxxTest: ...") have their
// own RESULT lines and don't count.
inline Level Classify(std::string_view line) {
    if (line.starts_with("ERROR:") || line.starts_with("CRASH") || line.starts_with("HANG")) return Level::Error;
    if (line.starts_with("WARNING:")) return Level::Warning;
    size_t colon = line.find(':');
    if (colon != std::string_view::npos && colon >= 4 && line.substr(colon - 4, 4) == "Test") return Level::Info;
    static constexpr std::string_view kWords[] = {"fail",        "not found",   "error",      "unreadable",
                                                  "invalid",     "not valid",   "ambiguous",  "could not",
                                                  "couldn't",    "can't",       "cannot",     "exception",
                                                  "different game version"};
    for (auto w : kWords)
        if (IFind(line, w) != std::string_view::npos) return Level::Warning;
    for (auto w : {"NOT applied", "NOT installed", "NOT available", "NOT raised"})
        if (line.find(w) != std::string_view::npos) return Level::Warning;
    return Level::Info;
}

// ---- anonymisation (text files in the problem report)
struct Replacement {
    std::string from, to;
    bool word = false;  // whole word only (a user or computer name), else anywhere (a path)
};
inline bool IsWordChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
           static_cast<unsigned char>(c) >= 0x80;
}
inline void ReplaceAllI(std::string& s, const Replacement& r) {
    if (r.from.empty()) return;
    size_t at = 0;
    while ((at = IFind(s, r.from, at)) != std::string::npos) {
        size_t end = at + r.from.size();
        if (r.word && ((at > 0 && IsWordChar(s[at - 1])) || (end < s.size() && IsWordChar(s[end])))) {
            at = end;
            continue;
        }
        s.replace(at, r.from.size(), r.to);
        at += r.to.size();
    }
}
// A path as text files may spell it: with '\', with '/', and with doubled backslashes (escaped strings).
inline std::vector<std::string> PathVariants(const std::string& path) {
    std::string p = path;
    while (!p.empty() && (p.back() == '\\' || p.back() == '/')) p.pop_back();
    std::vector<std::string> v{p};
    std::string fwd = p, dbl;
    std::replace(fwd.begin(), fwd.end(), '\\', '/');
    for (char c : p) {
        dbl += c;
        if (c == '\\') dbl += '\\';
    }
    for (auto& x : {dbl, fwd})
        if (std::find(v.begin(), v.end(), x) == v.end()) v.push_back(x);
    // Longest first, so a longer spelling is never cut by a shorter one.
    std::sort(v.begin(), v.end(), [](const std::string& a, const std::string& b) { return a.size() > b.size(); });
    return v;
}
// Steam ids: SteamID64 (7656119 followed by 10 digits) -> <steamid>; "userdata\<digits>" / "userdata/<digits>" ->
// "userdata\<steamid>".
inline void ReplaceSteamIds(std::string& s) {
    for (size_t i = 0; i + 17 <= s.size(); ++i) {
        if (s.compare(i, 7, "7656119") != 0 || (i > 0 && s[i - 1] >= '0' && s[i - 1] <= '9')) continue;
        size_t k = i + 7;
        while (k < s.size() && s[k] >= '0' && s[k] <= '9') ++k;
        if (k - i != 17) continue;
        s.replace(i, 17, "<steamid>");
    }
    for (std::string_view key : {"userdata\\", "userdata/"}) {
        size_t at = 0;
        while ((at = IFind(s, key, at)) != std::string::npos) {
            size_t d = at + key.size(), k = d;
            while (k < s.size() && s[k] >= '0' && s[k] <= '9') ++k;
            if (k > d) s.replace(d, k - d, "<steamid>");
            at = d;
        }
    }
}
// Applies the replacements in order (callers put the longest paths first), then the Steam id rules. `accountIds`: the
// Steam account ids (decimal) seen on this PC, replaced as whole numbers anywhere (the options / save folder name).
inline std::string Anonymise(std::string text, const std::vector<Replacement>& rules,
                             const std::vector<std::string>& accountIds = {}) {
    for (auto& r : rules) ReplaceAllI(text, r);
    ReplaceSteamIds(text);
    for (auto& id : accountIds)
        if (id.size() >= 5) ReplaceAllI(text, {id, "<steamid>", true});
    return text;
}
// The rules for a user profile folder, user name and computer name: profile paths (each spelling) -> %USERPROFILE%,
// then the user name and computer name as whole words (names shorter than 3 characters are left: too likely to
// match ordinary words).
inline std::vector<Replacement> UserRules(const std::string& profile, const std::string& user,
                                          const std::string& computer) {
    std::vector<Replacement> r;
    if (profile.size() >= 4)
        for (auto& v : PathVariants(profile)) r.push_back({v, "%USERPROFILE%", false});
    if (user.size() >= 3) r.push_back({user, "<user>", true});
    if (computer.size() >= 3) r.push_back({computer, "<computer>", true});
    return r;
}

// ---- text files in the report: Notepad-safe
// Whether `s` is well-formed UTF-8 (ASCII is).
inline bool IsUtf8(std::string_view s) {
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t n = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 9;
        if (n == 9 || (n == 1 && c < 0xC2) || (n > 0 && i + n >= s.size())) return false;
        for (size_t k = 1; k <= n; ++k)
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
        i += n + 1;
    }
    return true;
}
// Whether `bytes` look like UTF-16 LE text: a FF FE mark, or mostly zero high bytes (ASCII as UTF-16).
inline bool LooksUtf16(std::string_view bytes) {
    if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF && static_cast<unsigned char>(bytes[1]) == 0xFE)
        return true;
    if (bytes.size() < 8) return false;
    size_t pairs = bytes.size() / 2, zeroHigh = 0, zeroLow = 0;
    for (size_t i = 0; i + 1 < bytes.size(); i += 2) {
        zeroLow += bytes[i] == 0;
        zeroHigh += bytes[i + 1] == 0;
    }
    return zeroHigh * 10 >= pairs * 9 && zeroLow * 10 < pairs;
}
// A text file as Notepad reads it right on any Windows: a UTF-8 byte order mark, CRLF line ends, and no NUL or other
// control bytes (tabs kept). `utf8` must be UTF-8 already (an existing mark is kept, not doubled).
inline std::string NotepadText(std::string_view utf8) {
    static constexpr std::string_view kBom = "\xEF\xBB\xBF";
    if (utf8.starts_with(kBom)) utf8.remove_prefix(kBom.size());
    std::string out(kBom);
    out.reserve(utf8.size() + utf8.size() / 32 + 8);
    for (size_t i = 0; i < utf8.size(); ++i) {
        char c = utf8[i];
        if (c == '\r') {
            out += "\r\n";
            if (i + 1 < utf8.size() && utf8[i + 1] == '\n') ++i;
        } else if (c == '\n') {
            out += "\r\n";
        } else if (static_cast<unsigned char>(c) >= 0x20 || c == '\t') {
            out += c;
        }
    }
    return out;
}
// Replaces the value of every "<field>" line ("  Computer: NAME") with `value` (the field name and indent kept).
inline std::string MaskField(std::string text, std::string_view field, std::string_view value) {
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        size_t first = text.find_first_not_of(" \t", pos);
        if (first < end && text.compare(first, field.size(), field) == 0) {
            size_t v = first + field.size();
            while (v < end && (text[v] == ' ' || text[v] == '\t')) ++v;
            size_t vEnd = end;
            while (vEnd > v && (text[vEnd - 1] == '\r' || text[vEnd - 1] == ' ')) --vEnd;
            if (vEnd > v) {
                text.replace(v, vEnd - v, value);
                end = v + value.size() + (end - vEnd);
            }
        }
        pos = end + 1;
    }
    return text;
}
// The file name in a "Crash dump written: NAME (...)" / "Hang dump written: NAME" log line body ("" if not one).
inline std::string DumpWrittenName(std::string_view body) {
    for (std::string_view key : {"Crash dump written: ", "Hang dump written: "}) {
        if (!body.starts_with(key)) continue;
        body.remove_prefix(key.size());
        size_t end = body.find_first_of(" \r\n");
        return std::string(body.substr(0, end));
    }
    return {};
}

// ---- zip (store only, no compression; enough for a report of logs and dumps; readable by Windows Explorer)
inline uint32_t Crc32(const uint8_t* d, size_t n, uint32_t crc = 0) {
    static const auto kTable = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    crc = ~crc;
    for (size_t i = 0; i < n; ++i) crc = kTable[(crc ^ d[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

class ZipWriter {
public:
    // `t`: the entries' modification time (local).
    explicit ZipWriter(const DateTime& t)
        : time_(static_cast<uint16_t>((t.hour << 11) | (t.minute << 5) | (t.second / 2))),
          date_(static_cast<uint16_t>(((std::max(t.year, 1980) - 1980) << 9) | (t.month << 5) | t.day)) {}

    // `name`: ASCII path inside the zip with '/' separators.
    void Add(const std::string& name, const uint8_t* data, size_t size) {
        Entry e{name, Crc32(data, size), static_cast<uint32_t>(size), static_cast<uint32_t>(out_.size())};
        Header(0x04034b50, e, false);
        out_.insert(out_.end(), data, data + size);
        entries_.push_back(e);
    }
    void Add(const std::string& name, const std::string& text) {
        Add(name, reinterpret_cast<const uint8_t*>(text.data()), text.size());
    }
    // Writes the central directory; the zip is complete after this.
    const std::vector<uint8_t>& Finish() {
        uint32_t cd = static_cast<uint32_t>(out_.size());
        for (auto& e : entries_) Header(0x02014b50, e, true);
        uint32_t cdSize = static_cast<uint32_t>(out_.size()) - cd;
        U32(0x06054b50);
        U16(0), U16(0);
        U16(static_cast<uint16_t>(entries_.size())), U16(static_cast<uint16_t>(entries_.size()));
        U32(cdSize), U32(cd);
        U16(0);
        return out_;
    }
    size_t Size() const { return out_.size(); }

private:
    struct Entry {
        std::string name;
        uint32_t crc, size, offset;
    };
    void U16(uint16_t v) { out_.push_back(uint8_t(v)), out_.push_back(uint8_t(v >> 8)); }
    void U32(uint32_t v) { U16(uint16_t(v)), U16(uint16_t(v >> 16)); }
    void Header(uint32_t sig, const Entry& e, bool central) {
        U32(sig);
        if (central) U16(20);  // made by
        U16(20);               // version needed
        U16(0);                // flags
        U16(0);                // stored
        U16(time_), U16(date_);
        U32(e.crc), U32(e.size), U32(e.size);
        U16(static_cast<uint16_t>(e.name.size()));
        U16(0);  // extra
        if (central) {
            U16(0), U16(0), U16(0);  // comment, disk, internal attributes
            U32(0);                  // external attributes
            U32(e.offset);
        }
        out_.insert(out_.end(), e.name.begin(), e.name.end());
    }
    uint16_t time_, date_;
    std::vector<uint8_t> out_;
    std::vector<Entry> entries_;
};

// Entries of a zip written by ZipWriter (or any store-only zip): name and size; `ok` false when the structure or a
// CRC doesn't check out.
struct ZipEntry {
    std::string name;
    uint32_t size = 0;
    bool ok = false;
};
inline std::vector<ZipEntry> ReadZip(const uint8_t* d, size_t n) {
    auto u16 = [&](size_t o) { return o + 2 <= n ? uint32_t(d[o] | d[o + 1] << 8) : 0u; };
    auto u32 = [&](size_t o) { return o + 4 <= n ? u16(o) | u16(o + 2) << 16 : 0u; };
    std::vector<ZipEntry> v;
    if (n < 22) return v;
    size_t eocd = n - 22;
    while (eocd > 0 && u32(eocd) != 0x06054b50) --eocd;
    if (u32(eocd) != 0x06054b50) return v;
    uint32_t count = u16(eocd + 10), at = u32(eocd + 16);
    for (uint32_t i = 0; i < count && at + 46 <= n && u32(at) == 0x02014b50; ++i) {
        ZipEntry e;
        uint32_t method = u16(at + 10), crc = u32(at + 16), size = u32(at + 24);
        uint32_t nameLen = u16(at + 28), extra = u16(at + 30), comment = u16(at + 32), local = u32(at + 42);
        if (at + 46 + nameLen > n) break;
        e.name.assign(reinterpret_cast<const char*>(d + at + 46), nameLen);
        e.size = size;
        if (method == 0 && local + 30 <= n && u32(local) == 0x04034b50) {
            size_t data = local + 30 + u16(local + 26) + u16(local + 28);
            e.ok = data + size <= n && Crc32(d + data, size) == crc;
        }
        v.push_back(e);
        at += 46 + nameLen + extra + comment;
    }
    return v;
}

// ---- hang watch: the watchdog thread's decision, every ~0.5 s from DS2Fix's load on.
// `beat` is the main thread's progress counter (a finished frame; before the first frame and in blocking loads also a
// file read or open on that thread). A beat that doesn't move for kHangSeconds is a hang, also before the first frame
// (startup) and with the game window in the background; on a loading screen the limit is kHangLoadingSeconds (a
// blocking load may hold the thread). A gap between two checks longer than kHangMaxStep is not counted (the PC was
// asleep or the watchdog itself didn't run), and nothing is counted while `ignore` is set (a debugger is attached, or
// the game window is gone: the game is closing).
constexpr double kHangSeconds = 8.0;
constexpr double kHangLoadingSeconds = 30.0;
constexpr double kHangMaxStep = 2.0;

struct HangWatch {
    uint64_t beat = 0;      // the last beat seen
    double stall = 0;       // seconds counted since it last moved
    bool inHang = false;    // reported; waits for the beat to move again
    double overAfter = 0;   // the stall that a HangStep::Over ended
};
enum class HangStep { None, Hang, Over };
struct HangInput {
    uint64_t beat = 0;
    double dt = 0;          // seconds since the previous check
    bool loading = false;
    bool ignore = false;
};
inline double HangLimit(bool loading) { return loading ? kHangLoadingSeconds : kHangSeconds; }
inline HangStep StepHang(HangWatch& w, const HangInput& in) {
    if (in.beat != w.beat) {
        bool was = w.inHang;
        w.overAfter = w.stall;
        w.beat = in.beat;
        w.stall = 0;
        w.inHang = false;
        return was ? HangStep::Over : HangStep::None;
    }
    if (in.ignore || !(in.dt > 0) || in.dt > kHangMaxStep) return HangStep::None;
    w.stall += in.dt;
    if (!w.inHang && w.stall >= HangLimit(in.loading)) {
        w.inHang = true;
        return HangStep::Hang;
    }
    return HangStep::None;
}

// A start held in the background: frames keep coming (so no hang) but no title screen kSlowStartSeconds after launch
// while the game window is not active (the game's own focus-loss pause held the logos and the title for minutes in a
// test, 2026-12-05). True once, when the line is to be logged. 30 s: the logo videos alone (not skipped) take ~15 s.
constexpr double kSlowStartSeconds = 30.0;
struct SlowStart {
    bool logged = false;
};
inline bool StepSlowStart(SlowStart& s, double sinceLaunch, bool titleShown, bool framesRunning, bool windowActive) {
    if (s.logged || titleShown) {
        if (titleShown) s.logged = true;  // started: nothing to watch any more
        return false;
    }
    if (sinceLaunch < kSlowStartSeconds || !framesRunning || windowActive) return false;
    s.logged = true;
    return true;
}

// CPU time a thread used over a stall, as words for the HANG line: a spinning thread (a busy loop, an exception retried
// over and over) uses about all of it, a blocked one (a wait, a lock, a suspended thread) about none.
inline const char* CpuVerdict(double cpuSeconds, double wallSeconds) {
    if (!(wallSeconds > 0)) return "unknown";
    double share = cpuSeconds / wallSeconds;
    if (share >= 0.7) return "spinning (busy the whole time)";
    if (share <= 0.1) return "blocked (waiting, not running)";
    return "partly running";
}

// The player's note for the report (typed when exporting, UTF-8): control characters become spaces, runs of spaces
// one, trimmed, at most maxBytes (cut at a character boundary). "" if nothing is left.
inline std::string NoteLine(std::string_view utf8, size_t maxBytes = 240) {
    std::string out;
    for (char ch : utf8) {
        unsigned char c = static_cast<unsigned char>(ch);
        if (c < 0x20 || c == 0x7F) c = ' ';
        if (c == ' ' && (out.empty() || out.back() == ' ')) continue;
        out += static_cast<char>(c);
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    if (out.size() > maxBytes) {
        size_t cut = maxBytes;
        while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;
        out.resize(cut);
        while (!out.empty() && out.back() == ' ') out.pop_back();
        out += "...";
    }
    return out;
}

// Crash logger, first chance: a fatal exception inside the game exe gets the session's one crash dump (the game
// bypasses the unhandled filter, so a real crash only ever shows here). Not when it is an execute fault called from
// DS2Fix (the return address on the stack is in DS2Fix): DS2Fix calling a stale object's vtable inside its own
// __try lands on game data, is caught, and the game goes on. A player report (2026-12-13) had three such dumps,
// and one of them used up the dump a real crash 30 minutes later would have written.
inline bool FirstChanceDump(bool ripInExe, bool executeFault, bool returnInDs2fix) {
    return ripInExe && !(executeFault && returnInDs2fix);
}
}  // namespace diaglogic
