#include "streaming/game_files.h"
#include "core/cfx.h"
#include "core/logger.h"
#include "core/state.h"
#include "core/utils.h"
#include "streaming/gate.h"
#include "streaming/rsc.h"
#include <windows.h>
#include <cstdio>
#include <cstring>

// Only files that change how the game looks. Handling, population, trains, collision materials and
// the rest are game rules, and FiveM itself refuses some of them; they stay out.
static const char* const kPlaces[] = {
    "common/data/visualsettings.dat",
    "common/data/ui/hudcolor.dat",
    "common/data/levels/gta5/distantlights.dat",
    "common/data/levels/gta5/distantlights_hd.dat",
    "common/data/levels/gta5/vfx.dat",
    "common/data/effects/bloodfx.dat",
    "common/data/effects/decals.dat",
    "common/data/effects/decals_cs.dat",
    "common/data/effects/entityfx.dat",
    "common/data/effects/explosionfx.dat",
    "common/data/effects/firefx.dat",
    "common/data/effects/liquidfx.dat",
    "common/data/effects/materialfx.dat",
    "common/data/effects/ptxclipregions.dat",
    "common/data/effects/scriptfx.dat",
    "common/data/effects/weaponfx.dat",
    "common/data/effects/wheelfx.dat",
    "platform/textures/skydome.ytd",
    "platform/textures/graphics.ytd",
    "platform/textures/graphics_pc.ytd",
    "platform/textures/water.ytd",
    "platform/textures/fxweather.ytd",
    "platform/textures/fxdecal.ytd",
    "platform/textures/breakableglass.ytd",
    "platform/textures/mapdetail.ytd",
    "platform/textures/plantsmgr.ytd",
    "platform/textures/plantsmgr1.ytd",
    "platform/textures/plantsmgr2.ytd",
    "platform/textures/plantsmgrproc.ytd",
};

static const char* nameOf(const char* place) { return strrchr(place, '/') + 1; }

const char* gameFilePlace(const std::string& name)
{
    for (const char* p : kPlaces) if (name == nameOf(p)) return p;
    return nullptr;
}

std::vector<GameFile> findGameFiles()
{
    std::vector<GameFile> out;
    walkTree(g_overrideDir, "", [&](const WalkItem& it) {
        if (it.dir) return !isDisabledFolder(it.name);
        const std::string name = lower(it.name);
        const char* place = gameFilePlace(name);
        if (!place) {
            if (hasExt(name, ".dat"))
                LOG_WARN(LogCategory::Scan, "SKIP %s - only .dat files that change how the game looks are loaded, such as visualsettings.dat", fwd(it.childRel).c_str());
            return false;
        }
        GameFile f{ place, g_overrideDir + it.childRel, isOverridePath(lower(fwd(it.childRel))) };
        for (GameFile& held : out) {
            if (held.place != f.place) continue;
            const bool wins = f.prio && !held.prio;
            if (hasExt(name, ".dat"))                      // the scan already says it for a .ytd
                LOG_WARN(LogCategory::Scan, "DUPLICATE %s - using %s", name.c_str(), rel(fwd(wins ? f.full : held.full).c_str()));
            if (wins) held = f;
            return false;
        }
        out.push_back(f);
        return false;
    });
    return out;
}

static bool fileInfo(const std::string& path, uint64_t* size, uint64_t* time)
{
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(widen(path).c_str(), GetFileExInfoStandard, &d)) return false;
    *size = ((uint64_t)d.nFileSizeHigh << 32) | d.nFileSizeLow;
    *time = ((uint64_t)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
    return true;
}

// The game reads these with no check of its own, so a file that is plainly not what its name says
// is left out here.
static const char* whatIsWrong(const GameFile& f)
{
    uint64_t size = 0, time = 0;
    if (!fileInfo(f.full, &size, &time)) return "cannot be read";
    if (!size) return "the file is empty";
    if (hasExt(f.place, ".ytd")) return fileCost(f.full).rsc ? nullptr : "not a texture file the game can read";
    if (size > (1u << 20)) return "too big for a .dat file";
    char head[512];
    FILE* h = openFile(f.full, "rb");
    if (!h) return "cannot be read";
    const size_t n = fread(head, 1, sizeof head, h);
    fclose(h);
    return memchr(head, 0, n) ? "not a text file" : nullptr;
}

static std::string stagedPath(const std::string& stage, const std::string& place)
{
    std::string p = stage + place;
    for (char& c : p) if (c == '/') c = '\\';
    return p;
}

Staged stageGameFiles(const std::string& stage, const std::vector<GameFile>& files)
{
    // Only names this plugin puts there, never the whole folder.
    for (const char* p : kPlaces) deleteFile(stagedPath(stage, p));
    Staged n;
    for (const GameFile& f : files) {
        const char* name = nameOf(f.place.c_str());
        if (const char* wrong = whatIsWrong(f)) {
            LOG_WARN(LogCategory::Scan, "SKIP %s - %s", name, wrong);
            continue;
        }
        const std::string to = stagedPath(stage, f.place);
        for (size_t i = stage.size() - 1; i < to.size(); ++i)
            if (to[i] == '\\') CreateDirectoryW(widen(to.substr(0, i)).c_str(), nullptr);
        if (!CopyFileW(widen(f.full).c_str(), widen(to).c_str(), FALSE)) {
            LOG_WARN(LogCategory::Scan, "SKIP %s - could not be copied (error %lu)", name, GetLastError());
            continue;
        }
        SetFileAttributesW(widen(to).c_str(), FILE_ATTRIBUTE_NORMAL);   // a read only copy could not be replaced next time
        ++(f.place[0] == 'c' ? n.common : n.platform);
        LOG_INFO(LogCategory::Scan, "GAME FILE %s - your copy is used from %s", name, rel(fwd(f.full).c_str()));
    }
    return n;
}

bool gameFilesMayLoad(const std::string& marker, const std::vector<GameFile>& files)
{
    std::string id;
    for (const GameFile& f : files) {
        uint64_t size = 0, time = 0;
        fileInfo(f.full, &size, &time);
        id += f.place + ":" + std::to_string(size) + ":" + std::to_string(time) + ";";
    }
    const std::string sum = std::to_string(joaat(id.c_str(), id.size()));
    int starts = 0;
    if (FILE* h = openFile(marker, "rb")) {
        char was[32] = ""; int n = 0;
        if (fscanf_s(h, "%31s %d", was, (unsigned)sizeof was, &n) == 2 && sum == was) starts = n;
        fclose(h);
    }
    if (starts >= 3) return false;
    if (FILE* h = openFile(marker, "wb")) { fprintf(h, "%s %d\n", sum.c_str(), starts + 1); fclose(h); }
    return true;
}

// rage::fiDeviceRelative: 280 bytes in FiveM's header. More than that, zeroed, and never freed: the
// game keeps the pointer for the rest of the process.
using Ctor_t = void* (*)(void*);
using SetPath_t = void (*)(void*, const char*, void*, bool);
using Mount_t = void (*)(void*, const char*);
static Ctor_t s_ctor; static SetPath_t s_setPath; static Mount_t s_mount;

static void mountAt(const std::string& folder, const char* point)
{
    void* dev = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, 1024);
    if (!dev) return;
    s_ctor(dev);
    s_setPath(dev, folder.c_str(), nullptr, true);
    s_mount(dev, point);
}

static std::string markerPath() { return std::string(g_overrideDir) + "_gamefiles.txt"; }
static volatile LONG s_waiting = 0;

static void mountGameFiles()
{
    std::string stage(g_overrideDir);                      // ...\plugins\tex_overrides\ -> beside it
    stage.erase(stage.find_last_of('\\', stage.size() - 2) + 1);
    stage += "texoverride_game_files\\";
    std::vector<GameFile> files = findGameFiles();
    if (files.empty()) { stageGameFiles(stage, files); deleteFile(markerPath()); return; }
    if (stage.size() > 200) {                              // the game keeps the path in 256 bytes
        LOG_WARN(LogCategory::Scan, "SKIP %zu sky, graphics or .dat file(s) - the FiveM folder path is too long for the game", files.size());
        return;
    }
    if (!gameFilesMayLoad(markerPath(), files)) {
        LOG_WARN(LogCategory::Scan, "CRASH SAVER: the game did not finish loading three times in a row with your sky, graphics or .dat files, so they are left out. Change them, or delete _gamefiles.txt in tex_overrides, to try again");
        return;
    }
    const Staged n = stageGameFiles(stage, files);
    // The crc names are the same files; the game reads visualsettings.dat through that one.
    if (n.common) { mountAt(stage + "common/", "common:/"); mountAt(stage + "common/", "commoncrc:/"); }
    if (n.platform) { mountAt(stage + "platform/", "platform:/"); mountAt(stage + "platform/", "platformcrc:/"); }
    if (n.common + n.platform) InterlockedExchange(&s_waiting, 1);
    else deleteFile(markerPath());
}

void connectGameFiles()
{
    const char* dll = "rage-device-five.dll";
    s_ctor = (Ctor_t)cfxSymbol(dll, "??0fiDeviceRelative@rage@@QEAA@XZ");
    s_setPath = (SetPath_t)cfxSymbol(dll, "?SetPath@fiDeviceRelative@rage@@QEAAXPEBDPEAVfiDevice@2@_N@Z");
    s_mount = (Mount_t)cfxSymbol(dll, "?Mount@fiDeviceRelative@rage@@QEAAXPEBD@Z");
    void* ev = cfxSymbol(dll, "?OnInitialMount@fiDevice@rage@@2V?$fwEvent@$$V@@A");
    if (!s_ctor || !s_setPath || !s_mount || !ev) {
        LOG_WARN(LogCategory::Core, "FiveM changed how files are mounted; sky, graphics and .dat files are not loaded");
        return;
    }
    // Last in line: whoever mounts last is asked first, so your file also beats a mods package.
    cfxConnectLast(ev, [] {
        try { mountGameFiles(); }
        catch (...) { LOG_ERROR(LogCategory::Core, "Out of memory while loading sky, graphics or .dat files"); }
        return true;
    });
}

void gameFilesLoaded()
{
    if (InterlockedExchange(&s_waiting, 0)) deleteFile(markerPath());
}
