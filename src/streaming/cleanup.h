#pragma once

#include <cstdint>

// Lets go of textures the game has loaded and is no longer using, when texture memory is nearly
// full. The game itself only does that when it has already run out.
void cleanupLocate();   // beat thread at startup: check that this game build has what is needed
void cleanupTick();     // game main thread, every frame
int  cleanupWaiting();  // how many freed pieces of card memory the game has not given back yet, -1 = unknown
