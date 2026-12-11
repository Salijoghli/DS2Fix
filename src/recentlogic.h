#pragma once
// The last moments before a problem report (diag/recent.cpp): a small ring of game events, filled on state changes
// only (a press, a move state change, a screen opening, a load, a travel, a gear change), and the report block made
// from its last 30 s. Pure, unit tested (tests/test_recent.cpp).
//
// Inputs are logical: the key or button and the game command bound to it ("Space (Jump)", "pad A (Jump)"). Nothing
// typed into a text field is recorded (the caller drops keys while a DS2Fix text entry or the F2 menu is open).
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace recentlogic {
enum class Kind : uint8_t { Input, Move, Screen, Load, World, Gear, Menu };

inline const char* KindLabel(Kind k) {
    switch (k) {
        case Kind::Input: return "input";
        case Kind::Move: return "move";
        case Kind::Screen: return "screen";
        case Kind::Load: return "load";
        case Kind::World: return "travel";
        case Kind::Gear: return "gear";
        case Kind::Menu: return "DS2Fix";
    }
    return "?";
}

struct Event {
    double t = 0, last = 0;  // first and last time (repeats merged)
    Kind kind = Kind::Input;
    uint16_t count = 1;
    char text[88] = {};
};

// GameplayCommandId names known from the game's input map (keybinds.cpp, padbindslogic.h, the probes); "" otherwise.
inline const char* CommandName(int id) {
    switch (id) {
        case 0x00: return "Move forward";
        case 0x01: return "Move back";
        case 0x04: return "Jump";
        case 0x05: return "Interact";
        case 0x06: return "Evade";
        case 0x07: return "Lock on";
        case 0x09: return "Wrath";
        case 0x0E: return "Switch secondary";
        case 0x0F: return "Dust";
        case 0x10: return "Chronicle menu";
        case 0x11: return "Character menu";
        case 0x12: return "Attack";
        case 0x13: return "Gear display";
        case 0x14: return "Gear left";
        case 0x15: return "Gear up";
        case 0x16: return "Gear right";
        case 0x17: return "Aim";
        case 0x1B: return "Secondary attack / use gear";
        case 0x1D: return "Call Despair";
        case 0x20: return "Fire";
        case 0x21: return "Charge";
        case 0x28: return "Next target right";
        case 0x29: return "Next target left";
    }
    return "";
}

// "Space (Jump, Interact)", "W (Move forward)", "F5" (no command known), "pad A (Jump)".
inline std::string PressText(std::string_view key, const int* commands, int n) {
    std::string s(key), cmds;
    for (int i = 0; i < n; ++i) {
        const char* c = CommandName(commands[i]);
        char buf[16];
        if (!*c) std::snprintf(buf, sizeof buf, "cmd 0x%02X", commands[i] & 0xFF), c = buf;
        if (cmds.find(c) != std::string::npos) continue;
        cmds += (cmds.empty() ? "" : ", ") + std::string(c);
    }
    return cmds.empty() ? s : s + " (" + cmds + ")";
}

// "-12.3 s" (one decimal; "-0.0 s" for now).
inline std::string Rel(double ago) {
    if (ago < 0) ago = 0;
    char b[24];
    std::snprintf(b, sizeof b, "-%.1f s", ago);
    return b;
}

class Ring {
public:
    static constexpr size_t kCap = 256;
    // Same kind and text as the newest event, within `merge` s of its last repeat: counted there (held keys tapped
    // again, the wheel). Move states never merge (each change is a step).
    void Push(double t, Kind k, std::string_view text, double merge = 1.0) {
        if (n_ > 0 && k != Kind::Move) {
            Event& e = ev_[(head_ + kCap - 1) % kCap];
            if (e.kind == k && t - e.last <= merge && text == e.text) {
                if (e.count < 9999) ++e.count;
                e.last = t;
                return;
            }
        }
        Event& e = ev_[head_];
        e = Event{};
        e.t = e.last = t;
        e.kind = k;
        size_t len = text.size() < sizeof e.text - 1 ? text.size() : sizeof e.text - 1;
        std::memcpy(e.text, text.data(), len);
        head_ = (head_ + 1) % kCap;
        if (n_ < kCap) ++n_;
    }
    size_t Size() const { return n_; }
    // Oldest first.
    const Event& At(size_t i) const { return ev_[(head_ + kCap - n_ + i) % kCap]; }

    // The report block's lines (no heading), oldest first: events of the last `window` s before `now`. Move states
    // within `moveJoin` s of a line's first one are joined into that line ("move: Idle > Run > Jump"). At most
    // `maxLines` (the newest), with a line saying how many earlier ones were left out.
    std::vector<std::string> Lines(double now, double window = 30, size_t maxLines = 60, double moveJoin = 1.0) const {
        std::vector<std::string> out;
        for (size_t i = 0; i < n_;) {
            const Event& e = At(i);
            if (now - e.last > window || e.t > now + 0.001) {
                ++i;
                continue;
            }
            std::string line = "  " + Rel(now - e.t);
            line.resize(line.size() < 10 ? 11 : line.size() + 2, ' ');
            line += std::string(KindLabel(e.kind)) + ": " + e.text;
            ++i;
            if (e.kind == Kind::Move) {
                int joined = 0;
                while (i < n_ && At(i).kind == Kind::Move && At(i).t - e.t <= moveJoin && At(i).t <= now + 0.001) {
                    if (joined++ < 8) line += std::string(" > ") + At(i).text;
                    ++i;
                }
                if (joined > 8) line += " > ... (" + std::to_string(joined - 8) + " more)";
            } else if (e.count > 1) {
                line += " x" + std::to_string(e.count);
            }
            out.push_back(line);
        }
        if (out.size() > maxLines) {
            size_t drop = out.size() - maxLines;
            out.erase(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(drop));
            out.insert(out.begin(), "  (" + std::to_string(drop) + " earlier lines left out)");
        }
        return out;
    }

private:
    Event ev_[kCap];
    size_t head_ = 0, n_ = 0;
};

// Death's active gear by radial slot (gearscroll::ActiveRadialSlot).
inline const char* GearSlotName(int slot) {
    switch (slot) {
        case 0: return "Redemption";
        case 1: return "Death Grip";
        case 2: return "Interdiction / Soul Splitter";
        case 3: return "Voidwalker";
        case -1: return "none / other gear";
    }
    return "";
}

// Equipped lines that changed between two snapshots ("<slot>: <text>"): the new lines of slots that differ.
inline std::vector<std::string> EquipChanges(const std::vector<std::string>& before, const std::vector<std::string>& after) {
    std::vector<std::string> out;
    for (auto& a : after) {
        bool same = false;
        for (auto& b : before)
            if (a == b) same = true;
        if (!same) out.push_back(a);
    }
    return out;
}
}  // namespace recentlogic
