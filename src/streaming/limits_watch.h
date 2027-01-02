#pragma once

#include <cstdint>

// Dev builds only: how full each of the game's own fixed limits is, once a second in one line. A session
// with missing textures then shows which of them was short. Reads only.
#ifdef TEXOVERRIDE_DEV
struct LimitsNow {
    const uint8_t* manager = nullptr;
    int places = 0, left = -1;              // the game's list of loaded files
    uint64_t card = 0, cardMost = 0;
    int freed = -1;                         // freed pieces of card memory not given back yet
    uint32_t ours = 0;                      // files the cleaner let go of so far
    bool heapKnown = false;
    uint64_t heapUsed = 0, heapLeft = 0;
};
typedef bool (*RangeOf_t)(void* mgr, const char* ext, uint32_t total, uint32_t* first, uint32_t* end);
void limitsLocate();                                 // beat thread, once at startup
void limitsSecond(const LimitsNow& now);             // game thread, once a second
void limitsFrame(void* manager, RangeOf_t rangeOf);  // game thread, every frame: a bit of the slow counts
#endif
