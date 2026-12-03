#include "midi.h"
#include <algorithm>
#include <cstring>

namespace audio {

namespace {

struct Raw { uint64_t tick; uint32_t seq; uint32_t msg; uint32_t tempo; bool isTempo; };

uint32_t Be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

bool Vlq(const uint8_t*& p, const uint8_t* end, uint32_t& v) {
    v = 0;
    for (int i = 0; i < 4; i++) {
        if (p >= end) return false;
        const uint8_t b = *p++;
        v = v << 7 | (b & 0x7f);
        if (!(b & 0x80)) return true;
    }
    return false;
}

}  // namespace

bool ParseMidi(const std::vector<uint8_t>& d, std::vector<MidiEvent>& out) {
    out.clear();
    if (d.size() < 14 || memcmp(d.data(), "MThd", 4)) return false;
    const uint32_t hlen = Be32(&d[4]);
    const int ntrk = d[10] << 8 | d[11];
    const int div = d[12] << 8 | d[13];
    if (div & 0x8000) return false;                  // SMPTE-Zeitbasis kommt in den Dateien nicht vor
    std::vector<Raw> ev;
    size_t p = 8 + hlen;
    uint32_t seq = 0;
    for (int t = 0; t < ntrk && p + 8 <= d.size(); t++) {
        const uint32_t len = Be32(&d[p + 4]);
        const bool isTrack = !memcmp(&d[p], "MTrk", 4);
        const uint8_t* q = d.data() + p + 8;
        const uint8_t* end = d.data() + std::min(d.size(), (size_t)(p + 8 + len));
        p += 8 + (size_t)len;
        if (!isTrack) { t--; continue; }
        uint64_t tick = 0;
        uint8_t status = 0;
        while (q < end) {
            uint32_t delta;
            if (!Vlq(q, end, delta)) break;
            tick += delta;
            if (q >= end) break;
            uint8_t b = *q;
            if (b == 0xff) {                             // Meta
                if (q + 2 > end) break;
                const uint8_t type = q[1];
                q += 2;
                uint32_t mlen;
                if (!Vlq(q, end, mlen) || q + mlen > end) break;
                if (type == 0x51 && mlen == 3) ev.push_back({ tick, seq++, 0, (uint32_t)(q[0] << 16 | q[1] << 8 | q[2]), true });
                if (type == 0x2f) { q = end; break; }
                q += mlen;
                continue;
            }
            if (b == 0xf0 || b == 0xf7) {                // SysEx
                q++;
                uint32_t slen;
                if (!Vlq(q, end, slen) || q + slen > end) break;
                q += slen;
                continue;
            }
            if (b & 0x80) { status = b; q++; }
            if (!(status & 0x80)) break;
            const int n = (status & 0xf0) == 0xc0 || (status & 0xf0) == 0xd0 ? 1 : 2;
            if (q + n > end) break;
            const uint32_t msg = status | (uint32_t)q[0] << 8 | (n == 2 ? (uint32_t)q[1] << 16 : 0);
            q += n;
            ev.push_back({ tick, seq++, msg, 0, false });
        }
    }
    std::stable_sort(ev.begin(), ev.end(), [](const Raw& a, const Raw& b) { return a.tick < b.tick; });
    uint64_t lastTick = 0, us = 0;
    uint32_t tempo = 500000;
    for (const Raw& r : ev) {
        us += (r.tick - lastTick) * tempo / (uint64_t)div;
        lastTick = r.tick;
        if (r.isTempo) { tempo = r.tempo ? r.tempo : 500000; continue; }
        out.push_back({ us, r.msg });
    }
    return !out.empty();
}

}
