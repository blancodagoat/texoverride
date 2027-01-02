// What fills texture memory, without the game: whose file a handle and a path are, and the totals.
#undef NDEBUG
#include "features/mem_use.h"
#include <cassert>
#include <cstdio>

int main()
{
    const char* dir = "C:\\Games\\FiveM.app\\plugins\\tex_overrides\\";
    // 1. whose
    FileSource s = sourceOf(0x00010007, "compcache_nb:/gtaw_cars/../../gtaw_cars/adder.ytd", dir);
    assert(s.owner == Owner::Server && s.resource == "gtaw_cars" && s.file == "adder.ytd");
    s = sourceOf(7, "resources:/gtaw_peds/stream/sub/dog.ydd", dir);
    assert(s.owner == Owner::Server && s.resource == "gtaw_peds" && s.file == "dog.ydd");
    s = sourceOf(7, "c:/games/fivem.app/plugins/tex_overrides/mp_m_freemode_01/jbib.ytd", dir);
    assert(s.owner == Owner::Yours && s.file == "jbib.ytd");
    s = sourceOf(7, "D:/elsewhere/a.ytd", dir);
    assert(s.owner == Owner::Server && s.resource.empty() && s.file == "a.ytd");   // a drive is no resource
    assert(sourceOf(7, "cache:/a.ytd", dir).resource.empty());
    assert(sourceOf(7, "", dir).owner == Owner::Server && sourceOf(7, nullptr, "").owner == Owner::Server);
    assert(sourceOf(7, "platform:/textures/a.ytd", dir).owner == Owner::Game);
    assert(sourceOf(7, "dlc_mpheist:/x64/a.ytd", dir).owner == Owner::Game);
    assert(sourceOf(0x00020007, "addons:/a.ytd", dir).owner == Owner::Mods);
    assert(sourceOf(0x00030007, "", dir).owner == Owner::Game && sourceOf(0, "", dir).owner == Owner::Game);

    // 2. totals, the biggest first, and no more of them than fit
    const uint64_t MB = 1 << 20;
    MemTally t;
    for (int i = 1; i <= 9; ++i) {
        FileSource f; f.owner = Owner::Server; f.resource = "res" + std::to_string(i % 7); f.file = "f" + std::to_string(i) + ".ytd";
        t.add(f, i * MB, i % 2 == 0);
    }
    FileSource g; t.add(g, 100 * MB, true); t.add(g, 0, true);
    FileSource y; y.owner = Owner::Yours; y.file = "mine.ytd"; t.add(y, 300 * MB, false);
    MemUse u = t.finish();
    assert(u.ready && u.named && u.server == 45 * MB && u.game == 100 * MB && u.yours == 300 * MB && !u.mods);
    assert(u.unused == 120 * MB && u.counted() == 445 * MB);
    assert(u.files.size() == kMemTop && u.files[0].name == "f9.ytd" && u.files[4].name == "f5.ytd");
    assert(u.resources.size() == kMemTop && u.resources[0].name == "res2" && u.resources[0].bytes == 11 * MB && u.resources[1].name == "res1");
    assert(u.unknown(500 * MB) == 55 * MB && u.unknown(1) == 0);   // never below nothing
    assert(!u.knowsKinds && u.serverKinds[kOtherKind] == 45 * MB);
    { MemTally k; FileSource sv; sv.owner = Owner::Server;
      k.add(sv, 3 * MB, false, kindOf("ytd")); k.add(g, 4 * MB, false, kindOf("ydd")); k.add(g, 5 * MB, false, kindOf("yft"));
      k.add(g, 6 * MB, false, kindOf("ydr")); k.add(y, 9 * MB, false, kindOf("ytd")); k.add(g, MB, false, kindOf(""));
      k.addShape(2 * MB); k.addShape(5 * MB);
      MemUse v = k.finish(); v.knowsKinds = true;
      assert(v.counted() == 28 * MB && memLine(v, 0).find("counted in none of these: 7 MB") != std::string::npos);
      assert(!k.finish().shapes && memLine(k.finish(), 0).find("Shapes") == std::string::npos);
      const std::string s2 = memLine(v, 0);
      assert(s2.find("The game's own by type: textures 0 MB, map and props 6 MB, clothes 4 MB, cars 5 MB, other 1 MB") != std::string::npos);
      assert(s2.find("The server's by type: textures 3 MB, map and props 0 MB") != std::string::npos); }   // yours is in neither
    // 3. the next count starts from nothing
    MemUse none = t.finish();
    assert(none.ready && !none.named && !none.counted() && !none.unused && none.files.empty() && none.resources.empty());

    assert(memSize(0) == "0 MB" && memSize(5) == "<1 MB" && memSize(16 * MB) == "16 MB" && memSize(1024 * MB) == "1.0 GB");
    assert(memSize(1024 * MB - 1) == "1.0 GB");
    u.knowsUnused = true;
    const std::string line = memLine(u, 500 * MB);
    assert(line.find("server files 45 MB") != std::string::npos && line.find("not in any loaded file 55 MB") != std::string::npos);
    assert(line.find("Loaded but not in use: 120 MB. Biggest server resources: res2 11 MB, res1 9 MB") != std::string::npos);
    assert(line.find("mods folder") == std::string::npos && line.find("mine.ytd") == std::string::npos);

    // 4. when a line is written
    MemClock c;
    auto at = [&c](uint64_t sec, uint64_t percent, bool open) {   // one frame; true = a line went into the log
        c.watch(percent, 100, open);
        return c.countNow(sec * 1000, percent, 100, open) && c.counted(sec * 1000);
    };
    assert(!at(10, 50, false));                        // nothing to say
    assert(at(20, 50, true) && !at(23, 60, true));     // the panel opens; later counts stay out of the log
    assert(at(60, 90, true) && !at(63, 95, true));     // 90% passed 40 s after that line: the gap of 2026-12-30
    assert(!at(70, 104, false) && !at(300, 104, false) && at(361, 104, false));   // and every five minutes
    assert(!at(370, 88, false) && !at(371, 91, false));                           // hovering is not passing
    assert(!at(380, 80, false) && at(381, 90, false));                            // emptied and full again is
    // 5. each flag pattern lands in one group
    assert(holdOf(1, Ready::Yes, Owner::Game) == kUnusedGame && holdOf(1, Ready::Yes, Owner::Server) == kUnusedServer);
    assert(holdOf(1, Ready::Yes, Owner::Yours) == kUnusedYours && holdOf(1, Ready::Yes, Owner::Mods) == kUnusedMods);
    assert(holdOf(1, Ready::No, Owner::Game) == kByObject && holdOf(1, Ready::Fault, Owner::Game) == kNotAsked);
    for (uint32_t bit = 0; bit < 32; ++bit) {
        const uint32_t f = 1u << bit;
        const MemHold want = bit >= 2 && bit <= 15 ? kNeeded : (bit >= 16 && bit <= 23) || bit == 30 ? kKept : kUnusedGame;
        assert(holdOf(f, Ready::Yes, Owner::Game) == want && flagsLetGo(f) == (want == kUnusedGame));
        assert(want == kUnusedGame || holdOf(f, Ready::Fault, Owner::Game) == want);   // the flags answer first
    }
    assert(holdOf(0x00010004, Ready::Yes, Owner::Game) == kNeeded);                    // both: counted once

    // 6. the groups add up to what is loaded, a fault is apart, an empty model is counted
    { MemTally h;
      uint64_t files = 0, gfx = 0;
      auto put = [&](MemKind kind, uint32_t flags, Ready ready, Owner owner, uint64_t bytes, uint64_t model) {
          FileSource f; f.owner = owner;
          h.add(f, bytes, ready == Ready::Yes && flagsLetGo(flags), kind);
          h.hold(kind, holdOf(flags, ready, owner), bytes, model);
          ++files; gfx += bytes;
      };
      put(kTextures, 5, Ready::Yes, Owner::Server, 3 * MB, MB);
      put(kMapProps, 0x00010001, Ready::Yes, Owner::Game, 4 * MB, 2 * MB);
      put(kClothes, 1, Ready::No, Owner::Server, 5 * MB, 0);
      put(kCars, 1, Ready::Fault, Owner::Game, 6 * MB, MB);
      put(kTextures, 1, Ready::Yes, Owner::Yours, 7 * MB, 0);
      put(kMapProps, 1, Ready::Yes, Owner::Game, 0, 8 * MB);
      h.hold(kOtherKind, kByObject, MB, MB);   // not one of the four
      const MemUse v = h.finish();
      uint64_t count = 0, sum = 0, unused = 0;
      for (int k = 0; k < kHeldKinds; ++k)
          for (int w = 0; w < kMemHolds; ++w) {
              count += v.held[k][w].count; sum += v.held[k][w].gfx;
              if (w >= kUnusedGame && w <= kUnusedMods) unused += v.held[k][w].gfx;
          }
      assert(count == files && sum == gfx && sum == v.counted() && unused == v.unused);
      assert(v.held[kCars][kNotAsked].count == 1 && !v.held[kCars][kByObject].count);
      assert(v.held[kMapProps][kUnusedGame].count == 1 && !v.held[kMapProps][kUnusedGame].gfx && v.held[kMapProps][kUnusedGame].model == 8 * MB);
      const std::string l = memHoldLine(v);
      assert(l.find("textures: needed by another file 1 3 MB 1 MB") != std::string::npos);
      assert(l.find("unused yours 1 7 MB 0 MB. map and props: ") != std::string::npos);
      assert(l.find("check failed 1 6 MB 1 MB") != std::string::npos && l.find("mods folder") == std::string::npos);
      assert(!h.finish().held[kCars][kNotAsked].count); }   // the next count starts from nothing
    puts("mem_use: 6 groups ok");
    return 0;
}
