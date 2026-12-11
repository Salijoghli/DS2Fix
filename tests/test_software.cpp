#include <doctest/doctest.h>

#include <cstdint>
#include <string>
#include <vector>

#include "softwarelogic.h"

using namespace softwarelogic;

namespace {
// A VS_VERSIONINFO block as Windows' resource compiler lays it out (UTF-16 keys, 4-byte alignment).
struct Blk {
    std::u16string key;
    std::vector<uint8_t> value;  // raw bytes
    bool text = false;
    std::vector<Blk> children;
};
void Pad4(std::vector<uint8_t>& o) {
    while (o.size() % 4) o.push_back(0);
}
void Put16(std::vector<uint8_t>& o, uint16_t v) {
    o.push_back(static_cast<uint8_t>(v)), o.push_back(static_cast<uint8_t>(v >> 8));
}
void Emit(std::vector<uint8_t>& o, const Blk& b) {
    Pad4(o);
    size_t start = o.size();
    Put16(o, 0);
    Put16(o, static_cast<uint16_t>(b.text ? b.value.size() / 2 : b.value.size()));
    Put16(o, b.text ? 1 : 0);
    for (char16_t c : b.key) Put16(o, c);
    Put16(o, 0);
    Pad4(o);
    o.insert(o.end(), b.value.begin(), b.value.end());
    for (auto& c : b.children) Emit(o, c);
    size_t len = o.size() - start;
    o[start] = static_cast<uint8_t>(len), o[start + 1] = static_cast<uint8_t>(len >> 8);
}
std::vector<uint8_t> W(const std::u16string& s) {
    std::vector<uint8_t> v;
    for (char16_t c : s) Put16(v, c);
    Put16(v, 0);
    return v;
}
Blk Str(const std::u16string& k, const std::u16string& v) { return {k, W(v), true, {}}; }
std::vector<uint8_t> Fixed(uint16_t a, uint16_t b, uint16_t c, uint16_t d) {
    std::vector<uint8_t> v(52, 0);
    auto put32 = [&](size_t at, uint32_t x) {
        for (int i = 0; i < 4; ++i) v[at + i] = static_cast<uint8_t>(x >> (8 * i));
    };
    put32(0, 0xFEEF04BD);
    put32(4, 0x00010000);
    put32(8, (uint32_t(a) << 16) | b);
    put32(12, (uint32_t(c) << 16) | d);
    return v;
}
std::vector<uint8_t> Resource(std::vector<Blk> strings, bool withFixed = true) {
    Blk table{u"040904b0", {}, true, std::move(strings)};
    Blk sfi{u"StringFileInfo", {}, true, {table}};
    Blk vfi{u"VarFileInfo", {}, true, {{u"Translation", {0x09, 0x04, 0xb0, 0x04}, false, {}}}};
    Blk root{u"VS_VERSION_INFO", withFixed ? Fixed(6, 1, 1, 1858) : std::vector<uint8_t>{}, false, {sfi, vfi}};
    std::vector<uint8_t> o;
    Emit(o, root);
    return o;
}
}  // namespace

TEST_CASE("software: version resource parse") {
    auto r = Resource({Str(u"CompanyName", u"crosire"), Str(u"FileDescription", u"crosire's ReShade post-processing injector"),
                       Str(u"FileVersion", u"6.1.1.1858"), Str(u"ProductName", u"ReShade"),
                       Str(u"ProductVersion", u"6.1.1")});
    VersionInfo vi;
    REQUIRE(ParseVersion(r.data(), r.size(), vi));
    CHECK(vi.product == "ReShade");
    CHECK(vi.company == "crosire");
    CHECK(vi.fileVersion == "6.1.1.1858");
    CHECK(vi.productVersion == "6.1.1");
    CHECK(vi.hasFixed);
    CHECK(vi.fixed[0] == 6);
    CHECK(vi.fixed[3] == 1858);
    CHECK(FixedVersion(vi) == "6.1.1");
    // Truncated or foreign bytes: no crash, nothing found.
    CHECK_FALSE(ParseVersion(r.data(), 5, vi));
    std::vector<uint8_t> junk(64, 0xAB);
    CHECK_FALSE(ParseVersion(junk.data(), junk.size(), vi));
    auto cut = r;
    cut.resize(r.size() / 2);
    ParseVersion(cut.data(), cut.size(), vi);  // must not read past the end (no check of the result)
}

TEST_CASE("software: short versions") {
    CHECK(ShortVersion("6.1.1.1858") == "6.1.1");
    CHECK(ShortVersion("2, 3, 0, 0") == "2.3");
    CHECK(ShortVersion("v2.3") == "2.3");
    CHECK(ShortVersion("1.0.0.0") == "1");
    CHECK(ShortVersion("5.3.0 (build 2)") == "5.3");
    CHECK(ShortVersion("none") == "");
}

TEST_CASE("software: naming a proxy DLL") {
    VersionInfo vi;
    auto r = Resource({Str(u"ProductName", u"ReShade"), Str(u"ProductVersion", u"6.1.1"), Str(u"CompanyName", u"crosire")});
    REQUIRE(ParseVersion(r.data(), r.size(), vi));
    Identity id = Identify(vi, nullptr);
    CHECK(id.name == "ReShade 6.1.1");
    CHECK(id.d3d9);
    CHECK(id.known);

    // CreamAPI names itself in the description only.
    VersionInfo cream;
    cream.description = "CreamAPI by deadmau5";
    cream.fileVersion = "5.3.0.0";
    id = Identify(cream, nullptr);
    CHECK(id.name == "CreamAPI 5.3");
    CHECK_FALSE(id.d3d9);

    // DXVK has no version resource: the content marker names it.
    VersionInfo none;
    const char bytes[] = "....\0info:  DXVK: v2.3\0...";
    const Product* p = ScanContent(reinterpret_cast<const uint8_t*>(bytes), sizeof bytes);
    REQUIRE(p);
    id = Identify(none, p);
    CHECK(id.name == "DXVK");
    CHECK(id.d3d9);

    // Unknown products keep their own name and company.
    VersionInfo other;
    other.product = "Some Mod";
    other.fileVersion = "1.2.0.0";
    other.company = "Modder";
    CHECK(Identify(other, nullptr).name == "Some Mod 1.2 (Modder)");
    CHECK(Identify(VersionInfo{}, nullptr).name == "unknown (no version information)");
}

TEST_CASE("software: content markers") {
    const char reshade[] = "xxRESHADExx";
    CHECK(ScanContent(reinterpret_cast<const uint8_t*>(reshade), sizeof reshade - 1)->name == std::string("ReShade"));
    const char nothing[] = "plain bytes without a marker";
    CHECK(ScanContent(reinterpret_cast<const uint8_t*>(nothing), sizeof nothing - 1) == nullptr);
    const char edge[] = "dxv";  // a marker cut at the end
    CHECK(ScanContent(reinterpret_cast<const uint8_t*>(edge), 3) == nullptr);
}

TEST_CASE("software: overlays and programs") {
    CHECK(FindModule("gameoverlayrenderer64.dll")->name == std::string("Steam overlay"));
    CHECK(FindModule("we-graphics-hook64.dll")->name == std::string("Wallpaper Engine"));
    CHECK(FindModule("ow-graphics-hook64.dll")->name == std::string("Overwolf"));
    CHECK(FindModule("graphics-hook64.dll")->name == std::string("OBS game capture"));
    CHECK(FindModule("RTSSHooks64.dll")->kind == Kind::Overlay);
    CHECK(FindModule("ReShade64.dll")->kind == Kind::Injector);
    CHECK(FindModule("nvgpucomp64.dll")->kind == Kind::Driver);
    CHECK(FindModule("kernel32.dll") == nullptr);
    CHECK(FindProcess("GameBar.exe") == std::string("Xbox Game Bar"));
    CHECK(FindProcess("Discord.exe") == std::string("Discord"));
    CHECK(FindProcess("notepad.exe") == nullptr);
}

TEST_CASE("software: game folder files") {
    CHECK(GameOwnFile("binkw64.dll"));
    CHECK_FALSE(GameOwnFile("dxgi.dll"));
    CHECK(ProxyName("d3d9.dll"));
    CHECK_FALSE(ProxyName("mymod.dll"));
    CHECK(std::string(FileRole("steam_api64.dll", true)).find("steam_api64_o.dll") != std::string::npos);
    CHECK(std::string(FileRole("x.asi", false)) == "ASI plugin");
    VersionInfo valve;
    valve.company = "Valve Corporation";
    CHECK(IsValve(valve));
}

TEST_CASE("software: report block") {
    Found none;
    auto l = BlockLines(none);
    REQUIRE(l.size() == 2);
    CHECK(l[1].find("none found") != std::string::npos);

    Found f;
    f.files.push_back({"d3d9.dll", {"ReShade 6.1.1", true, true}, FileRole("d3d9.dll", false), false});
    f.files.push_back({"steam_api64.dll", {"CreamAPI 5.3", false, true}, FileRole("steam_api64.dll", true), false});
    f.overlays = {"Steam overlay (gameoverlayrenderer64.dll)"};
    f.running = {"Discord"};
    l = BlockLines(f);
    REQUIRE(l.size() == 6);
    CHECK(l[1].starts_with("  WARNING: in the Direct3D 9 chain"));
    CHECK(l[1].find("ReShade 6.1.1 (d3d9.dll)") != std::string::npos);
    CHECK(l[1].find("CreamAPI") == std::string::npos);
    CHECK(l[2] == "  game folder: d3d9.dll = ReShade 6.1.1; loaded in place of Windows' Direct3D 9");
    CHECK(l[4] == "  overlays:    Steam overlay (gameoverlayrenderer64.dll)");
    CHECK(l[5] == "  running:     Discord");

    // DS2Fix's own DXVK: named, no warning. A d3d9.dll nobody knows: a warning all the same.
    Found own;
    own.files.push_back({"DS2Fix\\dxvk\\d3d9.dll", {"DXVK (DS2Fix's Vulkan renderer)", true, true}, "", true});
    l = BlockLines(own);
    REQUIRE(l.size() == 2);
    CHECK(l[1].starts_with("  DS2Fix:      "));
    Found odd;
    odd.files.push_back({"d3d9.dll", {"unknown (no version information)", false, false}, "", false});
    l = BlockLines(odd);
    CHECK(l[1].find("WARNING") != std::string::npos);
}
