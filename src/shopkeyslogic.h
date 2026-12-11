#pragma once
// Shop keys (src/fixes/shop.cpp): Q / E switch the merchant screen's Buy / Sell tabs and A / D its item categories,
// as the controller's bumpers and triggers do. Pure, unit tested.
//
// The merchant movie (ui_merchant/MerchantMenu.swf, also the trainer's and Blackroot's windows) reads the pad as
// DSNavigationCode values: L1 81 / R1 87 on key up switch to Buy / Sell (_root.handleInput -> setMode), L2 69 / R2 82
// on key up step the category list back / forward (the shared Inventory component's handleInputEvent, wrapping). No
// keyboard key reaches either (2026-12-10 session: Q, E, A, D, W, R, Left / Right, Page Down changed neither the mode
// nor the category; the pad's LB / RB / LT / RT did).

namespace shopkeyslogic {

enum class Action { None, Buy, Sell, PrevCategory, NextCategory };

// The key's action (Windows VK code): Q = LB (Buy), E = RB (Sell), A = LT (previous category), D = RT (next).
constexpr Action ForKey(int vk) {
    switch (vk) {
        case 'Q': return Action::Buy;
        case 'E': return Action::Sell;
        case 'A': return Action::PrevCategory;
        case 'D': return Action::NextCategory;
        default: return Action::None;
    }
}

// The pad button's code in the movie (com.darksiders.DSNavigationCode), 0 for None.
constexpr int NavCode(Action a) {
    switch (a) {
        case Action::Buy: return 81;            // L1
        case Action::Sell: return 87;           // R1
        case Action::PrevCategory: return 69;   // L2
        case Action::NextCategory: return 82;   // R2
        default: return 0;
    }
}

constexpr const char* Name(Action a) {
    switch (a) {
        case Action::Buy: return "Buy (as LB)";
        case Action::Sell: return "Sell (as RB)";
        case Action::PrevCategory: return "previous category (as LT)";
        case Action::NextCategory: return "next category (as RT)";
        default: return "nothing";
    }
}

// When a key press may act.
struct State {
    bool enabled = true;        // the F2 switch
    bool merchantFront = false; // a merchant window (not a popup) is the active window and its movie is known
    bool overlay = false;       // a dialog over it: the Buy? / Sell? question, an item popup, the trainer's message
    bool textEntry = false;     // a DS2Fix text entry is open
    bool boundInMenus = false;  // the player bound this key to an action of the menus' input context
    bool repeat = false;        // the key was already down (Windows key repeat)
};

constexpr bool ShouldAct(Action a, const State& s) {
    return a != Action::None && s.enabled && s.merchantFront && !s.overlay && !s.textEntry && !s.boundInMenus &&
           !s.repeat;
}

// The key's letter on its cap: only while the game itself shows keyboard prompts (padPrompts =
// input::GamePromptsPad(): the game's prompt mode, which the caps' pictures follow, not the device used last), the
// shop keys are on and the player didn't bind the key in the menus.
constexpr bool CapLetter(bool keysOn, bool padPrompts, bool boundInMenus) {
    return keysOn && !padPrompts && !boundInMenus;
}

// Key-down tracking for the four keys (raw input repeats the press while held). Returns true for a new press.
struct Keys {
    bool down[4] = {};
    static constexpr int Index(int vk) { return vk == 'Q' ? 0 : vk == 'E' ? 1 : vk == 'A' ? 2 : vk == 'D' ? 3 : -1; }
    // pressed: key down (true) or up (false). True only on the first down after an up.
    bool Event(int vk, bool pressed) {
        int i = Index(vk);
        if (i < 0) return false;
        bool was = down[i];
        down[i] = pressed;
        return pressed && !was;
    }
};

}  // namespace shopkeyslogic
