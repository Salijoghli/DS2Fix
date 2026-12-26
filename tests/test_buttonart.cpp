#include <doctest/doctest.h>

#include <cstring>
#include <set>
#include <string>

#include "accessinputlogic.h"
#include "buttonartlogic.h"

namespace bl = buttonartlogic;

namespace {
// A flat grey key with an alpha ramp, as DXT5.
std::vector<uint8_t> GreyKey(int size) {
    std::vector<uint8_t> d(static_cast<size_t>(size) * size);
    for (size_t at = 0; at < d.size(); at += 16) {
        const uint8_t block[16] = {255, 0, 0x88, 0xC6, 0xFA, 0x88, 0xC6, 0xFA, 0x18, 0xC6, 0x10, 0x84, 0, 0, 0, 0};
        std::memcpy(&d[at], block, 16);
    }
    return d;
}
}  // namespace

TEST_CASE("PlayStation buttons: every picture's old letter and new sign lie inside it, names once") {
    std::set<std::string> names;
    for (auto& p : bl::kPictures) {
        CAPTURE(p.name);
        CHECK(names.insert(p.name).second);
        CHECK((p.size == 64 || p.size == 128));
        CHECK(p.box.x0 - p.pen > 0);
        CHECK(p.box.x1 + p.pen < p.size);
        CHECK(p.box.y1 + p.pen < p.size);
        if (bl::IsFace(p)) continue;
        CHECK(p.ey0 > 0);
        CHECK(p.ey1 + 1 < p.size);
        CHECK(p.box.x0 - p.pen / 2 >= p.ex0 - 1);  // the new digit stays where the old letter was
        CHECK(p.box.x1 + p.pen / 2 <= p.ex1 + 1);
        CHECK(p.box.y0 - p.pen / 2 >= p.ey0 - 1);
        CHECK(p.box.y1 + p.pen / 2 <= p.ey1 + 1);
    }
    CHECK(names.size() == 18);
}

TEST_CASE("PlayStation buttons: repainting changes the sign's place only, and never the alpha") {
    for (auto& p : bl::kPictures) {
        CAPTURE(p.name);
        const auto before = GreyKey(p.size), after = bl::Repaint(before, p);
        REQUIRE(after.size() == before.size());
        CHECK(after != before);
        bool alphaSame = true, outsideSame = true;
        for (size_t at = 0; at < before.size(); at += 16) {
            alphaSame &= std::memcmp(&before[at], &after[at], 8) == 0;
            int bx = static_cast<int>(at / 16 % (p.size / 4)) * 4, by = static_cast<int>(at / 16 / (p.size / 4)) * 4;
            bool near_ = bx + 4 > p.ex0 - 2 && bx < p.ex1 + 3 && by + 4 > p.ey0 - 2 && by < p.ey1 + 3;
            if (!bl::IsFace(p) && !near_) outsideSame &= std::memcmp(&before[at], &after[at], 16) == 0;
        }
        CHECK(alphaSame);
        CHECK(outsideSame);
    }
}

TEST_CASE("PlayStation buttons: DXT5 colours survive a decode and encode") {
    auto d = GreyKey(64);
    bl::Image m = bl::Decode(d.data(), 64, 64);
    CHECK(static_cast<int>(m.At(0, 0)[0]) == 198);  // 0xC618
    CHECK(static_cast<int>(m.At(0, 0)[3]) == 255);
    for (int i = 0; i < 4; ++i) m.At(i, 0)[0] = m.At(i, 0)[1] = m.At(i, 0)[2] = 0;
    uint8_t block[16] = {};
    bl::EncodeColor(m, 0, 0, block + 8);
    bl::Image back = bl::Decode((std::memcpy(&d[0], d.data(), 8), std::memcpy(&d[8], block + 8, 8), d.data()), 64, 64);
    CHECK(static_cast<int>(back.At(1, 0)[1]) == 0);
    CHECK(static_cast<int>(back.At(1, 1)[0]) == 198);
}

TEST_CASE("PlayStation buttons: the setting") {
    using C = bl::Choice;
    CHECK(bl::ParseChoice(L"playstation") == C::PlayStation);
    CHECK(bl::ParseChoice(L"Xbox") == C::Xbox);
    CHECK(bl::ParseChoice(L"") == C::Auto);
    CHECK(bl::ParseChoice(nullptr) == C::Auto);
    CHECK(bl::WantPlayStation(C::Auto, true));
    CHECK_FALSE(bl::WantPlayStation(C::Auto, false));
    CHECK_FALSE(bl::WantPlayStation(C::Xbox, true));
    CHECK(bl::WantPlayStation(C::PlayStation, false));
}

TEST_CASE("PlayStation buttons: DS2Fix's own texts name them too") {
    namespace pr = accessinput::padremap;
    CHECK(pr::Shown("LB + D-pad") == "LB + D-pad");
    CHECK(std::string(pr::Label(pr::A)) == "A");
    pr::g_playStationNames = true;
    CHECK(pr::Shown("LB + D-pad") == "L1 + D-pad");
    CHECK(pr::Shown("Hold LB, RT or (LT).") == "Hold L1, R2 or (L2).");
    CHECK(pr::Shown("ALT RTX LBS") == "ALT RTX LBS");  // only as words of their own
    CHECK(std::string(pr::Label(pr::X)) == "Square");
    CHECK(pr::GlyphOf(pr::A).shape == pr::GlyphShape::Cap);
    CHECK(pr::GlyphOf(pr::DUp).shape == pr::GlyphShape::DPad);
    pr::g_playStationNames = false;
}
