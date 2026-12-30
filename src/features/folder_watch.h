#pragma once

#include <string>

// Waits for changes in a folder and everything under it. Windows' own notification, no polling.
class FolderWatch {
public:
    enum Result { Quiet, Changed, Gone };         // Gone: the folder itself was deleted, or cannot be watched any more

    ~FolderWatch() { close(); }
    bool open(const std::string& dir);            // UTF-8. False: GetLastError says why
    Result wait(unsigned long ms);                // Changed only once the writes have gone quiet
    void close();

private:
    void* m_h = nullptr;
};
