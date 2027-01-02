#include "streaming/cleanup.h"
#include "streaming/cleaner.h"
#include "streaming/budget.h"
#include "streaming/limits_watch.h"
#include "streaming/slot_type.h"
#include "streaming/streaming.h"
#include "core/cfx.h"
#include "core/logger.h"
#include "core/pattern.h"
#include "core/settings.h"
#include "core/state.h"
#include "features/mem_use.h"
#include <windows.h>
#include <algorithm>
#include <string>
#include <unordered_map>

// Everything that asks or changes something here is FiveM's own exported wrapper around the
// game's function (gta-streaming-five, Streaming.h). FiveM finds those functions by pattern on
// first use and ends the process if one is missing, so the same patterns are looked for first
// and nothing is called unless they are all there.
typedef void* (*GetManager_t)();
typedef bool  (*IsReady_t)(void* mgr, uint32_t idx, int flags);
typedef bool  (*Remove_t)(void* mgr, uint32_t idx);
typedef void* (*ModuleByExt_t)(void* moduleMgr, const char* ext);
static GetManager_t    g_manager = nullptr;
static IsReady_t       g_isReady = nullptr;
static Remove_t        g_remove = nullptr;
static ModuleByIndex_t g_moduleAt = nullptr;
static ModuleByExt_t   g_moduleFor = nullptr;
static volatile LONG   g_located = 0;      // set last, on the beat thread
static Cleaner         g_cleaner;          // game thread only, like everything below it
static double          g_worstMs = 0;

static const uint8_t* called(const uint8_t* call) { return call && *call == 0xE8 ? call + 5 + *(const int32_t*)(call + 1) : nullptr; }

// What the game lets go of on the card first goes into a list, and the list is only emptied when it is
// full (16,384 entries) or when somebody asks for it. Until then the memory stays taken: on 2026-12-31
// 685 MB of dropped textures gave back nothing for a minute, then 0.56 GB at once. FiveM exports both
// the list and the call that empties it, and uses that call itself for its own windows (GtaNui.cpp).
typedef void* (*CacheGet_t)();
typedef void  (*CacheFlush_t)(void*);
static CacheGet_t    g_cacheGet = nullptr;
static CacheFlush_t  g_cacheFlush = nullptr;    // set only if the list looks the way it should
constexpr size_t     kWaiting = 0x20050;        // how many are in it (build 3889; the code is checked for it)
static uint32_t      g_flushes = 0;
static double        g_flushWorst = 0;
static const short PAT_CACHE[] = { 0x48,0x85,0xFF,0x74,0x0B,0x48,0x8B,0xD7,0x48,0x8B,0xC8,0xE8,-1,-1,-1,-1,0x48,0x83,0x63,0x28,0x00 };

static void locateList()
{
    const uint8_t* site = scanModule(PAT_CACHE);
    const short PAT_FLUSH[] = { 0x8B,0x45,0x07,0x4C,0x8B,0x17,0x44,0x8B,0x4D,0xFB };
    const uint8_t* add = site ? called(site + 11) : nullptr;
    bool known = false;
    for (size_t i = 0; add && i < 0x80 && !known; ++i) known = !memcmp(add + i, "\x8B\x83\x50\x00\x02\x00\x83\xC0\x10\x3D\x00\x40\x00\x00", 14);
    g_cacheGet = (CacheGet_t)cfxSymbol("rage-graphics-five.dll", "?GetInstance@grcResourceCache@rage@@SAPEAV12@XZ");
    const auto flush = (CacheFlush_t)cfxSymbol("rage-graphics-five.dll", "?FlushQueue@grcResourceCache@rage@@QEAAXXZ");
    if (known && g_cacheGet && flush && scanModule(PAT_FLUSH)) g_cacheFlush = flush;
    else LOG_INFO(LogCategory::Audit, "Texture cleanup: the game's list of freed memory was not found, so memory can come back late");
}

int cleanupWaiting()
{
    if (!g_located || !g_cacheFlush) return -1;
    __try { void* c = g_cacheGet(); return c ? *(int*)((uint8_t*)c + kWaiting) : -1; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}

// The game stops itself with ERR_STR_INFO_2 when this list is full (read from the crash of 2027-01-01 and
// counted in the session after it). Loaded files and a second list share its places. How many there are is
// counted once, from the row of free ones, and only believed if the game's own three counts add up.
static int g_places = 0;             // 0 = not looked yet, -1 = the list does not look the way it should
static int placesLeft()
{
    if (!g_located || g_places < 0) return -1;
    __try {
        const uint8_t* mgr = (const uint8_t*)g_manager();
        if (!mgr) return -1;
        const uint32_t taken = *(const uint32_t*)(mgr + 0xC0);
        if (!g_places) {
            if (!taken) return -1;            // nothing loaded yet
            uint32_t n = 0;
            for (const uint8_t* p = *(const uint8_t* const*)(mgr + 0xC8); p && n < 70000; ++n) p = *(const uint8_t* const*)p;
            const bool fits = taken == *(const uint32_t*)(mgr + 0x108) + *(const uint16_t*)(mgr + 0x11A);
            static int tries = 0;             // a file being loaded right now can put the counts off by one
            if (fits && n + taken >= 16384 && n + taken <= 65536) g_places = (int)(n + taken);
            else if (++tries >= 100) g_places = -1;
        }
        return g_places > 0 && taken <= (uint32_t)g_places ? g_places - (int)taken : -1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_places = -1; return -1; }
}

#ifdef TEXOVERRIDE_DEV
// Loaded files also need ordinary memory, from a heap of their own. FiveM makes it 2 GB (1 GB on a PC
// with under 12 GB). When it is full nothing more loads, however much the card has left. The order of its
// functions is in FiveM's sysAllocator.h: 11 and 12, and 6 further from build 2802 on (XBRVirtual.h).
static GetManager_t g_heap = nullptr;
static bool streamingHeap(uint64_t* used, uint64_t* left)
{
    static int wrong = 0;
    const int build = runningGameBuild();
    if (!g_located || !g_heap || !build || wrong >= 20) return false;
    __try {
        void* heap = g_heap();
        if (!heap) return false;
        void** table = *(void***)heap;
        const int at = build >= 2802 ? 17 : 11;
        *used = ((uint64_t(*)(void*, int))table[at])(heap, -1);
        *left = ((uint64_t(*)(void*))table[at + 1])(heap);
        // Together they have to be about the size FiveM gives it, or these are not the right functions.
        const uint64_t all = *used + *left;
        if (*left < (1ull << 32) && all >= (700ull << 20) && all <= (2200ull << 20)) return true;
        ++wrong;
        LOG_DEV(LogCategory::Audit, "file heap does not add up: %llu used, %llu left", (unsigned long long)*used, (unsigned long long)*left);
        return false;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { wrong = 20; return false; }
}

#endif

void cleanupLocate()
{
    if (!g_set.cleanup) return;
    if (g_set.cleanupMax) {   // before g_located, so the game thread has not touched the cleaner yet
        g_cleaner.hard = true;
        // 0.60 and 0.50 at first. This server never goes under that, so it worked all the time and let go of
        // what was needed again: 1,490 of 2,018 files were back within a minute (2027-01-01).
        g_cleaner.start = 0.85;
        g_cleaner.stop = 0.78;
    }
    LOG_INFO(LogCategory::Audit, "Texture cleanup: on. Unused %s are let go a few at a time when texture memory is %.0f%% full",
             g_set.cleanupMax ? "textures, map models and cars" : "textures", g_cleaner.start * 100);
    const short PAT_READY[] = { 0x89,0x54,0x24,0x10,0x48,0x83,0xEC,0x28,0x48,0x8B,0x01,0x41,0x81,0xE0,0x0E,0xFF };
    const short PAT_REMOVE[] = { 0x45,0x33,0xC0,0x03,0xD7,0xE8,-1,-1,-1,-1,0x48,0x8B,0x03,0x48,0x8B,0xCB };
    const short PAT_MODULE[] = { 0x45,0x33,0xC0,0x41,0xFF,0xC9,0x41,0x8B,0xC1,0xD1,0xF8,0x48 };
    const short PAT_BYEXT[] = { 0x74,0x15,0x48,0x8D,0x50,0x01,0x48,0x8D };
    const uint8_t* ready = scanModule(PAT_READY);
    const uint8_t* rem   = scanModule(PAT_REMOVE);
    const char* dll = "gta-streaming-five.dll";
    g_manager   = (GetManager_t)cfxSymbol(dll, "?GetInstance@Manager@streaming@@SAPEAV12@XZ");
    g_isReady   = (IsReady_t)cfxSymbol(dll, "?IsObjectReadyToDelete@Manager@streaming@@QEAA_NIH@Z");
    g_remove    = (Remove_t)cfxSymbol(dll, "?ReleaseObject@Manager@streaming@@QEAA_NI@Z");
    g_moduleAt  = (ModuleByIndex_t)cfxSymbol(dll, "?GetStreamingModule@strStreamingModuleMgr@streaming@@QEAAPEAVstrStreamingModule@2@H@Z");
    g_moduleFor = (ModuleByExt_t)cfxSymbol(dll, "?GetStreamingModule@strStreamingModuleMgr@streaming@@QEAAPEAVstrStreamingModule@2@PEBD@Z");
    if (!ready || !rem || !scanModule(PAT_MODULE) || !scanModule(PAT_BYEXT) || !g_manager || !g_isReady || !g_remove || !g_moduleAt || !g_moduleFor) {
        LOG_WARN(LogCategory::Audit, "Texture cleanup: this game build or FiveM does not allow counting or dropping single textures, so nothing is cleaned up");
        return;
    }
    if (!asksTheModule(ready, 0x120)) {
        LOG_WARN(LogCategory::Audit, "Texture cleanup: the game's own in-use check does not look the way it should, so single textures are never dropped, so nothing is cleaned up");
        return;
    }
    if (!slotTypeKnown() || !runningGameBuild()) {   // loadedObject needs both; the first is looked for just before this one (core.cpp)
        LOG_WARN(LogCategory::Audit, "Texture cleanup: off for this game build, because it cannot be told what is loaded in a slot");
        return;
    }
#ifdef TEXOVERRIDE_DEV
    g_heap = (GetManager_t)cfxSymbol(dll, "?GetInstance@strStreamingAllocator@rage@@SAPEAV12@XZ");
    limitsLocate();
#endif
    if (g_cleaner.hard) locateList();
    InterlockedExchange(&g_located, 1);
}

// Reads only, on memory the game is changing. No C++ objects in these frames, so __try is legal.
static bool readySafe(void* mgr, uint32_t i)
{
    // 0xF1 | 8 is what FiveM's own streaming memory window passes (StreamingDebug.cpp).
    __try { return g_isReady(mgr, i, 0xF1 | 8); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// Slots are numbered per file type, one block each, so every type is one unbroken range.
static bool rangeOf(void* mgr, const char* ext, uint32_t total, uint32_t* first, uint32_t* end)
{
    __try {
        void* modules = (uint8_t*)mgr + 0x1B8;   // streaming::Manager::moduleMgr
        void* type = g_moduleFor(modules, ext);
        if (!type) return false;
        const uint32_t base = *(uint32_t*)((uint8_t*)type + 8);
        return typeRange(g_moduleAt, modules, type, base, total, first, end);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// What is cleaned, in the order of Cleaner's kinds. .ydd is left out on purpose: clothes are in there,
// and nobody could show yet that the game counts every ped that wears one. Everything else (map
// placement, collisions, animations) holds next to no graphics memory.
static const char* const kCleaned[] = { "ytd", "ydr", "yft" };
constexpr int kCleanedCount = sizeof kCleaned / sizeof kCleaned[0];
static_assert(kCleanedCount <= Cleaner::kKinds, "every type needs its own proof");

struct RealGame : CleanGame {
    void* mgr = nullptr;
    // The cleaner sees one row of numbers; here the types lie one after the other in it.
    struct Range { uint32_t from = 0, slot = 0, n = 0; } range[kCleanedCount];
    uint32_t a = 0, b = 0;
    LARGE_INTEGER freq{};
    RealGame() { QueryPerformanceFrequency(&freq); }
    uint32_t first() override
    {
        a = b = 0;
        if (!g_located || !mgr) return 0;
        for (int k = 0; k < (g_cleaner.hard ? kCleanedCount : 1); ++k) {
            uint32_t from = 0, to = 0;
            if (!rangeOf(mgr, kCleaned[k], (uint32_t)g_mgr->numEntries, &from, &to)) {
                if (!k) return 0;
                from = to = 0;
            }
            if (!k) a = b = from;
            range[k] = { b, from, to - from };
            b += to - from;
        }
#ifdef TEXOVERRIDE_DEV
        if (b && (a != namesA || b != namesB)) { namesA = a; namesB = b; names.clear(); }   // the cleaner forgets its drops then too
#endif
        return a;
    }
    uint32_t end() override { return b; }
    int kind(uint32_t i) override
    {
        for (int k = kCleanedCount - 1; k > 0; --k) if (range[k].n && i >= range[k].from) return k;
        return 0;
    }
    uint32_t slot(uint32_t i) { const Range& r = range[kind(i)]; return r.slot + (i - r.from); }
    uint32_t flags(uint32_t i) override { i = slot(i); return i < (uint32_t)g_mgr->numEntries ? g_mgr->entries[i].flags : 0; }
    bool ready(uint32_t i) override { return readySafe(mgr, slot(i)); }
    uint64_t bytes(uint32_t i) override
    {
        const uint32_t s = slot(i);
        uint64_t p = 0;
        slotMemoryCost(s, nullptr, &p);
        return kind(i) ? p + slotModelSize(s) : p;     // the shape of a model is on the card as well
    }
    uint32_t handle(uint32_t i) override { i = slot(i); return i < (uint32_t)g_mgr->numEntries ? g_mgr->entries[i].handle : 0; }
    uint64_t object(uint32_t i) override { return (uint64_t)loadedObject(slot(i)); }
    // The player can save over one of these at any time, and until live reload has told the game its
    // new size, loading it again would read it short.
    bool ours(uint32_t i) override
    {
        const uint32_t h = handle(i);
        char path[512];
        if (!rawFileName(h, path, sizeof path)) path[0] = 0;
        return sourceOf(h, path, g_overrideDir).owner == Owner::Yours;
    }
    // No SEH here, on purpose: this changes the game's lists, and a fault swallowed half way
    // through comes back minutes later looking like somebody else's crash.
    bool drop(uint32_t i) override
    {
#ifdef TEXOVERRIDE_DEV
        // Written before the call, so that after a crash the log ends with the file it happened on.
        char path[512];
        const uint32_t h = handle(i);
        if (!rawFileName(h, path, sizeof path)) strcpy_s(path, "game file");
        LOG_DEV(LogCategory::Audit, "Texture cleanup: dropping %s slot %u, handle %08X, %.2f MB, %s", kCleaned[kind(i)], slot(i), h, bytes(i) / 1048576.0, path);
        names[i] = path;
#endif
        g_remove(mgr, slot(i));
        const bool gone = (flags(i) & 3) == 0;
#ifdef TEXOVERRIDE_DEV
        if (!gone) names.erase(i);
#endif
        return gone;
    }
#ifdef TEXOVERRIDE_DEV
    // The name as it was at the drop: the slot can belong to another file by now.
    std::unordered_map<uint32_t, std::string> names;
    uint32_t namesA = 0, namesB = 0;
    void note(uint32_t i, uint32_t parked, uint64_t size, int back) override
    {
        char when[32] = "never";
        if (back >= 0) sprintf_s(when, "after %d s", back);
        const auto it = names.find(i);
        LOG_DEV(LogCategory::Audit, "Texture cleanup: %s slot %u, unused for %u s, %.2f MB, came back %s, %s", kCleaned[kind(i)], slot(i), parked, size / 1048576.0, when,
                it != names.end() ? it->second.c_str() : "name not known");
        if (it != names.end()) names.erase(it);
    }
#endif
    double clockMs() override { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart * 1000.0 / freq.QuadPart; }
};


static const char* statusText()
{
    if (g_cleaner.state == Cleaner::GaveUp) return "cleanup stopped";
    if (g_cleaner.state != Cleaner::Watching) return "cleaning";
    return "cleanup ready";
}

void cleanupTick()
{
    if (!g_set.cleanup || !g_located || !g_mgr || !g_mgr->entries || g_mgr->numEntries <= 0 || g_mgr->numEntries > 10000000) return;
    static RealGame game;
    game.mgr = g_manager();
    uint64_t used = 0, cap = 0;
    if (!game.mgr || !poolNow(&used, &cap)) return;       // no world yet
    const Cleaner::State was = g_cleaner.state;
    const bool wasProven = g_cleaner.proven, wasDistrust = g_cleaner.distrust;
    const ULONGLONG now = GetTickCount64();
    const double t0 = game.clockMs();
    const int left = g_cleaner.hard ? placesLeft() : -1;
    g_cleaner.tick(game, now, used, cap, g_set.cleanup, left);
    static bool saidPlaces = false;
    if (!saidPlaces && g_places) {
        saidPlaces = true;
        if (g_places > 0) LOG_INFO(LogCategory::Audit, "Texture cleanup: the game has room for %d files at once; cleaning also starts when fewer than %d places are left", g_places, Cleaner::kFewLeft);
        else LOG_INFO(LogCategory::Audit, "Texture cleanup: how many files the game still has room for cannot be told on this build, so only memory is watched");
    }
    g_worstMs = (std::max)(g_worstMs, game.clockMs() - t0);
#ifdef TEXOVERRIDE_DEV
    static ULONGLONG nextLimits = 0;
    if (now >= nextLimits) {
        nextLimits = now + 1000;
        LimitsNow n;
        n.manager = (const uint8_t*)game.mgr;
        n.places = g_places; n.left = placesLeft();
        n.card = used; n.cardMost = cap;
        n.freed = cleanupWaiting(); n.ours = g_cleaner.cleanedCount;
        n.heapKnown = streamingHeap(&n.heapUsed, &n.heapLeft);
        limitsSecond(n);
    }
    limitsFrame(game.mgr, rangeOf);
#endif

    // Once a second at most, and only with memory getting tight, so each time it is a small bite.
    static ULONGLONG nextFlush = 0;
    if (g_cleaner.hard && now >= nextFlush && used >= (uint64_t)(cap * 0.85)) {
        nextFlush = now + 1000;
        if (cleanupWaiting() >= 32) {
            const double f0 = game.clockMs();
            g_cacheFlush(g_cacheGet());           // no SEH, for the same reason as in drop()
            g_flushWorst = (std::max)(g_flushWorst, game.clockMs() - f0);
            ++g_flushes;
        }
    }

    const Cleaner& c = g_cleaner;
    const double MB = 1048576.0;
    if (c.proven && !wasProven)
        LOG_INFO(LogCategory::Audit, "Texture cleanup: the game's in-use check agrees with its own counts, so it can be relied on");
    if (c.distrust && !wasDistrust)
        LOG_WARN(LogCategory::Audit, "Texture cleanup: the game called a texture unused while another file depended on it; no single texture will be dropped this session");
    static bool saidKind[kCleanedCount] = {};
    for (int k = 1; k < kCleanedCount; ++k) {
        if (saidKind[k] || (!c.kindProven[k] && !c.kindBad[k])) continue;
        saidKind[k] = true;
        LOG_INFO(LogCategory::Audit, "Texture cleanup: .%s files %s", kCleaned[k], c.kindBad[k] ? "are left alone, the game's in-use check cannot be relied on for them" : "can be let go as well, the game's in-use check knows who holds them");
    }
    static bool saidBlind = false;
    if (c.blind && !saidBlind) {
        saidBlind = true;
        LOG_WARN(LogCategory::Audit, "Texture cleanup: it cannot be told what is loaded in the unused slots, so nothing is dropped as long as that lasts");
    }
    if (c.state != was) {
        if (c.state == Cleaner::Working)
            LOG_INFO(LogCategory::Audit, "Texture cleanup: memory is %.0f%% full, %.0f MB of it unused, room for %d more files%s; letting go of it a few files at a time", used * 100.0 / cap, c.parkedBytes / MB, left, c.crowded ? " (few)" : "");
        else if (was == Cleaner::Settling)
            LOG_INFO(LogCategory::Audit, "Texture cleanup: let go of %.0f MB, texture memory went down by %.0f MB (round %u, %u dropped so far, %u came back within a minute, %u the game kept, slowest frame %.2f ms), %.0f MB loaded again within a minute, %.0f MB within ten, of %.0f MB let go so far. Files wait %u s now",
                     c.roundBytes / MB, c.roundFreed / MB, c.rounds, c.cleanedCount, c.cameBack, c.refused, g_worstMs,
                     c.backBytes / MB, (c.backBytes + c.lateBytes) / MB, c.cleanedBytes / MB, c.waitFor(0));
    }
    static ULONGLONG nextSay = 0;
    if (now >= nextSay && c.sweeps) {
        nextSay = now + 60000;
        LOG_DEBUG(LogCategory::Audit, "Texture cleanup: %u %s loaded (%.0f MB), %u unused (%.0f MB), slowest frame %.2f ms, let go so far: %u map models (%.0f MB), %u cars (%.0f MB), %s",
                  c.loadedCount, c.hard ? "files" : "textures", c.loadedBytes / MB, c.parkedCount, c.parkedBytes / MB, g_worstMs,
                  c.kindDropped[1], c.kindBytes[1] / MB, c.kindDropped[2], c.kindBytes[2] / MB, statusText());
        g_worstMs = 0;
        if (g_cacheFlush) {
            LOG_DEBUG(LogCategory::Audit, "Texture cleanup: the game's list of freed memory was emptied %u times so far, slowest %.2f ms, %d waiting", g_flushes, g_flushWorst, cleanupWaiting());
            g_flushWorst = 0;
        }
    }
}
