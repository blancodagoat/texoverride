// The x-ray panel without the game: whose copy is in memory, and that nothing is drawn outside
// the panel at any screen size. "test_xray dump" prints the draw list for a preview picture.
#undef NDEBUG
#include "features/xray_panel.h"
#include <cassert>
#include <cstdio>
#include <cstring>

static XrayData sample()
{
    XrayData d;
    d.version = "0.8.32"; d.key = "F11";
    d.usedGb = 6.1; d.capGb = 8.8; d.yoursGb = 0.31;
    for (int i = 0; i < 60; ++i) d.history.push_back(0.52f + 0.003f * i + (i % 7) * 0.004f);
    const uint64_t MB = 1 << 20;
    d.mem.ready = d.mem.named = d.mem.knowsUnused = true;
    d.mem.server = 2700 * MB; d.mem.game = 1900 * MB; d.mem.yours = 318 * MB; d.mem.unused = 1240 * MB;
    d.mem.knowsKinds = true;
    const uint64_t sk[] = { 1900, 420, 260, 100, 20 }, gk[] = { 1350, 380, 60, 95, 15 };
    for (int i = 0; i < kMemKinds; ++i) { d.mem.serverKinds[i] = sk[i] * MB; d.mem.gameKinds[i] = gk[i] * MB; }
    d.mem.resources = { { "example_vehicles", 912 * MB }, { "example_clothing", 640 * MB }, { "example_mlo_hospital", 388 * MB }, { "example_weapons", 121 * MB }, { "example_props", 74 * MB } };
    d.mem.files = { { "example_sedan.ytd", 85 * MB }, { "example_truck+hi.ytd", 64 * MB }, { "hospital_txd.ytd", 43 * MB }, { "a_very_long_texture_dictionary_name.ytd", 32 * MB }, { "pd_vest.ytd", 21 * MB } };
    d.claimed = true; d.files = 356; d.held = 352; d.inMemory = 41; d.notYours = 2; d.halfTotal = 1;
    auto add = [&](Owner o, const char* s, double mb, int age) { XrayRow r; r.owner = o; r.slot = s; r.mb = mb; r.age = age; d.rows.push_back(r); };
    add(Owner::Yours, "mp_m_freemode_01/jbib_diff_001_a_uni.ytd", 5.3, 1);
    add(Owner::Yours, "mp_m_freemode_01/jbib_001_u.ydd", 1.5, 1);
    add(Owner::Yours, "mp_m_freemode_01_mp_m_gtawclothes1/lowr_012_u.ydd", 0.9, 24);
    add(Owner::Server, "w_pi_pistol.ydr", 0.9, -1);
    add(Owner::Game, "mp_m_freemode_01/feet_004_u.ydd", 0.4, -1);
    add(Owner::Yours, "mp_m_freemode_01_mp_m_heist4/accs_diff_015_a_uni.ytd", 16.0, -1);
    add(Owner::Yours, "a_very_long_prop_name_that_does_not_fit_in_the_column.ytd", 0.01, -1);
    d.halves.push_back("mp_m_freemode_01/lowr_004_u.ydd has no texture");
    return d;
}

static void inside(const XrayData& d, int w, int h)
{
    auto c = layoutXray(d, w, h);
    assert(c.size() > 5 && c[0].rect);
    const DrawCmd& b = c[0];
    assert(b.x >= 0 && b.y >= 0 && b.x + b.w <= w && b.y + b.h <= h);
    for (auto& k : c) {
        const float right = k.rect ? k.x + k.w : k.x + k.text.size() * k.h * kAdvance;
        assert(k.x >= b.x - 0.5f && right <= b.x + b.w + 0.5f);
        assert(k.y >= b.y - 0.5f && k.y + k.h <= b.y + b.h + 0.5f);
    }
}

int main(int argc, char** argv)
{
    if (argc > 1 && !strcmp(argv[1], "dump")) {
        for (auto& k : layoutXray(sample(), 1920, 1080)) {
            printf("%d\t%.2f\t%.2f\t%.2f\t%.2f\t%d,%d,%d,%d\t", k.rect, k.x, k.y, k.w, k.h, k.rgba[0], k.rgba[1], k.rgba[2], k.rgba[3]);
            for (wchar_t c : k.text) putchar((char)c);
            putchar('\n');
        }
        return 0;
    }

    // 1. a load is judged by the handle it started with, not the one there afterwards
    Ov ov; ov.handle = 0x51;
    trackCopy(ov, 9, 0x0007, 3); trackCopy(ov, 9, 0x51, 1);
    assert(copyOwner(ov) == Owner::Server);
    trackCopy(ov, 9, 0x51, 1);                       // taking the slot back changes nothing yet
    assert(copyOwner(ov) == Owner::Server);
    trackCopy(ov, 9, 0x51, 0); trackCopy(ov, 9, 0x51, 1);   // dropped and loaded again
    assert(copyOwner(ov) == Owner::Yours);
    // 2. an archive handle is the game's own copy
    trackCopy(ov, 9, 0, 0); trackCopy(ov, 9, 0x01230004, 1); trackCopy(ov, 9, 0x51, 1);
    assert(copyOwner(ov) == Owner::Game);
    trackCopy(ov, 9, 0, 0); trackCopy(ov, 9, 0x00010051, 1);   // a server's .ytd has its own streamer
    assert(copyOwner(ov) == Owner::Server);
    trackCopy(ov, 9, 0, 0); trackCopy(ov, 9, 0x00020051, 1);
    assert(copyOwner(ov) == Owner::Mods);
    // 3. the name moved to another slot: start over
    trackCopy(ov, 10, 0x51, 1);
    assert(copyOwner(ov) == Owner::Yours);
    // 4. already in memory at claim time is never ours, until it is loaded again
    copyWasThereFirst(ov, 10); trackCopy(ov, 10, 0x51, 1);
    assert(copyIsNotYours(ov, 10) && !copyIsNotYours(ov, 11));
    { Ov mine; mine.handle = 0x77; trackCopy(mine, 5, 0x77, 1); assert(!copyIsNotYours(mine, 5));   // yours from the start
      copyWasThereFirst(mine, 5); trackCopy(mine, 5, 0x77, 0); trackCopy(mine, 5, 0x77, 1); assert(!copyIsNotYours(mine, 5)); }   // let go of, and read again
    assert(copyOwner(ov) == Owner::Game);
    trackCopy(ov, 10, 0x51, 0); trackCopy(ov, 10, 0x51, 2); trackCopy(ov, 10, 0x51, 1);
    assert(copyOwner(ov) == Owner::Yours);

    // 5. nothing outside the panel, panel never outside the screen, also when it is full
    XrayData full = sample();
    while (full.rows.size() < kXrayRows) full.rows.push_back(full.rows[6]);
    while (full.halves.size() < kXrayHalves) full.halves.push_back(std::string(200, 'x'));
    full.held = full.files = full.inMemory = 99999; full.notYours = 9999; full.halfTotal = 9999;
    full.usedGb = 24; full.mem.server = full.mem.game = full.mem.yours = full.mem.mods = full.mem.unused = 1023ull << 20;
    for (auto& i : full.mem.resources) i = { std::string(200, 'r'), 1023ull << 20 };
    for (auto& i : full.mem.files) i = { std::string(200, 'f'), 1023ull << 20 };
    for (int i = 0; i < kMemKinds; ++i) full.mem.serverKinds[i] = full.mem.gameKinds[i] = 1023ull << 20;
    XrayData none, counting = sample(), nameless = sample();
    counting.mem = MemUse{};
    nameless.mem.resources.clear(); nameless.mem.files.clear();
    for (auto& size : { std::pair<int, int>{ 1920, 1080 }, { 1280, 720 }, { 1024, 768 }, { 3840, 2160 }, { 3440, 1440 }, { 640, 480 }, { 1080, 1920 } })
        for (const XrayData* d : { &full, &none, &counting, &nameless }) inside(*d, size.first, size.second);
    inside(sample(), 1920, 1080);

    puts("xray: 5 groups ok");
    return 0;
}
