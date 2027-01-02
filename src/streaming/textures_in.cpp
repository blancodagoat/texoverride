#include "streaming/textures_in.h"
#include <windows.h>
#include <cstring>

// Offsets as in CodeWalker's Texture.cs, Drawable.cs and Frag.cs (same layout in memory as in the
// file). The format is a D3DFMT in the file; the game turns it into a DXGI_FORMAT while loading
// (Cfx's CrashFixes.TextureMipLevels.cpp). Both are known here. Of the numbers that mean something
// in both, only 28 matters, and a loaded texture has the DXGI one.
struct Format { uint32_t id; const char* name; int bits; bool raw; };   // bits for one pixel
static const Format kFormats[] = {
    { 27, "RGBA", 32, true }, { 28, "RGBA", 32, true }, { 29, "RGBA", 32, true },
    { 87, "BGRA", 32, true }, { 88, "BGRX", 32, true }, { 90, "BGRA", 32, true }, { 91, "BGRA", 32, true },
    { 92, "BGRX", 32, true }, { 93, "BGRX", 32, true },
    { 85, "B5G6R5", 16, true }, { 86, "B5G5R5A1", 16, true },
    { 60, "R8", 8, true }, { 61, "R8", 8, true }, { 65, "A8", 8, true },
    { 70, "DXT1", 4, false }, { 71, "DXT1", 4, false }, { 72, "DXT1", 4, false },
    { 73, "DXT3", 8, false }, { 74, "DXT3", 8, false }, { 75, "DXT3", 8, false },
    { 76, "DXT5", 8, false }, { 77, "DXT5", 8, false }, { 78, "DXT5", 8, false },
    { 79, "BC4", 4, false }, { 80, "BC4", 4, false }, { 82, "BC5", 8, false }, { 83, "BC5", 8, false },
    { 97, "BC7", 8, false }, { 98, "BC7", 8, false }, { 99, "BC7", 8, false },
    { 21, "BGRA", 32, true }, { 22, "BGRX", 32, true }, { 32, "RGBA", 32, true }, { 25, "B5G5R5A1", 16, true }, { 50, "L8", 8, true },
    { 0x31545844, "DXT1", 4, false }, { 0x33545844, "DXT3", 8, false }, { 0x35545844, "DXT5", 8, false },
    { 0x31495441, "BC4", 4, false }, { 0x32495441, "BC5", 8, false }, { 0x20374342, "BC7", 8, false },
};

static const Format* formatOf(uint32_t id)
{
    for (const Format& f : kFormats) if (f.id == id) return &f;
    return nullptr;
}
const char* formatName(uint32_t id) { const Format* f = formatOf(id); return f ? f->name : ""; }
bool formatUncompressed(uint32_t id) { const Format* f = formatOf(id); return f && f->raw; }

static uint64_t textureBytes(int w, int h, int levels, const Format& f)
{
    uint64_t sum = 0;
    for (; levels > 0; --levels) {
        // Compressed pictures are stored in blocks of 4 by 4.
        sum += f.raw ? (uint64_t)w * h * f.bits / 8 : (uint64_t)((w + 3) / 4) * ((h + 3) / 4) * 2 * f.bits;
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }
    return sum;
}

template <class T> static T at(const void* p, size_t offset) { return *(const T*)((const uint8_t*)p + offset); }

// A screen the game draws on (script_rt_...) has to be uncompressed, so it is not something to fix.
static bool isScreen(const void* tex)
{
    const char* name = at<const char*>(tex, 0x28);
    return name && !_strnicmp(name, "script_rt", 9);
}

constexpr int kMostTextures = 1024, kMostDrawables = 1024;

// A texture dictionary: a list of pointers at +0x30, how many at +0x38. False = this is none.
static bool addDictionary(const void* dict, TexInfo* t, uint64_t* biggest)
{
    if (!dict) return true;      // a model without textures of its own
    const void* const* list = at<const void* const*>(dict, 0x30);
    const int n = at<uint16_t>(dict, 0x38);
    if (!n) return true;
    if (!list || n > kMostTextures) return false;
    for (int i = 0; i < n; ++i) {
        const void* tex = list[i];
        if (!tex) continue;
        const int w = at<uint16_t>(tex, 0x50), h = at<uint16_t>(tex, 0x52), levels = at<uint8_t>(tex, 0x5D);
        const uint32_t id = at<uint32_t>(tex, 0x58);
        const Format* f = formatOf(id);
        if (!f || !w || !h || w > 16384 || h > 16384 || !levels || levels > 15) return false;
        const uint64_t bytes = textureBytes(w, h, levels, *f);
        ++t->count;
        t->bytes += bytes;
        if (f->raw && !isScreen(tex)) t->rawBytes += bytes;
        if (bytes > *biggest) { *biggest = bytes; t->width = w; t->height = h; t->format = id; }
    }
    return true;
}

static bool addDrawable(const void* drawable, TexInfo* t, uint64_t* biggest)
{
    if (!drawable) return true;
    const void* shaders = at<const void*>(drawable, 0x10);
    return !shaders || addDictionary(at<const void*>(shaders, 0x08), t, biggest);
}

// No C++ objects in here, so __try is legal.
static bool walk(const void* obj, const char* ext, TexInfo* t)
{
    uint64_t biggest = 0;
    __try {
        if (!strcmp(ext, "ytd")) return addDictionary(obj, t, &biggest);
        if (!strcmp(ext, "ydr")) return addDrawable(obj, t, &biggest);
        if (!strcmp(ext, "yft")) return addDrawable(at<const void*>(obj, 0x30), t, &biggest);
        if (strcmp(ext, "ydd")) return false;
        const void* const* list = at<const void* const*>(obj, 0x30);
        const int n = at<uint16_t>(obj, 0x38);
        if (n > kMostDrawables || (n && !list)) return false;
        for (int i = 0; i < n; ++i) if (!addDrawable(list[i], t, &biggest)) return false;
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

TexInfo texturesIn(const void* obj, const char* ext, uint64_t fileBytes)
{
    TexInfo t;
    if (!obj || !walk(obj, ext, &t) || t.bytes > fileBytes + fileBytes / 8) return TexInfo{};
    t.known = true;
    return t;
}
