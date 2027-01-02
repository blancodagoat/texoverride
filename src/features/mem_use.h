#pragma once

#include "core/types.h"
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

// What fills the game's texture memory, with no game in it: whose file each loaded thing is, and
// the biggest of the server's. mem_sweep.cpp feeds it; tools/test_mem_use.cpp runs it offline.

// Where a loaded file was read from. handle is the slot's, path what FiveM's raw streamer calls
// it ("" when it has no name for it), ourDir tex_overrides.
struct FileSource {
    Owner owner = Owner::Game;
    std::string resource;    // the server resource it came with, "" when the path does not say
    std::string file;        // the last part of the path
};
FileSource sourceOf(uint32_t handle, const char* path, const char* ourDir);

// What kind of file it is, by its extension. ydd is mostly clothes and hair, yft mostly vehicles.
enum MemKind { kTextures, kMapProps, kClothes, kCars, kOtherKind, kMemKinds };
MemKind kindOf(const char* ext);

struct MemItem { std::string name; uint64_t bytes = 0; };

// Why a loaded model or texture file is still there, so we know what could be dropped at all.
// The first that fits wins. kNotAsked: the game's in-use check faulted, so we do not know.
enum MemHold { kNeeded, kKept, kByObject, kUnusedGame, kUnusedServer, kUnusedYours, kUnusedMods, kNotAsked, kMemHolds };
enum class Ready { No, Yes, Fault };       // what the game's in-use check said
bool flagsLetGo(uint32_t flags);           // no other file depends on it and nothing asked to keep it
MemHold holdOf(uint32_t flags, Ready ready, Owner owner);   // ready and owner only count once the flags let go

constexpr int kHeldKinds = kCars + 1;      // textures, map and props, clothes, cars
struct HeldSum { uint64_t count = 0, gfx = 0, model = 0; };

constexpr size_t kMemTop = 5;

struct MemUse {
    bool ready = false;          // one full count is done
    bool named = false;          // the server's files could be told by name
    bool knowsUnused = false;
    uint64_t server = 0, game = 0, yours = 0, mods = 0;
    uint64_t unused = 0;         // of all four together: loaded, and nothing is using it
    uint64_t shapes = 0;         // of all loaded models: what they take beside their pictures, in no total above
    bool knowsKinds = false;
    uint64_t serverKinds[kMemKinds] = {}, gameKinds[kMemKinds] = {};
    std::vector<MemItem> resources, files;   // the server's biggest, at most kMemTop each
    HeldSum held[kHeldKinds][kMemHolds];     // counted in dev builds only

    uint64_t counted() const { return server + game + yours + mods; }
    // In use according to the game, but not in any loaded file.
    uint64_t unknown(uint64_t used) const { return used > counted() ? used - counted() : 0; }
};

class MemTally {
public:
    void add(const FileSource& from, uint64_t bytes, bool unused, MemKind kind = kOtherKind);
    void addShape(uint64_t bytes) { m_use.shapes += bytes; }
    void hold(MemKind kind, MemHold why, uint64_t gfx, uint64_t model);   // every loaded slot of those kinds, empty ones too
    MemUse finish();             // and starts over

private:
    MemUse m_use;
    std::unordered_map<std::string, uint64_t> m_resources;
    std::vector<MemItem> m_files;    // the biggest so far, biggest first
};

// When to count and when to write it down. Counts every two seconds while the panel is open, and
// writes a line when it opens, when memory passes 90%, and every five minutes while it stays there.
class MemClock {
public:
    bool countNow(uint64_t nowMs, uint64_t used, uint64_t cap, bool panelOpen);   // while no count is running
    void watch(uint64_t used, uint64_t cap, bool panelOpen);                      // every frame, before countNow
    bool counted(uint64_t nowMs);                                                 // a count is done: write it down?

private:
    uint64_t m_next = 0, m_nextLog = 0;
    bool m_open = false, m_full = false;
};

std::string memSize(uint64_t bytes);                      // "3.4 GB", "16 MB"
std::string memLine(const MemUse& u, uint64_t used);      // the line for the log
std::string memHoldLine(const MemUse& u);                 // the second line: why it is all still loaded
