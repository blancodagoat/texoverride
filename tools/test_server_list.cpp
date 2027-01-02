// The list of server files and the textures read out of them, without the game.
#undef NDEBUG
#include "features/server_list.h"
#include <cassert>
#include <cstdio>
#include <cstring>

template <class T> static void put(void* p, size_t at, T v) { memcpy((char*)p + at, &v, sizeof v); }

struct Tex { alignas(8) char b[0x90] = {}; };
struct Dict { alignas(8) char b[0x40] = {}; };
static void texture(Tex& t, int w, int h, uint32_t format, int levels)
{
    put<uint16_t>(&t, 0x50, (uint16_t)w); put<uint16_t>(&t, 0x52, (uint16_t)h);
    put<uint32_t>(&t, 0x58, format); put<uint8_t>(&t, 0x5D, (uint8_t)levels);
}
static void list(void* d, const void* const* items, int n) { put<const void*>(d, 0x30, items); put<uint16_t>(d, 0x38, (uint16_t)n); }

int main()
{
    const uint64_t MB = 1 << 20;
    // 1. a .ytd: one 2048 RGBA with one level is 16 MB, one 1024 DXT1 is half a MB
    Tex a, b; texture(a, 2048, 2048, 28, 1); texture(b, 1024, 1024, 71, 1);
    const void* items[] = { &b, &a };
    Dict d; list(&d, items, 2);
    TexInfo t = texturesIn(&d, "ytd", 20 * MB);
    assert(t.known && t.count == 2 && t.width == 2048 && t.height == 2048 && t.format == 28);
    assert(t.rawBytes == 16 * MB && t.bytes == 16 * MB + MB / 2);
    assert(formatUncompressed(t.format) && !strcmp(formatName(28), "RGBA") && !formatUncompressed(71) && !*formatName(1234));
    // a screen the game draws on has to be uncompressed and does not count as such
    put<const char*>(&a, 0x28, "script_rt_tvscreen"); t = texturesIn(&d, "ytd", 20 * MB);
    assert(t.known && !t.rawBytes && t.bytes == 16 * MB + MB / 2);
    put<const char*>(&a, 0x28, "wall_d"); assert(texturesIn(&d, "ytd", 20 * MB).rawBytes == 16 * MB);
    // the same formats as the file on disk writes them, and every level down to 1x1
    texture(b, 4, 4, 0x35545844, 3); const void* one[] = { &b }; list(&d, one, 1);
    t = texturesIn(&d, "ytd", MB);
    assert(t.known && t.bytes == 48 && !t.rawBytes);

    // 2. inside models: .ydr, .yft and .ydd
    list(&d, items + 1, 1);
    alignas(8) char group[0x40] = {}, drawable[0xA8] = {}, frag[0x130] = {};
    put<const void*>(group, 0x08, &d); put<const void*>(drawable, 0x10, group); put<const void*>(frag, 0x30, drawable);
    assert(texturesIn(drawable, "ydr", 20 * MB).rawBytes == 16 * MB && texturesIn(frag, "yft", 20 * MB).count == 1);
    const void* two[] = { drawable, drawable }; Dict ydd; list(&ydd, two, 2);
    assert(texturesIn(&ydd, "ydd", 40 * MB).count == 2);
    put<const void*>(drawable, 0x10, nullptr);
    t = texturesIn(drawable, "ydr", MB);
    assert(t.known && !t.count);                                // no textures of its own is an answer too

    // 3. nonsense is "not known", never a guess and never a crash
    assert(!texturesIn(&d, "ytd", 10 * MB).known);              // more than the whole file
    assert(!texturesIn(nullptr, "ytd", MB).known && !texturesIn(&d, "ybn", MB).known && !texturesIn(&d, "", MB).known);
    assert(!texturesIn((void*)0x10, "ytd", MB).known);
    texture(a, 2048, 2048, 1234, 1); assert(!texturesIn(&d, "ytd", 20 * MB).known);
    texture(a, 0, 2048, 28, 1); assert(!texturesIn(&d, "ytd", 20 * MB).known);
    put<const void*>(&d, 0x30, (void*)0x20); assert(!texturesIn(&d, "ytd", 20 * MB).known);

    // 4. the list over several counts
    ServerList l;
    ServerFile f; f.resource = "maps"; f.file = "wall.ytd"; f.kind = "ytd"; f.bytes = 32 * MB; f.used = true;
    f.tex.known = true; f.tex.count = 3; f.tex.width = 2048; f.tex.height = 1024; f.tex.format = 28; f.tex.rawBytes = 8 * MB;
    ServerFile g; g.resource = "a, \"b\""; g.file = "car.yft"; g.kind = "yft"; g.bytes = 40 * MB; g.shape = 3 * MB;
    l.add({ f, g });
    f.bytes = 30 * MB; f.used = false; f.tex = TexInfo{};       // smaller and unreadable the second time
    l.add({ f });
    l.add({});                                                  // nothing counted is no count
    const std::string s = l.csv();
    const size_t car = s.find("car.yft,\"a, \"\"b\"\"\",yft,40.0,?,?,?,?,1,0,2,3.0\r\n");
    const size_t wall = s.find("wall.ytd,maps,ytd,32.0,8.0,3,2048x1024,RGBA,2,1,2,0.0\r\n");
    assert(car != std::string::npos && wall != std::string::npos && car < wall);
    // every line has as many columns as the first (no commas inside names here)
    const size_t head = s.find("\r\n");
    int want = 0, got = 0;
    for (char c : s.substr(0, head)) want += c == ',';
    for (char c : s.substr(wall)) got += c == ',';
    assert(want == got);
    puts("server_list: 4 groups ok");
    return 0;
}
