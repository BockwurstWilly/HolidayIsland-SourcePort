#include "framebuffer.h"
#include <cstdio>
#include <cstring>

namespace render {

bool SaveBmp(const Framebuffer& fb, const char* path, int scale) {
    int k = scale < 1 ? 1 : scale, w = fb.w * k, h = fb.h * k;
    std::vector<uint8_t> out((size_t)w * h * 3);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        uint32_t c = fb.px[(size_t)(y / k) * fb.w + x / k];
        uint8_t* p = &out[((size_t)(h - 1 - y) * w + x) * 3];
        p[0] = c & 255; p[1] = (c >> 8) & 255; p[2] = (c >> 16) & 255;
    }
    // Kopf von Hand, damit die Datei unabhaengig von Strukturausrichtung immer gleich ist
    uint8_t hdr[54] = {};
    auto put32 = [&](int o, uint32_t v) { memcpy(hdr + o, &v, 4); };
    hdr[0] = 'B'; hdr[1] = 'M';
    put32(2, 54 + (uint32_t)out.size()); put32(10, 54); put32(14, 40);
    put32(18, (uint32_t)w); put32(22, (uint32_t)h);
    hdr[26] = 1; hdr[28] = 24;
    FILE* f = fopen(path, "wb"); if (!f) return false;
    bool ok = fwrite(hdr, 1, 54, f) == 54 && fwrite(out.data(), 1, out.size(), f) == out.size();
    return fclose(f) == 0 && ok;
}

}
