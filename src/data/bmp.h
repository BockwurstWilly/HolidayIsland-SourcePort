// 8-Bit-BMPs des Originals (Sprite-Atlanten). Pixel bleiben Palettenindizes, weil die Masken
// der Sprites als eigene Rechtecke im selben Bild liegen (Index 0 = deckend).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace data {

struct Atlas {
    int w = 0, h = 0;
    std::vector<uint8_t> idx;   // Palettenindex, Zeilen von oben nach unten
    uint32_t pal[256] = {};     // 0x00RRGGBB
};

Atlas LoadBmp(const std::string& name);   // aus GRAFIK\, wirft data::Error
Atlas LoadBmpFile(const std::string& relPath);   // path relative to the data folder (e.g. UPGRADE\X.BMP)

}
