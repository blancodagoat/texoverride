// The sky, graphics and .dat files: which names are taken, which copy wins, what is copied where,
// and when they are left out after failed starts. Plus the event slot they are mounted from.
#undef NDEBUG
#include "core/cfx.h"
#include "core/state.h"
#include "core/utils.h"
#include "streaming/game_files.h"
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <cstring>

static std::string dir, stage;
static void put(const std::string& rel, const std::string& data)
{
    std::string p = dir;
    for (char c : rel) { if (c == '/') CreateDirectoryW(widen(p).c_str(), nullptr); p += c == '/' ? '\\' : c; }
    FILE* f = openFile(p, "wb"); assert(f); fwrite(data.data(), 1, data.size(), f); fclose(f);
}
static std::string get(const std::string& path)
{
    FILE* f = openFile(path, "rb"); if (!f) return "(none)";
    char b[64]; size_t n = fread(b, 1, sizeof b, f); fclose(f); return std::string(b, n);
}

struct Ev { void* head; long long cookie; };               // FiveM's event: first node, counter
static void run(Ev& e)                                     // the way FiveM walks it
{
    for (char* n = (char*)e.head; n;) { char* next = *(char**)(n + 0x40); if (!(*(std::function<bool()>*)n)()) return; n = next; }
}

int main()
{
    // names
    assert(!strcmp(gameFilePlace("skydome.ytd"), "platform/textures/skydome.ytd"));
    assert(!strcmp(gameFilePlace("graphics.ytd"), "platform/textures/graphics.ytd"));
    assert(!strcmp(gameFilePlace("visualsettings.dat"), "common/data/visualsettings.dat"));
    assert(!strcmp(gameFilePlace("distantlights.dat"), "common/data/levels/gta5/distantlights.dat"));
    for (const char* no : { "materials.dat", "relationships.dat", "popcycle.dat", "trains1.dat", "handling.dat", "water.dat", "nav.dat", "skydome", "myskydome.ytd", "" })
        assert(!gameFilePlace(no));

    char tmp[MAX_PATH]; GetTempPathA(MAX_PATH, tmp);
    const std::string root = std::string(tmp) + "texoverride_gf_\xC3\xA9\\";     // a letter outside ASCII
    CreateDirectoryW(widen(root).c_str(), nullptr);
    dir = root + "tex_overrides\\"; stage = root + "stage\\";
    CreateDirectoryW(widen(dir).c_str(), nullptr);
    strcpy_s(g_overrideDir, dir.c_str());

    const std::string rsc = std::string("RSC7", 4) + std::string("\xA5\0\0\0\0\0\0\0\0\0\0\0", 12);
    put("a/VisualSettings.dat", "first"); put("b_override/visualsettings.dat", "second");
    put("a/skydome.ytd", rsc); put("a/graphics.ytd", "a dds, renamed");
    put("a/bloodfx.dat", ""); put("a/decals.dat", std::string("x\0y", 3)); put("a/materials.dat", "no");
    put("disabledpack/hudcolor.dat", "off"); put("a/other.ytd", rsc);
    std::vector<GameFile> f = findGameFiles();
    assert(f.size() == 5);                                 // materials, disabledpack and other.ytd are not in
    Staged n = stageGameFiles(stage, f);
    assert(n.common == 1 && n.platform == 1);              // the empty, the binary and the renamed one are not copied
    assert(get(stage + "common\\data\\visualsettings.dat") == "second");
    assert(get(stage + "platform\\textures\\skydome.ytd") == rsc);
    assert(get(stage + "platform\\textures\\graphics.ytd") == "(none)" && get(stage + "common\\data\\effects\\bloodfx.dat") == "(none)");

    // a file taken out of tex_overrides is gone from the copy as well; a stranger's file stays
    { FILE* s = openFile(stage + "common\\mine.txt", "wb"); assert(s); fclose(s); }
    SetFileAttributesW(widen(dir + "a\\skydome.ytd").c_str(), FILE_ATTRIBUTE_READONLY);
    stageGameFiles(stage, f); n = stageGameFiles(stage, f); assert(n.platform == 1);   // a read only source does not get stuck
    SetFileAttributesW(widen(dir + "a\\skydome.ytd").c_str(), FILE_ATTRIBUTE_NORMAL);
    n = stageGameFiles(stage, {});
    assert(!n.common && !n.platform && get(stage + "platform\\textures\\skydome.ytd") == "(none)");
    assert(get(stage + "common\\data\\visualsettings.dat") == "(none)" && fileExists(stage + "common\\mine.txt"));

    // three starts that never finished, then no more until something changes
    const std::string mark = dir + "_gamefiles.txt";
    for (int i = 0; i < 3; ++i) assert(gameFilesMayLoad(mark, f));
    assert(!gameFilesMayLoad(mark, f) && !gameFilesMayLoad(mark, f));
    put("b_override/visualsettings.dat", "changed it");
    assert(gameFilesMayLoad(mark, findGameFiles()));
    deleteFile(mark); assert(gameFilesMayLoad(mark, f));

    // last in line, whatever was there before and whatever came in front later
    { Ev e{}; std::string order;
      assert(cfxConnectLast(&e, [&] { order += "L"; return true; })); run(e); assert(order == "L"); }
    { Ev e{}; std::string order;
      cfxConnect(&e, [&] { order += "b"; return true; }); cfxConnect(&e, [&] { order += "a"; return true; });
      assert(cfxConnectLast(&e, [&] { order += "L"; return true; })); cfxConnect(&e, [&] { order += "0"; return true; });
      run(e); assert(order == "0abL"); }
    assert(!cfxConnectLast(nullptr, [] { return true; }));

    for (const char* x : { "a\\VisualSettings.dat", "b_override\\visualsettings.dat", "a\\skydome.ytd", "a\\graphics.ytd", "a\\bloodfx.dat", "a\\decals.dat", "a\\materials.dat", "disabledpack\\hudcolor.dat", "a\\other.ytd", "_gamefiles.txt" }) deleteFile(dir + x);
    deleteFile(stage + "common\\mine.txt");
    for (const char* x : { "tex_overrides\\a", "tex_overrides\\b_override", "tex_overrides\\disabledpack", "tex_overrides", "stage\\common\\data\\effects", "stage\\common\\data", "stage\\common", "stage\\platform\\textures", "stage\\platform", "stage", "" })
        RemoveDirectoryW(widen(root + x).c_str());
    puts("game files: ok");
    return 0;
}
