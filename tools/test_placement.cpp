// Tattoo placement against a pretend game: only the tattoo a file names may move, and nothing at all
// may move while one name is out of place.
#undef NDEBUG
#include <windows.h>
#include <cassert>
#include <cstdio>
#include "features/placement.cpp"

struct Pre { float v[5]; uint32_t name; uint32_t rest[10]; };
static_assert(sizeof(Pre) == 0x40, "");
static uint8_t mgr[256]; static uint8_t* mgrPtr = mgr; static uint8_t coll[0xA0 * 4]; static Pre game[64];

static uint32_t nameOf(int i) { char b[16]; snprintf(b, sizeof b, "T%03d", i); return joaat(b, 4); }
static void setup(int n)
{
    memset(coll, 0, sizeof coll); memset(game, 0, sizeof game);
    for (int i = 0; i < n; ++i) { game[i].name = nameOf(i); for (float& f : game[i].v) f = 0.5f; }
    *(Pre**)coll = game; *(uint16_t*)(coll + 8) = (uint16_t)n; *(uint32_t*)(coll + 0x10) = joaat("c", 1);
    *(uint8_t**)(mgr + 0x20) = coll; *(uint16_t*)(mgr + 0x28) = 1;
    g_decorMgr = &mgrPtr; g_decorCollOff = 0x20; g_plLocated = true; g_pl.clear(); g_layoutKnown = false;
}
static PlColl fileOf(int n)
{
    PlColl p; p.name = "c"; p.src = "f.xml"; p.hash = joaat("c", 1);
    for (int i = 0; i < n; ++i) { PlPreset q{}; q.hash = nameOf(i); for (float& f : q.v) f = 0.5f; p.presets.push_back(q); }
    return p;
}
static int movedCount(int n) { int k = 0; for (int i = 0; i < n; ++i) for (float f : game[i].v) k += f != 0.5f; return k; }

int main()
{
    InitializeCriticalSection(&g_cs);
    PlColl p;
    setup(20); p = fileOf(20); p.presets[10].v[0] = 0.9f; g_pl.push_back(p); placementBeatSafe();
    assert(game[10].v[0] == 0.9f && movedCount(20) == 1);                  // an ordinary edit
    game[10].v[0] = 0.5f; placementBeatSafe(); assert(game[10].v[0] == 0.9f);        // and it is kept

    setup(20); p = fileOf(20); std::swap(p.presets[10], p.presets[11]); p.presets[10].v[0] = 0.9f; g_pl.push_back(p); placementBeatSafe();
    assert(movedCount(20) == 0);                                           // two names in another order
    setup(20); p = fileOf(20); p.presets[12].hash = joaat("OTHER", 5); p.presets[12].v[0] = 0.9f; g_pl.push_back(p); placementBeatSafe();
    assert(movedCount(20) == 0);                                           // a name the game does not have

    setup(20); p = fileOf(20); p.presets[10].v[0] = 0.9f; g_pl.push_back(p); placementBeatSafe();
    std::swap(game[10], game[15]); game[15].v[0] = 0.5f; placementBeatSafe();
    assert(movedCount(20) == 0);                                           // the game built its list again, in another order
    std::swap(game[10], game[15]); placementBeatSafe(); assert(game[10].v[0] == 0.9f);
    *(uint16_t*)(coll + 8) = 12; game[10].v[0] = 0.5f; placementBeatSafe(); assert(game[10].v[0] == 0.5f);     // and with fewer

    setup(20); p = fileOf(20); for (int i = 0; i < 9; ++i) p.presets[i].v[1] = 0.7f; g_pl.push_back(p); placementBeatSafe();
    assert(movedCount(20) == 0);                                           // 11 of 20 as the game has them: not enough to be sure
    setup(20); p = fileOf(20); for (int i = 0; i < 6; ++i) p.presets[i].v[1] = 0.7f; g_pl.push_back(p); placementBeatSafe();
    assert(movedCount(20) == 6);
    setup(20); p = fileOf(20); const PlPreset last = p.presets[19]; for (int i = 0; i < 65536; ++i) p.presets.push_back(last); g_pl.push_back(p); placementBeatSafe();
    assert(!g_plFault && movedCount(20) == 0);                             // a count that only fits after losing its top half
    puts("placement: ok");
    return 0;
}
