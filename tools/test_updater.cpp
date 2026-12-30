// The updater against a pretend GitHub: it may only ever put in a whole file whose hash is right, over
// https, and must put the old one back when anything goes wrong. Works in its own temporary folder.
#undef NDEBUG
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#include <bcrypt.h>
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

static std::string g_api, g_file; static size_t g_pos, g_served; static bool g_isApi; static long long g_cutAt = -1; static DWORD g_status = 200; static size_t g_endless = 0; static int g_boxes = 0;
static HINTERNET fOpen(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, DWORD) { return (HINTERNET)1; }
static BOOL fTime(HINTERNET, int, int, int, int) { return TRUE; }
static HINTERNET fConn(HINTERNET, LPCWSTR h, INTERNET_PORT, DWORD) { g_isApi = !wcscmp(h, L"api.github.com"); g_pos = g_served = 0; return (HINTERNET)2; }
static HINTERNET fReq(HINTERNET, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR*, DWORD) { return (HINTERNET)3; }
static BOOL fSend(HINTERNET, LPCWSTR, DWORD, LPVOID, DWORD, DWORD, DWORD_PTR) { return TRUE; }
static BOOL fRecv(HINTERNET, LPVOID) { return TRUE; }
static BOOL fHdr(HINTERNET, DWORD, LPCWSTR, LPVOID b, LPDWORD, LPDWORD) { *(DWORD*)b = g_status; return TRUE; }
static BOOL fClose(HINTERNET) { return TRUE; }
static BOOL fRead(HINTERNET, LPVOID b, DWORD n, LPDWORD got)
{
    if (g_endless) { if (g_served >= g_endless) { *got = 0; return TRUE; } memset(b, 'x', n); g_served += n; *got = n; return TRUE; }
    const std::string& s = g_isApi ? g_api : g_file;
    if (!g_isApi && g_cutAt >= 0 && (long long)g_pos >= g_cutAt) { SetLastError(12030); return FALSE; }
    size_t k = (std::min)((size_t)n, s.size() - g_pos); if (!g_isApi && g_cutAt >= 0) k = (std::min)(k, (size_t)(g_cutAt - g_pos));
    memcpy(b, s.data() + g_pos, k); g_pos += k; g_served += k; *got = (DWORD)k; return TRUE;
}
static int fBox(HWND, LPCSTR, LPCSTR, UINT) { ++g_boxes; return IDYES; }
static HINSTANCE fShell(HWND, LPCSTR, LPCSTR, LPCSTR, LPCSTR, INT) { return (HINSTANCE)33; }
#define WinHttpOpen fOpen
#define WinHttpSetTimeouts fTime
#define WinHttpConnect fConn
#define WinHttpOpenRequest fReq
#define WinHttpSendRequest fSend
#define WinHttpReceiveResponse fRecv
#define WinHttpQueryHeaders fHdr
#define WinHttpReadData fRead
#define WinHttpCloseHandle fClose
#undef MessageBoxA
#define MessageBoxA fBox
#undef ShellExecuteA
#define ShellExecuteA fShell
#include "features/update.cpp"

static std::string slurp(const std::string& p) { std::string o; if (FILE* f = openFile(p, "rb")) { char b[8192]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) o.append(b, n); fclose(f); } return o; }
static void spit(const std::string& p, const std::string& d) { FILE* f = openFile(p, "wb"); assert(f); fwrite(d.data(), 1, d.size(), f); fclose(f); }

int main()
{
    char tmp[MAX_PATH]; GetTempPathA(MAX_PATH, tmp); std::string dir = std::string(tmp) + "texoverride_updater\\"; CreateDirectoryA(dir.c_str(), nullptr);
    char sys[MAX_PATH]; GetSystemDirectoryA(sys, MAX_PATH);
    // Two small DLLs every Windows has: one is "installed", the other is "the new version".
    const std::string oldOne = slurp(std::string(sys) + "\\version.dll"), newOne = slurp(std::string(sys) + "\\msimg32.dll").size() > 30000 ? slurp(std::string(sys) + "\\msimg32.dll") : slurp(std::string(sys) + "\\winmm.dll");
    assert(oldOne.size() > 10000 && newOne.size() > 30000);
    const std::string asi = dir + "texoverride.asi", url = "https://h/d/texoverride.asi";
    spit(dir + "h", newOne); const std::string sha = sha256File(dir + "h"); deleteFile(dir + "h"); assert(sha.size() == 64);
    g_set.autoUpdate = true;
    auto answer = [&](const std::string& tag, const std::string& h, const std::string& u) { return "{\"tag_name\":\"" + tag + "\",\"assets\":[{\"name\":\"texoverride.zip\",\"digest\":\"sha256:" + std::string(64, 'b') + "\",\"browser_download_url\":\"https://x/z.zip\"},{\"name\":\"texoverride.asi\",\"digest\":\"sha256:" + h + "\",\"browser_download_url\":\"" + u + "\"}],\"body\":\"notes\"}"; };
    auto result = [&] {
        if (g_self) { FreeLibrary(g_self); g_self = nullptr; }
        deleteFile(asi + ".old"); deleteFile(asi + ".download"); deleteFile(asi); spit(asi, oldOne);
        g_self = LoadLibraryExW(widen(asi).c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES); assert(g_self);
        updateCheck(); const std::string now = slurp(asi); assert(!fileExists(asi + ".download"));
        return now == newOne ? 'n' : now == oldOne ? 'o' : '?';
    };
    g_file = newOne; g_api = answer("v9.9.9", sha, url); assert(result() == 'n');
    g_cutAt = 20000; assert(result() == 'o'); g_cutAt = -1;                                 // connection lost
    g_file = newOne.substr(0, newOne.size() / 2); assert(result() == 'o'); g_file = newOne;  // short, but no error
    g_api = answer("v9.9.9", std::string(64, 'c'), url); assert(result() == 'o');           // another file
    g_api = answer("v9.9.9", sha, "http://h/d"); assert(result() == 'o');                   // not https
    g_api = answer("v9.9.9", sha, url); g_status = 404; assert(result() == 'o'); g_status = 200;
    g_api = answer("v0.0.1", sha, url); assert(result() == 'o');                            // older
    g_api = "{\"tag_name\":null,\"assets\":[]}"; assert(result() == 'o');
    const std::string whole = answer("v9.9.9", sha, url);
    for (size_t i = 0; i <= whole.size(); ++i) { const Release r = parseRelease(whole.substr(0, i)); assert(r.sha.empty() || r.sha == sha); assert(r.url.find("zip") == std::string::npos); }

    // The finished file cannot be moved into place: the old one has to come back.
    if (g_self) { FreeLibrary(g_self); g_self = nullptr; }
    deleteFile(asi + ".old"); deleteFile(asi); spit(asi, oldOne); g_self = LoadLibraryExW(widen(asi).c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    static HANDLE held = INVALID_HANDLE_VALUE; static std::wstring part; part = widen(asi + ".download"); g_api = whole;
    HANDLE t = CreateThread(nullptr, 0, [](LPVOID) -> DWORD { for (int i = 0; i < 400000 && held == INVALID_HANDLE_VALUE; ++i) held = CreateFileW(part.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr); return 0; }, nullptr, 0, nullptr);
    updateCheck(); WaitForSingleObject(t, INFINITE); CloseHandle(t);
    { const std::string now = slurp(asi); assert(now == oldOne || now == newOne); if (held != INVALID_HANDLE_VALUE) { assert(now == oldOne); CloseHandle(held); } }
    deleteFile(asi + ".download");

    g_file.assign(80u << 20, 'x'); assert(result() == 'o' && g_served < (52u << 20)); g_file = newOne;       // stops, does not fill the disk
    g_endless = 1u << 30; assert(fetchLatestRelease().empty() && g_served < (8u << 20)); g_endless = 0;
    if (g_self) FreeLibrary(g_self);
    deleteFile(asi + ".old"); deleteFile(asi); RemoveDirectoryA(dir.c_str());
    puts("updater: ok");
    return 0;
}
