#include "streaming/slot_type.h"
#include "core/cfx.h"
#include "core/logger.h"
#include "core/pattern.h"
#include "core/state.h"
#include <windows.h>

typedef void* (*ModuleByIndex_t)(void* moduleMgr, int idx);
typedef void* (*ModuleByExt_t)(void* moduleMgr, const char* ext);
static ModuleByIndex_t g_moduleAt = nullptr;
static ModuleByExt_t   g_moduleFor = nullptr;
static volatile LONG   g_known = 0;       // set last, on the beat thread

static const char* const kExts[] = { "ytd", "ydr", "ydd", "yft", "ybn", "ycd" };
constexpr int kExtCount = sizeof kExts / sizeof kExts[0];
static void* g_modules[kExtCount] = {};   // game main thread; the game makes them once and keeps them

void slotTypeLocate()
{
    // FiveM looks for these two by itself on first use and ends the process if one is missing, so
    // they are looked for here first (Cfx's Streaming.cpp).
    const short PAT_MODULE[] = { 0x45,0x33,0xC0,0x41,0xFF,0xC9,0x41,0x8B,0xC1,0xD1,0xF8,0x48 };
    const short PAT_BYEXT[]  = { 0x74,0x15,0x48,0x8D,0x50,0x01,0x48,0x8D };
    g_moduleAt  = (ModuleByIndex_t)cfxSymbol("gta-streaming-five.dll", "?GetStreamingModule@strStreamingModuleMgr@streaming@@QEAAPEAVstrStreamingModule@2@H@Z");
    g_moduleFor = (ModuleByExt_t)cfxSymbol("gta-streaming-five.dll", "?GetStreamingModule@strStreamingModuleMgr@streaming@@QEAAPEAVstrStreamingModule@2@PEBD@Z");
    if (g_moduleAt && g_moduleFor && scanModule(PAT_MODULE) && scanModule(PAT_BYEXT)) InterlockedExchange(&g_known, 1);
    else LOG_DEBUG(LogCategory::Audit, "File types cannot be told on this game build, so the panel and the log do not split by type");
}

bool slotTypeKnown() { return g_known != 0; }

// GetPtr of the file type, by Cfx's Streaming.h: number 8 in the list, and 14 from build 2802 on, as
// with FindSlot in streaming.cpp (2 and 8). It looks one pointer up and changes nothing.
typedef void* (*GetPtr_t)(void* module, uint32_t local);
const void* loadedObject(uint32_t slot)
{
    const int build = runningGameBuild();
    if (!g_known || !g_mgr || !build) return nullptr;
    __try {
        void* m = g_moduleAt((uint8_t*)g_mgr + 0x1B8, (int)slot);
        if (!m) return nullptr;
        const uint32_t base = *(uint32_t*)((uint8_t*)m + 8);
        if (slot < base) return nullptr;
        return ((GetPtr_t)(*(void***)m)[build >= 2802 ? 14 : 8])(m, slot - base);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}

const char* slotType(uint32_t slot)
{
    if (!g_known || !g_mgr) return "";
    __try {
        void* manager = (uint8_t*)g_mgr + 0x1B8;   // streaming::Manager::moduleMgr
        void* m = g_moduleAt(manager, (int)slot);
        if (!m) return "";
        for (int i = 0; i < kExtCount; ++i) {
            if (!g_modules[i]) g_modules[i] = g_moduleFor(manager, kExts[i]);
            if (g_modules[i] == m) return kExts[i];
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return "";
}
