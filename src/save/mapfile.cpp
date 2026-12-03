#include "mapfile.h"
#include "../data/files.h"

namespace save {

enum { DS_PLAYER_COLORS = 0x74, DS_SHOW_OWNER = 0x58, DS_SHOW_OCCUPANCY = 0x59,
       PTR_OWNER_MARKERS = 0x66c6, PTR_OCCUPANCY_MARKERS = 0x66c2, MARKER_BYTES = 24 };

bool MapFile::ShowOwner() const { return game.Ds(DS_SHOW_OWNER)[0] != 0; }
bool MapFile::ShowOccupancy() const { return game.Ds(DS_SHOW_OCCUPANCY)[0] != 0; }

static bool MarkerRow(const Bytes& t, size_t row, int out[8]) {
    if ((row + 1) * MARKER_BYTES > t.size()) return false;
    const uint8_t* r = &t[row * MARKER_BYTES];
    for (int k = 0; k < 8; k++) out[k] = (int16_t)(r[k * 2] | r[k * 2 + 1] << 8);
    return true;
}

bool MapFile::OwnerMarker(int kind, int color, int out[8]) const {
    if (kind < 1 || kind > 3 || color < 1 || color > 8) return false;
    return MarkerRow(game.Ptr(PTR_OWNER_MARKERS), (size_t)(kind - 1) * 8 + (color - 1), out);
}

bool MapFile::OccupancyMarker(int kind, int level, int out[8]) const {
    if (kind < 1 || kind > 3 || level < 0 || level > 10) return false;
    return MarkerRow(game.Ptr(PTR_OCCUPANCY_MARKERS), (size_t)(kind - 1) * 11 + level, out);
}

int MapFile::PlayerColor(int player) const {
    if (player < 1 || player > 8) return 0;
    int c = game.Ds(DS_PLAYER_COLORS)[(size_t)player - 1];
    return (c >= 1 && c <= 8) ? c : 0;
}

MapFile::Sprite MapFile::GetSprite(int index) const {
    const Bytes& b = game.Ptr(0x6fd6);
    Sprite s = {};
    if (index < 0 || (size_t)(index + 1) * SPRITE_BYTES > b.size()) return s;
    const uint8_t* r = &b[(size_t)index * SPRITE_BYTES];
    auto w = [&](int n) { return (int)(int16_t)(r[n * 2] | r[n * 2 + 1] << 8); };
    s.i = w(0); s.j = w(1); s.offX = w(2); s.offY = w(3); s.frame = w(5); s.type = r[23];
    return s;
}

void MapFile::Bind() {
    const size_t cells = (size_t)MAPN * MAPN;
    auto arr = [&](uint16_t ptrAddr) {
        const Bytes& b = game.Ptr(ptrAddr);
        if (b.size() != cells) throw data::Error("Spielstand: Kartenarray hat unerwartete Groesse");
        return b.data();
    };
    height = arr(0x5500); ground = arr(0x5504); object = arr(0x5508);
    shape = arr(0x550c);  variant = arr(0x5510); owner = arr(0x5514);
    occupancy = arr(0x5518);
}

void LoadMap(const std::string& relPath, MapFile& m) {
    LoadSaveGame(relPath, m.game);
    m.Bind();
}

}
