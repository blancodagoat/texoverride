#pragma once

#include "features/mem_use.h"

void memSweepLocate();   // beat thread, at startup: the pattern scan
// Game main thread, every frame. Counts while the panel is open, when texture memory passes 90%
// and every five minutes while it stays there, so that a log from a session with texture loss says what filled it.
void memSweepTick(bool panelOpen);
const MemUse& memUseNow();   // game main thread: the last full count
