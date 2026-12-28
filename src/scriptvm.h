#pragma once
// The game's script VM from C++ (game thread only): script members of an object and zero-argument script calls.
// Values are ref-counted objects (+8 count; vtable +8 type: 2 int, 3 float, 4 bool, 5 string, 7 object, 15 name;
// +0x70 toString into a std::string; +0x88 the object of an object value). A script object: vtable +8 getClass,
// +0x48 the function by name (0x1400FC418, borrowed). A class: +0x10 name, +0x40 findMember(class, const Name*,
// Class** owner). A member: +0x60 get(member, Value** out, object). A call (as 0x140A1486C does for the movies'
// ExternalInterface "A"): an argument stack (alloc + constructor), the argument count pushed as an int value,
// `function vtable +0x38 invoke(fn, object, stack, 0)` (0 = ran), the stack destroyed and freed. Entry points:
// patches.h kScriptExternalA / kScriptCallArgs. Every read and call is SEH guarded.
#include <string>

namespace scriptvm {
// Resolves the entry points (once; any thread). False if they don't match this exe.
bool Init();
bool Ready();

// obj's script class name ("" if none).
std::string ClassName(void* obj);
// Whether obj's class chain has member `name`; if so, *isNull tells whether its value is null / not an object and the
// object it holds is returned (an owned reference: Release it), else nullptr.
void* MemberObject(void* obj, const char* name, bool* hasMember, bool* isNull);
// A member's value object (an owned reference: Release it, or hand it to SetMemberValue), nullptr if none.
void* MemberValue(void* obj, const char* name);
// Sets a member to a value from MemberValue (consumed in any case). False if there is no such member, it is read-only,
// or the set faulted. Member: +0x28 read-only, +0x58 set(member, obj, Value** consumed).
bool SetMemberValue(void* obj, const char* name, void* value);
// A member's value as text (toString), "" if there is no such member or no value. Test tooling (dev skills).
std::string MemberText(void* obj, const char* name);
// Calls a script function without arguments; its result as text into *result (may be nullptr). 0 = ran, 1 = no such
// function, 2 = it takes arguments, 3 = the VM refused, -1 = exception.
int Call0(void* obj, const char* function, std::string* result);
// obj.function(target.getter()): one argument, what another function without arguments returns. The same codes.
int CallWith(void* obj, const char* function, void* target, const char* getter);
// The game's intrusive reference count at +8.
void AddRef(void* p);
void Release(void* p);
}  // namespace scriptvm
