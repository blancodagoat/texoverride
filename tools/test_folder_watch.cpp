// Watching a real folder: files, folders moved in, and the folder itself deleted and made again.
#undef NDEBUG
#include "features/folder_watch.h"
#include "core/utils.h"
#include <windows.h>
#include <cassert>
#include <cstdio>

static std::string base;
static void put(const std::string& p) { FILE* f = openFile(p, "wb"); assert(f); fputs("x", f); fclose(f); }
static bool dir(const std::string& p) { return CreateDirectoryW(widen(p).c_str(), nullptr) != 0; }
static void move(const std::string& a, const std::string& b) { assert(MoveFileW(widen(a).c_str(), widen(b).c_str())); }

int main()
{
    char tmp[MAX_PATH]; GetTempPathA(MAX_PATH, tmp);
    base = std::string(tmp) + "texoverride_watch_" + std::to_string(GetCurrentProcessId());
    const std::string in = base + "\\in", out = base + "\\out";
    assert(dir(base) && dir(in) && dir(out) && dir(out + "\\pack")); put(out + "\\pack\\a.ytd");

    FolderWatch w;
    assert(!w.open(base + "\\nothing") && w.wait(0) == FolderWatch::Gone);
    assert(w.open(in) && w.wait(100) == FolderWatch::Quiet);
    put(in + "\\b.ytd"); assert(w.wait(3000) == FolderWatch::Changed);
    move(out + "\\pack", in + "\\pack"); assert(w.wait(3000) == FolderWatch::Changed);          // a whole pack, same drive
    move(in + "\\pack", in + "\\disabledpack"); assert(w.wait(3000) == FolderWatch::Changed);   // switched off
    assert(w.wait(100) == FolderWatch::Quiet);

    deleteFile(in + "\\disabledpack\\a.ytd"); deleteFile(in + "\\b.ytd");
    RemoveDirectoryW(widen(in + "\\disabledpack").c_str()); RemoveDirectoryW(widen(in).c_str());
    int looks = 0; while (w.wait(1000) != FolderWatch::Gone) assert(++looks < 5);
    w.close(); assert(dir(in) && w.open(in));
    put(in + "\\c.ytd"); assert(w.wait(3000) == FolderWatch::Changed);

    w.close(); deleteFile(in + "\\c.ytd");
    for (auto& d : { in, out, base }) RemoveDirectoryW(widen(d).c_str());
    puts("folder_watch: ok");
    return 0;
}
