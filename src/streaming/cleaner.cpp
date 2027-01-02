#include "streaming/cleaner.h"
#include <algorithm>

// flags: bits 0-1 status, 2-15 how many loaded files depend on this one, 16 up who asked to keep
// it (streaming.cpp has the list). Any dependent and any request means hands off. Bit 30 is one
// that Cfx clears before it forces an unload, so something set it for a reason.
bool Cleaner::wanted(uint32_t flags)
{
    return (flags & 0xFFFC) != 0 || ((flags >> 16) & 0x40FF) != 0;
}

// Nobody was looking for a while, so every wait starts again and the list made before that is void.
void Cleaner::forgetWaits()
{
    m_cands.clear();
    m_found.clear();
    for (Seen& s : m_seen) s.since = 0;
    m_sweeping = false;
}

// Measured on 2026-12-31 in real play: of what went after 30 s unused 26% came back, after 120 s 8%.
// So with room left it waits long, and only a full pool, where textures go missing, is worth guessing.
uint32_t Cleaner::waitFor(int kind) const
{
    if (!hard) return idleSeconds;
    const uint32_t s = (m_fill >= 1.0 ? 15 : tight() ? 30 : 120) * (idleSeconds / 30);
    return kind ? std::max(s, kModelWait) : s;
}

void Cleaner::tick(CleanGame& g, uint64_t nowMs, uint64_t used, uint64_t cap, bool allowed, int left)
{
    if (m_last) m_play += std::min<uint64_t>(nowMs - m_last, 250);
    if (m_last && nowMs - m_last > kFreezeMs) { forgetWaits(); m_nextSweep = 0; }
    m_last = nowMs;
    m_fill = cap ? (double)used / cap : 0;
    m_left = left;
    crowded = hard && left >= 0 && left < (crowded ? kEnoughLeft : kFewLeft);
    const uint32_t now = (uint32_t)(m_play / 1000) + 1;   // never 0, which means "in use"

    if (!distrust && !m_sweeping && nowMs >= m_nextSweep) {
        m_nextSweep = nowMs + 2000;
        const uint32_t a = g.first(), b = g.end();
        if (b > a) {
            if (a != m_first || b != m_end) { m_first = a; m_end = b; m_seen.assign(b - a, Seen{}); m_dropped.clear(); m_needed.clear(); m_cands.clear(); m_notes.clear(); }
            m_at = m_first;
            m_parkedB = m_loadedB = 0;
            m_parkedN = m_loadedN = m_dependedOn = m_unreadN = 0;
            for (int k = 0; k < kKinds; ++k) m_kindDepended[k] = m_kindHeld[k] = 0;
            m_found.clear();
            m_sweeping = true;
        }
        else forgetWaits();   // the slots cannot be found right now, so nothing checks the old list either
    }
    if (m_sweeping) sweep(g, now);
    for (int n = 0; n < kFrameNotes && !m_notes.empty(); ++n) {
        const Note t = m_notes.front();
        m_notes.pop_front();
        g.note(t.i, t.parked, t.bytes, t.back);
    }
    if (!cap) return;

    if (state == Watching && allowed && (crowded || used >= (uint64_t)(cap * start)) && (!rounds || nowMs - m_ended >= gapSeconds * 1000ull))
        startRound(nowMs, used);
    if (state == Working || state == Settling) m_usedLeast = std::min(m_usedLeast, used);
    if (state == Working) {
        bool over = !allowed || (!crowded && used <= (uint64_t)(cap * stop));
        if (!over) {
            dropSome(g, now, used, cap);
            over = m_cands.empty() || roundBytes >= kRoundMax || (!crowded && used < roundBytes + (uint64_t)(cap * stop));
        }
        if (over) { state = Settling; m_settleUntil = nowMs + (hard && tight() ? 1000 : 5000); }
    }
    if (state == Settling && nowMs >= m_settleUntil) { m_ended = nowMs; endRound(cap); }
}

void Cleaner::startRound(uint64_t nowMs, uint64_t used)
{
    if (distrust) { state = GaveUp; return; }
    if (!proven || m_cands.empty()) return;
    // Full again soon after the last round: the game needs that much here, so do it less often.
    // A round that did not finish the job is simply followed by the next one.
    if (hard) gapSeconds = tight() ? 1 : 3;
    else if (rounds && !m_madeRoom) gapSeconds = 3;
    else gapSeconds = rounds && nowMs - m_ended < 180000 + gapSeconds * 1000ull ? std::min(std::max(gapSeconds, 30u) * 2, 600u) : 60;
    ++rounds;
    state = Working;
    m_started = nowMs;
    m_usedBefore = m_usedLeast = used;
    roundBytes = 0;
}

void Cleaner::endRound(uint64_t cap)
{
    roundFreed = (int64_t)m_usedBefore - (int64_t)m_usedLeast;
    state = Watching;
    m_madeRoom = m_usedLeast <= (uint64_t)(cap * (start + stop) / 2);
    if (!m_madeRoom) gapSeconds = 3;      // not done: go on, whatever the wait was when the round began
    // A small round says nothing: the game can load more than that in five seconds by itself.
    if (roundBytes >= (128ull << 20)) m_kept = roundFreed < (int64_t)(roundBytes / 5) ? m_kept + 1 : 0;
    // Three in a row without effect: rest two minutes, then go on. Stopping for good was wrong. On
    // 2026-12-31 the pool went from 109% to 102% while the single rounds read 0 MB, because the game
    // loads as much meanwhile and gives memory back late.
    if (m_kept >= 3) { m_kept = 0; gapSeconds = hard ? 10 : 120; }
}

void Cleaner::sweep(CleanGame& g, uint32_t now)
{
    const double t0 = g.clockMs();
    for (; m_at < m_end; ++m_at) {
        if ((m_at & 63) == 0 && g.clockMs() - t0 > kSweepMs) return;   // the rest next frame
        Seen& s = m_seen[m_at - m_first];
        uint32_t& since = s.since;
        const uint32_t f = g.flags(m_at);
        if ((f & 3) != 1) { since = 0; continue; }
        ++m_loadedN;
        if (!m_dropped.empty()) {
            auto it = m_dropped.find(m_at);
            if (it != m_dropped.end()) {
                Gone& d = it->second;
                const uint32_t after = now - d.at;
                if (g.handle(m_at) != d.handle) m_dropped.erase(it);      // the slot is another file's now
                else if (!d.back) {
                    m_notes.push_back({ m_at, d.parked, d.bytes, (int)after });
                    if (after <= 60) { d.back = true; ++cameBack; backBytes += d.bytes; m_needed[m_at] = now + kLeaveAlone; }
                    else {
                        if (!d.counted) ++m_windowDrops;      // back right after its minute, before finishSweep got to it
                        ++lateBack; lateBytes += d.bytes; m_dropped.erase(it);
                    }
                }
            }
        }
        const int k = g.kind(m_at);
        const uint64_t size = g.bytes(m_at);
        m_loadedB += size;
        const bool ok = g.ready(m_at);
        if (f & 0xFFFC) {
            if (k) { ++m_kindDepended[k]; if (ok) { kindBad[k] = true; kindProven[k] = false; } }
            else ++m_dependedOn;
            if (ok && !k) { distrust = true; proven = false; m_sweeping = false; m_cands.clear(); return; }
        }
        if (k && !ok && !wanted(f)) ++m_kindHeld[k];   // only a live object can be the reason
        if (wanted(f) || !ok) { since = 0; continue; }
        // The wait belongs to what is loaded, not to the slot: the game can let go and load again between two sweeps.
        const uint32_t h = g.handle(m_at);
        const uint64_t o = g.object(m_at);
        if (!h || !o) { since = 0; m_unreadN += h != 0; continue; }
        if (!since || s.handle != h || s.object != o) s = { now, h, o };
        m_parkedB += size;
        ++m_parkedN;
        if (k && !kindProven[k]) continue;
        if (now - since < waitFor(k) || (size < (64u << 10) && !crowded)) continue;
        if (!m_needed.empty()) {
            auto it = m_needed.find(m_at);
            if (it != m_needed.end()) {
                if (now < it->second) continue;
                m_needed.erase(it);
            }
        }
        if (g.ours(m_at)) continue;   // last, because it reads a file name
        m_found.push_back({ m_at, since, size });
    }
    finishSweep(now);
}

void Cleaner::finishSweep(uint32_t now)
{
    m_sweeping = false;
    ++sweeps;
    parkedBytes = m_parkedB; parkedCount = m_parkedN;
    loadedBytes = m_loadedB; loadedCount = m_loadedN;
    blind = m_unreadN >= 50 && !m_parkedN;
    // Enough textures that others depend on, and the check said "no" to every one of them.
    if (m_dependedOn >= 50 && ++m_proof >= 3) proven = true;

    // A model has to show more: that the check also knows about live objects, which the counts do not.
    for (int k = 1; k < kKinds; ++k)
        if (!kindBad[k] && !kindProven[k] && m_kindDepended[k] >= 50 && m_kindHeld[k] >= kHeldProof && ++m_kindProof[k] >= 3) kindProven[k] = true;

    // What came straight back is left alone from then on. Waiting longer with everything, as this
    // did at first, also kept what nobody wanted: on 2026-12-31 a third came back, and the cleaner
    // stood still at 100% with 2 GB unused. Only when most of it comes back is waiting the answer.
    // A drop is counted once its minute is over, so both numbers are about the same files.
    for (auto it = m_dropped.begin(); it != m_dropped.end();) {
        Gone& d = it->second;
        if (now - d.at > 60 && !d.counted) { d.counted = true; ++m_windowDrops; m_windowBack += d.back; }
        const bool never = now - d.at > 600;
        if (never && !d.back) m_notes.push_back({ it->first, d.parked, d.bytes, -1 });
        it = never || (d.back && d.counted) ? m_dropped.erase(it) : std::next(it);
    }
    // It has to come down again as well. It only ever grew at first, up to 40 minutes with cleanup = max,
    // and then nothing was let go of for the rest of a session (replayed on 2027-01-01).
    if (m_windowDrops >= kJudged) {
        if (m_windowBack * 2 > m_windowDrops) { idleSeconds = std::min(idleSeconds * 2, kIdleMost); m_idleSince = now; }
        else if (m_windowBack * 4 < m_windowDrops) { idleSeconds = std::max(idleSeconds / 2, kIdleLeast); m_idleSince = now; }
        m_windowDrops = m_windowBack = 0;
    }
    if (now - m_idleSince >= kIdleEases) { idleSeconds = std::max(idleSeconds / 2, kIdleLeast); m_idleSince = now; }

    if (state == Working) return;   // a round works through the list it started with
    m_cands.swap(m_found);
    std::sort(m_cands.begin(), m_cands.end(), [](const Cand& a, const Cand& b) {   // taken from the back
        if (a.since != b.since) return a.since > b.since;                          // longest unused last
        if (a.bytes != b.bytes) return a.bytes < b.bytes;
        return a.i < b.i;
    });
}

void Cleaner::dropSome(CleanGame& g, uint32_t now, uint64_t used, uint64_t cap)
{
    uint64_t frame = 0;
    const int fast = hard && tight() ? 2 : 1;
    for (int n = 0; n < kFrameDrops * fast && frame < kFrameMax * fast && !m_cands.empty(); ) {
        if (roundBytes >= kRoundMax || (!crowded && used < roundBytes + (uint64_t)(cap * stop))) return;
        const Cand c = m_cands.back();
        m_cands.pop_back();
        // The list is up to a few seconds old. Everything is asked again, right here.
        const uint32_t f = g.flags(c.i);
        const int k = g.kind(c.i);
        if ((f & 3) != 1 || wanted(f) || (k && !kindProven[k]) || !g.ready(c.i)) continue;
        // And it has to be the very thing that was waited for, not one loaded into the slot since.
        Seen& s = m_seen[c.i - m_first];
        if (s.since != c.since || g.handle(c.i) != s.handle || g.object(c.i) != s.object) continue;
        n += k ? 2 : 1;                       // a model takes the game longer
        if (!g.drop(c.i)) { ++refused; m_needed[c.i] = now + kLeaveAlone; continue; }   // or every round would ask again
        m_dropped[c.i] = { now, now - s.since, s.handle, c.bytes, false, false };
        s.since = 0;
        ++cleanedCount;
        ++kindDropped[k]; kindBytes[k] += c.bytes;
        cleanedBytes += c.bytes;
        roundBytes += c.bytes;
        frame += c.bytes;
    }
}

// The one thing the in-use count does not cover is a texture held by a live object rather than by
// another file, and that count lives in the file type's own class. A check that asks about it has
// to make a virtual call. If there is none in it, it does not know, and it is not good enough.
bool asksTheModule(const uint8_t* p, size_t n)
{
    for (size_t i = 0; i + 2 < n; ++i) {
        if (p[i] == 0xC3 && p[i + 1] == 0xCC) return false;   // end of the function
        if (p[i] != 0xFF) continue;
        const uint8_t m = p[i + 1], op = m & 0x38, mod = m >> 6;
        if ((op == 0x10 || op == 0x20) && (mod == 1 || mod == 2) && (m & 7) != 4) return true;
    }
    return false;
}

// Slots are numbered per file type, one block each: from base on they are this type, up to the first
// that is not.
bool typeRange(ModuleByIndex_t moduleAt, void* modules, void* type, uint32_t base, uint32_t total, uint32_t* first, uint32_t* end)
{
    if (base >= total || moduleAt(modules, (int)base) != type) return false;
    uint32_t lo = base, hi = total;          // lo is this type, hi is not
    while (hi - lo > 1) {
        const uint32_t mid = lo + (hi - lo) / 2;
        if (moduleAt(modules, (int)mid) == type) lo = mid; else hi = mid;
    }
    *first = base; *end = hi;
    return true;
}
