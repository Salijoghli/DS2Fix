#pragma once
// The "delay=" option of the probes in the regression launch (probelogic::ReadDelay): every one reads it here, so they
// all take the same range (tools/regress.py checks that they do).
#include <string_view>

#include "log.h"
#include "probelogic.h"

namespace probedelay {
// `delay` keeps its value without the option. False with a delay out of range: the probe must not start (its FAIL is
// logged here, under the name of its RESULT line).
inline bool Read(const char* probe, std::string_view text, double& delay) {
    if (probelogic::ReadDelay(text, delay) != probelogic::DelayRead::Bad) return true;
    logger::Info("{}: RESULT FAIL delay= is not a number from 0 to {}: not started", probe, probelogic::kMaxDelay);
    return false;
}
}  // namespace probedelay
