#pragma once
// Shared access to the game's Scaleform movies: one hook on AS2 MovieRoot::Invoke (the game calling ActionScript
// functions) and one on the game's ExternalInterface handler (ActionScript calling the game), with filters other
// modules can register, plus helpers to call into a movie ourselves.
#include <cstdint>
#include <initializer_list>
#include <string>

namespace gfx {
struct Value {  // Scaleform GFx::Value (32 bytes)
    void* objif = nullptr;
    uint32_t type = 0;  // & 0x8F: 0 undefined, 2 bool, 3 int, 4 uint, 5 number, 6 string, 10 display object
    uint32_t pad = 0;
    union {
        double n = 0;
        bool b;
        int32_t i;
        const char* s;    // type 6, unmanaged
        const char** ms;  // type 6 with 0x40 (managed)
        void* p;
    };
    uintptr_t aux = 0;

    static Value Number(double v) { Value x; x.type = 5; x.n = v; return x; }
    static Value Bool(bool v) { Value x; x.type = 2; x.b = v; return x; }
    static Value String(const char* v) { Value x; x.type = 6; x.s = v; return x; }
    const char* Str() const;      // string contents or nullptr
    bool Num(double& out) const;  // number / int / uint contents
};

// Return true to drop the call (the movie never sees it). Called on the game thread, for calls made by the game
// (not for our own Invoke).
using InvokeFilter = bool (*)(void* root, const char* path, const Value* args, unsigned n);
// ActionScript `flash.external.ExternalInterface.call(method, args...)` reaching the game (game thread). The menus
// use method "A" with args (target, function, ...): target "parent" = the movie's owning UI control (a script
// class), "Sound", "Platform", ... = global script objects. Return true to drop the call (ActionScript then gets
// undefined back). Number args may be changed in place.
using ExternalFilter = bool (*)(void* root, const char* method, Value* args, unsigned n);

bool Install();          // hooks Invoke; safe to call more than once
bool InstallExternal();  // hooks the ExternalInterface handler; safe to call more than once
void AddInvokeFilter(InvokeFilter fn);
void AddExternalFilter(ExternalFilter fn);
bool Invoke(void* root, const char* path, const Value* args, unsigned n);  // calls ActionScript; game thread only
// Only from inside an ExternalFilter: makes another ExternalInterface call to the game for the same movie, as if the
// movie had made it (not seen by the filters), e.g. ("A", {"Save", "loadContinueGame"}) runs that script function the
// way the movies' own calls do. The return value goes to the movie and is lost. False if there is no call to borrow.
bool CallGame(const char* method, Value* args, unsigned n);
// Only from inside an ExternalFilter: the value ExternalInterface.call returns to ActionScript for the call being
// filtered (the AS2 MovieRoot's SetExternalInterfaceRetVal, vtable slot 0xE0, which the game's own handlers call with
// a script function's result). Then drop the call (return true), or the game's handler sets it again.
bool SetExternalResult(void* root, const Value& v);
// The same call for a movie the caller knows is alive (a GFx::MovieImpl, e.g. the HUD movie during a HUD update
// listener), outside any filter; game thread. Hands on the handler object of the last ExternalInterface call seen
// (false if none was seen yet). The "A" method resolves a global script object by name (not "this" / "parent", which
// need the movie's own control), so ("A", {"TeleportHelper", "warpToMap", ...}) works from any movie.
bool CallGameOn(void* movie, const char* method, Value* args, unsigned n);
// For a filter that forwards the game's call itself: like Invoke, but calls the game makes into a movie while this
// one runs (e.g. the CallbackMoveList that answers a getMoveList the movie makes meanwhile) still go through the
// filters. Invoke hides them from the filters.
bool ForwardInvoke(void* root, const char* path, const Value* args, unsigned n);
// Same, and hands back the function's return value (release it with ReleaseValue).
bool InvokeResult(void* root, const char* path, const Value* args, unsigned n, Value& result);
// The game's calls reach the Invoke filters on this thread now (false while one of DS2Fix's own calls runs, and if a
// faulting one ever left the flag set). For the pause-menu probe.
bool FiltersOn();
// Probe checks: a fault inside one of DS2Fix's own Invoke calls, taken by an __except outside it, as the draw
// listeners' guards do; true when the filters are still on after it. TestFiltersOff turns the filters off on this
// thread (the 2026-12-02 bug) until called with false.
bool TestOwnCallFault();
void TestFiltersOff(bool off);
bool GetNumber(void* root, const char* path, double& out);                // reads a number/bool variable
bool GetString(void* root, const char* path, std::string& out);           // reads a string variable
bool SetString(void* root, const char* path, const char* value);          // sets a variable to a string
bool SetNumber(void* root, const char* path, double value);               // sets a variable to a number
// Reads any variable (e.g. a movie clip to pass back into Invoke). Release it with ReleaseValue.
bool GetValue(void* root, const char* path, Value& out);
void ReleaseValue(Value& v);
bool SetValue(void* root, const char* path, const Value& value);  // sets a variable to any value
bool SetBool(void* root, const char* path, bool value);
bool SetNull(void* root, const char* path);
// Calls an ActionScript function with no arguments, or with the given ones.
bool Call(void* root, const std::string& path, std::initializer_list<Value> args = {});

// Hands a menu movie a key release the way the game's input does: `_root.handleInput(details)` with a details object
// (an empty movie clip made on _root, removed again) whose value is "keyUp" and code `code` (a DSNavigationCode, e.g.
// CANCEL 8, or a DSConst key such as KEYBOARD_ESCAPE 27); no pathToFocus, so the focused control doesn't see it. The
// movie then makes the calls its own Back makes (genericselection: "A parent returnCancel"; the Options movie: its
// sound and "A parent onExit"); no key event reaches the game. Game thread. False if the movie has no handleInput.
bool SendKeyUp(void* root, double code);

// Gives a CLIK list at least `want` renderer clips (at most `max`) by duplicating its last renderer one row lower and
// registering the copy with the list (setUpRenderer + renderers.push), then redraws the list. `parent` is the path
// of the clip holding the renderers <prefix>1..N, `list` the list's path. Returns how many renderers were added, or
// -1 if fewer than two were found (no row step to copy: the list scrolls instead).
int EnsureListRows(void* root, const std::string& parent, const char* prefix, const std::string& list, int want,
                   int max);
}  // namespace gfx
