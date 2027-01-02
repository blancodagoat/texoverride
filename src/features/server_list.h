#pragma once

#include "features/mem_use.h"
#include "streaming/textures_in.h"
#include <string>
#include <unordered_map>
#include <vector>

// Every server file seen in texture memory this session, for texoverride_server_files.csv: whoever
// runs the server can sort it and see which files are worth making smaller. No game in here;
// tools/test_server_list.cpp runs it offline.
struct ServerFile {
    std::string resource, file, kind;
    uint64_t bytes = 0;
    uint64_t shape = 0;          // a model without its pictures
    bool used = false;
    TexInfo tex;
};

class ServerList {
public:
    void add(std::vector<ServerFile> count);   // one full count of the memory
    std::string csv() const;                   // the biggest first

private:
    struct Seen { ServerFile f; int loaded = 0, used = 0; };
    std::unordered_map<std::string, Seen> m_seen;
    int m_counts = 0;
};
