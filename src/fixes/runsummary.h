#pragma once
// The summary at the end of a run: after the credits the game asks a question in its own box ("Nightmare unlocked", "New Game
// Plus"). That box first shows the run's time, deaths, kills and more (runsummarylogic.h) with one Accept button; Accept goes on
// to the question. Always on. Called by menu/native.cpp, which handles the game's boxes. Game thread.
namespace fixes::runsummary {
void Install();             // after gamestate and framelimiter
bool Wanted();              // the next box of the game is the first one after the credits
bool Show(void* root);      // that box is about to show, in the movie's own layout; false: left as the game set it up
bool ShownIn(void* root);   // the box shows the summary now
bool MayClose();            // up long enough that the key isn't one meant for the credits
void Hide(void* root);      // the game's question is back, as the game set it up
bool Active();              // for the end-game test
}  // namespace fixes::runsummary
