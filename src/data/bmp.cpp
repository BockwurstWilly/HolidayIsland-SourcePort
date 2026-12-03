#include "bmp.h"
#include "files.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace data {

static Atlas Load(const std::string& relPath, const std::string& name);

Atlas LoadBmp(const std::string& name) { return Load("GRAFIK\\" + name, name); }
Atlas LoadBmpFile(const std::string& relPath) { return Load(relPath, relPath); }

static Atlas Load(const std::string& relPath, const std::string& name) {
    std::vector<uint8_t> d = ReadFile(relPath);
    if (d.size() < 54 || d[0] != 'B' || d[1] != 'M') throw Error(name + ": kein BMP");
    auto u32 = [&](size_t o) { uint32_t v; memcpy(&v, &d[o], 4); return v; };
    auto u16 = [&](size_t o) { uint16_t v; memcpy(&v, &d[o], 2); return v; };
    uint32_t off = u32(10), hdr = u32(14);
    Atlas a; a.w = (int)u32(18); int hh = (int)u32(22);
    bool bottomUp = hh > 0; a.h = abs(hh);
    if (u16(28) != 8 || u32(30) != 0) throw Error(name + ": nur unkomprimierte 8-Bit-BMPs");
    uint32_t colors = u32(46); if (!colors) colors = 256;
    for (uint32_t i = 0; i < colors && i < 256; i++) {
        size_t po = 14 + (size_t)hdr + i * 4;
        if (po + 3 >= d.size()) break;
        a.pal[i] = (d[po + 2] << 16) | (d[po + 1] << 8) | d[po];
    }
    int stride = (a.w + 3) & ~3;
    a.idx.assign((size_t)a.w * a.h, 0);
    for (int y = 0; y < a.h; y++) {
        size_t src = off + (size_t)(bottomUp ? a.h - 1 - y : y) * stride;
        if (src >= d.size()) continue;                       // einige Originaldateien sind am Ende abgeschnitten
        size_t n = std::min<size_t>((size_t)a.w, d.size() - src);
        memcpy(&a.idx[(size_t)y * a.w], &d[src], n);
    }
    return a;
}

}
