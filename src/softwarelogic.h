#pragma once
// Other software in the game, for the problem report's "Other software in the game" block and the log's module list
// (diag/software.cpp, diag/monitor.cpp). Pure, unit tested (tests/test_software.cpp).
//   - Proxy DLLs and plugins in the game folder (d3d9.dll, dxgi.dll, steam_api64.dll replacements, .asi files): named
//     from their version resource (ProductName, FileVersion, CompanyName, ...; parsed here from the raw RT_VERSION
//     bytes, so DS2Fix needs no version.dll, which a proxy in the game folder could replace), else from marker strings
//     in the file ("ReShade", "DXVK", "CreamAPI", ...).
//   - Overlays and capture hooks loaded into the game, by module file name (a fixed list).
//   - Overlay programs running alongside, by process name (the same kind of fixed list; nothing else is reported).
// A graphics injector in front of Direct3D 9 (a d3d9.dll in the game folder, ReShade, Special K, DXVK, ENB, ...) gets
// a warning line: DS2Fix's own D3D9 hooks and graphics options sit on the same device. DS2Fix's own DXVK (the Vulkan
// renderer, <game>\DS2Fix\dxvk\d3d9.dll) is named as such, without a warning.
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace softwarelogic {

inline char Lower(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }
inline std::string LowerStr(std::string_view s) {
    std::string r(s);
    for (auto& c : r) c = Lower(c);
    return r;
}
inline bool Contains(std::string_view hayLower, std::string_view needleLower) {
    return hayLower.find(needleLower) != std::string_view::npos;
}

// ---- version resource (VS_VERSIONINFO)
struct VersionInfo {
    std::string product, description, company, fileVersion, productVersion, originalName, internalName;
    uint16_t fixed[4] = {};  // VS_FIXEDFILEINFO file version (major, minor, build, revision)
    bool hasFixed = false;
};

// UTF-16 LE (n code units) -> UTF-8.
inline std::string Utf16To8(const uint8_t* p, size_t units) {
    std::string out;
    for (size_t i = 0; i < units; ++i) {
        uint32_t c = p[2 * i] | (p[2 * i + 1] << 8);
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < units) {
            uint32_t lo = p[2 * i + 2] | (p[2 * i + 3] << 8);
            if (lo >= 0xDC00 && lo < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00), ++i;
        }
        if (c < 0x80) {
            out += static_cast<char>(c);
        } else if (c < 0x800) {
            out += static_cast<char>(0xC0 | (c >> 6));
            out += static_cast<char>(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            out += static_cast<char>(0xE0 | (c >> 12));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (c >> 18));
            out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return out;
}

namespace detail {
inline uint16_t U16(const uint8_t* d, size_t o) { return static_cast<uint16_t>(d[o] | (d[o + 1] << 8)); }
inline uint32_t U32(const uint8_t* d, size_t o) { return U16(d, o) | (static_cast<uint32_t>(U16(d, o + 2)) << 16); }
inline size_t Align4(size_t o) { return (o + 3) & ~static_cast<size_t>(3); }
// Length in code units of the NUL-terminated UTF-16 string at o (stops at end).
inline size_t WLen(const uint8_t* d, size_t o, size_t end) {
    size_t n = 0;
    while (o + 2 * n + 1 < end && U16(d, o + 2 * n) != 0) ++n;
    return n;
}
inline void SetKey(VersionInfo& v, const std::string& key, const std::string& value) {
    std::string* f = key == "ProductName"        ? &v.product
                     : key == "FileDescription"  ? &v.description
                     : key == "CompanyName"      ? &v.company
                     : key == "FileVersion"      ? &v.fileVersion
                     : key == "ProductVersion"   ? &v.productVersion
                     : key == "OriginalFilename" ? &v.originalName
                     : key == "InternalName"     ? &v.internalName
                                                 : nullptr;
    if (f && f->empty()) *f = value;  // the first string table wins
}
// One block at o (offsets relative to the resource start, which is 4-byte aligned); depth 0 = VS_VERSIONINFO,
// 1 = StringFileInfo / VarFileInfo, 2 = a string table, 3 = a string.
inline void Walk(const uint8_t* d, size_t o, size_t end, int depth, bool inStrings, VersionInfo& v) {
    if (depth > 3 || o + 6 > end) return;
    size_t len = U16(d, o), valueLen = U16(d, o + 2), type = U16(d, o + 4);
    if (len < 6 || o + len > end) return;
    size_t blockEnd = o + len;
    size_t keyAt = o + 6, keyLen = WLen(d, keyAt, blockEnd);
    std::string key = Utf16To8(d + keyAt, keyLen);
    size_t valueAt = Align4(keyAt + 2 * (keyLen + 1));
    size_t valueBytes = type == 1 ? 2 * valueLen : valueLen;
    if (depth == 0) {
        if (key != "VS_VERSION_INFO") return;
        if (valueLen >= 52 && valueAt + 52 <= blockEnd && U32(d, valueAt) == 0xFEEF04BD) {
            uint32_t ms = U32(d, valueAt + 8), ls = U32(d, valueAt + 12);
            v.fixed[0] = static_cast<uint16_t>(ms >> 16), v.fixed[1] = static_cast<uint16_t>(ms);
            v.fixed[2] = static_cast<uint16_t>(ls >> 16), v.fixed[3] = static_cast<uint16_t>(ls);
            v.hasFixed = true;
        }
    }
    if (depth == 3) {
        if (inStrings && valueAt < blockEnd) {
            size_t n = WLen(d, valueAt, blockEnd);
            std::string value = Utf16To8(d + valueAt, n);
            while (!value.empty() && (value.back() == ' ' || value.back() == '\t')) value.pop_back();
            SetKey(v, key, value);
        }
        return;
    }
    bool strings = inStrings || (depth == 1 && key == "StringFileInfo");
    if (depth == 1 && !strings) return;  // VarFileInfo
    size_t child = Align4(valueAt + (valueAt + valueBytes <= blockEnd ? valueBytes : 0));
    while (child + 6 <= blockEnd) {
        size_t cl = U16(d, child);
        if (cl < 6) break;
        Walk(d, child, blockEnd, depth + 1, strings, v);
        child = Align4(child + cl);
    }
}
}  // namespace detail

// The raw RT_VERSION resource bytes (as FindResource / LoadResource give them). False if it isn't one.
inline bool ParseVersion(const uint8_t* data, size_t size, VersionInfo& out) {
    out = VersionInfo{};
    if (!data || size < 6) return false;
    detail::Walk(data, 0, size, 0, false, out);
    return out.hasFixed || !out.product.empty() || !out.fileVersion.empty() || !out.description.empty();
}

// "6, 1, 1, 1858" / "6.1.1.1858" / "v2.3.0.0" -> "6.1.1" / "2.3": at most three parts, trailing ".0" parts dropped
// (one part is always kept); text after the numbers (" (build ...)") dropped. "" if it has no digits.
inline std::string ShortVersion(std::string_view v) {
    std::vector<std::string> parts;
    std::string cur;
    bool started = false;
    for (char c : v) {
        if (c >= '0' && c <= '9') {
            cur += c, started = true;
        } else if (started && (c == '.' || c == ',')) {
            parts.push_back(cur.empty() ? "0" : cur), cur.clear();
        } else if (started && c == ' ' && cur.empty()) {
            continue;  // "6, 1, 1": the space after a comma
        } else if (started) {
            break;
        }
    }
    if (!cur.empty()) parts.push_back(cur);
    if (parts.empty()) return {};
    if (parts.size() > 3) parts.resize(3);
    while (parts.size() > 1 && parts.back() == "0") parts.pop_back();
    std::string r = parts[0];
    for (size_t i = 1; i < parts.size(); ++i) r += "." + parts[i];
    return r;
}
inline std::string FixedVersion(const VersionInfo& v) {
    if (!v.hasFixed) return {};
    return ShortVersion(std::to_string(v.fixed[0]) + "." + std::to_string(v.fixed[1]) + "." + std::to_string(v.fixed[2]) +
                        "." + std::to_string(v.fixed[3]));
}

// ---- known products (version strings or file content, lower case)
struct Product {
    const char* marker;  // lower case
    const char* name;
    bool d3d9;           // sits between the game and Direct3D 9 when loaded
};
inline constexpr Product kProducts[] = {
    {"reshade", "ReShade", true},
    {"special k", "Special K", true},
    {"specialk", "Special K", true},
    {"dxvk", "DXVK", true},
    {"dgvoodoo", "dgVoodoo", true},
    {"enbseries", "ENBSeries", true},
    {"gedosato", "GeDoSaTo", true},
    {"lossless scaling", "Lossless Scaling", false},
    {"creamapi", "CreamAPI", false},
    {"smokeapi", "SmokeAPI", false},
    {"goldberg", "Goldberg Steam Emulator", false},
    {"ultimate asi loader", "Ultimate ASI Loader", false},
    {"asi loader", "ASI Loader", false},
};

// The known product whose marker is in `lowerText`, nullptr if none.
inline const Product* FindProduct(std::string_view lowerText) {
    for (auto& p : kProducts)
        if (Contains(lowerText, p.marker)) return &p;
    return nullptr;
}

// Marker search in a file's bytes (ASCII, any case), for DLLs without a version resource (DXVK has none). The
// first product of kProducts found, nullptr if none.
inline const Product* ScanContent(const uint8_t* data, size_t size) {
    // One pass per marker over the bytes would be slow on big files; a lower-cased sliding comparison per marker is
    // fine for the few MB a proxy DLL has.
    for (auto& p : kProducts) {
        size_t n = std::strlen(p.marker);
        if (n == 0 || size < n) continue;
        const char first = p.marker[0];
        for (size_t i = 0; i + n <= size; ++i) {
            if (Lower(static_cast<char>(data[i])) != first) continue;
            size_t k = 1;
            while (k < n && Lower(static_cast<char>(data[i + k])) == p.marker[k]) ++k;
            if (k == n) return &p;
        }
    }
    return nullptr;
}

struct Identity {
    std::string name;   // "ReShade 6.1.1", "DXVK", "Microsoft d3d9.dll 10.0.22621 (Microsoft Corporation)", ...
    bool d3d9 = false;  // a graphics injector (see kProducts)
    bool known = false; // a kProducts entry
};

// Names a file from its version resource (vi, may be empty) and, failing that, its content marker (may be null).
inline Identity Identify(const VersionInfo& vi, const Product* content) {
    Identity id;
    std::string hay = LowerStr(vi.product + " | " + vi.description + " | " + vi.company + " | " + vi.originalName + " | " +
                               vi.internalName);
    std::string ver = ShortVersion(vi.productVersion.empty() ? vi.fileVersion : vi.productVersion);
    if (ver.empty()) ver = ShortVersion(vi.fileVersion);
    if (ver.empty()) ver = FixedVersion(vi);
    const Product* p = FindProduct(hay);
    if (!p) p = content;
    if (p) {
        id.name = p->name;
        if (!ver.empty()) id.name += " " + ver;
        id.d3d9 = p->d3d9;
        id.known = true;
        return id;
    }
    std::string what = !vi.product.empty() ? vi.product : vi.description;
    if (what.empty()) {
        id.name = ver.empty() ? "unknown (no version information)" : "unknown, version " + ver;
        return id;
    }
    id.name = what;
    if (!ver.empty()) id.name += " " + ver;
    if (!vi.company.empty() && LowerStr(what).find(LowerStr(vi.company)) == std::string::npos)
        id.name += " (" + vi.company + ")";
    return id;
}

// ---- game folder files
// The game's own DLLs in its folder (Steam build); anything else there was put there by a mod or tool. dinput8.dll is
// DS2Fix (checked by path by the caller), steam_api64.dll is checked on its own (Steam's or a replacement).
inline bool GameOwnFile(std::string_view lowerName) {
    return lowerName == "binkw32.dll" || lowerName == "binkw64.dll" || lowerName == "steam_api.dll";
}
// Files Windows or the game load by name from the game folder first (proxy DLLs: whatever is there runs inside the
// game), plus ASI plugins (an ASI loader runs them).
inline bool ProxyName(std::string_view lowerName) {
    static constexpr std::string_view kNames[] = {
        "d3d9.dll",   "dxgi.dll",     "d3d11.dll",    "d3d10.dll",  "d3d12.dll",     "opengl32.dll", "dinput8.dll",
        "winmm.dll",  "version.dll",  "xinput1_3.dll", "xinput1_4.dll", "xinput9_1_0.dll", "dsound.dll", "winhttp.dll",
        "wininet.dll", "dbghelp.dll", "msacm32.dll",  "binkw64.dll", "steam_api64.dll"};
    for (auto n : kNames)
        if (lowerName == n) return true;
    return false;
}
// What a game-folder file is for (the line's tail), "" if nothing to say.
inline const char* FileRole(std::string_view lowerName, bool steamApiOriginalBeside) {
    if (lowerName == "d3d9.dll") return "loaded in place of Windows' Direct3D 9";
    if (lowerName == "dxgi.dll" || lowerName == "d3d11.dll" || lowerName == "d3d10.dll" || lowerName == "d3d12.dll")
        return "loaded in place of Windows' DirectX file";
    if (lowerName == "steam_api64.dll")
        return steamApiOriginalBeside ? "replaces Steam's steam_api64.dll (the original renamed steam_api64_o.dll)"
                                      : "replaces Steam's steam_api64.dll";
    if (lowerName == "steam_api64_o.dll") return "Steam's original, renamed by a replacement";
    if (lowerName.ends_with(".asi")) return "ASI plugin";
    if (ProxyName(lowerName)) return "loaded in place of the Windows file of that name";
    return "";
}
// steam_api64.dll is Valve's (no need to list it).
inline bool IsValve(const VersionInfo& vi) {
    std::string c = LowerStr(vi.company + " " + vi.product);
    return Contains(c, "valve");
}

// ---- overlays and hooks loaded into the game (module file name, lower case)
enum class Kind { Overlay, Injector, Driver };
struct Known {
    const char* part;  // lower-case substring of the module's file name
    const char* name;
    Kind kind;
};
// Specific names first (Wallpaper Engine's and Overwolf's hooks are named like OBS's graphics-hook).
inline constexpr Known kModules[] = {
    {"we-graphics-hook", "Wallpaper Engine", Kind::Overlay},
    {"ow-graphics-hook", "Overwolf", Kind::Overlay},
    {"owclient", "Overwolf", Kind::Overlay},
    {"overwolf", "Overwolf", Kind::Overlay},
    {"graphics-hook", "OBS game capture", Kind::Overlay},
    {"gameoverlayrenderer", "Steam overlay", Kind::Overlay},
    {"discordhook", "Discord overlay", Kind::Overlay},
    {"discord_overlay", "Discord overlay", Kind::Overlay},
    {"rtsshooks", "RivaTuner Statistics Server (MSI Afterburner overlay)", Kind::Overlay},
    {"rtss", "RivaTuner Statistics Server", Kind::Overlay},
    {"msiafterburner", "MSI Afterburner", Kind::Overlay},
    {"nvspcap", "NVIDIA overlay / ShadowPlay", Kind::Overlay},
    {"nvcamera", "NVIDIA Ansel / game filters", Kind::Overlay},
    {"medal", "Medal", Kind::Overlay},
    {"eosovh", "Epic overlay", Kind::Overlay},
    {"igo64", "EA overlay", Kind::Overlay},
    {"uplay_overlay", "Ubisoft overlay", Kind::Overlay},
    {"fraps", "Fraps", Kind::Overlay},
    {"bdcam", "Bandicam", Kind::Overlay},
    {"action_x64", "Mirillis Action", Kind::Overlay},
    {"xsplit", "XSplit", Kind::Overlay},
    {"gamecapture", "game capture hook", Kind::Overlay},
    {"amdxcffx", "AMD overlay", Kind::Overlay},
    {"lossless", "Lossless Scaling", Kind::Overlay},
    {"reshade", "ReShade", Kind::Injector},
    {"specialk", "Special K", Kind::Injector},
    {"dxvk", "DXVK", Kind::Injector},
    {"dgvoodoo", "dgVoodoo", Kind::Injector},
    {"enbseries", "ENBSeries", Kind::Injector},
    {"nvgpucomp", "NVIDIA driver (shader compiler)", Kind::Driver},
    {"amdxc", "AMD driver (shader compiler)", Kind::Driver},
    {"igc64", "Intel driver (shader compiler)", Kind::Driver},
};
inline const Known* FindModule(std::string_view fileName) {
    std::string n = LowerStr(fileName);
    for (auto& k : kModules)
        if (Contains(n, k.part)) return &k;
    return nullptr;
}

// ---- overlay programs running alongside (process file name, lower case, exact)
struct Process {
    const char* exe;
    const char* name;
};
inline constexpr Process kProcesses[] = {
    {"gamebar.exe", "Xbox Game Bar"},
    {"gamebarftserver.exe", "Xbox Game Bar"},
    {"rtss.exe", "RivaTuner Statistics Server"},
    {"msiafterburner.exe", "MSI Afterburner"},
    {"obs64.exe", "OBS Studio"},
    {"obs32.exe", "OBS Studio"},
    {"discord.exe", "Discord"},
    {"overwolf.exe", "Overwolf"},
    {"wallpaper64.exe", "Wallpaper Engine"},
    {"wallpaper32.exe", "Wallpaper Engine"},
    {"medal.exe", "Medal"},
    {"nvidia overlay.exe", "NVIDIA overlay"},
    {"nvidia app.exe", "NVIDIA app"},
    {"nvidia share.exe", "NVIDIA overlay"},
    {"lossless scaling.exe", "Lossless Scaling"},
    {"ds4windows.exe", "DS4Windows"},
    {"x360ce.exe", "x360ce"},
    {"bdcam.exe", "Bandicam"},
    {"fraps.exe", "Fraps"},
    {"specialk64.exe", "Special K"},
    {"skif.exe", "Special K"},
};
inline const char* FindProcess(std::string_view exe) {
    std::string n = LowerStr(exe);
    for (auto& p : kProcesses)
        if (n == p.exe) return p.name;
    return nullptr;
}

// ---- the report block
struct FolderFile {
    std::string file;   // "d3d9.dll", "scripts\\x.asi"
    Identity id;
    std::string role;   // FileRole
    bool ds2fixOwn = false;  // DS2Fix's own DXVK
};
struct Found {
    std::vector<FolderFile> files;       // game folder (and DS2Fix's own DXVK when loaded)
    std::vector<std::string> overlays;   // loaded overlay / hook modules: "Steam overlay (gameoverlayrenderer64.dll)"
    std::vector<std::string> injectors;  // loaded graphics injectors outside the game folder: "ReShade (ReShade64.dll)"
    std::vector<std::string> running;    // overlay programs running alongside (names)
};

inline void AddUnique(std::vector<std::string>& v, const std::string& s) {
    for (auto& x : v)
        if (x == s) return;
    v.push_back(s);
}

// summary.txt lines, the heading first.
inline std::vector<std::string> BlockLines(const Found& f) {
    std::vector<std::string> out;
    out.push_back("Other software in the game (mods, overlays, hooks):");
    std::vector<std::string> chain;
    for (auto& x : f.files)
        if (x.id.d3d9 && !x.ds2fixOwn) chain.push_back(x.id.name + " (" + x.file + ")");
    for (auto& x : f.files)
        if (!x.ds2fixOwn && x.file == "d3d9.dll" && !x.id.d3d9) chain.push_back(x.id.name + " (d3d9.dll)");
    for (auto& x : f.injectors) chain.push_back(x);
    if (!chain.empty()) {
        std::string list;
        for (auto& c : chain) list += (list.empty() ? "" : ", ") + c;
        out.push_back("  WARNING: in the Direct3D 9 chain, between the game and the GPU: " + list +
                      ". Graphics problems, black screens or crashes at startup may come from it (or from it together"
                      " with DS2Fix's graphics options): try once without it.");
    }
    for (auto& x : f.files)
        out.push_back("  " + std::string(x.ds2fixOwn ? "DS2Fix:      " : "game folder: ") + x.file + " = " + x.id.name +
                      (x.role.empty() ? "" : "; " + x.role));
    auto joined = [](const std::vector<std::string>& v) {
        std::string s;
        for (auto& x : v) s += (s.empty() ? "" : ", ") + x;
        return s;
    };
    if (!f.injectors.empty()) out.push_back("  injected:    " + joined(f.injectors));
    if (!f.overlays.empty()) out.push_back("  overlays:    " + joined(f.overlays));
    if (!f.running.empty()) out.push_back("  running:     " + joined(f.running));
    if (out.size() == 1) out.push_back("  none found (no extra DLLs in the game folder, no known overlay or hook loaded)");
    return out;
}
}  // namespace softwarelogic
