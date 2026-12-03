#include "fensterlage.h"
#include <algorithm>
#include <cstdint>

namespace ui {

bool SavedWindowPos(const save::SaveGame& g, int form, int screenW, int screenH, int& left, int& top) {
    static const uint8_t kSkip[3] = { 0x0c, 0x4d, 0x00 };       // DS:148E: Formulare 2, 3, 8, 10, 11, 14
    if (form < 0 || form > 16 || form == 2 || (kSkip[form / 8] >> (form % 8) & 1)) return false;
    const size_t at = (size_t)(form < 2 ? form : form - 1) * 10;   // Eintrag 2 fehlt im Spielstand
    if (at + 10 > g.windows.size()) return false;
    auto word = [&](size_t o) { return (int)(int16_t)(g.windows[at + o] | g.windows[at + o + 1] << 8); };
    const int t = word(0), l = word(2), w = word(4), h = word(6);
    top = std::min(t, screenH - std::max(h, 16));                // seg3:09e8 (seg7:0f19 Maximum, 0f53 Minimum)
    left = std::min(l, screenW - w);                             // seg3:0a20
    return true;
}

}
