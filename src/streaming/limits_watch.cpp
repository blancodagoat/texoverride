#include "streaming/limits_watch.h"
#ifdef TEXOVERRIDE_DEV
#include "streaming/streaming.h"
#include "core/logger.h"
#include "core/pattern.h"
#include "core/state.h"
#include <windows.h>
#include <algorithm>
#include <string>
#include <vector>

// Every model the game knows takes one of 65,535 places (16 bit, cannot be more). FiveM logs once per
// session that they ran out, "Archetype registration failed (FreeCount=0)": what is defined after that
// is never made, and nothing tries again. Layout from FiveM's EntitySystem.cpp (atPoolBase).
struct DefPool { const uint8_t* items; uint64_t size, free, itemSize; };
static const DefPool* g_defs = nullptr;

// How often a pattern is in the game's code, and the first few places.
static int findAll(const short* pat, size_t len, const uint8_t** out, int most)
{
    const uint8_t* mod = (const uint8_t*)GetModuleHandleA(nullptr);
    const auto nt = (const IMAGE_NT_HEADERS*)(mod + ((const IMAGE_DOS_HEADER*)mod)->e_lfanew);
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    int n = 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const uint8_t* b = mod + sec->VirtualAddress;
        for (size_t j = 0, sz = sec->Misc.VirtualSize; j + len <= sz; ++j) {
            size_t k = 0;
            while (k < len && (pat[k] < 0 || b[j + k] == (uint8_t)pat[k])) ++k;
            if (k == len) { if (n < most) out[n] = b + j; ++n; }
        }
    }
    return n;
}

// The game's code is only readable while it runs, so a few places are written down as hex.
static void showBytes(const char* name, const uint8_t* p, size_t n)
{
    const uint8_t* game = (const uint8_t*)GetModuleHandleA(nullptr);
    for (size_t at = 0; at < n; at += 64) {
        uint8_t raw[64]; SIZE_T got = 0;
        if (!ReadProcessMemory(GetCurrentProcess(), p + at, raw, sizeof raw, &got) || got != sizeof raw) return;
        char hex[129];
        for (int i = 0; i < 64; ++i) sprintf_s(hex + i * 2, 3, "%02X", raw[i]);
        LOG_DEV(LogCategory::Audit, "code %s game+%llX %s", name, (unsigned long long)(p + at - game), hex);
    }
}

static bool readFloat(const uint8_t* p, float* f)
{
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), p, f, sizeof *f, &got) && got == sizeof *f;
}

void limitsLocate()
{
    const uint8_t* at[8] = {};
    const short PAT_DEFS[] = { 0x48,0x8D,0x0D,-1,-1,-1,-1,0x45,0x33,0xC0,0xE8,-1,-1,-1,-1,0x0F,0xB7,0x1D };
    int n = findAll(PAT_DEFS, _countof(PAT_DEFS), at, 8);
    if (n == 1) g_defs = (const DefPool*)ripTarget((uint8_t*)at[0] + 3);
    LOG_DEV(LogCategory::Audit, "model definitions: %s (%d place(s) in the game's code)", g_defs ? "found" : "not found", n);

    // Where the game looks up the size of its file list (the name MaxLoadedInfo, as a number).
    const short PAT_SIZE[] = { 0xE0,0x7B,0xE3,0xF2 };
    n = findAll(PAT_SIZE, _countof(PAT_SIZE), at, 8);
    LOG_DEV(LogCategory::Audit, "the name of the file list's size is %d time(s) in the game's code", n);
    for (int i = 0; i < (std::min)(n, 8); ++i) showBytes("list-size", at[i] - 256, 512);
    if (runningGameBuild() == 3889) {
        const uint8_t* game = (const uint8_t*)GetModuleHandleA(nullptr);
        showBytes("list-hash-take", game + 0x168809C, 512);
        showBytes("list-remove", game + 0x169EF24, 512);
        showBytes("list-start-load", game + 0x168AF68, 512);
        showBytes("list-drop", game + 0x169EC88, 512);
    }

    // The extra 500 units of map that the distance setting adds (Cfx pull request 3958). Only looked at.
    const short PAT_RANGE[] = { 0xF3,0x0F,0x10,0x3D,-1,-1,-1,-1,0x48,0x8D,0x55,-1,0x48,0x8D,0x0D };
    n = findAll(PAT_RANGE, _countof(PAT_RANGE), at, 8);
    float value = -1;
    if (n >= 1 && !readFloat(ripTarget((uint8_t*)at[0] + 4), &value)) value = -1;
    LOG_DEV(LogCategory::Audit, "map range: %d place(s), the first one reads %.1f", n, value);
    if (n >= 1) showBytes("map-range", at[0] - 32, 64);
}

static bool defsNow(uint32_t* size, uint32_t* free)
{
    if (!g_defs) return false;
    __try {
        const uint64_t s = g_defs->size, f = g_defs->free;
        if (!g_defs->items || s < 1000 || s > 65536 || f > s) return false;
        *size = (uint32_t)s; *free = (uint32_t)f;
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// Which map file a definition came from: 0xFFF = the base game. -1 = free, -2 = cannot be told.
// A free place holds the address of the next free one, or nothing.
static int ownerOf(uint32_t i)
{
    __try {
        const uint8_t* item = g_defs->items + i * g_defs->itemSize;
        const uint8_t* p = *(const uint8_t* const*)item;
        if (!p || (p >= g_defs->items && p < g_defs->items + g_defs->size * g_defs->itemSize)) return -1;
        const uint32_t id = *(const uint32_t*)(p + 0x1C);      // fwModelId
        return (id & 0xFFFF) == i ? (int)((id >> 16) & 0xFFF) : -2;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -2; }
}

static bool managerNumbers(const uint8_t* m, uint32_t* loaded, uint32_t* second, int* waiting)
{
    __try { *loaded = *(const uint32_t*)(m + 0x108); *second = *(const uint16_t*)(m + 0x11A); *waiting = *(const int*)(m + 0x1E0); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

void limitsSecond(const LimitsNow& n)
{
    const double MB = 1048576.0, GB = 1073741824.0;
    uint32_t loaded = 0, second = 0, defs = 0, defsFree = 0;
    int waiting = -1;
    if (!n.manager || !managerNumbers(n.manager, &loaded, &second, &waiting)) return;
    const bool known = defsNow(&defs, &defsFree);
    MEMORYSTATUSEX pc = { sizeof pc };
    GlobalMemoryStatusEx(&pc);

    static uint32_t loadedBefore = 0, oursBefore = 0;
    static int leftBefore = -1, defsBefore = -1;      // -1 = not known
    static uint64_t cardBefore = 0;
    static double heapBefore = -1;
    if (loadedBefore >= loaded + 500)
        LOG_DEV(LogCategory::Audit, "BIG FALL: %u files went in a second, %u of them let go by us. Card %.2f -> %.2f GB, places left %d -> %d, definitions free %d -> %d, file heap left before %.0f MB%s",
                loadedBefore - loaded, n.ours - oursBefore, cardBefore / GB, n.card / GB, leftBefore, n.left, defsBefore, known ? (int)defsFree : -1, heapBefore,
                loadedBefore >= loaded + 3000 && n.card + (100ull << 20) > cardBefore ? " (looks like /fixtextures or another map switch)" : "");
    loadedBefore = loaded; oursBefore = n.ours; cardBefore = n.card; leftBefore = n.left; heapBefore = n.heapKnown ? n.heapLeft / MB : -1.0; defsBefore = known ? (int)defsFree : -1;

    LOG_DEV(LogCategory::Audit, "limits: places left %d of %d (loaded %u, second list %u), definitions free %d of %d, card %.2f of %.2f GB, file heap %.0f MB used %.0f MB left, %d on their way, %d freed waiting, PC memory free %.1f GB, commit left %.1f GB",
            n.left, n.places, loaded, second, known ? (int)defsFree : -1, known ? (int)defs : -1, n.card / GB, n.cardMost / GB,
            n.heapKnown ? n.heapUsed / MB : -1.0, n.heapKnown ? n.heapLeft / MB : -1.0, waiting, n.freed, pc.ullAvailPhys / GB, pc.ullAvailPageFile / GB);
}

// ---- once a minute, a few thousand per frame: who has the definitions, and what kinds of file are loaded ----

static const char* const kTypes[] = { "ytd", "ydr", "ydd", "yft", "ybn", "ymap", "ytyp", "ycd", "ynd", "ynv", "ypt", "ysc", "yld", "yed", "ymf", "gfx", "ywr", "yvr", "ymt" };

static void tellDefs(void* mgr, RangeOf_t rangeOf, const std::vector<uint32_t>& count, uint32_t unclear)
{
    uint32_t from = 0, to = 0, always = 0, comes = 0, files = 0;
    const bool named = rangeOf(mgr, "ytyp", (uint32_t)g_mgr->numEntries, &from, &to);
    std::vector<std::pair<uint32_t, uint32_t>> big;
    for (uint32_t f = 1; f < 0xFFF; ++f) {      // 0 is not a file: FiveM keeps it for "other game content"
        if (!count[f]) continue;
        ++files;
        const bool kept = named && from + f < to && (g_mgr->entries[from + f].flags & 0x00F10000) != 0;   // FiveM's own keep bits
        (kept ? always : comes) += count[f];
        big.push_back({ count[f], f });
    }
    std::sort(big.rbegin(), big.rend());
    std::string top;
    for (size_t i = 0; i < big.size() && i < 15; ++i) {
        char path[512] = "";
        const uint32_t slot = from + big[i].second;
        if (!named || slot >= to || !rawFileName(g_mgr->entries[slot].handle, path, sizeof path)) path[0] = 0;
        const char* name = strrchr(path, '/');
        top += std::string(top.empty() ? "" : ", ") + (name ? name + 1 : path[0] ? path : ("game file " + std::to_string(big[i].second)).c_str()) + " " + std::to_string(big[i].first);
    }
    LOG_DEV(LogCategory::Audit, "definitions: base game %u, other game content %u, files that always stay %u, files that come and go %u, unclear %u, in %u files. Most: %s", count[0xFFF], count[0], always, comes, unclear, files, top.c_str());
}

void limitsFrame(void* mgr, RangeOf_t rangeOf)
{
    static ULONGLONG next = 0;
    static int step = 0;
    static uint32_t at = 0, unclear = 0;
    static std::vector<uint32_t> count;
    static uint32_t from[_countof(kTypes)], to[_countof(kTypes)], kinds[_countof(kTypes)], others;
    if (!mgr || !g_mgr || !g_mgr->entries) return;
    if (step == 0) {
        if (GetTickCount64() < next) return;
        next = GetTickCount64() + 60000;
        count.assign(0x1000, 0);
        at = unclear = others = 0;
        for (size_t k = 0; k < _countof(kTypes); ++k) {
            kinds[k] = 0;
            if (!rangeOf(mgr, kTypes[k], (uint32_t)g_mgr->numEntries, &from[k], &to[k])) from[k] = to[k] = 0;
        }
        step = 1;
        return;
    }
    if (step == 1) {
        uint32_t size = 0, free = 0;
        if (!defsNow(&size, &free)) { at = 0; step = 2; return; }
        for (const uint32_t stop = (std::min)(size, at + 2048); at < stop; ++at) {
            const int o = ownerOf(at);
            if (o >= 0) ++count[o]; else if (o == -2) ++unclear;
        }
        if (at >= size) { tellDefs(mgr, rangeOf, count, unclear); at = 0; step = 2; }
        return;
    }
    const uint32_t end = (uint32_t)g_mgr->numEntries;
    for (const uint32_t stop = (std::min)(end, at + 16384); at < stop; ++at) {
        if ((g_mgr->entries[at].flags & 3) != 1) continue;
        size_t k = 0;
        while (k < _countof(kTypes) && (at < from[k] || at >= to[k])) ++k;
        if (k < _countof(kTypes)) ++kinds[k]; else ++others;
    }
    if (at < end) return;
    step = 0;
    std::string line;
    for (size_t k = 0; k < _countof(kTypes); ++k) if (kinds[k]) line += std::string(kTypes[k]) + " " + std::to_string(kinds[k]) + ", ";
    LOG_DEV(LogCategory::Audit, "loaded by type: %sanother type %u", line.c_str(), others);
}
#endif
