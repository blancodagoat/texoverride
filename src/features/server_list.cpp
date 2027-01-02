#include "features/server_list.h"
#include <algorithm>
#include <cstdio>

void ServerList::add(std::vector<ServerFile> count)
{
    if (count.empty()) return;
    ++m_counts;
    for (ServerFile& f : count) {
        Seen& s = m_seen[f.resource + '/' + f.file];
        ++s.loaded;
        if (f.used) ++s.used;
        // A file that was read once stays read, also when a later look came at a bad moment.
        if (!f.tex.known) f.tex = s.f.tex;
        f.bytes = std::max(f.bytes, s.f.bytes);
        s.f = std::move(f);
    }
}

static std::string cell(const std::string& s)
{
    if (s.find_first_of(",\"\r\n") == std::string::npos) return s;
    std::string q = "\"";
    for (char c : s) { if (c == '"') q += '"'; q += c; }
    return q + '"';
}

static std::string mb(uint64_t bytes)
{
    char b[32];
    snprintf(b, sizeof b, "%.1f", bytes / 1048576.0);
    return b;
}

std::string ServerList::csv() const
{
    std::vector<const Seen*> all;
    for (auto& s : m_seen) all.push_back(&s.second);
    std::sort(all.begin(), all.end(), [](const Seen* a, const Seen* b) {
        if (a->f.bytes != b->f.bytes) return a->f.bytes > b->f.bytes;
        return a->f.file != b->f.file ? a->f.file < b->f.file : a->f.resource < b->f.resource;
    });
    std::string s = "file,resource,type,MB,uncompressed MB,textures,biggest texture,format,times loaded,times in use,times checked,model MB\r\n";
    for (const Seen* p : all) {
        const ServerFile& f = p->f;
        s += cell(f.file) + ',' + cell(f.resource) + ',' + f.kind + ',' + mb(f.bytes) + ',';
        if (f.tex.known) {
            s += mb(f.tex.rawBytes) + ',' + std::to_string(f.tex.count) + ',';
            if (f.tex.count) s += std::to_string(f.tex.width) + 'x' + std::to_string(f.tex.height) + ',' + formatName(f.tex.format);
            else s += ',';
        }
        else s += "?,?,?,?";
        s += ',' + std::to_string(p->loaded) + ',' + std::to_string(p->used) + ',' + std::to_string(m_counts) + ',' + mb(f.shape) + "\r\n";
    }
    return s;
}
