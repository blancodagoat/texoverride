#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <unordered_map>
#include <vector>

// Decides which textures the game can let go of, and when. No game in here: cleanup.cpp connects
// it to the real one, tools/test_cleaner.cpp to a pretend one.
//
// It lets go of a few unused textures per frame. Lowering the whole texture budget for a moment
// (what moving the Extended Texture Budget slider does) empties the pool too, but the game does it
// all in one frame: 0.2 to 3.9 seconds of freeze per round in the flight of 2026-12-28.
//
// The rule that keeps this safe is that it never overrules the game. A texture is only dropped
// when the game's own "may this be deleted" check says yes, when nothing else depends on it,
// when nothing has asked to keep it, and when all of that has been true for a while. 0.8.24
// zeroed the in-use count first, dropped what was still on a ped, and crashed.
struct CleanGame {
    virtual ~CleanGame() = default;
    virtual uint32_t first() = 0;                // the range of slots that hold textures
    virtual uint32_t end() = 0;
    virtual uint32_t flags(uint32_t i) = 0;      // strStreamingInfo's second dword
    virtual bool     ready(uint32_t i) = 0;      // the game's own check
    virtual uint64_t bytes(uint32_t i) = 0;      // graphics memory it holds
    virtual uint32_t handle(uint32_t i) = 0;     // the file it is read from, 0 = made in memory, cannot be loaded again
    virtual uint64_t object(uint32_t i) = 0;     // what is loaded in the slot right now, 0 = cannot tell
    virtual bool     ours(uint32_t) { return false; }   // the player's own file: live reload works on those
    // What a drop led to. back: seconds until it was loaded again, -1 = not within ten minutes.
    virtual void     note(uint32_t /*i*/, uint32_t /*parkedSeconds*/, uint64_t /*bytes*/, int /*back*/) {}
    virtual bool     drop(uint32_t i) = 0;       // true if the game let go of it
    virtual int      kind(uint32_t) { return 0; }  // 0 = a texture file, 1 and up = a type of model
    virtual double   clockMs() = 0;              // for keeping a sweep inside its share of a frame
};

// Two checks on the real game that have to be right before anything is dropped. No game in them
// either, so the test can hand them made up code and lists.
bool asksTheModule(const uint8_t* code, size_t bytes);
typedef void* (*ModuleByIndex_t)(void* moduleMgr, int idx);
bool typeRange(ModuleByIndex_t moduleAt, void* modules, void* type, uint32_t base, uint32_t total, uint32_t* first, uint32_t* end);

class Cleaner {
public:
    enum State {
        Watching,    // nothing to do, or not allowed to
        Working,     // a round is running
        Settling,    // a round is over; waiting to see whether memory really went down
        GaveUp,      // the game's in-use check cannot be trusted, so nothing is dropped
    };

    // Once a frame, on the game's main thread. used and cap are the texture pool.
    // left: how many more files fit in the game's list of loaded files, -1 = not known.
    void tick(CleanGame& g, uint64_t nowMs, uint64_t used, uint64_t cap, bool allowed, int left = -1);

    State    state = Watching;
    bool     distrust = false;      // the check contradicted the in-use count; never drop anything
    uint32_t rounds = 0;
    uint32_t gapSeconds = 3;        // least time between rounds; grows if memory fills straight up again
    bool     proven = false;        // the check has been seen to agree with the in-use count
    uint64_t parkedBytes = 0;       // loaded, and nothing is using it (last full sweep)
    uint32_t parkedCount = 0, loadedCount = 0;
    uint64_t loadedBytes = 0;
    uint64_t cleanedBytes = 0;      // this session
    uint32_t cleanedCount = 0, refused = 0, cameBack = 0;
    uint32_t idleSeconds = 30;      // how long a texture has to sit unused; grows if they come back, and comes down again
    uint64_t roundBytes = 0;        // this round, or the last one
    int64_t  roundFreed = 0;        // how much the pool really went down by, last round
    uint32_t sweeps = 0;
    uint64_t backBytes = 0, lateBytes = 0;   // loaded again within a minute, within ten
    uint32_t lateBack = 0;
    bool     blind = false;         // last full sweep: plenty unused, but not for one of them could it be told what is loaded
    // Set once, before the first tick. hard: memory is kept further down, the wait gets shorter the
    // fuller it is, and there are no long rests. See cleanup = max.
    bool     hard = false;
    double   start = kStart, stop = kStop;
    static constexpr int kKinds = 4;
    bool     kindProven[kKinds] = {}, kindBad[kKinds] = {};   // 1 and up; textures have proven and distrust
    uint32_t kindDropped[kKinds] = {};
    uint64_t kindBytes[kKinds] = {};
    uint32_t waitFor(int kind) const;   // seconds it has to sit unused, as full as memory is now
    bool     crowded = false;       // hard only: that list is filling up, so files go even with memory to spare

    static constexpr double kStart = 0.85, kStop = 0.75;       // of the pool
    static constexpr uint64_t kRoundMax = 512ull << 20;
    static constexpr uint64_t kFrameMax = 24ull << 20;
    static constexpr int kFrameDrops = 4;
    // The game stops itself (ERR_STR_INFO_2) when the list is full. It has 32,768 places; on 2027-01-01
    // 278 were left after 14 minutes, with texture memory at 82%.
    static constexpr int kFewLeft = 4000, kEnoughLeft = 6000, kVeryFewLeft = 3000;
    static constexpr double kTight = 0.92;          // hard only: from here on everything goes twice as fast
    static constexpr uint32_t kModelWait = 60;      // seconds, however full it is: a model takes longer to be out of every list
    static constexpr uint32_t kHeldProof = 10;      // models a live object was seen to hold, before any is dropped
    static constexpr uint32_t kLeaveAlone = 900;    // seconds
    static constexpr uint32_t kIdleLeast = 30, kIdleMost = 120, kIdleEases = 600;   // seconds
    static constexpr uint32_t kJudged = 200;        // drops before the wait is looked at again
    static constexpr double kSweepMs = 0.15;
    static constexpr int kFrameNotes = 4;           // each one can be a log line
    static constexpr uint64_t kFreezeMs = 1000;     // no frame for this long: nobody saw what was used meanwhile

private:
    struct Cand { uint32_t i; uint32_t since; uint64_t bytes; };
    static bool wanted(uint32_t flags);
    void forgetWaits();
    void sweep(CleanGame& g, uint32_t now);
    void finishSweep(uint32_t now);
    void dropSome(CleanGame& g, uint32_t now, uint64_t used, uint64_t cap);

    struct Seen { uint32_t since = 0, handle = 0; uint64_t object = 0; };   // since: second it was first seen unused, 0 = in use
    struct Gone { uint32_t at, parked, handle; uint64_t bytes; bool back, counted; };
    struct Note { uint32_t i, parked; uint64_t bytes; int back; };
    std::vector<Seen> m_seen;
    std::unordered_map<uint32_t, Gone> m_dropped;        // slot -> what we dropped there, for ten minutes
    std::unordered_map<uint32_t, uint32_t> m_needed;     // slot -> second until which it is left alone, because it came straight back
    std::vector<Cand> m_found, m_cands;
    std::deque<Note> m_notes;       // a round's drops run out together, so they are told a few per frame
    uint32_t m_first = 0, m_end = 0, m_at = 0;
    bool     m_sweeping = false, m_madeRoom = false;
    void startRound(uint64_t nowMs, uint64_t used);
    void endRound(uint64_t cap);
    uint64_t m_play = 0, m_last = 0;   // time with frames in it: a freeze or a loading screen makes nothing unused
    uint64_t m_nextSweep = 0, m_settleUntil = 0, m_usedBefore = 0, m_usedLeast = 0, m_started = 0, m_ended = 0;
    uint64_t m_parkedB = 0, m_loadedB = 0;
    uint32_t m_parkedN = 0, m_loadedN = 0, m_dependedOn = 0, m_proof = 0, m_unreadN = 0;
    double   m_fill = 0;
    int      m_left = -1;
    bool tight() const { return m_fill >= kTight || (crowded && m_left < kVeryFewLeft); }
    uint32_t m_kindDepended[kKinds] = {}, m_kindHeld[kKinds] = {}, m_kindProof[kKinds] = {};
    uint32_t m_windowDrops = 0, m_windowBack = 0, m_idleSince = 0;
    int      m_kept = 0;
};
