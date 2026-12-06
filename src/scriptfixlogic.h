#pragma once
// Decision logic of three fixes for vanilla script / UI hangs (pure, unit tested in tests/test_scriptfixes.cpp):
//   gearswap    #48 Phasewalker unusable after Lilith (fixes/gearscroll.cpp): a script swapped one gear for another
//               of the same radial slot; refresh the new one the way a load does.
//   scenestuck  #19 the Guardian scene never ends (fixes/cutsceneskip.cpp): a main scene sits at its end without
//               finishing; give it a normal finish once it has sat there a few seconds with no popup up.
//   hiddenmenu  #18 two menus at once leave Death frozen (fixes/menustuck.cpp): the active menu window draws
//               nothing while the gameplay HUD shows; pop it.
// Every watch acts only on its exact state, held for a while, and gives up on anything it can't read.

namespace scriptfix {

// ---- #48: a gear swap (removeItem + addItem of gear in the same radial slot, Lilith's onLilithAddPhasewalker)
namespace gearswap {
constexpr int kMaxItems = 16;
struct Item {
    const void* p = nullptr;
    int slot = -1;  // radial slot (gearlist.h: 0 Redemption, 1 Deathgrip, 2 Interdiction / Soul Splitter, 3 Voidwalker)
    bool equipped = false;
};
struct Snapshot {
    const void* owner = nullptr;  // the gear owner (player) the items belong to; nullptr = not read
    Item items[kMaxItems] = {};
    int n = 0;
    const void* active = nullptr;  // the owner's active gear
    const Item* Find(const void* p) const {
        for (int i = 0; i < n; ++i)
            if (items[i].p == p) return &items[i];
        return nullptr;
    }
};
struct Swap {
    bool found = false;
    const void* oldItem = nullptr;  // gone from the Gear container (may be freed: never dereferenced)
    const void* newItem = nullptr;  // new in the Gear container, same radial slot
    int slot = -1;
    bool oldEquipped = false, oldActive = false;
};

// Same owner, an item of radial slot s gone and a new item of slot s there: a swap. Gear simply gained (a pickup) or
// lost, another owner (level load, Soul Splitter's bodies) or two candidates in the slot: none.
inline Swap Detect(const Snapshot& before, const Snapshot& now) {
    Swap s;
    if (!before.owner || before.owner != now.owner) return s;
    for (int i = 0; i < before.n; ++i) {
        const Item& old = before.items[i];
        if (old.slot < 0 || now.Find(old.p)) continue;
        const Item* added = nullptr;
        int candidates = 0;
        for (int k = 0; k < now.n; ++k)
            if (now.items[k].slot == old.slot && !before.Find(now.items[k].p)) {
                added = &now.items[k];
                ++candidates;
            }
        if (candidates != 1) continue;
        s.found = true;
        s.oldItem = old.p;
        s.newItem = added->p;
        s.slot = old.slot;
        s.oldEquipped = old.equipped;
        s.oldActive = before.active == old.p;
        return s;
    }
    return s;
}

// What the refresh does, from the state when it runs.
struct Plan {
    bool act = false;          // the new item is still owned (else nothing)
    bool unequipFirst = false; // it is flagged equipped: unequip, then equip (a load equips a flagged item afresh)
    bool setActive = false;    // make it the active gear (the old one was active, or the active gear is not owned)
};
inline Plan Decide(const Swap& swap, const Snapshot& now) {
    Plan p;
    const Item* item = now.Find(swap.newItem);
    if (!swap.found || !item) return p;
    p.act = true;
    p.unequipFirst = item->equipped;
    bool activeOwned = now.active && now.Find(now.active);
    p.setActive = now.active != swap.newItem && (swap.oldActive || now.active == swap.oldItem || !activeOwned);
    return p;
}

// The refresh waits for gameplay (the swap happens inside Lilith's scene): kGameplayFor seconds of it in a row.
constexpr double kGameplayFor = 1.0;
struct Pending {
    Swap swap;
    bool active = false;
    double gameplay = 0;
    void Start(const Swap& s) {
        swap = s;
        active = s.found;
        gameplay = 0;
    }
    // dt: seconds since the last look. True once when the refresh should run now.
    bool Step(bool inGameplay, double dt) {
        if (!active) return false;
        gameplay = inGameplay ? gameplay + (dt > 0.5 ? 0.5 : dt) : 0;
        if (gameplay < kGameplayFor) return false;
        active = false;
        return true;
    }
};
}  // namespace gearswap

// ---- #19: a main scene that reached its end and doesn't finish
namespace scenestuck {
constexpr double kStuckAfter = 5.0;  // seconds at its end with nothing up before DS2Fix finishes it (a scene ends
                                     // within a frame of its length; 5 s leaves room for a slow frame or stream)
constexpr float kEndSlack = 0.05f;
inline bool AtEnd(float time, float length) { return length > 0.f && time >= length - kEndSlack; }

struct Watch {
    const void* inst = nullptr;
    double atEnd = 0;       // seconds at its end with no popup / menu up (the scene's own updates; pauses don't count)
    bool finished = false;  // finished by DS2Fix (once per instance)
    bool blockedSeen = false;
    enum Act { None, Finish };
    // One update of a main scene the game says is still running. blocked: a popup / menu window is up (the scene may
    // wait for it). dt: seconds since its previous update.
    Act Step(const void* instance, float time, float length, bool blocked, double dt) {
        if (instance != inst) {
            *this = Watch{};
            inst = instance;
        }
        if (finished || !AtEnd(time, length)) {
            atEnd = 0;
            return None;
        }
        if (blocked) {
            blockedSeen = true;
            atEnd = 0;  // "with the popup closed for a few seconds"
            return None;
        }
        atEnd += dt > 0.25 ? 0.25 : (dt < 0 ? 0 : dt);
        if (atEnd < kStuckAfter) return None;
        finished = true;
        return Finish;
    }
};
}  // namespace scenestuck

// ---- #18: an invisible menu window holds the input
namespace hiddenmenu {
constexpr double kHiddenFor = 1.0;  // seconds the state must hold
constexpr int kMaxCloses = 10;      // per session: a wrong guess can't keep closing menus
struct Inputs {
    const void* window = nullptr;  // the active window, when it is a menu (not the HUD); nullptr otherwise
    int movies = 0;                // its Scaleform movie controls (a window without any is never touched)
    bool drawn = false;            // one of them drew in the last moments
    bool hudShown = false;         // the gameplay HUD drew in the last moments
    bool excluded = false;         // loading, a scene / NPC dialogue camera, a video
    bool underIsHud = false;       // the window popWindow would go back to is the gameplay HUD
    bool underLoaded = false;      // ... and each of its movie controls that has a movie file has that movie loaded
};
// How a hidden menu is closed. First its own exit (Exit: the script's onExit, what the menu's Back / Esc calls; the
// game then closes it at its own point, with its transition back to the HUD and the unpause). Only when the window has
// no exit, or it is still there and hidden a second after its exit: popWindow (Pop), and only back to a HUD whose
// movies are loaded. popWindow re-adds the HUD as it is; a HUD whose UI category was unloaded for the menu (the character
// menu's transition swaps the Hud category for Inventory) has no movie, and the game crashes on it in the next UI
// update (session 2026-12-06-2). Otherwise the window is left (Leave, logged once).
struct Watch {
    const void* window = nullptr;
    double hidden = 0;
    int closes = 0;
    bool exitTried = false;  // onExit was called on this window
    bool blocked = false;    // nothing safe left to try on this window (logged once)
    enum Act { None, Exit, Pop, Leave };
    static bool Hidden(const Inputs& in) {
        return in.window && in.movies > 0 && !in.drawn && in.hudShown && !in.excluded;
    }
    static bool PopSafe(const Inputs& in) { return in.underIsHud && in.underLoaded; }
    Act Step(const Inputs& in, double dt) {
        if (in.window != window) {
            window = in.window;
            hidden = 0;
            exitTried = false;
            blocked = false;
        }
        if (!Hidden(in)) {
            hidden = 0;
            return None;
        }
        hidden += dt > 0.25 ? 0.25 : (dt < 0 ? 0 : dt);
        if (hidden < kHiddenFor || blocked || closes >= kMaxCloses) return None;
        hidden = 0;
        if (!exitTried) {
            exitTried = true;
            ++closes;
            return Exit;
        }
        return NoExit(in);
    }
    // The exit didn't run (the window has no onExit, or the call failed): popWindow when safe, else leave it.
    Act NoExit(const Inputs& in) {
        if (!PopSafe(in)) {
            blocked = true;
            return Leave;
        }
        if (closes >= kMaxCloses) return None;
        ++closes;
        return Pop;
    }
};
}  // namespace hiddenmenu
}  // namespace scriptfix
