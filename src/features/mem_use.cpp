#include "features/mem_use.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

// Same folder, whichever way the slashes and capitals go.
static bool under(const char* path, const char* dir)
{
    if (!dir || !*dir) return false;
    for (; *dir; ++path, ++dir) {
        const char a = *path == '\\' ? '/' : (char)tolower((unsigned char)*path);
        const char b = *dir == '\\' ? '/' : (char)tolower((unsigned char)*dir);
        if (a != b) return false;
    }
    return true;
}

// The game's own folders. Everything else a raw streamer reads is a server's cache.
static bool gameDevice(const std::string& device)
{
    for (const char* own : { "platform", "common", "update", "x64" })
        if (device.compare(0, strlen(own), own) == 0) return true;
    return device.compare(0, 3, "dlc") == 0;
}

// The top half of a handle is the collection: 0 and 1 are loose files (1 is FiveM's own, for
// .ytd), 2 the player's FiveM mods folder, everything above that an archive of the game's.
// A server's file is called "compcache_nb:/resource/file.ytd" (or resources:, cache:, ...).
FileSource sourceOf(uint32_t handle, const char* path, const char* ourDir)
{
    FileSource s;
    if (!path) path = "";
    const std::string p = path;
    const size_t cut = p.find_last_of("/\\");
    s.file = cut == std::string::npos ? p : p.substr(cut + 1);
    const uint32_t from = handle >> 16;
    if (from == 2) { s.owner = Owner::Mods; return s; }
    if (from > 2 || !handle) return s;
    if (under(path, ourDir)) { s.owner = Owner::Yours; return s; }
    const size_t colon = p.find(":/");
    if (colon != std::string::npos && gameDevice(p.substr(0, colon))) return s;
    s.owner = Owner::Server;
    if (colon == std::string::npos || colon < 2) return s;   // one letter is a drive
    const size_t begin = colon + 2, end = p.find('/', begin);
    if (end != std::string::npos) s.resource = p.substr(begin, end - begin);
    return s;
}

MemKind kindOf(const char* ext)
{
    if (!strcmp(ext, "ytd")) return kTextures;
    if (!strcmp(ext, "ydr")) return kMapProps;
    if (!strcmp(ext, "ydd")) return kClothes;
    if (!strcmp(ext, "yft")) return kCars;
    return kOtherKind;
}

bool flagsLetGo(uint32_t flags)
{
    return (flags & 0xFFFC) == 0 && ((flags >> 16) & 0x40FF) == 0;
}

MemHold holdOf(uint32_t flags, Ready ready, Owner owner)
{
    if (flags & 0xFFFC) return kNeeded;
    if (!flagsLetGo(flags)) return kKept;
    if (ready == Ready::Fault) return kNotAsked;    // not the same as a "no" from the game
    if (ready == Ready::No) return kByObject;
    return owner == Owner::Server ? kUnusedServer : owner == Owner::Yours ? kUnusedYours
         : owner == Owner::Mods ? kUnusedMods : kUnusedGame;
}

void MemTally::hold(MemKind kind, MemHold why, uint64_t gfx, uint64_t model)
{
    if (kind >= kHeldKinds) return;
    HeldSum& s = m_use.held[kind][why];
    ++s.count;
    s.gfx += gfx;
    s.model += model;
}

static bool bigger(const MemItem& a, const MemItem& b)
{
    return a.bytes != b.bytes ? a.bytes > b.bytes : a.name < b.name;
}

void MemTally::add(const FileSource& from, uint64_t bytes, bool unused, MemKind kind)
{
    if (!bytes) return;
    (from.owner == Owner::Yours ? m_use.yours : from.owner == Owner::Server ? m_use.server
     : from.owner == Owner::Mods ? m_use.mods : m_use.game) += bytes;
    if (unused) m_use.unused += bytes;
    if (from.owner == Owner::Server) m_use.serverKinds[kind] += bytes;
    if (from.owner == Owner::Game) m_use.gameKinds[kind] += bytes;
    if (from.owner != Owner::Server) return;
    if (!from.resource.empty()) m_resources[from.resource] += bytes;
    if (from.file.empty()) return;
    m_use.named = true;
    if (m_files.size() == kMemTop && bytes <= m_files.back().bytes) return;
    const MemItem item{ from.file, bytes };
    m_files.insert(std::upper_bound(m_files.begin(), m_files.end(), item, bigger), item);
    if (m_files.size() > kMemTop) m_files.pop_back();
}

MemUse MemTally::finish()
{
    MemUse u = std::move(m_use);
    u.ready = true;
    u.files = std::move(m_files);
    for (auto& r : m_resources) u.resources.push_back({ r.first, r.second });
    std::sort(u.resources.begin(), u.resources.end(), bigger);
    if (u.resources.size() > kMemTop) u.resources.resize(kMemTop);
    *this = MemTally{};
    return u;
}

void MemClock::watch(uint64_t used, uint64_t cap, bool panelOpen)
{
    const bool passed = !m_full && used >= cap / 10 * 9;
    if (passed) m_full = true;
    else if (used < cap / 100 * 85) m_full = false;   // not at 89%, or hovering there would fill the log
    if (passed || (panelOpen && !m_open)) m_next = m_nextLog = 0;
    m_open = panelOpen;
}

bool MemClock::countNow(uint64_t nowMs, uint64_t used, uint64_t cap, bool panelOpen)
{
    return panelOpen ? nowMs >= m_next : used >= cap / 10 * 9 && nowMs >= m_nextLog;
}

bool MemClock::counted(uint64_t nowMs)
{
    m_next = nowMs + 2000;
    if (nowMs < m_nextLog) return false;
    m_nextLog = nowMs + 300000;
    return true;
}

std::string memSize(uint64_t bytes)
{
    char b[32];
    const double mb = bytes / 1048576.0;
    if (mb >= 1023.5) snprintf(b, sizeof b, "%.1f GB", mb / 1024);
    else if (bytes && mb < 1) snprintf(b, sizeof b, "<1 MB");
    else snprintf(b, sizeof b, "%.0f MB", mb);
    return b;
}

std::string memLine(const MemUse& u, uint64_t used)
{
    std::string s = "What fills texture memory: server files " + memSize(u.server) + ", the game's own " + memSize(u.game)
                  + ", yours " + memSize(u.yours);
    if (u.mods) s += ", FiveM mods folder " + memSize(u.mods);
    s += ", not in any loaded file " + memSize(u.unknown(used));
    if (u.knowsUnused) s += ". Loaded but not in use: " + memSize(u.unused);
    if (u.shapes) s += ". Shapes of the loaded models, counted in none of these: " + memSize(u.shapes);
    auto kinds = [&s](const char* what, const uint64_t* k) {
        s += std::string(what) + "textures " + memSize(k[kTextures]) + ", map and props " + memSize(k[kMapProps]) + ", clothes "
           + memSize(k[kClothes]) + ", cars " + memSize(k[kCars]) + ", other " + memSize(k[kOtherKind]);
    };
    if (u.knowsKinds) {
        kinds(". The game's own by type: ", u.gameKinds);
        kinds(". The server's by type: ", u.serverKinds);
    }
    auto list = [&s](const char* what, const std::vector<MemItem>& v) {
        for (size_t i = 0; i < v.size(); ++i) s += (i ? ", " : what) + v[i].name + " " + memSize(v[i].bytes);
    };
    list(". Biggest server resources: ", u.resources);
    list(". Biggest server files: ", u.files);
    return s;
}

// Each entry is: files, graphics memory, the rest of the file.
std::string memHoldLine(const MemUse& u)
{
    static const char* const kind[kHeldKinds] = { "textures", "map and props", "clothes", "cars" };
    static const char* const why[kMemHolds] = { "needed by another file", "asked to keep", "held by a live object",
        "unused game", "unused server", "unused yours", "unused mods folder", "check failed" };
    std::string s = "Why it stays loaded (files, graphics, other)";
    for (int k = 0; k < kHeldKinds; ++k) {
        s += std::string(k ? ". " : ": ") + kind[k] + ": ";
        for (int w = 0; w < kMemHolds; ++w) {
            const HeldSum& h = u.held[k][w];
            if ((w == kUnusedMods || w == kNotAsked) && !h.count) continue;   // normally nothing
            s += std::string(w ? ", " : "") + why[w] + " " + std::to_string(h.count) + " " + memSize(h.gfx) + " " + memSize(h.model);
        }
    }
    return s;
}
