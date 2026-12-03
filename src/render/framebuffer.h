// Interner Bildpuffer in Originalaufloesung. Die Plattformschicht skaliert ihn ganzzahlig hoch.
#pragma once
#include <cstdint>
#include <vector>

namespace render {

struct Framebuffer {
    int w = 0, h = 0;
    std::vector<uint32_t> px;              // 0x00RRGGBB, Zeilen von oben nach unten

    void Resize(int nw, int nh) { w = nw; h = nh; px.assign((size_t)w * h, 0); }
};

// 24-Bit-BMP, jedes Pixel `scale`-fach vergroessert (Nearest Neighbour). false bei Schreibfehler.
bool SaveBmp(const Framebuffer& fb, const char* path, int scale);

}
