// The texture cleaner against a pretend game: it must never drop something in use, must stop when
// there is room, and must back off when it is not helping.
#undef NDEBUG
#include "streaming/cleaner.h"
#include <cassert>
#include <cstdio>
#include <vector>

struct Tex { uint32_t handle = 7; uint64_t object = 1; bool mine = false; uint64_t born = 0; uint32_t flags = 0; bool held = false; uint64_t size = 4ull << 20; int kind = 0; };

static uint64_t g_now;
struct Fake : CleanGame {
    std::vector<Tex> t;
    uint64_t used = 0;
    double ms = 0;
    bool keepsMemory = false, lies = false, refuses = false, lost = false;
    int drops = 0;
    uint32_t first() override { return lost ? 0 : 100; }
    uint32_t end() override { return lost ? 0 : 100 + (uint32_t)t.size(); }
    Tex& at(uint32_t i) { assert(i >= 100 && i < 100 + t.size()); return t[i - 100]; }
    uint32_t flags(uint32_t i) override { ms += 0.001; return at(i).flags; }
    bool ready(uint32_t i) override { return lies || (modelLies && at(i).kind) || (!at(i).held && !(at(i).flags & 0xFFFC)); }
    uint64_t bytes(uint32_t i) override { return at(i).size; }
    int kind(uint32_t i) override { return at(i).kind; }
    uint64_t least = 28000;
    bool modelLies = false; int modelDrops = 0;
    uint32_t handle(uint32_t i) override { return at(i).handle; }
    uint64_t object(uint32_t i) override { return at(i).object; }
    bool ours(uint32_t i) override { return at(i).mine; }
    struct Note { uint32_t i, parked; int back; };
    std::vector<Note> notes;
    void note(uint32_t i, uint32_t p, uint64_t, int b) override { notes.push_back({ i, p, b }); }
    bool drop(uint32_t i) override
    {
        Tex& x = at(i);
        assert(x.handle && !x.mine && g_now - x.born >= (x.kind ? 58000 : least));            // never one that was only just loaded
        assert((x.flags & 3) == 1);                                        // loaded
        assert(!x.held && !(x.flags & 0xFFFC) && !((x.flags >> 16) & 0x40FF));   // and nobody wants it
        if (refuses) return false;
        x.flags = 0; ++drops; modelDrops += x.kind != 0;
        if (!keepsMemory) used -= x.size;
        return true;
    }
    double clockMs() override { return ms; }
    void load(size_t k) { if (!(t[k].flags & 3)) used += t[k].size; t[k].flags |= 1; }
};

static const uint64_t CAP = 4000ull << 20;

// 1,000 textures of 4 MB: 200 that others depend on, 100 on a live object, 50 a script asked for,
// 650 parked.
static Fake world()
{
    Fake f;
    f.t.resize(1000);
    for (size_t k = 0; k < 1000; ++k) {
        f.load(k);
        if (k < 200) f.t[k].flags |= 1 << 2;
        else if (k < 300) f.t[k].held = true;
        else if (k < 350) f.t[k].flags |= 0x10u << 16;
    }
    return f;
}

static void run(Cleaner& c, Fake& f, int seconds, bool allowed = true, void (*each)(Fake&, int) = nullptr)
{
    for (int i = 0; i < seconds * 20; ++i) {
        g_now += 50;
        if (each) each(f, i);
        const uint64_t before = c.cleanedBytes; const uint32_t n = c.cleanedCount; const size_t told = f.notes.size();
        c.tick(f, g_now, f.used, CAP, allowed);
        assert(c.cleanedBytes - before <= Cleaner::kFrameMax * (c.hard ? 2 : 1) + (4ull << 20) && c.cleanedCount - n <= (uint32_t)Cleaner::kFrameDrops * (c.hard ? 2 : 1));
        assert(f.notes.size() - told <= (size_t)Cleaner::kFrameNotes);
    }
}

int main()
{
    { // 1. full pool: only parked ones go, and only until there is room (drop() checks each one)
        Fake f = world(); Cleaner c;
        run(c, f, 20);
        assert(c.proven && c.parkedCount == 650 && c.parkedBytes == 650 * (4ull << 20));
        assert(f.drops == 0);                                    // 30 seconds have not passed
        run(c, f, 300);
        assert(f.drops > 0 && f.used <= CAP * 0.86);
        assert(f.used >= CAP * 0.70);                            // and it stopped
        const int d = f.drops; run(c, f, 60); assert(f.drops == d);
        assert(c.state == Cleaner::Watching);
    }
    { // 2. room left: nothing is touched, but it is measured
        Fake f = world(); for (size_t k = 400; k < 1000; ++k) { f.used -= f.t[k].size; f.t[k].flags = 0; }
        Cleaner c; run(c, f, 120); assert(f.drops == 0 && c.parkedCount == 50);
    }
    { // 3. switched off
        Fake f = world(); Cleaner c; run(c, f, 120, false); assert(f.drops == 0 && c.parkedCount == 650);
    }
    { // 4. a check that contradicts the counts is never used again
        Fake f = world(); f.lies = true; Cleaner c; run(c, f, 120);
        assert(f.drops == 0 && c.distrust && !c.proven && c.state == Cleaner::GaveUp);
    }
    { // 5. too little to prove the check with: no drops
        Fake f = world(); for (size_t k = 0; k < 160; ++k) f.t[k].flags = 1;
        Cleaner c; run(c, f, 120); assert(f.drops == 0 && !c.proven);
    }
    { // 6. no effect to be seen: a rest after every third round, but never for good
        Fake f = world(); f.keepsMemory = true; Cleaner c; for (int k = 0; k < 600 && c.gapSeconds != 120; ++k) run(c, f, 1);
        assert(c.gapSeconds == 120);
        const int d = f.drops; assert(d > 0 && d <= 3 * 129 + 8 && c.state != Cleaner::GaveUp);
        run(c, f, 60); assert(f.drops == d);                      // resting
        run(c, f, 300); assert(f.drops > d);
    }
    { // 7. in use for a moment every few seconds: the clock starts again each time
        Fake f = world(); Cleaner c;
        run(c, f, 200, true, [](Fake& g, int i) { for (size_t k = 350; k < 1000; ++k) g.t[k].held = (i / 100) % 4 == 0; });
        assert(f.drops == 0 && c.proven);
    }
    { // 8. what comes straight back is left alone, the rest still goes, without waiting longer
        Fake f = world(); Cleaner c;
        run(c, f, 600, true, [](Fake& g, int i) { if (i % 100 == 0) for (size_t k = 350; k < 1000; k += 3) g.load(k); });
        assert(c.cameBack > 0 && c.idleSeconds == 30 && f.used <= CAP * 0.86);
        int kept = 0; for (size_t k = 350; k < 1000; k += 3) kept += (f.t[k].flags & 3) == 1;
        assert(kept == 217);                                     // every third one, all of them in
        const int d = f.drops; run(c, f, 300, true, [](Fake& g, int i) { if (i % 100 == 0) for (size_t k = 350; k < 1000; k += 3) g.load(k); });
        assert(f.drops == d);
    }
    { // 9. a "no" from the game is counted, not counted as cleaned
        Fake f = world(); f.refuses = true; Cleaner c; run(c, f, 100);
        assert(c.refused > 0 && c.cleanedBytes == 0 && f.drops == 0);
    }
    { // 10. all of it comes back every time: dropped once per quarter of an hour at most
        Fake f = world(); Cleaner c;
        run(c, f, 3600, true, [](Fake& g, int i) { if (i % 200 == 0) for (size_t k = 350; k < 1000; ++k) g.load(k); });
        printf("  gap %u s, idle %u s, %u rounds, %d drops\n", c.gapSeconds, c.idleSeconds, c.rounds, f.drops); assert(f.drops <= 650 * 4);
    }
    { // 13. replaced between two sweeps, never seen gone: the wait starts again (drop() checks the age)
        g_now += 1000000; Fake f = world(); Cleaner c;
        run(c, f, 300, true, [](Fake& g, int i) { if (i % 140 == 139) for (size_t k = 350; k < 1000; ++k) { ++g.t[k].object; g.t[k].born = g_now; } });
        assert(c.proven && f.drops == 0);
        run(c, f, 100); assert(f.drops > 0);
    }
    { // 14. replaced after the last sweep, right before the drop
        g_now += 1000000; Fake f = world(); f.used = CAP / 2; Cleaner c; run(c, f, 60); assert(f.drops == 0);
        for (size_t k = 350; k < 1000; ++k) { ++f.t[k].object; f.t[k].born = g_now; }
        f.used = CAP; run(c, f, 25); assert(f.drops == 0); run(c, f, 30); assert(f.drops > 0);
    }
    { // 15. the player's own files, files that cannot be loaded again, and slots that cannot be read
        g_now += 1000000; Fake f = world();
        for (size_t k = 350; k < 1000; ++k) { if (k % 3 == 0) f.t[k].mine = true; else if (k % 3 == 1) f.t[k].handle = 0; else f.t[k].object = 0; }
        Cleaner c; run(c, f, 300); assert(c.proven && f.drops == 0);
    }
    { // 16. a freeze of 40 s does not count as waiting, and neither does the time before it
        g_now += 1000000; Fake f = world(); Cleaner c; run(c, f, 20); g_now += 40000; run(c, f, 25); assert(f.drops == 0);
        run(c, f, 15); assert(f.drops > 0);
    }
    { // 17. one in three comes back 4 s later, for ten minutes: each is counted once, and the wait stays 30 s
        g_now += 1000000; Fake f = world(); f.t.resize(20000); for (size_t k = 1000; k < 20000; ++k) { f.t[k].size = 1 << 20; f.t[k].flags = 1; }
        static std::vector<uint64_t> gone; gone.assign(20000, 0);
        f.used = CAP; f.keepsMemory = true; Cleaner c;
        run(c, f, 600, true, [](Fake& g, int) { for (size_t k = 350; k < 20000; k += 3) { if (g.t[k].flags & 3) continue; if (!gone[k]) gone[k] = g_now; else if (g_now - gone[k] >= 4000) { g.t[k].flags = 1; g.t[k].held = true; gone[k] = 0; } } });
        printf("  one in three back: idle %u s, %u dropped, %u back\n", c.idleSeconds, c.cleanedCount, c.cameBack);
        assert(c.idleSeconds == 30 && c.cleanedCount > 500 && c.cameBack * 100 > c.cleanedCount * 25 && c.cameBack * 100 < c.cleanedCount * 40);
    }
    { // 18. notes: back after 30 s, back after 300 s, never, and a slot that went to another file
        g_now += 1000000; Fake f = world(); for (size_t k = 354; k < 1000; ++k) f.t[k].held = true;
        Cleaner c; while (f.drops < 4) run(c, f, 1);
        run(c, f, 30); f.t[350].flags = 1; run(c, f, 270); f.t[351].flags = 1; f.t[353].flags = 1; f.t[353].handle = 9; run(c, f, 400);
        int fast = 0, late = 0, never = 0; for (auto& n : f.notes) { if (n.back < 0) never += n.i == 452; else if (n.back <= 60) fast += n.i == 450; else late += n.i == 451; }
        assert(fast == 1 && late == 1 && never == 1 && f.notes.size() == 3 && c.cameBack == 1 && c.lateBack == 1);
    }
    { // 19. a first round that did not make room is followed at once, not after a minute
        g_now += 1000000; Fake f = world(); f.used = CAP * 2; Cleaner c; while (c.rounds < 1) run(c, f, 1);
        for (int k = 0; k < 25 && c.rounds < 2; ++k) run(c, f, 1);
        assert(c.rounds == 2);
    }
    { // 20. the wait comes down again: most of it comes back at first, later nothing does, or nothing is let go of at all
        for (bool quiet : { false, true }) {
            g_now += 1000000; Fake f = world(); f.t.resize(20000); for (size_t k = 1000; k < 20000; ++k) { f.t[k].size = 1 << 20; f.t[k].flags = 1; }
            static std::vector<uint64_t> gone; gone.assign(20000, 0);
            f.used = CAP; f.keepsMemory = true; Cleaner c;
            run(c, f, 300, true, [](Fake& g, int) { for (size_t k = 350; k < 20000; ++k) { if ((g.t[k].flags & 3) || k % 10 == 0) continue; if (!gone[k]) gone[k] = g_now; else if (g_now - gone[k] >= 4000) { g.t[k].flags = 1; g.t[k].held = true; gone[k] = 0; } } });
            assert(c.idleSeconds > 30 && c.idleSeconds <= 120);
            if (quiet) f.used = CAP / 2; else for (size_t k = 350; k < 20000; ++k) { f.t[k].held = false; f.t[k].flags = 1; }
            run(c, f, 1900); assert(c.idleSeconds == 30);
        }
    }
    { // 21. the same place in memory, but read from another file: that is a new one too
        g_now += 1000000; Fake f = world(); Cleaner c;
        run(c, f, 300, true, [](Fake& g, int i) { if (i % 140 == 139) for (size_t k = 350; k < 1000; ++k) { ++g.t[k].handle; g.t[k].born = g_now; } });
        assert(c.proven && f.drops == 0);
        g_now += 1000000; Fake f2 = world(); f2.used = CAP / 2; Cleaner c2; run(c2, f2, 60);
        for (size_t k = 350; k < 1000; ++k) { ++f2.t[k].handle; f2.t[k].born = g_now; }
        f2.used = CAP; run(c2, f2, 25); assert(f2.drops == 0); run(c2, f2, 30); assert(f2.drops > 0);
    }
    { // 22. the last ones of a round's list, replaced and swept again before their turn: the list is out of date
        g_now += 1000000; Fake f = world(); f.keepsMemory = true; for (size_t k = 350; k < 1000; ++k) f.t[k].size = 1 << 20;
        static bool swapped; swapped = false; Cleaner c;
        run(c, f, 55, true, [](Fake& g, int) { if (swapped || !g.drops) return; swapped = true; for (size_t k = 350; k < 600; ++k) { ++g.t[k].object; g.t[k].born = g_now; } });
        assert(swapped && f.drops > 300 && f.drops <= 400);
    }
    { // 23. seven in ten come back at once, the rest just after their minute: more than half, so it waits longer, two minutes at most
        g_now += 1000000; Fake f = world(); f.t.resize(20000); for (size_t k = 1000; k < 20000; ++k) { f.t[k].size = 1 << 20; f.t[k].flags = 1; }
        static std::vector<uint64_t> gone; gone.assign(20000, 0);
        f.used = CAP; f.keepsMemory = true; Cleaner c;
        run(c, f, 600, true, [](Fake& g, int) { for (size_t k = 350; k < 20000; ++k) { if (g.t[k].flags & 3) continue; if (!gone[k]) gone[k] = g_now; else if (g_now - gone[k] >= (k % 10 < 7 ? 4000u : 61000u)) { g.t[k].flags = 1; g.t[k].held = true; gone[k] = 0; } } });
        printf("  seven in ten back: idle %u s, %u dropped, %u back, %u late\n", c.idleSeconds, c.cleanedCount, c.cameBack, c.lateBack);
        assert(c.idleSeconds > 30 && c.idleSeconds <= 120 && c.cleanedCount > 500 && c.lateBack > 100);
    }
    { // 24. nine in ten come back and the rest never do: waiting longer is right, and one that stays away counts once
        g_now += 1000000; Fake f = world(); f.t.resize(20000); for (size_t k = 1000; k < 20000; ++k) { f.t[k].size = 1 << 20; f.t[k].flags = 1; }
        static std::vector<uint64_t> gone; gone.assign(20000, 0);
        f.used = CAP; f.keepsMemory = true; Cleaner c;
        run(c, f, 600, true, [](Fake& g, int) { for (size_t k = 350; k < 20000; ++k) { if ((g.t[k].flags & 3) || k % 10 == 0) continue; if (!gone[k]) gone[k] = g_now; else if (g_now - gone[k] >= 4000) { g.t[k].flags = 1; g.t[k].held = true; gone[k] = 0; } } });
        assert(c.idleSeconds == 120);
    }
    { // 25. a freeze after the list was made, wherever the sweep was: all of it was used meanwhile, so all of it waits again
        for (int ticks = 0; ticks < 45; ++ticks) {
            g_now += 1000000; Fake f = world(); f.used = CAP * 8 / 10; Cleaner c; run(c, f, 60);
            for (int k = 0; k < ticks; ++k) { g_now += 50; c.tick(f, g_now, f.used, CAP, true); }
            assert(c.proven && f.drops == 0);
            g_now += 40000; for (Tex& x : f.t) x.born = g_now;
            f.used = CAP; run(c, f, 25); assert(f.drops == 0);
            run(c, f, 15); assert(f.drops > 0);
        }
    }
    { // 26. the slots cannot be found for ten minutes: the list from before that is not used, then or later
        g_now += 1000000; Fake f = world(); f.used = CAP / 2; Cleaner c; run(c, f, 60);
        f.lost = true; run(c, f, 600); for (Tex& x : f.t) x.born = g_now;
        f.used = CAP; run(c, f, 3); assert(f.drops == 0);
        f.lost = false; run(c, f, 22); assert(f.drops == 0);
        run(c, f, 20); assert(f.drops > 0);
    }
    { // 27. the game refuses everything for an hour: each is asked for once per quarter of an hour
        g_now += 1000000; Fake f = world(); f.refuses = true; Cleaner c; run(c, f, 3600);
        assert(c.refused >= 650 && c.refused <= 650 * 4);
    }
    { // 28. a whole round runs out at the same moment: every drop is told once, a few per frame (run() checks that)
        g_now += 1000000; Fake f = world(); Cleaner c; run(c, f, 60); const size_t n = f.drops;
        assert(n > 50); run(c, f, 700);
        size_t never = 0; for (auto& t : f.notes) never += t.back < 0;
        assert(never == (size_t)f.drops && f.notes.size() == never);
    }
    { // 29. nothing can be told about any unused slot: that is said, and one readable slot is enough to take it back
        g_now += 1000000; Fake f = world(); for (Tex& x : f.t) x.object = 0;
        Cleaner c; run(c, f, 60); assert(c.blind && f.drops == 0);
        f.t[350].object = 1; run(c, f, 5); assert(!c.blind);
        Fake f2 = world(); for (Tex& x : f2.t) x.handle = 0; Cleaner c2; run(c2, f2, 10); assert(!c2.blind);   // made in memory: read fine
    }
    { // 11. the game's in-use check has to ask the file type, or it is not trusted
        const uint8_t call[] = { 0x48, 0x8B, 0x01, 0xFF, 0x50, 0x28, 0xC3, 0xCC }, jump[] = { 0x48, 0x8B, 0x01, 0xFF, 0xA0, 0x80, 0, 0, 0, 0xC3, 0xCC };
        assert(asksTheModule(call, sizeof call) && asksTheModule(jump, sizeof jump));
        const uint8_t none[] = { 0x48, 0x8B, 0x01, 0x33, 0xC0, 0xC3, 0xCC, 0xFF, 0x50, 0x28 };       // the call belongs to the next function
        const uint8_t inc[] = { 0xFF, 0x40, 0x10, 0xC3, 0xCC }, direct[] = { 0xFF, 0xD0, 0xC3, 0xCC };  // counts something up; calls a register
        assert(!asksTheModule(none, sizeof none) && !asksTheModule(inc, sizeof inc) && !asksTheModule(direct, sizeof direct) && !asksTheModule(call, 0));
    }
    { // 30. wanted again, or gone, between the last sweep and its turn: asked again right there (drop() checks each)
        for (int what = 0; what < 4; ++what) {
            g_now += 1000000; Fake f = world(); f.used = CAP / 2; Cleaner c; run(c, f, 60); assert(f.drops == 0);
            for (size_t k = 350; k < 1000; ++k) {
                if (k % 2) continue;                                 // the other half may go
                if (what == 0) f.t[k].held = true;                   // on a live object
                if (what == 1) f.t[k].flags |= 1 << 2;               // another file depends on it
                if (what == 2) f.t[k].flags |= 0x10u << 16;          // a script asked for it
                if (what == 3) f.t[k].flags = 0;                     // the game let go of it itself
            }
            f.used = CAP; run(c, f, 60); assert(f.drops > 0);
            for (size_t k = 350; k < 1000; k += 2) assert(what == 3 || (f.t[k].flags & 3) == 1);
        }
    }
    { // 12. the block of slots that holds textures, wherever it starts and ends
        static int kinds[3]; static uint32_t from, to;
        auto at = [](void*, int i) -> void* { return (uint32_t)i < from ? &kinds[0] : (uint32_t)i < to ? &kinds[1] : &kinds[2]; };
        for (uint32_t total = 1; total < 40; ++total) for (from = 0; from < total; ++from) for (to = from + 1; to <= total; ++to) {
            uint32_t a = 99, b = 99; assert(typeRange(at, nullptr, &kinds[1], from, total, &a, &b) && a == from && b == to);
        }
        from = 5; to = 9; uint32_t a = 99, b = 99;
        assert(!typeRange(at, nullptr, &kinds[1], 4, 20, &a, &b) && !typeRange(at, nullptr, &kinds[1], 20, 20, &a, &b) && a == 99 && b == 99);
    }
    auto fresh = [] { Fake f = world(); for (Tex& x : f.t) x.born = g_now; return f; };   // drop() checks how old each one is
    auto hard = [] { Cleaner c; c.hard = true; c.start = 0.60; c.stop = 0.50; return c; };
    auto loaded = [](Fake& f, size_t from, size_t to) { size_t n = 0; for (size_t k = from; k < to; ++k) n += (f.t[k].flags & 3) == 1; return n; };
    { // 31. hard, room left: it still waits two minutes, starts at 60% and stops at 50%
        g_now += 1000000; Fake f = fresh(); f.least = 118000; f.used = (uint64_t)(CAP * 0.70); Cleaner c = hard();
        run(c, f, 115); assert(f.drops == 0); run(c, f, 100);
        assert(f.drops > 0 && f.used <= CAP * 0.60 && f.used >= CAP * 0.48);
    }
    { // 32. hard, over the limit: 15 seconds are enough, and it does not rest when nothing seems to help
        g_now += 1000000; Fake f = fresh(); f.least = 13000; f.used = CAP + (1ull << 20); Cleaner c = hard();
        run(c, f, 40); assert(f.drops > 50);
        g_now += 1000000; Fake f2 = fresh(); f2.least = 13000; f2.used = CAP * 2; f2.keepsMemory = true; Cleaner c2 = hard();
        run(c2, f2, 150); assert(f2.drops == 650);
    }
    { // 33. models: only once the check was seen to know about live objects, and not before a minute
        for (int held : { 0, 9, 10 }) {
            g_now += 1000000; Fake f = fresh(); f.least = 13000; f.used = CAP * 2;
            for (size_t k = 100; k < 200; ++k) f.t[k].kind = 1;            // others depend on these
            for (int k = 0; k < held; ++k) f.t[200 + k].kind = 1;          // these are on a live object
            for (size_t k = 600; k < 1000; ++k) f.t[k].kind = 1;           // and nobody needs these
            Cleaner c = hard(); run(c, f, 200);
            assert(c.kindProven[1] == (held == 10) && loaded(f, 600, 1000) == (held == 10 ? 0u : 400u));
            assert(loaded(f, 350, 600) == 0 && c.kindDropped[1] == (uint32_t)f.modelDrops && loaded(f, 0, 350) == 350);
        }
    }
    { // 34. a check that is wrong about models stops models for good, and textures go on
        g_now += 1000000; Fake f = fresh(); f.least = 13000; f.used = CAP * 2; f.modelLies = true;
        for (size_t k = 100; k < 200; ++k) f.t[k].kind = 2;
        for (size_t k = 600; k < 1000; ++k) f.t[k].kind = 2;
        Cleaner c = hard(); run(c, f, 200);
        assert(c.kindBad[2] && !c.kindProven[2] && !c.distrust && f.modelDrops == 0 && loaded(f, 350, 600) == 0);
        f.modelLies = false; run(c, f, 100); assert(f.modelDrops == 0);
    }
    { // 35. a model that was the only user of a texture: the texture follows
        g_now += 1000000; Fake f = fresh(); f.least = 13000; f.used = CAP * 2;
        for (size_t k = 100; k < 210; ++k) f.t[k].kind = 1;
        for (size_t k = 600; k < 1000; ++k) f.t[k].kind = k < 800 ? 1 : 0;
        for (size_t k = 800; k < 1000; ++k) f.t[k].flags |= 1 << 2;
        Cleaner c = hard();
        run(c, f, 300, true, [](Fake& g, int) { for (size_t k = 800; k < 1000; ++k) if ((g.t[k].flags & 0xFFFC) && !(g.t[k - 200].flags & 3)) g.t[k].flags &= ~0xFFFCu; });
        assert(loaded(f, 600, 1000) == 0);
    }
    { // 36. memory to spare but the game's file list nearly full: files go, small ones too, until there are enough places
        auto crowd = [](Cleaner& c, Fake& f, int s, int base) { int least = 99999; for (int i = 0; i < s * 20; ++i) { g_now += 50; const int left = base + f.drops * 10; least = left < least ? left : least; c.tick(f, g_now, f.used, CAP, true, left); } return least; };
        g_now += 1000000; Fake f = fresh(); f.least = 118000; for (Tex& x : f.t) x.size = 4096; f.used = CAP / 10;
        Cleaner c = hard(); crowd(c, f, 115, 3500); assert(f.drops == 0 && c.crowded);      // the long wait still counts
        crowd(c, f, 200, 3500); assert(f.drops >= 250 && f.drops <= 258 && !c.crowded && loaded(f, 0, 350) == 350);
        g_now += 1000000; Fake f2 = fresh(); f2.least = 28000; f2.used = CAP / 10; Cleaner c2 = hard();
        crowd(c2, f2, 60, 100); assert(f2.drops > 0);                                       // nearly none left: half a minute
        for (int left : { -1, 4000, 20000 }) {                                             // not known, or enough
            g_now += 1000000; Fake g = fresh(); g.used = CAP / 10; Cleaner d = hard();
            for (int i = 0; i < 6000; ++i) { g_now += 50; d.tick(g, g_now, g.used, CAP, true, left); } assert(!g.drops);
        }
        g_now += 1000000; Fake s = fresh(); s.used = CAP / 10; Cleaner e;                   // cleanup = yes does not do this
        for (int i = 0; i < 6000; ++i) { g_now += 50; e.tick(s, g_now, s.used, CAP, true, 50); } assert(!s.drops);
    }
    { // 37. cleanup = max as it is set up: nothing at 72% with 5,970 places left (the loss of 2027-01-01), yes at 86%, yes at 3,900 places
        auto real = [](double fill, int left) { g_now += 1000000; Fake f = world(); for (Tex& x : f.t) x.born = g_now; f.used = (uint64_t)(CAP * fill); Cleaner c; c.hard = true; c.start = 0.85; c.stop = 0.78;
            for (int i = 0; i < 6000; ++i) { g_now += 50; c.tick(f, g_now, f.used, CAP, true, left); } return f.drops; };
        assert(real(0.72, 5970) == 0); assert(real(0.86, 20000) > 0); assert(real(0.72, 3900) > 0); assert(real(0.84, -1) == 0);
    }
    puts("cleaner: 37 groups ok");
    return 0;
}
