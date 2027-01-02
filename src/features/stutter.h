#pragma once

#include <cstdint>

// Writes down every stutter with what was going on at that moment, so the log can say whether
// the game was busy, waiting, loading, or short of texture memory. Reads and logs, nothing else.
void connectStutter();   // Setup(), on the loader thread, like every other event subscription
void stutterTick();      // game main thread, once a frame, before the plugin's own work
bool streamerCounts(int* pending, uint32_t* loaded);   // files asked for and not there yet, files loaded
void stutterOwnWork(double ms);   // game main thread: what the plugin itself used up, before or after that

// One frame against the usual one. Long on its own terms, so 30 fps is not one long stutter.
constexpr bool isStutter(double ms, double usualMs) { return ms >= 50.0 && ms >= usualMs * 2.5; }

// What a frame usually takes. Stutters do not count towards it, unless they do not stop: after 30 in
// a row this is simply how fast the game runs now.
struct UsualFrame {
    double ms = 0;
    int row = 0;
    constexpr bool stutter(double now)           // takes the frame in as well
    {
        if (now >= 10000) return false;          // a loading screen or a stopped PC
        const bool yes = ms > 0 && isStutter(now, ms);
        row = yes ? row + 1 : 0;
        if (!yes) ms = ms > 0 ? ms * 0.98 + now * 0.02 : now;
        else if (row > 30) ms = ms * 0.9 + now * 0.1;
        return yes;
    }
};

constexpr int stuttersIn(int frames, double from, double to)   // the game was at one speed and drops to another
{
    UsualFrame u; int n = 0;
    for (int i = 0; i < 100; ++i) u.stutter(from);
    for (int i = 0; i < frames; ++i) n += u.stutter(to);
    return n;
}
static_assert(stuttersIn(5000, 7, 60) < 60, "a long slow stretch is not one stutter after another");
static_assert(stuttersIn(20, 7, 60) == 20, "a bad second still is");
static_assert(stuttersIn(5, 7, 20000) == 0, "a pause is not a stutter");

static_assert(!isStutter(16, 7), "a normal dip");
static_assert(isStutter(60, 7), "a visible hitch");
static_assert(!isStutter(60, 40), "just slow");
static_assert(isStutter(500, 40), "slow and stuck");
