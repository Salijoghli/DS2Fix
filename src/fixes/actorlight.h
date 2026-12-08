#pragma once

namespace fixes::actorlight {
// Actor omni lights released twice (a use after free; the exit crash at Darksiders2.exe+0x524B1F). Always on.
void Install();
}  // namespace fixes::actorlight
