#include <doctest/doctest.h>

#include <string>

#include "keycombologic.h"

using namespace keycombologic;
using St = Gate::St;

namespace {
// What the game gets from one modifier side over a key sequence, as text: "P" press, "R" release, "T" a tap (press
// now, release a moment later). Mirrors how keycombos.cpp drives the gate.
struct Sim {
    Gate g;
    Mode mode = Mode::kWait;
    bool comboUsesMod = true;  // some combo has this modifier
    bool modBound = true;      // the modifier has an action of its own
    bool recording = false;
    uint32_t holdMs = kDefaultHoldMs;
    std::string game;

    bool Waits() const { return mode == Mode::kWait && comboUsesMod && modBound; }
    void Down(uint64_t t) {
        if (g.Down(t, recording, Waits()) == Out::kPass) game += 'P';
    }
    void Up() {
        switch (g.Up(recording)) {
            case Out::kPass: game += 'R'; break;
            case Out::kTap: game += 'T'; break;
            case Out::kHide: break;
        }
    }
    void Combo() { g.ComboKey(); }
    void Other() {
        if (g.OtherKey()) game += 'P';
    }
    void Tick(uint64_t t) {
        if (g.HoldDue(t, holdMs)) {
            g.Sent();
            game += 'P';
        }
    }
    // Ticks every 4 ms from..to (a 250 fps game).
    void Ticks(uint64_t from, uint64_t to) {
        for (uint64_t t = from; t <= to; t += 4) Tick(t);
    }
};
}  // namespace

TEST_CASE("KeyCombos: mode names parse in any case, with spaces") {
    Mode m = Mode::kWait;
    CHECK(ParseMode(L"Instant", m));
    CHECK(m == Mode::kInstant);
    CHECK(ParseMode(L"  wait ", m));
    CHECK(m == Mode::kWait);
    CHECK(ParseMode(L"INSTANT", m));
    CHECK(m == Mode::kInstant);
    CHECK_FALSE(ParseMode(L"", m));
    CHECK_FALSE(ParseMode(L"1", m));
    CHECK_FALSE(ParseMode(L"Waiting", m));
    CHECK(m == Mode::kInstant);  // unchanged by a bad value
    CHECK(std::wstring(ModeName(Mode::kWait)) == L"Wait");
    CHECK(std::wstring(ModeName(Mode::kInstant)) == L"Instant");
}

TEST_CASE("KeyCombos: hold time is clamped") {
    CHECK(ClampHoldMs(200) == 200);
    CHECK(ClampHoldMs(0) == kMinHoldMs);
    CHECK(ClampHoldMs(-5) == kMinHoldMs);
    CHECK(ClampHoldMs(5000) == kMaxHoldMs);
}

TEST_CASE("KeyCombos Wait: a tap fires the modifier's action on release") {
    Sim s;
    s.Down(0);
    s.Ticks(0, 120);
    CHECK(s.game.empty());  // nothing yet
    s.Down(30);             // key repeat: still hidden
    CHECK(s.game.empty());
    s.Up();
    CHECK(s.game == "T");
    CHECK(s.g.State() == St::kUp);
}

TEST_CASE("KeyCombos Wait: with a combo key only the combo fires") {
    Sim s;
    s.Down(0);
    s.Ticks(0, 60);
    s.Combo();             // Alt+E
    s.Ticks(60, 1000);     // held long afterwards: still the combo's
    s.Down(500);           // key repeat
    s.Up();
    CHECK(s.game.empty());  // never pressed, never released
}

TEST_CASE("KeyCombos Wait: held without a combo key fires at the hold time, then behaves as a normal key") {
    Sim s;
    s.Down(1000);
    s.Ticks(1000, 1000 + kDefaultHoldMs - 4);
    CHECK(s.game.empty());
    s.Tick(1000 + kDefaultHoldMs);
    CHECK(s.game == "P");
    s.Ticks(1200, 2000);  // only once
    CHECK(s.game == "P");
    s.Combo();  // a combo key after that: the modifier's action already runs, nothing changes
    s.Down(1500);
    CHECK(s.game == "PP");  // key repeat reaches the game like any held key
    s.Up();
    CHECK(s.game == "PPR");
}

TEST_CASE("KeyCombos Wait: the hold time is the player's") {
    Sim s;
    s.holdMs = 500;
    s.Down(0);
    s.Ticks(0, 496);
    CHECK(s.game.empty());
    s.Tick(500);
    CHECK(s.game == "P");
}

TEST_CASE("KeyCombos Wait: another key (no combo) sends the modifier at once") {
    Sim s;
    s.Down(0);
    s.Other();
    CHECK(s.game == "P");
    s.Ticks(0, 400);
    s.Other();
    s.Up();
    CHECK(s.game == "PR");
}

TEST_CASE("KeyCombos Instant: the modifier's action fires at the press, combos fire too") {
    Sim s;
    s.mode = Mode::kInstant;
    s.Down(0);
    CHECK(s.game == "P");
    s.Combo();
    s.Ticks(0, 400);
    s.Up();
    CHECK(s.game == "PR");

    Sim tap;
    tap.mode = Mode::kInstant;
    tap.Down(0);
    tap.Up();
    CHECK(tap.game == "PR");
}

TEST_CASE("KeyCombos: Wait needs both a combo with the modifier and an action on it") {
    for (int c = 0; c < 2; ++c) {
        Sim s;
        (c ? s.modBound : s.comboUsesMod) = false;
        s.Down(0);
        CHECK(s.game == "P");
        s.Up();
        CHECK(s.game == "PR");
    }
}

TEST_CASE("KeyCombos: the key prompt holds every modifier back, whatever the mode") {
    for (Mode m : {Mode::kInstant, Mode::kWait}) {
        Sim s;
        s.mode = m;
        s.recording = true;
        s.Down(0);
        s.Ticks(0, 1000);  // no hold timeout in the prompt
        s.Other();         // nor does another key send it
        CHECK(s.game.empty());
        s.Up();
        CHECK(s.game == "T");  // a modifier alone binds the modifier itself

        Sim c;
        c.mode = m;
        c.recording = true;
        c.Down(0);
        c.Combo();  // the prompt took Shift + 1
        c.Up();
        CHECK(c.game.empty());
    }
}

TEST_CASE("KeyCombos: a prompt's modifier released after the prompt closed is dropped") {
    Sim s;
    s.recording = true;
    s.Down(0);
    s.recording = false;
    s.Up();
    CHECK(s.game.empty());
}

TEST_CASE("KeyCombos: reset forgets a held-back press") {
    Sim s;
    s.Down(0);
    s.g.Reset();
    s.Ticks(0, 1000);
    s.Up();  // release of a key the gate thinks is up: passes (the game ignores it)
    CHECK(s.game == "R");
}

TEST_CASE("KeyCombos mouse: only the middle button and Mouse 4 / 5 take a modifier") {
    CHECK(ComboButton(0x04));
    CHECK(ComboButton(0x05));
    CHECK(ComboButton(0x06));
    CHECK_FALSE(ComboButton(0x01));  // left: clicks the menus, attacks
    CHECK_FALSE(ComboButton(0x02));  // right
    CHECK_FALSE(ComboButton(0x03));  // VK_CANCEL, not a button
    CHECK_FALSE(ComboButton('1'));
    for (auto& b : kMouseButtons) CHECK(IsMouseVk(b.vk));
    CHECK_FALSE(IsMouseVk(0x03));
    CHECK_FALSE(IsMouseVk(0x70));
}

TEST_CASE("KeyCombos mouse: the raw input flags are one down / up pair per button, never the wheel") {
    uint16_t all = 0;
    for (auto& b : kMouseButtons) {
        CHECK(b.up == b.down << 1);
        CHECK((all & (b.down | b.up)) == 0);
        all |= b.down | b.up;
    }
    CHECK(all == 0x03FF);
    CHECK((all & 0x0400) == 0);  // RI_MOUSE_WHEEL
    CHECK((all & 0x0800) == 0);  // RI_MOUSE_HWHEEL
}

TEST_CASE("KeyCombos mouse: a combo press and its release become the spare key's") {
    uint8_t active = 0, spare = 0;
    CHECK(ButtonDown(active, 0x7C) == Btn::kPressSpare);  // Shift held + Mouse 4 -> F13
    CHECK(active == 0x7C);
    // The modifier is let go before the button: the release still pairs with the spare key's press.
    CHECK(ButtonUp(active, spare) == Btn::kReleaseSpare);
    CHECK(spare == 0x7C);
    CHECK(active == 0);
}

TEST_CASE("KeyCombos mouse: without a combo the button is untouched") {
    uint8_t active = 0, spare = 0;
    CHECK(ButtonDown(active, 0) == Btn::kPass);
    CHECK(active == 0);
    CHECK(ButtonUp(active, spare) == Btn::kPass);
    CHECK(spare == 0);
    // A plain press, then the modifier, then the release: still the button's own release.
    CHECK(ButtonDown(active, 0) == Btn::kPass);
    CHECK(ButtonUp(active, spare) == Btn::kPass);
}

TEST_CASE("KeyCombos mouse: a second press before the release keeps the first spare key down") {
    uint8_t active = 0, spare = 0;
    CHECK(ButtonDown(active, 0x7D) == Btn::kPressSpare);
    CHECK(ButtonDown(active, 0) == Btn::kHide);     // release lost: the game still holds F14, no plain press now
    CHECK(ButtonDown(active, 0x7E) == Btn::kHide);  // nor another spare key
    CHECK(ButtonUp(active, spare) == Btn::kReleaseSpare);
    CHECK(spare == 0x7D);
    CHECK(ButtonDown(active, 0) == Btn::kPass);
}

TEST_CASE("KeyCombos copy: combo text splits into modifier and key, any case and spacing") {
    int mod = -1;
    std::wstring key;
    CHECK(SplitComboText(L"Shift+1", mod, key));
    CHECK(mod == 1);
    CHECK(key == L"1");
    CHECK(SplitComboText(L"  ctrl + Mouse 4 ", mod, key));
    CHECK(mod == 2);
    CHECK(key == L"Mouse 4");
    CHECK(SplitComboText(L"Control+J", mod, key));
    CHECK(mod == 2);
    CHECK(SplitComboText(L"ALT++", mod, key));  // the '+' key itself
    CHECK(mod == 3);
    CHECK(key == L"+");
}

TEST_CASE("KeyCombos copy: lines that are no combo are refused") {
    int mod = -1;
    std::wstring key;
    CHECK_FALSE(SplitComboText(L"", mod, key));
    CHECK_FALSE(SplitComboText(L"F14", mod, key));       // no modifier
    CHECK_FALSE(SplitComboText(L"+1", mod, key));        // '+' first: no modifier before it
    CHECK_FALSE(SplitComboText(L"Win+1", mod, key));     // DS2Fix keys never take Win
    CHECK_FALSE(SplitComboText(L"Shift+  ", mod, key));  // no key
    CHECK(mod == 1);                                     // (the modifier was read; the line still doesn't count)
}

TEST_CASE("KeyCombos copy: DS2Fix.ini wins, a missing combo comes back from the copy (reinstall)") {
    auto p = PickCombo(L"Shift+1", L"Alt+2");
    CHECK(p.value == L"Shift+1");
    CHECK_FALSE(p.restored);
    p = PickCombo(L"", L"Alt+2");  // DS2Fix.ini new (reinstalled): the copy's combo, written back into DS2Fix.ini
    CHECK(p.value == L"Alt+2");
    CHECK(p.restored);
    p = PickCombo(L"", L"");
    CHECK(p.value.empty());
    CHECK_FALSE(p.restored);
}

TEST_CASE("KeyCombos copy: brought up to date only when it differs") {
    CHECK(CopyNeedsWrite(L"Shift+1", L""));       // recorded before the copy existed
    CHECK(CopyNeedsWrite(L"Shift+1", L"Alt+1"));  // changed in DS2Fix.ini by hand
    CHECK_FALSE(CopyNeedsWrite(L"Shift+1", L"Shift+1"));
}
