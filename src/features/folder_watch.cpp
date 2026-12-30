#include "features/folder_watch.h"
#include "core/utils.h"
#include <windows.h>

bool FolderWatch::open(const std::string& dir)
{
    close();
    // Folder names too: moving a pack in from the same drive changes nothing but the name of its folder.
    HANDLE h = FindFirstChangeNotificationW(widen(dir).c_str(), TRUE,
        FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE);
    if (h == INVALID_HANDLE_VALUE) return false;
    m_h = h;
    return true;
}

FolderWatch::Result FolderWatch::wait(unsigned long ms)
{
    if (!m_h) return Gone;
    const DWORD w = WaitForSingleObject(m_h, ms);
    if (w == WAIT_TIMEOUT) return Quiet;
    if (w != WAIT_OBJECT_0) return Gone;
    do {
        // Fails once the folder is deleted. The handle never fires again after that.
        if (!FindNextChangeNotification(m_h)) return Gone;
    } while (WaitForSingleObject(m_h, 500) == WAIT_OBJECT_0);
    return Changed;
}

void FolderWatch::close()
{
    if (m_h) FindCloseChangeNotification(m_h);
    m_h = nullptr;
}
