#include "cinepak.h"
#include <cstring>

namespace video {

namespace {
uint32_t Be16(const uint8_t* p) { return (uint32_t)(p[0] << 8 | p[1]); }
uint32_t Be24(const uint8_t* p) { return (uint32_t)(p[0] << 16 | p[1] << 8 | p[2]); }
uint32_t Be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
uint8_t Clip(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
}

void Cinepak::Reset(int w, int h) {
    w_ = w; h_ = h;
    px_.assign((size_t)w * h, 0);
    strips_.clear();
}

// Codebuch: 0x20/0x22 ganz (v4/v1), 0x21/0x23 teilweise (32-Bit-Masken), +0x04 nur Helligkeit (4 statt 6 Byte)
void Cinepak::Codebook(Entry* cb, int id, const uint8_t* d, const uint8_t* end) {
    const int n = (id & 0x04) ? 4 : 6;
    uint32_t flag = 0, mask = 0;
    for (int i = 0; i < 256; i++) {
        if ((id & 0x01) && !(mask >>= 1)) {
            if (d + 4 > end) break;
            flag = Be32(d); d += 4; mask = 0x80000000u;
        }
        if (!(id & 0x01) || (flag & mask)) {
            if (d + n > end) break;
            Entry& e = cb[i];
            memcpy(e.y, d, 4);
            if (n == 6) { e.u = (int8_t)d[4]; e.v = (int8_t)d[5]; } else { e.u = 0; e.v = 0; }
            d += n;
        }
    }
}

// Ein Pixel des Eintrags (Helligkeit k) setzen: R = Y + 2V, G = Y - U/2 - V, B = Y + 2U
void Cinepak::Put(int x, int y, const Entry& e, int k) {
    if (x >= w_ || y >= h_) return;
    const int Y = e.y[k];
    px_[(size_t)y * w_ + x] = (uint32_t)Clip(Y + 2 * e.v) << 16 | (uint32_t)Clip(Y - e.u / 2 - e.v) << 8 | Clip(Y + 2 * e.u);
}

// Helligkeit k als 2 x 2 Pixel (v1-Block)
void Cinepak::Put2(int x, int y, const Entry& e, int k) {
    Put(x, y, e, k); Put(x + 1, y, e, k); Put(x, y + 1, e, k); Put(x + 1, y + 1, e, k);
}

// Bloecke 4 x 4: 0x30 Schluesselstreifen (je Block ein Bit v4/v1), 0x31 Zwischenstreifen (erst Bit geaendert,
// dann v4/v1), 0x32 nur v1
bool Cinepak::Vectors(const Strip& s, int id, int y1, int y2, const uint8_t* d, const uint8_t* end) {
    uint32_t flag = 0, mask = 0;
    for (int y = y1; y < y2; y += 4) {
        for (int x = 0; x < w_; x += 4) {
            if ((id & 0x01) && !(mask >>= 1)) {
                if (d + 4 > end) return false;
                flag = Be32(d); d += 4; mask = 0x80000000u;
            }
            if ((id & 0x01) && !(flag & mask)) continue;          // Block unveraendert
            if (!(id & 0x02) && !(mask >>= 1)) {
                if (d + 4 > end) return false;
                flag = Be32(d); d += 4; mask = 0x80000000u;
            }
            if ((id & 0x02) || !(flag & mask)) {                  // v1: ein Eintrag, jede Helligkeit 2 x 2
                if (d + 1 > end) return false;
                const Entry& e = s.v1[*d++];
                Put2(x, y, e, 0); Put2(x + 2, y, e, 1); Put2(x, y + 2, e, 2); Put2(x + 2, y + 2, e, 3);
            } else {                                              // v4: vier Eintraege, je ein 2 x 2-Viertel
                if (d + 4 > end) return false;
                for (int q = 0; q < 4; q++) {
                    const Entry& e = s.v4[d[q]];
                    const int qx = x + (q & 1) * 2, qy = y + (q >> 1) * 2;
                    Put(qx, qy, e, 0); Put(qx + 1, qy, e, 1); Put(qx, qy + 1, e, 2); Put(qx + 1, qy + 1, e, 3);
                }
                d += 4;
            }
        }
    }
    return true;
}

bool Cinepak::Decode(const uint8_t* d, size_t n) {
    if (n == 0) return true;
    if (n < 10) return false;
    const uint8_t* end = d + n;
    const int flags = d[0];
    const uint32_t len = Be24(d + 1);
    if (len >= 10 && len < n) end = d + len;
    const int nstrips = (int)Be16(d + 8);
    d += 10;
    if ((int)strips_.size() < nstrips) strips_.resize((size_t)nstrips);
    int y0 = 0;
    for (int i = 0; i < nstrips; i++) {
        if (d + 12 > end) return false;
        const uint32_t ssize = Be24(d + 1);
        const int top = (int)Be16(d + 4), bottom = (int)Be16(d + 8);
        if (ssize < 12 || d + ssize > end) return false;
        // Streifenhoehe relativ (oben 0) oder absolut
        const int y1 = top == 0 ? y0 : top, y2 = top == 0 ? y0 + bottom : bottom;
        Strip& s = strips_[(size_t)i];
        if (i > 0 && !(flags & 0x01)) s = strips_[(size_t)i - 1];   // Codebuecher vom vorigen Streifen erben
        const uint8_t* c = d + 12;
        const uint8_t* send = d + ssize;
        while (c + 4 <= send) {
            const int cid = c[0] << 8 | c[1];
            const uint32_t clen = Be16(c + 2);
            if (clen < 4 || c + clen > send) break;
            const uint8_t* body = c + 4;
            const uint8_t* cend = c + clen;
            switch (cid >> 8) {
            case 0x20: case 0x21: case 0x24: case 0x25: Codebook(s.v4, cid >> 8, body, cend); break;
            case 0x22: case 0x23: case 0x26: case 0x27: Codebook(s.v1, cid >> 8, body, cend); break;
            case 0x30: case 0x31: case 0x32: Vectors(s, cid >> 8, y1, y2, body, cend); break;
            default: break;
            }
            c = cend;
        }
        y0 = y2;
        d += ssize;
    }
    return true;
}

}
