#pragma once

// The Foundry (Z1_LD): Karn sometimes never picks up the second heartstone after Death pulls it down, and nothing in
// the game makes him try again (the quest can't be finished). Detects that state and asks him again through the
// game's own event, once per level load. Always on.
namespace fixes::foundry {
void Install();
}
