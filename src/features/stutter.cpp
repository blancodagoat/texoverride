#include "features/stutter.h"
#include "core/cfx.h"
#include "core/logger.h"
#include "core/settings.h"
#include "core/state.h"
#include "core/utils.h"
#include "streaming/budget.h"
#include <windows.h>
#include <psapi.h>
#include <intrin.h>
#include <cstdio>

// One frame has three parts, cut at FiveM's own two events. OnMainGameFrame (our tick) comes
// first and is FiveM's work, between begin and end is the game itself with the server's scripts,
// and from end to the next tick the main thread mostly waits for the render thread.
static LONGLONG s_begin = 0, s_end = 0;            // main thread only
static DWORD s_mainId = 0;
static volatile LONG s_renderId = 0;
static volatile LONG s_inGame = 0;
static volatile LONG s_pcLoad = -1;                // whole PC, percent, over the last quarter second

static LONGLONG qpc() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }

void connectStutter()
{
    void* begin = cfxSymbol("rage-nutsnbolts-five.dll", "?OnBeginGameFrame@@3V?$fwEvent@$$V@@A");
    void* end   = cfxSymbol("rage-nutsnbolts-five.dll", "?OnEndGameFrame@@3V?$fwEvent@$$V@@A");
    void* draw  = cfxSymbol("rage-graphics-five.dll", "?OnPostFrontendRender@@3V?$fwEvent@$$V@@A");
    const bool split = begin && end &&
        cfxConnect(begin, [] { if (GetCurrentThreadId() == s_mainId) s_begin = qpc(); return true; }) &&
        cfxConnect(end,   [] { if (GetCurrentThreadId() == s_mainId) s_end = qpc(); return true; });
    if (draw) cfxConnect(draw, [] {
        if (!s_renderId) InterlockedExchange(&s_renderId, (LONG)GetCurrentThreadId());
        return true;
    });
    if (!split) LOG_WARN(LogCategory::Core, "Stutter recorder: this FiveM has no frame events, so stutters are not split into parts");
}

// streaming::Manager in FiveM's Streaming.h: requests on their way at 0x1E0, and the length of
// the loaded list at 264 (PatchExtendedBudgeting.cpp), which stops all loading at 30,000.
static bool streamerCounts(int* pending, uint32_t* loaded)
{
    __try {
        *pending = *(int*)((uint8_t*)g_mgr + 0x1E0);
        *loaded = *(uint32_t*)((uint8_t*)g_mgr + 264);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// ---- a thread of our own, for what is too slow for a frame ----

// Whole PC, every program: percent of all cores since the last call with the same numbers.
struct PcLoad { uint64_t idle = 0, all = 0; };
static double pcLoad(PcLoad& last)
{
    FILETIME i, k, u;
    if (!GetSystemTimes(&i, &k, &u)) return 0;
    auto n = [](const FILETIME& f) { return ((uint64_t)f.dwHighDateTime << 32) | f.dwLowDateTime; };
    const PcLoad now{ n(i), n(k) + n(u) };           // kernel time already includes idle
    const double pct = last.all && now.all > last.all ? 100.0 * (1.0 - (double)(now.idle - last.idle) / (double)(now.all - last.all)) : 0;
    last = now;
    return pct;
}

// The settings that cost the most, read from the game's own file whenever it changes, so a log
// holds which part of a session ran with what.
static void settingsTick()
{
    static std::string path;
    static uint64_t last = 0;
    if (path.empty()) {
        wchar_t dir[MAX_PATH];
        const DWORD n = GetEnvironmentVariableW(L"APPDATA", dir, MAX_PATH);
        if (!n || n >= MAX_PATH) return;
        path = narrow(dir) + "\\CitizenFX\\gta5_settings.xml";
    }
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(widen(path).c_str(), GetFileExInfoStandard, &a)) return;
    const uint64_t at = ((uint64_t)a.ftLastWriteTime.dwHighDateTime << 32) | a.ftLastWriteTime.dwLowDateTime;
    if (at == last) return;
    last = at;
    FILE* f = openFile(path, "rb");
    if (!f) return;
    std::string text(16384, 0);
    text.resize(fread(&text[0], 1, text.size(), f));
    fclose(f);
    std::string line;
    for (const char* key : { "LodScale", "MaxLodScale", "PedLodBias", "VehicleLodBias", "CityDensity", "PedVarietyMultiplier",
                             "VehicleVarietyMultiplier", "ShadowQuality", "Shadow_Distance", "Shadow_LongShadows", "GrassQuality",
                             "ReflectionQuality", "TextureQuality", "HdStreamingInFlight", "VSync" }) {
        const std::string tag = std::string("<") + key + " value=\"";
        const size_t p = text.find(tag);
        const size_t q = p == std::string::npos ? p : text.find('"', p + tag.size());
        if (q != std::string::npos) line += (line.empty() ? "" : ", ") + std::string(key) + " " + text.substr(p + tag.size(), q - p - tag.size());
    }
    LOG_INFO(LogCategory::Core, "Graphics settings: %s", line.c_str());
}

static void sideLoop()
{
    PcLoad minute, now;
    pcLoad(minute); pcLoad(now);
    ULONGLONG nextSettings = 0, inGameSince = 0;
    for (;;) {
        Sleep(250);                                  // Windows counts in steps of 16 ms, so not more often
        InterlockedExchange(&s_pcLoad, (LONG)pcLoad(now));
        const ULONGLONG t = GetTickCount64();
        if (t >= nextSettings) { nextSettings = t + 5000; settingsTick(); }
        if (!s_inGame) { inGameSince = 0; continue; }
        if (!inGameSince) { inGameSince = t; pcLoad(minute); }
        if (t - inGameSince < 60000) continue;
        inGameSince = t;
        uint64_t used = 0, given = 0, spilled = 0;
        vramNow(&used, &given, &spilled);
        LOG_INFO(LogCategory::Core, "  this PC: all programs together keep it %.0f%% busy, the game uses %.1f GB of the %.1f GB Windows gives it on the graphics card, %.1f GB sits in normal memory instead",
                 pcLoad(minute), used / 1073741824.0, given / 1073741824.0, spilled / 1073741824.0);
    }
}

static DWORD WINAPI sideThread(LPVOID)
{
    try { sideLoop(); }
    catch (...) { LOG_ERROR(LogCategory::Core, "Stutter recorder: out of memory, numbers about the PC stop here"); }
    return 0;
}

// ---- the game's main thread ----

static double s_own = 0;                           // since the last tick
void stutterOwnWork(double ms) { s_own += ms; }

// How much a thread really ran, as a share of the time in between.
static ULONG64 renderCycles()
{
    static HANDLE h = nullptr;
    if (!h && s_renderId) h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)s_renderId);
    ULONG64 c = 0;
    return h && QueryThreadCycleTime(h, &c) ? c : 0;
}

void stutterTick()
{
    static LARGE_INTEGER freq{};
    static LONGLONG last = 0;
    static ULONG64 lastCycles = 0;
    static uint64_t lastTsc = 0, lastRead = 0;
    static DWORD lastFaults = 0;
    static UsualFrame usual;
    static ULONG64 lastRender = 0;
    static int lastPending = 0;
    static long said = 0, count = 0, frames = 0;
    static double total = 0, worst = 0, minuteMs = 0, partSum[3] = {};

    if (!s_mainId) {
        s_mainId = GetCurrentThreadId();
        if (!g_set.stutterLog) return;
        QueryPerformanceFrequency(&freq);
        HANDLE h = CreateThread(nullptr, 0, sideThread, nullptr, 0, nullptr);
        if (h) CloseHandle(h);
    }
    if (!g_set.stutterLog) return;
    const LONGLONG t = qpc();
    ULONG64 cycles = 0;
    QueryThreadCycleTime(GetCurrentThread(), &cycles);
    const uint64_t tsc = __rdtsc();
    IO_COUNTERS io{};
    PROCESS_MEMORY_COUNTERS mem{};
    GetProcessIoCounters(GetCurrentProcess(), &io);
    K32GetProcessMemoryInfo(GetCurrentProcess(), &mem, sizeof mem);

    const bool first = !last;
    const double perMs = 1000.0 / freq.QuadPart;
    const double ms = first ? 0 : (t - last) * perMs;
    // Of the time that frame took, how much this thread was really running rather than waiting.
    const double busy = !first && tsc > lastTsc ? 100.0 * (double)(cycles - lastCycles) / (double)(tsc - lastTsc) : 0;
    const ULONG64 render = renderCycles();
    const double renderBusy = !first && lastRender && render > lastRender && tsc > lastTsc ? 100.0 * (double)(render - lastRender) / (double)(tsc - lastTsc) : -1;
    lastRender = render;
    const double own = s_own; s_own = 0;
    const double readMb = (io.ReadTransferCount - lastRead) / 1048576.0;
    const DWORD faults = mem.PageFaultCount - lastFaults;
    double part[3] = {};
    const bool split = !first && s_begin >= last && s_end >= s_begin && t >= s_end;
    if (split) { part[0] = (s_begin - last) * perMs; part[1] = (s_end - s_begin) * perMs; part[2] = (t - s_end) * perMs; }
    last = t; lastCycles = cycles; lastTsc = tsc; lastRead = io.ReadTransferCount; lastFaults = mem.PageFaultCount;
    if (first) return;

    uint64_t used = 0, cap = 0;
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    // Loading screens and a game that is not in front are slow on purpose.
    bool front = pid == GetCurrentProcessId();
#ifdef TEXOVERRIDE_DEV
    // A test run is often driven by a script with something else in front. Only a minimized game
    // is left out there, and the log says when the game was behind another window.
    static bool wasFront = true;
    static HWND window = nullptr;
    if (!window) {
        window = FindWindowW(L"grcWindow", nullptr);
        DWORD owner = 0;
        if (window) GetWindowThreadProcessId(window, &owner);
        if (owner != GetCurrentProcessId()) window = nullptr;
    }
    if (front != wasFront) LOG_DEV(LogCategory::Core, "the game is %s", front ? "in front again" : "behind another window, numbers go on");
    wasFront = front;
    if (window) front = !IsIconic(window);
#endif
    const bool inGame = g_mgr && poolNow(&used, &cap) && cap && front;
    InterlockedExchange(&s_inGame, inGame);
    if (!inGame) return;

    int pending = 0; uint32_t loaded = 0;
    streamerCounts(&pending, &loaded);

    ++frames; minuteMs += ms;
    for (int i = 0; i < 3; ++i) partSum[i] += part[i];
    const double usually = usual.ms;
    const bool stutter = usual.stutter(ms);
    if (stutter) {
        ++count; total += ms;
        if (ms > worst) worst = ms;
        if (++said <= 500) {
            char parts[96] = "", ours[48] = "", renderer[40] = "", others[80] = "";
            if (own >= 1) snprintf(ours, sizeof ours, ", %.1f ms of it this plugin", own);
            const LONG pc = s_pcLoad;
            if (renderBusy >= 0) snprintf(renderer, sizeof renderer, ", render thread %.0f%%", renderBusy);
            if (split) snprintf(parts, sizeof parts, " = FiveM %.0f + game and scripts %.0f + waiting for render %.0f", part[0], part[1], part[2]);
            if (pc >= 85) snprintf(others, sizeof others, ", WHOLE PC %ld%% BUSY, another program may be the cause", pc);
            LOG_INFO(LogCategory::Core, "STUTTER: %.0f ms%s%s (usually %.1f). Main thread %.0f%% busy%s, texture memory %.0f%% full, loading %d before and %d after, "
                     "%.1f MB read, %lu page faults, %u files loaded%s",
                     ms, parts, ours, usually, busy, renderer, used * 100.0 / cap, lastPending, pending, readMb, faults, loaded, others);
        }
        else if (said == 501) LOG_INFO(LogCategory::Core, "STUTTER: 500 written down, the rest only counts in the minutes below");
    }
    lastPending = pending;

    if (minuteMs >= 60000) {
        LOG_INFO(LogCategory::Core, "Last minute: %.0f fps on average, %ld stutter(s), %.1f s lost to them, worst %.0f ms, texture memory %.0f%% full. "
                 "A frame is FiveM %.1f + game and scripts %.1f + waiting for render %.1f ms, %u files loaded",
                 frames * 1000.0 / minuteMs, count, total / 1000, worst, used * 100.0 / cap, partSum[0] / frames, partSum[1] / frames, partSum[2] / frames, loaded);
        frames = count = 0; minuteMs = total = worst = 0; partSum[0] = partSum[1] = partSum[2] = 0;
    }
}
