#pragma once

#include "streaming/halves.h"
#include <vector>

// The in-game panel that shows what the game is doing with the player's files. It exists only on
// the player's own screen, and only between two presses of the key.
void connectXray();     // Setup(), on the loader thread, like every other event subscription
void xrayTick();        // game main thread, every frame: the key, and a fresh look 4 times a second
void xraySetHalves(const std::vector<Half>& halves);   // beat thread, once
