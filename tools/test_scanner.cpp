// The startup scan on a real folder: which copy of a file wins, and what happens when it is broken.
#undef NDEBUG
#include <windows.h>
#include <cassert>
#include <cstdio>
#include "features/crash_saver.cpp"
#include "features/scanner.cpp"

void costReport(uint64_t, uint64_t, std::vector<std::pair<uint64_t, std::string>>&) {}      // only writes to the log

static std::string dir;
static void put(const std::string& rel, bool good)
{
    std::string p = dir; for (char c : rel) { if (c == '/') CreateDirectoryA(p.c_str(), nullptr); p += c == '/' ? '\\' : c; }
    const uint32_t head[4] = { good ? 0x37435352u : 1u, 165, 0, 0 };
    FILE* f = openFile(p, "wb"); assert(f); fwrite(head, 4, 4, f); fclose(f);
}
static std::string used(const char* slot) { auto it = g_bySlot.find(slot); return it == g_bySlot.end() ? "" : std::string(it->second).substr(dir.size()); }

int main()
{
    InitializeCriticalSection(&g_cs);
    char tmp[MAX_PATH]; GetTempPathA(MAX_PATH, tmp); dir = std::string(tmp) + "texoverride_scan\\"; CreateDirectoryA(dir.c_str(), nullptr); strcpy_s(g_overrideDir, dir.c_str());
    const char* files[] = { "a/one.ydr", "b/one.ydr", "a/two.ydr", "b_override/two.ydr", "a/three.ydr", "b_override/three.ydr", "a/four.ydr", "b/four.ydr", "a/five.ydr" };
    const bool good[] = { false, true, true, true, true, false, false, false, true };
    for (int i = 0; i < 9; ++i) put(files[i], good[i]);
    scanOverrides();
    assert(used("one.ydr") == "b/one.ydr");                // the first is broken, the second is not
    assert(used("two.ydr") == "b_override/two.ydr");       // both fine: the _override folder wins
    assert(used("three.ydr") == "a/three.ydr");            // unless its copy is broken
    assert(used("four.ydr").empty() && used("five.ydr") == "a/five.ydr" && g_ovs.size() == 4);
    for (const char* f : files) deleteFile(dir + f);
    for (const char* d : { "a", "b", "b_override" }) RemoveDirectoryA((dir + d).c_str());
    RemoveDirectoryA(dir.c_str());
    puts("scanner: ok");
    return 0;
}
