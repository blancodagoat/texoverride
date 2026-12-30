// The crash saver's two files, through every order of events that matters.
#undef NDEBUG
#include <windows.h>
#include <cassert>
#include <cstdio>
#include "features/crash_saver.cpp"

static std::string slurp(const std::string& p) { std::string o; if (FILE* f = openFile(p, "rb")) { char b[8192]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) o.append(b, n); fclose(f); } return o; }
static void fresh() { SetFileAttributesW(widen(s_quarantine).c_str(), FILE_ATTRIBUTE_NORMAL); deleteFile(s_inflight); deleteFile(s_quarantine); s_keys.clear(); s_hot = 0; s_clearAt = 0; s_ran = true; s_journal = nullptr; s_keep = 0; s_unsaved.clear(); }
static std::vector<LiveOp> ops(const std::string& a) { LiveOp o; o.kind = LiveOp::Register; o.slot = a; return { o }; }
static void died() { if (s_journal) fclose(s_journal); s_journal = nullptr; s_hot = 0; s_clearAt = 0; s_keys.clear(); s_unsaved.clear(); crashSaverStartup(); }

int main()
{
    char tmp[MAX_PATH]; GetTempPathA(MAX_PATH, tmp); strcat_s(tmp, "texoverride_saver\\"); CreateDirectoryA(tmp, nullptr); strcpy_s(g_overrideDir, tmp);
    crashSaverInit();
    fresh(); journalBegin(); journalOne("aaaaaaaaaaaaaaaaaaaa.ytd"); journalOne("b.ytd"); assert(slurp(s_inflight) == "b.ytd\n");
    journalOnDetach(); died(); assert(isQuarantined("b.ytd") && !isQuarantined("aaaaaaaaaaaaaaaaaaaa.ytd") && slurp(s_inflight).empty());
    fresh(); journalBegin(); journalOne("b.ytd"); journalEnd(); assert(slurp(s_inflight).empty());
    fresh(); journalWrite(ops("l1.ytd")); journalWrite(ops("l2.ytd")); journalOnDetach(); assert(slurp(s_inflight) == "l1.ytd\nl2.ytd\n");
    s_clearAt = GetTickCount64() - 1; journalTick(true); assert(!slurp(s_inflight).empty()); journalTick(false); assert(slurp(s_inflight).empty());

    // the startup claim inside a live batch's thirty seconds: neither may wipe out the other
    fresh(); journalWrite(ops("l1.ytd")); journalBegin(); journalOne("s1.ytd"); journalOne("s2.ytd"); assert(slurp(s_inflight) == "l1.ytd\ns2.ytd\n");
    journalEnd(); assert(slurp(s_inflight) == "l1.ytd\n"); died(); assert(isQuarantined("l1.ytd") && !isQuarantined("s2.ytd"));

    // a quarantine list that cannot be written: the journal keeps the name until it can
    fresh(); if (FILE* f = openFile(s_quarantine, "wb")) fclose(f);
    SetFileAttributesW(widen(s_quarantine).c_str(), FILE_ATTRIBUTE_READONLY);
    if (FILE* f = openFile(s_inflight, "wb")) { fputs("bad.ytd\n", f); fclose(f); }
    died(); assert(isQuarantined("bad.ytd")); died(); assert(isQuarantined("bad.ytd"));
    // and through whole sessions: other files are claimed, one is added live, the game closes
    for (int i = 0; i < 4; ++i) {
        journalBegin(); journalOne("good.ytd"); assert(slurp(s_inflight) == "bad.ytd\ngood.ytd\n"); journalEnd(); assert(slurp(s_inflight) == "bad.ytd\n");
        journalWrite(ops("live.ytd")); s_clearAt = GetTickCount64() - 1; journalTick(false); assert(slurp(s_inflight) == "bad.ytd\n");
        journalOnDetach(); died(); assert(isQuarantined("bad.ytd") && !isQuarantined("good.ytd") && !isQuarantined("live.ytd"));
    }
    SetFileAttributesW(widen(s_quarantine).c_str(), FILE_ATTRIBUTE_NORMAL); died(); assert(slurp(s_quarantine) == "bad.ytd\n" && slurp(s_inflight).empty());

    fresh(); const std::string lng = std::string(600, 'k') + ".ytd"; journalWrite(ops(lng)); died(); assert(isQuarantined(lng) && s_keys.size() == 1);
    fresh(); puts("crash_saver: ok");
    return 0;
}
