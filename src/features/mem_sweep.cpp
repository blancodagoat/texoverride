#include "features/mem_sweep.h"
#include "features/server_list.h"
#include "core/logger.h"
#include "core/pattern.h"
#include "core/state.h"
#include "core/utils.h"
#include "streaming/budget.h"
#include "streaming/slot_type.h"
#include "streaming/streaming.h"
#include <windows.h>
#include <algorithm>
#include <mutex>
#include <thread>

// Reads only. The game's list has about a million slots, of which some ten thousand are loaded, so
// one count is spread over as many frames as it needs.

// The game's own "may this be deleted" check: it asks the file type as well, which knows about the
// objects in the world. The slot's flags alone only know about other files.
typedef bool (*IsReady_t)(void* mgr, uint32_t idx, int flags);
static IsReady_t g_isReady = nullptr;   // set on the beat thread before the claim, read long after

static MemTally  g_tally;               // game main thread only, like everything below
static MemUse    g_use;
static std::vector<ServerFile> g_server;   // the server's files of the running count
static uint32_t  g_at = 0;              // next slot of the running count, 0 = none running
static constexpr double kFrameMs = 0.15;

void memSweepLocate()
{
    // Same pattern as Cfx's _isReadyToDelete (gta-streaming-five, Streaming.cpp).
    const short PAT_READY[] = { 0x89,0x54,0x24,0x10,0x48,0x83,0xEC,0x28,0x48,0x8B,0x01,0x41,0x81,0xE0,0x0E,0xFF };
    g_isReady = (IsReady_t)scanModule(PAT_READY);
    if (!g_isReady) LOG_DEBUG(LogCategory::Audit, "X-ray panel: the game's in-use check was not found, so unused memory is not shown");
}

const MemUse& memUseNow() { return g_use; }

// No C++ objects in these two, so __try is legal.
static bool entryAt(uint32_t i, StrEntry* out)
{
    __try { *out = g_mgr->entries[i]; return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static Ready unusedNow(uint32_t i, uint32_t flags)
{
    if (!flagsLetGo(flags)) return Ready::No;
    // 0xF1 | 8 is what FiveM's own streaming memory window passes (StreamingDebug.cpp).
    __try { return g_isReady(g_mgr, i, 0xF1 | 8) ? Ready::Yes : Ready::No; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return Ready::Fault; }
}

static double clockMs()
{
    static LARGE_INTEGER freq{};
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    return t.QuadPart * 1000.0 / freq.QuadPart;
}

// True when the count is complete.
static bool sweep()
{
    const double t0 = clockMs();
    const uint32_t end = (uint32_t)g_mgr->numEntries;
    int loaded = 0;
    for (; g_at < end; ++g_at) {
        if ((g_at & 1023) == 0 && clockMs() - t0 > kFrameMs) return false;   // the rest next frame
        StrEntry e;
        if (!entryAt(g_at, &e) || (e.flags & 3) != 1) continue;
        uint64_t bytes = 0;
        slotMemoryCost(g_at, nullptr, &bytes);
        const char* ext = slotType(g_at);
        const MemKind kind = kindOf(ext);
        const uint64_t shape = kind == kMapProps || kind == kClothes || kind == kCars ? slotModelSize(g_at) : 0;
        g_tally.addShape(shape);
#ifdef TEXOVERRIDE_DEV
        const bool split = g_isReady && kind < kHeldKinds;   // empty files count here too
#else
        const bool split = false;
#endif
        if (bytes || shape || split) {
            const Ready ready = g_isReady ? unusedNow(g_at, e.flags) : Ready::No;
            const bool unused = ready == Ready::Yes;
            FileSource from;
            if (bytes || shape || unused) {      // the name is only needed for these
                char path[512];
                if (!rawFileName(e.handle, path, sizeof path)) path[0] = 0;
                from = sourceOf(e.handle, path, g_overrideDir);
            }
            if (split)
                g_tally.hold(kind, holdOf(e.flags, ready, from.owner), bytes, kind == kTextures ? slotModelSize(g_at) : shape);
            g_tally.add(from, bytes, unused, kind);
            if ((bytes || shape) && from.owner == Owner::Server && !from.file.empty()) {   // empty ones are only counted above
                ServerFile f;
                f.tex = texturesIn(*ext ? loadedObject(g_at) : nullptr, ext, bytes);
                f.resource = std::move(from.resource);
                f.file = std::move(from.file);
                f.kind = ext;
                f.bytes = bytes;
                f.shape = shape;
                f.used = !unused;
                g_server.push_back(std::move(f));
            }
        }
        if ((++loaded & 15) == 0 && clockMs() - t0 > kFrameMs) { ++g_at; return g_at >= end; }
    }
    return true;
}

// Sorting and writing thousands of lines takes longer than a frame may, so a thread does it. The
// list lives in there, and nothing of it is freed at exit while that thread may still run.
static void writeServerList(std::vector<ServerFile> count)
{
    static const std::string path = [] {
        const std::string self = modulePath(g_self);
        return self.substr(0, self.find_last_of("\\/") + 1) + "texoverride_server_files.csv";
    }();
    static bool said = false;
    if (!said) {
        said = true;
        LOG_INFO(LogCategory::Audit, "All server files seen in texture memory go into texoverride_server_files.csv, next to this log");
    }
    std::thread([](std::vector<ServerFile> files) {
        static std::mutex& lock = *new std::mutex;
        static ServerList& list = *new ServerList;
        try {
            std::lock_guard<std::mutex> one(lock);
            list.add(std::move(files));
            const std::string text = list.csv();
            FILE* f = openFile(path, "wb");      // null while a spreadsheet has it open: the next one gets it
            if (!f) return;
            fwrite(text.data(), 1, text.size(), f);
            fclose(f);
        }
        catch (...) {}
    }, std::move(count)).detach();
}

void memSweepTick(bool panelOpen)
{
    static MemClock clock;
    uint64_t used = 0, cap = 0;
    if (!g_mgr || !g_mgr->entries || g_mgr->numEntries <= 0 || g_mgr->numEntries > 10000000 || !poolNow(&used, &cap)) return;
    const ULONGLONG now = GetTickCount64();
    clock.watch(used, cap, panelOpen);
    if (!g_at) {
        if (!clock.countNow(now, used, cap, panelOpen)) return;
        g_tally = MemTally{};
        g_server.clear();
        g_at = 1;     // slot 0 is nobody's
    }
    if (!sweep()) return;
    g_at = 0;
    g_use = g_tally.finish();
    g_use.knowsUnused = g_isReady != nullptr;
    g_use.knowsKinds = slotTypeKnown();
    static bool said = false;
    if (g_use.server && !g_use.named && !said) {
        said = true;
        LOG_WARN(LogCategory::Audit, "X-ray panel: FiveM's names for server files could not be read, so your own files count as the server's here");
    }
    if (!clock.counted(now)) return;
    LOG_INFO(LogCategory::Audit, "%s", memLine(g_use, used).c_str());
#ifdef TEXOVERRIDE_DEV
    if (g_use.knowsUnused && g_use.knowsKinds) LOG_DEV(LogCategory::Audit, "%s", memHoldLine(g_use).c_str());
#endif
    if (!g_server.empty()) writeServerList(std::move(g_server));
    g_server.clear();
}
