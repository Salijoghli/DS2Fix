#include <doctest/doctest.h>

#include <string>

#include "legendrowlogic.h"

using namespace legendrowlogic;

namespace {
constexpr int kTypes = 6;
constexpr double kGap = 23, kBottom = 585;

// The movie's fields as the caller writes them.
struct Fields {
    bool visible[kTypes] = {};
    double y[kTypes] = {};
    std::string text[kTypes];
    void Recreate() { *this = Fields{}; }  // the map page rebuilt: new, empty, hidden fields
};

int Apply(Rows& rows, Fields& f, const std::string* text) {
    RowAction act[kTypes];
    int mask = rows.Update(kTypes, text, kBottom, true, kGap, act);
    for (int t = 0; t < kTypes; ++t) {
        if (act[t].layout) {
            f.visible[t] = act[t].visible;
            if (act[t].visible) f.y[t] = act[t].y;
        }
        if (act[t].writeText) f.text[t] = text[t];
    }
    return mask;
}

// Every visible row has its text, every hidden row is hidden with its badge.
void CheckShown(const Fields& f, const std::string* text) {
    for (int t = 0; t < kTypes; ++t) {
        CHECK(f.visible[t] == !text[t].empty());
        if (!text[t].empty()) CHECK(f.text[t] == text[t]);
    }
}

// Z4 (Shadow's Edge with its dungeons): every type; the Crucible-like dungeon map: no Stonebites or gnome statues.
const std::string kAll[kTypes] = {"Book of the Dead pages  0 / 5", "Lost Relics  0 / 3", "Stonebites  0 / 6",
                                  "Gnome statues  0 / 1",          "Chests  4 / 16",     "Boatman coins  0 / 5"};
const std::string kNoStones[kTypes] = {"Book of the Dead pages  0 / 1", "Lost Relics  0 / 1", "", "", "Chests  2 / 5",
                                       "Boatman coins  0 / 3"};
}  // namespace

TEST_CASE("Legend rows: types without text are hidden and the rows close up") {
    Rows rows;
    Fields f;
    int mask = Apply(rows, f, kNoStones);
    CHECK(mask == 0b110011);
    CheckShown(f, kNoStones);
    // Bottom up: coins on the bottom row, chests above, then relics, pages.
    CHECK(f.y[5] == kBottom);
    CHECK(f.y[4] == kBottom - kGap);
    CHECK(f.y[1] == kBottom - 2 * kGap);
    CHECK(f.y[0] == kBottom - 3 * kGap);
}

TEST_CASE("Legend rows: top-down layout") {
    Rows rows;
    RowAction act[kTypes];
    rows.Update(kTypes, kNoStones, 84, false, kGap, act);
    CHECK(act[0].y == 84);
    CHECK(act[1].y == 84 + kGap);
    CHECK(act[4].y == 84 + 2 * kGap);
    CHECK(act[5].y == 84 + 3 * kGap);
    CHECK_FALSE(act[2].visible);
}

TEST_CASE("Legend rows: text is written only when it changes") {
    Rows rows;
    Fields f;
    Apply(rows, f, kAll);
    RowAction act[kTypes];
    rows.Update(kTypes, kAll, kBottom, true, kGap, act);
    for (int t = 0; t < kTypes; ++t) {
        CHECK_FALSE(act[t].layout);
        CHECK_FALSE(act[t].writeText);
    }
}

// The bug (2026-12-02): fields re-created on the same movie kept the old "already written" text, so rows whose text
// hadn't changed stayed empty (badge, no text).
TEST_CASE("Legend rows: after the fields are re-created every shown row is written again") {
    Rows rows;
    Fields f;
    Apply(rows, f, kAll);
    Apply(rows, f, kNoStones);
    f.Recreate();
    rows.Reset();
    Apply(rows, f, kNoStones);  // mask unchanged since before the rebuild: still laid out and written
    CheckShown(f, kNoStones);
    Apply(rows, f, kAll);  // Stonebites / gnomes text same as before the rebuild
    CheckShown(f, kAll);
}

TEST_CASE("Legend rows: a row shown again is written again (its field may be new)") {
    Rows rows;
    Fields f;
    Apply(rows, f, kAll);
    Apply(rows, f, kNoStones);
    f.text[2].clear();  // field lost its text while hidden
    Apply(rows, f, kAll);
    CheckShown(f, kAll);
}

TEST_CASE("Legend rows: Forget makes the next update write the row") {
    Rows rows;
    Fields f;
    Apply(rows, f, kAll);
    f.text[0].clear();
    rows.Forget(0);
    Apply(rows, f, kAll);
    CheckShown(f, kAll);
    rows.Forget(-1);  // out of range: ignored
    rows.Forget(kMaxRows);
}

TEST_CASE("Legend rows: nothing to show hides every row") {
    Rows rows;
    Fields f;
    Apply(rows, f, kAll);
    const std::string none[kTypes];
    CHECK(Apply(rows, f, none) == 0);
    CheckShown(f, none);
    CHECK(rows.Mask() == 0);
}
