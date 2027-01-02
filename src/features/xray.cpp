#include "features/xray.h"
#include "features/xray_panel.h"
#include "features/mem_sweep.h"
#include "core/cfx.h"
#include "core/logger.h"
#include "core/settings.h"
#include "core/state.h"
#include "core/utils.h"
#include "core/version.h"
#include "streaming/budget.h"
#include "streaming/streaming.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>
#include <string>

// Three threads, and each has one job. The game's main thread reads the key and looks at the
// slots (it is allowed to call into the game). The render thread only draws the last finished
// picture. The beat thread hands over the half-installed list once. Nothing is written to the
// game from here at all.

static int           g_key = 0;
static std::string   g_keyName;
static void*         g_theFonts = nullptr;       // font-renderer!TheFonts, a FontRenderer**
static HMODULE       g_fontDll = nullptr;
static void        (*g_resolution)(int&, int&) = nullptr;
static volatile LONG g_open = 0;

static std::mutex    g_lock;                     // the two below; held only to swap or copy them
static std::shared_ptr<const XrayData> g_data;
static std::vector<std::string> g_halves;
static int           g_halfTotal = -1;

// Main thread only: what the last look saw, one per override and in the same order. g_ovs only
// ever grows, so an index stays good.
struct Seen { bool loaded = false; ULONGLONG at = 0; double mb = -1; };
static std::vector<Seen>  g_seen;
static std::vector<float> g_history;

void xraySetHalves(const std::vector<Half>& halves)
{
    std::lock_guard<std::mutex> lk(g_lock);
    g_halfTotal = (int)halves.size();
    g_halves.clear();
    for (size_t i = 0; i < halves.size() && i < (size_t)kXrayHalves; ++i)
        g_halves.push_back(halves[i].have + (halves[i].kind == Half::NoTexture ? " has no texture" : " is missing its other half"));
}

// Whatever is already loaded when the panel opens has no known age, only what arrives after.
static bool g_firstLook = true;

static void look(ULONGLONG now)
{
    auto d = std::make_shared<XrayData>();
    d->version = TEXOVERRIDE_VERSION;
    d->key = g_keyName;
    uint64_t used = 0, cap = 0, yours = 0;
    poolNow(&used, &cap);
    d->usedGb = used / 1073741824.0;
    d->capGb = cap / 1073741824.0;
    d->history = g_history;
    d->mem = memUseNow();

    struct Pick { size_t i; Owner owner; };
    std::vector<Pick> picks;
    {
        // The beat thread and the game's streaming thread want this lock too. Missing one look
        // costs the panel a quarter of a second; waiting would cost the game a frame.
        if (!TryEnterCriticalSection(&g_cs)) return;
        struct Leave { ~Leave() { LeaveCriticalSection(&g_cs); } } leave;
        d->files = (int)g_ovs.size();
        g_seen.resize(g_ovs.size());
        int costs = 0;
        for (size_t i = 0; i < g_ovs.size(); ++i) {
            Ov& ov = g_ovs[i];
            if (ov.handle) d->claimed = true;
            const uint32_t which = slotInUse(ov);
            if (!ov.handle || !validStreamingId(which)) { g_seen[i].loaded = false; continue; }
            const StrEntry e = g_mgr->entries[which];
            trackCopy(ov, which, e.handle, e.flags & 3);
            if (e.handle == ov.handle) ++d->held;
            Seen& s = g_seen[i];
            if ((e.flags & 3) != 1) { s = Seen{}; continue; }
            if (!s.loaded) { s.loaded = true; s.at = g_firstLook ? 0 : now; s.mb = -1; }
            // Asking the game for a size is a call, so a big pack is spread over several looks.
            if (s.mb < 0 && costs < 64) {
                ++costs;
                uint64_t phys = 0;
                slotMemoryCost(which, nullptr, &phys);
                s.mb = phys / 1048576.0;
            }
            const Owner who = copyOwner(ov);
            ++d->inMemory;
            if (who != Owner::Yours) ++d->notYours;
            else if (s.mb > 0) yours += (uint64_t)(s.mb * 1048576.0);
            picks.push_back({ i, who });
        }
        // Newest first, then the ones that are not the player's copy, then the biggest.
        const size_t n = (std::min)(picks.size(), (size_t)kXrayRows);
        std::partial_sort(picks.begin(), picks.begin() + n, picks.end(), [](const Pick& a, const Pick& b) {
            const Seen& x = g_seen[a.i]; const Seen& y = g_seen[b.i];
            if (x.at != y.at) return x.at > y.at;
            const bool ax = a.owner != Owner::Yours, by = b.owner != Owner::Yours;
            if (ax != by) return ax;
            if (x.mb != y.mb) return x.mb > y.mb;
            return a.i < b.i;
        });
        for (size_t k = 0; k < n; ++k) {
            const Seen& s = g_seen[picks[k].i];
            XrayRow r;
            r.owner = picks[k].owner;
            r.slot = g_ovs[picks[k].i].slot;
            r.mb = s.mb;
            r.age = s.at ? (int)((now - s.at) / 1000) : -1;
            d->rows.push_back(std::move(r));
        }
    }
    g_firstLook = false;
    d->yoursGb = yours / 1073741824.0;
    std::lock_guard<std::mutex> lk(g_lock);
    d->halves = g_halves;
    d->halfTotal = g_halfTotal;
    g_data = std::move(d);
}

void xrayTick()
{
    memSweepTick(g_open != 0);
    if (!g_key) return;
    static bool held = false;
    static ULONGLONG nextLook = 0, nextSample = 0;
    const bool down = (GetAsyncKeyState(g_key) & 0x8000) != 0;
    if (down && !held) {
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        if (pid == GetCurrentProcessId()) {
            const bool open = !g_open;
            if (open) {
                nextLook = 0;
                g_firstLook = true;
                g_seen.clear();
                std::lock_guard<std::mutex> lk(g_lock);
                g_data.reset();   // the picture from last time must not flash up
            }
            InterlockedExchange(&g_open, open ? 1 : 0);
            LOG_INFO(LogCategory::Core, "X-ray panel %s", open ? "opened" : "closed");
        }
    }
    held = down;
#ifdef TEXOVERRIDE_DEV
    // Nobody presses the key in an unattended run: open it once by itself, a minute and a half
    // after the world is there, so the log holds what drawing it costs.
    static ULONGLONG worldAt = 0;
    static int autoStep = 0;
    uint64_t u = 0, c = 0;
    if (!worldAt && poolNow(&u, &c) && c) worldAt = GetTickCount64();
    const ULONGLONG inWorld = worldAt ? GetTickCount64() - worldAt : 0;
    if (autoStep == 0 && inWorld > 90000) {
        autoStep = 1;
        if (!g_open) { autoStep = 2; nextLook = 0; g_firstLook = true; g_seen.clear(); InterlockedExchange(&g_open, 1); LOG_DEV(LogCategory::Core, "X-ray panel opened by itself for 20 s"); }
    }
    else if (autoStep == 2 && inWorld > 110000) {
        autoStep = 3;
        InterlockedExchange(&g_open, 0);
        LOG_DEV(LogCategory::Core, "X-ray panel closed by itself");
    }
#endif

    const ULONGLONG now = GetTickCount64();
    if (now >= nextSample) {   // always, so the last minute is there when the panel opens
        nextSample = now + 1000;
        uint64_t used = 0, cap = 0;
        if (poolNow(&used, &cap) && cap) {
            if (g_history.size() >= (size_t)kXrayHistory) g_history.erase(g_history.begin());
            g_history.push_back((float)((double)used / (double)cap));
        }
    }
    if (g_open && now >= nextLook) { nextLook = now + 250; look(now); }
}

// ---- drawing, render thread ----
// FiveM's font renderer takes its two strings BY VALUE, and the callee frees them. Ours are
// built by this DLL's own runtime, so a string that owned heap memory would be freed by a
// different one. Up to 7 wide characters (15 narrow) a std::string keeps its text inside itself
// and there is nothing to free, so the text goes over in pieces of 7. The font is monospaced,
// which is what makes the pieces line up. Layout checked against the shipped font-renderer.dll:
// slot 1 compares the capacities with 7 and 15 before it follows the pointers.
constexpr size_t kPiece = 7;
typedef void(__fastcall* DrawText_t)(void* self, std::wstring text, const float* rect, const uint8_t* rgba, float size, float scale, std::string font);
typedef void(__fastcall* DrawRect_t)(void* self, const float* rect, const uint8_t* rgba);

static bool inFontDll(void* fn)
{
    HMODULE m = nullptr;
    return GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)fn, &m)
        && m && m == g_fontDll;
}

static void draw()
{
    if (!g_open) return;
    std::shared_ptr<const XrayData> d;
    { std::lock_guard<std::mutex> lk(g_lock); d = g_data; }
    void* fonts = *(void**)g_theFonts;
    int w = 0, h = 0;
    g_resolution(w, h);
    if (!d || !fonts || w < 640 || h < 400) return;

    void** vt = *(void***)fonts;
    static void** okVt = nullptr;
    if (vt != okVt) {
        if (!inFontDll(vt[1]) || !inFontDll(vt[2])) return;
        okVt = vt;
    }

    static std::shared_ptr<const XrayData> drawnFrom;
    static int drawnW = 0, drawnH = 0;
    static std::vector<DrawCmd> cmds;
    if (d != drawnFrom || w != drawnW || h != drawnH) {
        cmds = layoutXray(*d, w, h);
        drawnFrom = d; drawnW = w; drawnH = h;
    }

    LARGE_INTEGER t0, t1, f;
    QueryPerformanceCounter(&t0);
    for (const DrawCmd& c : cmds) {
        if (c.rect) {
            const float r[4] = { c.x, c.y, c.x + c.w, c.y + c.h };
            ((DrawRect_t)vt[2])(fonts, r, c.rgba);
            continue;
        }
        for (size_t i = 0; i < c.text.size();) {
            if (c.text[i] == L' ') { ++i; continue; }
            // The renderer caches a piece by its text and colour but not by its box, so every
            // piece gets the same size of box.
            const float x = c.x + i * c.h * kAdvance;
            const float r[4] = { x, c.y, x + 2000.0f, c.y + 200.0f };
            ((DrawText_t)vt[1])(fonts, std::wstring(c.text, i, kPiece), r, c.rgba, c.h, 1.0f, std::string("Consolas"));
            i += kPiece;
        }
    }
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&f);
    static double sum = 0, worst = 0;
    static int frames = 0;
    const double ms = (t1.QuadPart - t0.QuadPart) * 1000.0 / f.QuadPart;
    sum += ms; worst = (std::max)(worst, ms);
    if (++frames == 600) {
        LOG_DEBUG(LogCategory::Core, "X-ray panel: %.2f ms a frame to draw, %.2f ms at worst", sum / frames, worst);
        sum = worst = 0; frames = 0;
    }
}

void connectXray()
{
    g_keyName = g_set.xray;
    const int vk = vkFromName(g_keyName);
    if (vk < 0)
        LOG_WARN(LogCategory::Core, "xray in _settings.txt is \"%s\", which is not a key I know (use f1 to f12, a letter, a digit, or no)", g_keyName.c_str());
    if (vk <= 0) return;
    for (char& c : g_keyName) c = (char)toupper((unsigned char)c);

    g_fontDll    = GetModuleHandleA("font-renderer.dll");
    g_theFonts   = cfxSymbol("font-renderer.dll", "?TheFonts@@3PEAVFontRenderer@@EA");
    g_resolution = (decltype(g_resolution))cfxSymbol("rage-graphics-five.dll", "?GetGameResolution@@YAXAEAH0@Z");
    void* ev     = cfxSymbol("rage-graphics-five.dll", "?OnPostFrontendRender@@3V?$fwEvent@$$V@@A");
    if (!g_fontDll || !g_theFonts || !g_resolution || !ev || !cfxConnect(ev, [] {
            try { draw(); }
            catch (...) { InterlockedExchange(&g_open, 0); }   // out of memory: close, never throw into FiveM
            return true;
        })) {
        LOG_WARN(LogCategory::Core, "X-ray panel: this FiveM does not offer what it needs to draw, so the key does nothing");
        return;
    }
    g_key = vk;
    LOG_INFO(LogCategory::Core, "X-ray panel: press %s in game to see what the game is doing with your files", g_keyName.c_str());
}
