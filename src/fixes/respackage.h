#pragma once
// The game's resource packages (media/manifest.bin): the models, animations and sounds of one thing each, e.g. "legion",
// "skeleton". A level loads the ones it lists; the script class of an enemy from elsewhere can be created anywhere, but it
// has no model and can't move until its package is there. This asks the game's own package manager for one, the way a
// weapon is loaded when it is picked up: in the background, with what it depends on. Game thread.
#include <string>
#include <vector>

namespace fixes::respackage {
bool Available();
int Id(const std::string& name);  // -1: no such package
// Loads them in the background; they stay loaded (one reference each, never given back). False: nothing asked for.
bool Load(const std::vector<int>& ids);
void* LastRequest();  // the newest request (null: none)
bool Done(void* request);  // everything it asked for is loaded
}  // namespace fixes::respackage
