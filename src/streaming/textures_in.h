#pragma once

#include <cstdint>

// The textures inside a loaded file: how many, the biggest, and what is stored uncompressed.
struct TexInfo {
    bool known = false;         // the file could be read and every texture in it made sense
    int count = 0;
    int width = 0, height = 0;  // of the biggest one
    uint32_t format = 0;        // of the biggest one
    uint64_t bytes = 0;         // all of them, worked out from size, format and mips
    uint64_t rawBytes = 0;      // of those, the uncompressed ones, without the screens the game draws on
};

// obj is what the game holds for a loaded .ytd, .ydr, .ydd or .yft. Only reads, and a pointer that
// leads nowhere ends in known = false. fileBytes is what the file takes: textures that come to more
// than that were misread.
TexInfo texturesIn(const void* obj, const char* ext, uint64_t fileBytes);

const char* formatName(uint32_t format);        // "DXT1", "BC7", "RGBA" ..., "" when it is none we know
bool formatUncompressed(uint32_t format);
