#pragma once
// Faster unpacking in loads: the game unpacks its archives (media.upak, maps.upak, ...) with a zlib 1.2.5 inflate built
// into Darksiders2.exe, on one loader thread; on a loading screen that is about two thirds of the loader's CPU time.
// DS2Fix hands new inflate streams to zlib-ng (zlib-compatible mode, same z_stream layout, same output byte for
// byte), which unpacks the game's data about 1.7x as fast. See fastunpack.cpp; stream ownership in src/unpacklogic.h.
#include <cstdint>

namespace fixes::fastunpack {
void Install();
// F2 Testing switch until the user has confirmed it (on by default; not saved). Takes effect for streams the game
// opens from then on; a stream keeps the inflate that started it.
bool Enabled();
void SetEnabled(bool on);
bool Installed();
// Running totals since startup, for loadtimes' per-load line.
struct Totals {
    double seconds = 0;     // time spent in inflate calls (all threads)
    uint64_t bytesOut = 0;  // bytes unpacked
    uint64_t calls = 0;     // inflate calls
    uint64_t ngCalls = 0;   // of them, calls on zlib-ng streams
    uint64_t workerCalls = 0;  // calls on other threads than the game thread (the loader's unpacking)
};
// loadtimes: the game thread (its inflate calls are the UI's, not the loader's).
void SetGameThread(unsigned long tid);
Totals Get();
}  // namespace fixes::fastunpack
