// The armor look table (appearancelist.h) and its menu rows.
#include <doctest/doctest.h>

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <set>
#include <string>

#include "appearanceicons_list.h"
#include "appearancelist.h"
#include "effecthidelogic.h"
#include "headpiecelogic.h"
#include "settings.h"

using namespace appearancelist;

TEST_CASE("appearance: Name hashes of the armor containers and visuals (as in scripts.obsp's string tables)") {
    CHECK(gearlist::NameHash("BodyArmor") == 0xF2A52D49AFA460EEull);
    CHECK(gearlist::NameHash("Shoulder") == 0xFD5A64A94AE4E3E0ull);
    CHECK(gearlist::NameHash("SlayerA01_body") == 0xB0F9F85CDAB1F3CEull);
    CHECK(gearlist::NameHash("DLCc01_body") == 0x425A08895A85C1CAull);  // case kept as in the file
    CHECK(SlotOfContainer(gearlist::NameHash("BodyArmor")) == kChest);
    CHECK(SlotOfContainer(gearlist::NameHash("Boot")) == kBoots);
    CHECK(SlotOfContainer(gearlist::NameHash("Gauntlet")) == kGloves);
    CHECK(SlotOfContainer(gearlist::NameHash("Shoulder")) == kShoulders);
    CHECK(SlotOfContainer(gearlist::NameHash("PrimaryWeapon")) == kPrimary);
    CHECK(SlotOfContainer(gearlist::NameHash("SecondaryWeapon")) == kSecondary);
    CHECK(SlotOfContainer(gearlist::NameHash("Talisman")) == -1);
    CHECK(gearlist::NameHash("doublescythea01") == 0x295C22F0CC89CD1Full);
}

TEST_CASE("appearance: looks are unique and findable") {
    std::set<std::wstring> labels;
    std::set<uint64_t> visuals;
    int pieces = 0;
    for (int i = 0; i < kLookCount; ++i) {
        auto& l = kLooks[i];
        CAPTURE(i);
        CHECK(labels.insert(l.label).second);
        CHECK(std::wcschr(l.label, L';') == nullptr);  // the ini treats ; as a comment
        CHECK(std::wcscmp(l.label, kDefault) != 0);
        CHECK(LookByLabel(l.label) == i);
        bool any = false;
        int slots = 0;
        for (int s = 0; s < kSlotCount; ++s) slots += l.visual[s] ? 1 : 0;
        if (l.family != kAnyFamily) {  // a weapon: one mesh, in a weapon slot
            CHECK(slots == 1);
            CHECK((l.visual[kPrimary] != nullptr) == (l.family == kScythes));
            CHECK(l.visual[kShoulders] == nullptr);
        } else {
            CHECK(l.visual[kPrimary] == nullptr);
            CHECK(l.visual[kSecondary] == nullptr);
        }
        for (int s = 0; s < kSlotCount; ++s) {
            if (!l.visual[s]) continue;
            any = true;
            ++pieces;
            CHECK(visuals.insert(gearlist::NameHash(l.visual[s])).second);
            CHECK(LookByVisual(s, gearlist::NameHash(l.visual[s])) == i);
        }
        CHECK(any);
    }
    CHECK(pieces == 201 + 194);  // every armor piece in scripts.obsp with a Visual, and every distinct weapon mesh
    CHECK(LookByLabel(L"slayer a01") == LookByLabel(L"Slayer A01"));
    CHECK(LookByLabel(L"Default") == -1);
    CHECK(LookByLabel(L"Slayer") == -1);
    CHECK(LookByVisual(kChest, gearlist::NameHash("SlayerA01_shoulder")) == -1);  // another slot's piece
}

TEST_CASE("appearance: one menu row per slot, Default first, then the looks with a piece for the slot") {
    int rows = 0;
    for (auto& s : settings::All()) {
        if (std::wcscmp(s.section, L"Appearance") != 0 || s.kind != settings::Kind::Choice) continue;
        int slot = -1;
        for (int k = 0; k < kSlotCount; ++k)
            if (std::wcscmp(s.key, kSlots[k].key) == 0) slot = k;
        CAPTURE(std::string(s.label));
        REQUIRE(slot >= 0);
        ++rows;
        REQUIRE(!s.choices.empty());
        CHECK(std::wcscmp(s.choices[0], kDefault) == 0);
        size_t expected = 1;
        for (auto& l : kLooks) expected += l.visual[slot] ? 1 : 0;
        CHECK(s.choices.size() == expected);
        CHECK(s.choiceAvailable != nullptr);
        CHECK(s.status != nullptr);
        CHECK(settings::ChoiceOffered(s, 0, L"Default"));
    }
    CHECK(rows == kSlotCount);
    // Every row fits the Mod Settings page (label: longest look); the page test checks it too, this names the slot.
    for (auto& s : settings::All())
        if (std::wcscmp(s.section, L"Appearance") == 0) {
            CAPTURE(std::string(s.label));
            CHECK(settings::PageTextMax(s) <= settings::kPageSliderChars);
        }
    // Darksiders is a shoulder piece only.
    CHECK(LookByLabel(L"Darksiders") >= 0);
    CHECK(kLooks[LookByLabel(L"Darksiders")].visual[kChest] == nullptr);
}

TEST_CASE("settings: ChoiceOffered keeps the current value and asks the setting for the rest") {
    settings::Setting s{"Test/X", L"T", L"K", "k", nullptr, settings::Kind::Choice, 0, 0, 0, nullptr, L"A",
                        {L"A", L"B", L"C"}};
    CHECK(settings::ChoiceOffered(s, 1, L"A"));  // no filter: everything
    CHECK_FALSE(settings::ChoiceOffered(s, 3, L"A"));
    s.choiceAvailable = [](const settings::Setting&, const wchar_t* c) { return std::wcscmp(c, L"C") == 0; };
    CHECK_FALSE(settings::ChoiceOffered(s, 1, L"A"));
    CHECK(settings::ChoiceOffered(s, 2, L"A"));
    CHECK(settings::ChoiceOffered(s, 0, L"a"));  // the current value, case-insensitive
}

TEST_CASE("appearance: weapons only take looks of their own class") {
    int hammer = LookByLabel(L"Hammer G01"), hammer2 = LookByLabel(L"Hammer A01"), axe = LookByLabel(L"Axe A01");
    int scythes = LookByLabel(L"Scythes A01"), lifebane = LookByLabel(L"Lifebane"), slayer = LookByLabel(L"Slayer A01");
    REQUIRE(hammer >= 0);
    REQUIRE(hammer2 >= 0);
    REQUIRE(axe >= 0);
    REQUIRE(scythes >= 0);
    REQUIRE(lifebane >= 0);
    REQUIRE(slayer >= 0);
    CHECK(Fits(hammer, kSecondary, hammer2));
    CHECK_FALSE(Fits(axe, kSecondary, hammer2));
    CHECK_FALSE(Fits(hammer, kSecondary, -1));   // unknown own weapon: no weapon look
    CHECK_FALSE(Fits(hammer, kPrimary, scythes));  // no primary mesh
    CHECK(Fits(lifebane, kPrimary, scythes));
    CHECK(Fits(slayer, kChest, -1));              // armor: any piece of the slot
    CHECK_FALSE(Fits(slayer, kSecondary, hammer2));
    CHECK(LookByVisual(kSecondary, gearlist::NameHash("hammerg01")) == hammer);
    CHECK(LookByVisual(kPrimary, gearlist::NameHash("doublescythet01")) == lifebane);
    CHECK(std::wstring(kSlots[kPrimary].key) == L"Primary");
}

TEST_CASE("appearance: every look's piece has an inventory icon (appearanceicons_list.h, the catalog's tiles)") {
    auto icon = [](const char* visual) -> const char* {
        for (auto& li : appearanceicons::kIcons) {
            std::string a = li.visual, b = visual;
            for (auto& c : a) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            for (auto& c : b) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (a == b) return li.icon;
        }
        return nullptr;
    };
    for (int i = 0; i < kLookCount; ++i)
        for (int s = 0; s < kSlotCount; ++s) {
            if (!kLooks[i].visual[s]) continue;
            CAPTURE(std::string(kLooks[i].visual[s]));
            const char* ic = icon(kLooks[i].visual[s]);
            REQUIRE(ic != nullptr);
            CHECK(*ic != 0);
            CHECK(std::strstr(ic, "_common") == nullptr);  // the item's own icon, not the weapon class's
            CHECK(std::strcmp(ic, "ui_icons_small/icon_shoulder_ui") != 0);
        }
    CHECK(appearanceicons::kIconCount == 201 + 194);
    CHECK(std::string(appearanceicons::kSlotIcons[kShoulders]).rfind("ui_icons_small/", 0) == 0);
}

TEST_CASE("appearance: photo mode's effect hiding (effecthidelogic.h)") {
    using namespace effecthide;
    // The effect set's weak handle: live while the block word holds serial << 2 (low bits are flags).
    CHECK(HandleLive(7u << 2, 7));
    CHECK(HandleLive((7u << 2) | 3, 7));
    CHECK_FALSE(HandleLive(8u << 2, 7));
    CHECK_FALSE(HandleLive(0, 7));
    // Hiding: only effects the game shows are taken; one the game hid itself is left to the game.
    CHECK(Decide(false, false) == OnHide::Take);
    CHECK(Decide(false, true) == OnHide::Leave);
    CHECK(Decide(true, false) == OnHide::Retake);
    CHECK(Decide(true, true) == OnHide::Keep);
    // Putting back: only DS2Fix's own, and only while still hidden.
    CHECK(Restore(true, true));
    CHECK_FALSE(Restore(true, false));
    CHECK_FALSE(Restore(false, true));
    CHECK_FALSE(Restore(false, false));
    // A whole hide / show round: the game had hidden one effect itself; after the round exactly that one stays hidden.
    struct Fx {
        bool hidden, recorded = false;
    };
    Fx fx[3] = {{false}, {true}, {false}};
    for (Fx& f : fx) {
        OnHide d = Decide(f.recorded, f.hidden);
        if (d == OnHide::Take || d == OnHide::Retake) f.hidden = f.recorded = true;
    }
    for (const Fx& f : fx) CHECK(f.hidden);
    fx[2].hidden = false;  // the game showed one again meanwhile: hidden again next frame
    CHECK(Decide(fx[2].recorded, fx[2].hidden) == OnHide::Retake);
    fx[2].hidden = true;
    for (Fx& f : fx)
        if (Restore(f.recorded, f.hidden)) f.hidden = f.recorded = false;
    CHECK_FALSE(fx[0].hidden);
    CHECK(fx[1].hidden);
    CHECK_FALSE(fx[2].hidden);
}

TEST_CASE("appearance: photo mode hides every body of Death's (effecthidelogic.h deathbodies)") {
    using namespace deathbodies;
    using P = uintptr_t;
    P out[kMax] = {};
    int role[kMax] = {};
    // Not split: only the player, whatever the splitter still holds.
    const P stale[4] = {0x100, 0x100, 0x200, 0x300};
    CHECK(Collect<P>(0x100, false, stale, out, role) == 1);
    CHECK(out[0] == 0x100);
    CHECK(role[0] == kInControl);
    // Split: the soul in control (one of the splitter's two), the other soul and Death's stone body (Death himself, at
    // +0x78 and +0x18): three bodies, each once, the one in control first.
    const P split[4] = {0x100, 0x100, 0x200, 0x300};
    CHECK(Collect<P>(0x300, true, split, out, role) == 3);
    CHECK(out[0] == 0x300);
    CHECK(role[0] == kInControl);
    CHECK(out[1] == 0x100);
    CHECK(role[1] == kDeath);
    CHECK(out[2] == 0x200);
    CHECK(role[2] == kOtherSoul);
    // Control switched to the other soul: still the same three.
    CHECK(Collect<P>(0x200, true, split, out, role) == 3);
    CHECK(out[0] == 0x200);
    CHECK(out[2] == 0x300);
    // Slots that are empty (or failed the object check) are skipped; no player: none.
    const P partial[4] = {0, 0x100, 0, 0x300};
    CHECK(Collect<P>(0x300, true, partial, out, role) == 2);
    CHECK(Collect<P>(0, false, partial, out, role) == 0);
    CHECK(Collect<P>(0, true, partial, out, role) == 2);
    CHECK(out[0] == 0x100);
    CHECK(role[0] == kDeath);
    CHECK(std::string(RoleName(kOtherSoul)) == "the other soul");
}

TEST_CASE("appearance: photo mode's walk for mesh parts (effecthidelogic.h meshwalk)") {
    using namespace meshwalk;
    // A body's own sub-visuals (depth 1): meshes taken, anything else looked into; as before, no object check there.
    CHECK(Decide(true, true, 1) == Step::Take);
    CHECK(Decide(false, true, 1) == Step::Descend);
    // An item's visual itself (depth 0): a mesh is taken whole (never looked into), anything else looked into.
    CHECK(Decide(true, true, 0) == Step::Take);
    CHECK(Decide(false, true, 0) == Step::Descend);
    // Deeper: only what looks like an object (0xFFFFFFFFFFFFFFFF entries were read under a mesh's +0x28), and not past
    // the depth limit.
    CHECK(Decide(false, false, 2) == Step::Skip);
    CHECK(Decide(true, false, 3) == Step::Skip);
    CHECK(Decide(true, true, 2) == Step::Take);
    CHECK(Decide(false, true, kMaxDepth - 1) == Step::Descend);
    CHECK(Decide(false, true, kMaxDepth) == Step::Skip);
    CHECK(Decide(true, true, kMaxDepth) == Step::Take);
    // Lists: the top visual's capped as before; deeper ones with an unlikely count are not lists.
    CHECK(ListCount(19, 0) == 19);
    CHECK(ListCount(1000, 0) == kMaxTopList);
    CHECK(ListCount(0, 0) == 0);
    CHECK(ListCount(-5, 1) == 0);
    CHECK(ListCount(2, 1) == 2);
    CHECK(ListCount(kMaxDeepList + 1, 2) == 0);
}

TEST_CASE("appearance: photo mode hides what hangs on Death (effecthidelogic.h attachwalk)") {
    using namespace attachwalk;
    using P = uintptr_t;
    const P death = 0x10, soulA = 0x20, soulB = 0x30, horse = 0x40;
    const P figure = 0x100, onFigure = 0x110, lantern = 0x120, other = 0x200, otherChild = 0x210;
    // {child, parent}: the reaper figure on Death, something on the figure, a lantern on a soul, an unrelated pair.
    const P pairs[] = {figure, death, onFigure, figure, lantern, soulA, otherChild, other};
    const P bodies[] = {soulA, death, soulB};
    P out[kMaxOut] = {};
    int n = Collect<P>(pairs, 4, bodies, 3, false, out);
    CHECK(n == 3);
    CHECK(out[0] == figure);
    CHECK(out[1] == lantern);
    CHECK(out[2] == onFigure);  // one level further, next round
    // Pairs listed child-before-parent order doesn't matter: a deeper object found in a later round.
    const P reversed[] = {onFigure, figure, figure, death};
    CHECK(Collect<P>(reversed, 2, bodies, 3, false, out) == 2);
    // On the horse (not split): Death hangs on Despair, who stays.
    const P riding[] = {death, horse};
    const P alone[] = {death};
    CHECK(Collect<P>(riding, 1, alone, 1, false, out) == 0);
    // Split: what a body hangs on goes too.
    const P onFocus[] = {soulA, other};
    CHECK(Collect<P>(onFocus, 1, bodies, 3, true, out) == 1);
    CHECK(out[0] == other);
    // A body hanging on a body is no extra object; nulls skipped; nothing twice.
    const P bodyOnBody[] = {soulA, death, 0, death, figure, death, figure, death};
    CHECK(Collect<P>(bodyOnBody, 4, bodies, 3, true, out) == 1);
    CHECK(In<P>(bodies, 3, death));
    CHECK_FALSE(In<P>(bodies, 3, horse));
}

namespace {
// An MSVC std::map node as the game lays it out (the attachment manager's: key = child, +0x30 = what it hangs on).
struct alignas(8) MapNode {
    MapNode* left = nullptr;
    MapNode* parent = nullptr;
    MapNode* right = nullptr;
    char color = 0, isnil = 0;
    char pad[6] = {};
    uint64_t key = 0;
    uint64_t value = 0;
    uint64_t hangsOn = 0;
};
static_assert(offsetof(MapNode, isnil) == 0x19 && offsetof(MapNode, key) == 0x20 && offsetof(MapNode, value) == 0x28 &&
              offsetof(MapNode, hangsOn) == 0x30);
struct MapObj {
    MapNode* head;
    uint64_t size;
};
}  // namespace

TEST_CASE("appearance: reading the game's std::map (effecthidelogic.h stdmap)") {
    // head (nil) <- root 20, children 10 and 30.
    MapNode head, n10, n20, n30;
    head.isnil = 1;
    head.parent = &n20;  // the head's +8: the root
    n20.key = 20, n20.value = 200, n20.left = &n10, n20.right = &n30, n20.parent = &head;
    n10.key = 10, n10.value = 100, n10.left = &head, n10.right = &head, n10.parent = &n20;
    n30.key = 30, n30.value = 300, n30.left = &head, n30.right = &head, n30.parent = &n20;
    head.left = &n10, head.right = &n30;
    MapObj map{&head, 3};  // +8 is the size: 090fedf took it for the root (a small number, a fault every frame)
    auto* found = static_cast<const MapNode*>(stdmap::Find(&map, 30));
    REQUIRE(found != nullptr);
    CHECK(found->value == 300);
    CHECK(stdmap::Find(&map, 10) == &n10);
    CHECK(stdmap::Find(&map, 25) == nullptr);
    CHECK(stdmap::Find(&map, 40) == nullptr);
    uint64_t keys[4] = {};
    int seen = 0;
    int n = stdmap::ForEach(&map, 8, [&](const void* node) { keys[seen++] = static_cast<const MapNode*>(node)->key; });
    CHECK(n == 3);
    CHECK(keys[0] == 10);
    CHECK(keys[1] == 20);
    CHECK(keys[2] == 30);
    CHECK(stdmap::ForEach(&map, 2, [](const void*) {}) == 2);  // capped
    // An empty map (root = head) and a map object whose head isn't a pointer: nothing, no read through it.
    MapNode emptyHead;
    emptyHead.isnil = 1;
    emptyHead.parent = &emptyHead;
    MapObj empty{&emptyHead, 0};
    CHECK(stdmap::Find(&empty, 10) == nullptr);
    CHECK(stdmap::ForEach(&empty, 8, [](const void*) {}) == 0);
    MapObj bogus{reinterpret_cast<MapNode*>(uintptr_t{0x25}), 0};
    CHECK(stdmap::Find(&bogus, 10) == nullptr);
    CHECK(stdmap::ForEach(&bogus, 8, [](const void*) {}) == 0);
}

TEST_CASE("appearance: hide head piece: which parts are head pieces") {
    using namespace headpiece;
    const uint64_t shoulder = gearlist::NameHash("Shoulder"), head = gearlist::NameHash("Bone_Head");
    const uint64_t pauldron = gearlist::NameHash("Bone_Shoulder_L"), body = gearlist::NameHash("BodyArmor");
    // Abyssal shoulders: the horns on Bone_Head are one, the pauldron on Bone_Shoulder_L is not.
    CHECK(IsHeadPiece(true, shoulder, "Shoulder", head, "Bone_Head"));
    CHECK_FALSE(IsHeadPiece(true, shoulder, "Shoulder", pauldron, "Bone_Shoulder_L"));
    // Names compare without case when the name table has the text; by the exact hash when it hasn't.
    CHECK(IsHeadPiece(true, shoulder, "shoulder", head, "BONE_HEAD"));
    CHECK(IsHeadPiece(true, shoulder, nullptr, head, nullptr));
    CHECK_FALSE(IsHeadPiece(true, shoulder, nullptr, gearlist::NameHash("bone_head"), nullptr));
    // Only the shoulder slot: another piece on the head, or no merge slot (Death's own body), stays.
    CHECK_FALSE(IsHeadPiece(true, body, "BodyArmor", head, "Bone_Head"));
    CHECK_FALSE(IsHeadPiece(true, 0, nullptr, head, "Bone_Head"));
    // Not a mesh (a sub-visual that is no static / skin / cloth mesh): never.
    CHECK_FALSE(IsHeadPiece(false, shoulder, "Shoulder", head, "Bone_Head"));
    // Other bones near the head are not the head.
    CHECK_FALSE(IsHeadBone(gearlist::NameHash("Bone_Neck"), "Bone_Neck"));
    CHECK_FALSE(IsHeadBone(gearlist::NameHash("Bone_Head_Helper"), "Bone_Head_Helper"));
    CHECK_FALSE(IsHeadBone(0, nullptr));
}

TEST_CASE("appearance: hide head piece: take out, put back") {
    using namespace headpiece;
    // On: a drawn head piece goes out (also one the game put back: the inventory's Death, a rebuilt visual).
    CHECK(Decide(true, true, false, true, false) == Act::TakeOut);
    CHECK(Decide(true, true, true, true, false) == Act::TakeOut);
    CHECK(Decide(true, true, false, false, true) == Act::TakeOut);
    CHECK(Decide(true, false, true, true, false) == Act::None);
    // Off: only the parts DS2Fix took out go back, into the scene the rest of the body is drawn in.
    CHECK(Decide(false, false, true, true, false) == Act::PutBack);
    CHECK(Decide(false, false, false, true, false) == Act::None);  // out by someone else (photo mode)
    CHECK(Decide(false, true, true, true, false) == Act::None);    // the game drew it already
    // Nothing to put it back into (photo mode hides Death, or the body is in no scene): wait.
    CHECK(Decide(false, false, true, false, false) == Act::None);
    CHECK(Decide(false, false, true, true, true) == Act::None);
}
