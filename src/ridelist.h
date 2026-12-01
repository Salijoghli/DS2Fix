#pragma once
// Generated from media/worlds.bin + scripts.obsp (tools/rides.py): scripted flights the player rides (Bird
// actors flying a BezierCurve), identified in game by their path's length (BirdFlight state +0xE0).
// skipTo: path distance a skip jumps the flight to, 2000 units before the first trigger the path runs
// into after its start, so every trigger on the way (map, region name, the level script's dismount
// trigger) still fires by flying through it. Pure data, used by cutscenelogic.h.

namespace ridelist {

struct Ride {
    const char* path;     // BezierCurve name
    float length;         // its CurveLength
    float skipTo;         // distance along it the skip jumps to
    const char* trigger;  // first trigger ahead of skipTo (logged)
};

inline constexpr Ride kRides[] = {
    {"Z3_AO_03_Griffin_FlightPath_01", 86234.8125f, 69687.6f, "Z3_LD_Rm01_RegName_Trig_01"},  // z3_world, Z3_AO_03_Griffin_VSM (griffon/griffon_ao)
};

}  // namespace ridelist
