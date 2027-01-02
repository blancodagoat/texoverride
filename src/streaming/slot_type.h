#pragma once

#include <cstdint>

void slotTypeLocate();                  // beat thread, at startup: the pattern scan
bool slotTypeKnown();
const char* slotType(uint32_t slot);    // game main thread: "ytd", "ydr", "ydd", "yft", "ybn", "ycd", or "" for any other
const void* loadedObject(uint32_t slot);   // game main thread: what the game holds for a loaded slot, or null
