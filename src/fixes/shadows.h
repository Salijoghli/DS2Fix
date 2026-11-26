#pragma once

namespace fixes::shadows {
// Idempotent; called from the hook thread and from the D3D9 CreateDevice hook (whichever runs first), so the hook
// is in place before the renderer creates its shadow maps.
void Install();
}
