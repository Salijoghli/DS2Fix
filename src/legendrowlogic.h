#pragma once
// Rows of badge + text on the world map (collectibles legend bottom left and hover panel, src/fixes/collectibles.cpp):
// which rows show, where, and when a row's text has to be written into its movie text field. Pure, unit tested
// (tests/test_legendrows.cpp) without a game.
//
// A row shows only with text: a type with no spots in the shown map (and its dungeons) has no text, so its badge and
// text stay hidden and the rows below close up. The text fields are created empty; the map screen re-creates them on
// the same movie when its page is rebuilt (reopening the map, switching the shown map), so after Reset() every
// shown row is written again, and a row that was hidden is written again when it shows (its field may have been
// re-created meanwhile, so what was written before says nothing about what it holds now).

#include <string>

namespace legendrowlogic {

constexpr int kMaxRows = 8;

struct RowAction {
    bool layout = false;     // place / hide this row (the set of rows shown changed)
    bool visible = false;    // with layout: show it (badge and text) or hide it
    double y = 0;            // with layout and visible: the row's top
    bool writeText = false;  // write `text` into the row's field
};

class Rows {
public:
    // The fields were (re)created: nothing is laid out or written.
    void Reset() {
        mask_ = -1;
        for (auto& s : written_) s = "\x01";
    }
    // The field of row t lost its text (read back empty): write it again on the next Update.
    void Forget(int t) {
        if (t >= 0 && t < kMaxRows) written_[t] = "\x01";
    }
    int Mask() const { return mask_; }

    // text[t] for t < types: the row's text, "" = the row is hidden. Rows are stacked in type order, kGap apart,
    // from `firstY` down (or with `fromBottom`, the last row's top at `firstY`). Fills act[0 .. types-1]; returns the
    // rows shown (bit per type).
    int Update(int types, const std::string* text, double firstY, bool fromBottom, double gap, RowAction* act) {
        if (types > kMaxRows) types = kMaxRows;
        int mask = 0, n = 0;
        for (int t = 0; t < types; ++t)
            if (!text[t].empty()) mask |= 1 << t, ++n;
        bool changed = mask != mask_;
        int row = 0;
        for (int t = 0; t < types; ++t) {
            RowAction& a = act[t];
            a = RowAction{};
            bool show = (mask >> t) & 1;
            if (changed) {
                a.layout = true;
                a.visible = show;
                if (show) a.y = fromBottom ? firstY - (n - 1 - row) * gap : firstY + row * gap;
            }
            if (show) {
                a.writeText = text[t] != written_[t];
                written_[t] = text[t];
                ++row;
            } else {
                written_[t] = "\x01";
            }
        }
        mask_ = mask;
        return mask;
    }

private:
    int mask_ = -1;
    std::string written_[kMaxRows] = {"\x01", "\x01", "\x01", "\x01", "\x01", "\x01", "\x01", "\x01"};
};

}  // namespace legendrowlogic
