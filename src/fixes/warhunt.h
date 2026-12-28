#pragma once
#include <string>

// War hunts Death while he roams the open world ([WarHunt] HowOften). See warhunt.cpp.
namespace fixes::warhunt {
void Install();  // after randomizer
void Reload();
std::string ComeNow();  // test only (dev hunt): he comes at once
}  // namespace fixes::warhunt
