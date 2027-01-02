#include "features/xray_panel.h"
#include "core/utils.h"
#include <algorithm>
#include <cstdio>

void trackCopy(Ov& ov, uint32_t which, uint32_t handle, uint32_t status)
{
    if (ov.copyAt != which) { ov.copyAt = which; ov.copySeen = 0; }
    if (status == 0) ov.copySeen = 0;                                // nothing in memory
    else if (status >= 2) { ov.copyHandle = handle; ov.copySeen = 1; }  // being read right now
    else if (!ov.copySeen) { ov.copyHandle = handle; ov.copySeen = 1; } // loaded between two looks
}

void copyWasThereFirst(Ov& ov, uint32_t which)
{
    ov.copyAt = which;
    ov.copyHandle = 0xFFFFFFFF;
    ov.copySeen = 1;
}

bool copyIsNotYours(const Ov& ov, uint32_t which)
{
    return ov.copySeen && ov.copyAt == which && ov.copyHandle != ov.handle;
}

// The top half of a handle is the collection it reads from (Cfx's Streaming.cpp): 0 is the game's
// loose file streamer, 1 is FiveM's own for .ytd, 2 is for the player's FiveM mods folder, and
// everything above that is an archive, which is the game's own copy.
Owner copyOwner(const Ov& ov)
{
    if (ov.copyHandle == ov.handle) return Owner::Yours;
    const uint32_t from = ov.copyHandle >> 16;
    return from < 2 ? Owner::Server : from == 2 ? Owner::Mods : Owner::Game;
}

namespace {

struct Rgba { uint8_t r, g, b, a; };
constexpr Rgba kBack{ 12, 14, 18, 225 }, kLine{ 255, 255, 255, 28 }, kText{ 236, 239, 244, 255 },
               kDim{ 140, 149, 163, 255 }, kAccent{ 94, 200, 255, 255 }, kGood{ 112, 219, 146, 255 },
               kWarn{ 255, 184, 77, 255 }, kBad{ 255, 107, 107, 255 }, kTrack{ 255, 255, 255, 30 },
               kFresh{ 94, 200, 255, 40 };

constexpr int kCols = 74;

struct Painter {
    std::vector<DrawCmd> out;
    float x0 = 0, font = 0;

    void rect(float x, float y, float w, float h, Rgba c)
    {
        if (w <= 0 || h <= 0) return;
        DrawCmd d;
        d.rect = true; d.x = x; d.y = y; d.w = w; d.h = h;
        d.rgba[0] = c.r; d.rgba[1] = c.g; d.rgba[2] = c.b; d.rgba[3] = c.a;
        out.push_back(std::move(d));
    }
    void text(int col, float y, const std::wstring& t, Rgba c)
    {
        if (t.empty()) return;
        DrawCmd d;
        d.x = x0 + col * font * kAdvance; d.y = y; d.h = font;
        d.rgba[0] = c.r; d.rgba[1] = c.g; d.rgba[2] = c.b; d.rgba[3] = c.a;
        d.text = t;
        out.push_back(std::move(d));
    }
    void textRight(int endCol, float y, const std::wstring& t, Rgba c) { text(endCol - (int)t.size(), y, t, c); }
};

// Keeps the end of a name, which is the part that tells two clothing files apart.
std::wstring fit(const std::string& s, size_t n)
{
    std::wstring w = widen(s);
    if (w.size() > n) w = L".." + w.substr(w.size() - (n - 2));
    return w;
}

std::wstring fmt(const char* f, double v)
{
    char b[64];
    _snprintf_s(b, _TRUNCATE, f, v);
    return widen(b);
}

std::wstring size(double gb) { return gb < 1 ? fmt("%.0f MB", gb * 1024) : fmt("%.1f GB", gb); }

std::wstring num(int n) { return std::to_wstring(n); }

// What fills texture memory: a line of totals, then the server's biggest on the left by resource
// and on the right by file.
float memBlock(Painter& p, const XrayData& d, float y, float row)
{
    const MemUse& m = d.mem;
    if (!m.ready) { p.text(0, y, L"Counting what fills it...", kDim); return y + row * 1.5f; }
    int col = 0;
    auto part = [&](uint64_t bytes, const wchar_t* what, Rgba c) {
        const std::wstring n = widen(memSize(bytes));
        p.text(col, y, n, c);
        col += (int)n.size() + 1;
        p.text(col, y, what, kDim);
        col += (int)wcslen(what) + 2;
    };
    part(m.server, L"server", kWarn);
    part(m.game, L"game", kText);
    part(m.yours, L"yours", kAccent);
    if (m.mods) part(m.mods, L"mods", kText);
    part(m.unknown((uint64_t)(d.usedGb * 1073741824.0)), L"unknown", kText);
    y += row;
    if (m.knowsUnused) {
        col = 0;
        part(m.unused, L"of that is loaded but not in use right now", kText);
        y += row;
    }
    y += row * 0.3f;
    if (m.knowsKinds) {
        static const wchar_t* const heads[kMemKinds] = { L"TEXTURES", L"MAP, PROPS", L"CLOTHES", L"CARS", L"OTHER" };
        auto kinds = [&](const wchar_t* who, const uint64_t* k, Rgba c) {
            p.text(0, y, who, kDim);
            for (int i = 0; i < kMemKinds; ++i) p.textRight(22 + i * 13, y, widen(memSize(k[i])), c);
            y += row;
        };
        for (int i = 0; i < kMemKinds; ++i) p.textRight(22 + i * 13, y, heads[i], kDim);
        y += row;
        kinds(L"server", m.serverKinds, kWarn);
        kinds(L"game", m.gameKinds, kText);
        y += row * 0.3f;
    }
    const size_t lines = std::max(m.resources.size(), m.files.size());
    if (lines) {
        p.text(0, y, L"BIGGEST SERVER RESOURCES", kDim);
        p.text(38, y, L"BIGGEST SERVER FILES", kDim);
        y += row;
    }
    auto item = [&](const std::vector<MemItem>& v, size_t i, int at, int end) {
        if (i >= v.size()) return;
        p.text(at, y, fit(v[i].name, 26), kText);
        p.textRight(end, y, widen(memSize(v[i].bytes)), kWarn);
    };
    for (size_t i = 0; i < lines; ++i) {
        item(m.resources, i, 0, 35);
        item(m.files, i, 38, kCols);
        y += row;
    }
    return y + row * 0.5f;
}

} // namespace

std::vector<DrawCmd> layoutXray(const XrayData& d, int screenW, int screenH)
{
    Painter p;
    const float s = std::min(screenH / 1080.0f, screenW / 1280.0f);
    p.font = 15.0f * s;
    const float row = 21.0f * s, pad = 16.0f * s, inner = kCols * p.font * kAdvance;
    const float w = inner + 2 * pad;
    const float left = screenW - w - 24.0f * s;
    const float top = 120.0f * s;   // under the clock and money most servers keep up there
    p.x0 = left + pad;
    p.rect(left, top, w, 1, kBack);   // the height is known at the end
    p.rect(left, top, w, 3.0f * s, kAccent);

    float y = top + pad;
    p.text(0, y, L"X-RAY", kAccent);
    p.text(7, y, L"texoverride " + widen(d.version), kDim);
    p.textRight(kCols, y, widen(d.key) + L" closes this", kDim);
    y += row * 1.5f;

    // texture memory: the bar is the whole pool, the bright part is this pack
    if (d.capGb > 0) {
        const float used = (float)std::min(1.0, d.usedGb / d.capGb);
        const float yours = std::min(used, (float)(d.yoursGb / d.capGb));
        const Rgba tone = used >= 0.9f ? kBad : used >= 0.75f ? kWarn : kGood;
        p.text(0, y, L"TEXTURE MEMORY", kDim);
        p.text(16, y, fmt("%.1f", d.usedGb) + L" of " + fmt("%.1f GB", d.capGb), tone);
        p.textRight(kCols, y, L"your files " + size(d.yoursGb), kAccent);
        y += row * 1.1f;
        p.rect(p.x0, y, inner, 10 * s, kTrack);
        p.rect(p.x0, y, inner * yours, 10 * s, kAccent);
        p.rect(p.x0 + inner * yours, y, inner * (used - yours), 10 * s, tone);
        y += 16 * s;
        const float slot = inner / kXrayHistory, tall = 30 * s;
        const size_t n = std::min(d.history.size(), (size_t)kXrayHistory);
        for (size_t i = 0; i < n; ++i) {
            const float v = std::max(0.0f, std::min(1.0f, d.history[d.history.size() - n + i]));
            const Rgba c = v >= 0.9f ? kBad : v >= 0.75f ? kWarn : kGood;
            p.rect(p.x0 + slot * (kXrayHistory - n + i), y + tall * (1 - v), slot * 0.7f, tall * v, { c.r, c.g, c.b, 110 });
        }
        y += tall + 3 * s;
        p.text(0, y, L"last minute", kDim);
        y += row * 1.5f;
        y = memBlock(p, d, y, row);
    }

    // one line of counts
    int col = 0;
    auto stat = [&](const std::wstring& n, const wchar_t* what, Rgba c) {
        p.text(col, y, n, c);
        col += (int)n.size() + 1;
        p.text(col, y, what, kDim);
        col += (int)wcslen(what) + 3;
    };
    stat(num(d.held), L"held", kGood);
    stat(num(d.inMemory), L"in memory", kText);
    stat(num(d.notYours), L"not yours", d.notYours ? kWarn : kText);
    if (d.halfTotal >= 0) stat(num(d.halfTotal), L"half installed", d.halfTotal ? kBad : kText);
    y += row * 1.2f;
    p.rect(p.x0, y, inner, std::max(1.0f, s), kLine);
    y += row * 0.5f;

    if (d.rows.empty()) {
        const wchar_t* why = !d.files   ? L"There are no files in tex_overrides."
                           : !d.claimed ? L"Waiting for the game to start streaming."
                                        : L"None of your files are in memory yet. Put one on, or look at one.";
        p.text(0, y, why, kText);
        y += row;
    }
    for (const auto& r : d.rows) {
        if (r.age >= 0 && r.age < 5) p.rect(left, y - 2 * s, w, row, kFresh);
        const size_t cut = r.slot.rfind('/');
        const std::string file = cut == std::string::npos ? r.slot : r.slot.substr(cut + 1);
        const std::string coll = cut == std::string::npos ? "" : r.slot.substr(0, cut);
        const wchar_t* who = r.owner == Owner::Yours ? L"YOURS" : r.owner == Owner::Server ? L"SERVER" : r.owner == Owner::Mods ? L"MODS" : L"GAME";
        p.text(0, y, who, r.owner == Owner::Yours ? kGood : kWarn);
        p.text(8, y, fit(file, 30), kText);
        p.text(39, y, fit(coll, 21), kDim);
        if (r.mb >= 0) p.textRight(67, y, r.mb < 0.05 ? std::wstring(L"<0.1") : fmt("%.1f", r.mb), r.mb >= 8 ? kWarn : kText);
        if (r.mb >= 0) p.text(68, y, L"MB", kDim);
        if (r.age >= 0 && r.age < 60) p.textRight(kCols, y, num(r.age) + L"s", kAccent);
        y += row;
    }
    if (d.inMemory > (int)d.rows.size() && !d.rows.empty()) {
        p.text(8, y, L"and " + num(d.inMemory - (int)d.rows.size()) + L" more", kDim);
        y += row;
    }
    for (const auto& h : d.halves) {
        p.text(0, y, L"HALF", kBad);
        p.text(8, y, fit(h, kCols - 8), kText);
        y += row;
    }

    y += row * 0.4f;
    p.text(0, y, L"In memory means the game loaded it, not that you are wearing it.", kDim);
    y += row + pad * 0.6f;
    p.out[0].h = y - top;
    return std::move(p.out);
}
