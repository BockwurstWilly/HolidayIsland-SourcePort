#include "specials.h"
#include "build.h"
#include "sim.h"
#include "sprites.h"
#include <algorithm>

namespace game {

namespace {
constexpr int MAPN = 251, SLOTS = 3, SLOT = 8;
enum { P_KIND = 0, P_X = 1, P_Y = 3, P_REST = 5, P_ACTIVE = 7 };
int16_t R16(const save::Bytes& b, size_t o) { return (int16_t)(b[o] | b[o + 1] << 8); }
void W16(save::Bytes& b, size_t o, int v) { b[o] = (uint8_t)v; b[o + 1] = (uint8_t)(v >> 8); }
int32_t L32(const save::Bytes& b, size_t o) { return (int32_t)(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24); }
void P32(save::Bytes& b, size_t o, int32_t v) { for (int k = 0; k < 4; k++) b[o + (size_t)k] = (uint8_t)((uint32_t)v >> (8 * k)); }
size_t C(int x, int y) { return (size_t)x * MAPN + (size_t)y; }
bool Active(int b) { return b == 0x70 || (b >= 0x75 && b <= 0x78) || b == 0x7b || b == 0x7c; }   // DS:1418
bool Idle(int b) { return b == 0x6f || (b >= 0x71 && b <= 0x74) || b == 0x79 || b == 0x7a; }     // DS:1438

// Ruf des Besitzers der Zelle: DS:6F24 + 0x2F + Besitzer := Min(Ruf + by, 100) (seg7:0f53)
void RaiseReputation(save::SaveGame& g, int x, int y, int by) {
    const int owner = g.Ptr(0x5514)[C(x, y)];
    save::Bytes& t = g.Ptr(0x6f24);
    const size_t o = 0x2f + (size_t)owner;
    if (o < t.size()) t[o] = (uint8_t)std::min(t[o] + by, 100);
}
void Msg(save::MapFile& map, Random& rng, int text, int x, int y) {      // Rubrik-Fenster mit Ansicht (flag 1)
    PostMessage(map, rng, 1, x, y, 0, 0, 0, 0, map.game.Ptr(0x5514)[C(x, y)], text);
}
}

void CreateSpecial(save::MapFile& map, int b, int x, int y) {
    save::Bytes& t = map.game.Ptr(0x705e);
    for (int k = 0; k < SLOTS && (size_t)(k + 1) * SLOT <= t.size(); k++) {
        const size_t o = (size_t)k * SLOT;
        if (t[o + P_ACTIVE] != 0) continue;
        W16(t, o + P_X, x); W16(t, o + P_Y, y);
        t[o + P_ACTIVE] = 1;
        if (b == 0x6f) { t[o + P_KIND] = 0; W16(t, o + P_REST, 0x3c); }
        else if (b >= 0x71 && b <= 0x74) { t[o + P_KIND] = 1; W16(t, o + P_REST, 0x3c); }
        else if (b == 0x79 || b == 0x7a) { t[o + P_KIND] = 2; W16(t, o + P_REST, 0x1e); }
        return;
    }
}

void ChangeSpecial(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int b, int x, int y) {
    save::SaveGame& g = map.game;
    if (b == 0x6f) FreeSpritesOfKind(map, gd, 0x4d, 0x50);
    else if (b == 0x7a || b == 0x79) FreeSpritesOfKind(map, gd, 0x41, 0x41);
    // seg16:169a: Eintrag der Liste 1 oder 2 an (x, y)
    save::Bytes* e = nullptr;
    for (int l = 1; l <= 2 && !e; l++)
        for (save::Bytes& r : g.lists[l])
            if (r.size() >= 0x16 && R16(r, 3) == x && R16(r, 5) == y) { e = &r; break; }
    // Flaeche aus DS:54F2 (HAUSNR je Gebaeude: Wort 3 Breite, Wort 4 Hoehe)
    const auto& nr = (size_t)b < gd.hausNr.size() ? gd.hausNr[(size_t)b] : gd.hausNr[0];
    const int w = nr.size() > 3 ? nr[3] : 1, hh = nr.size() > 4 ? nr[4] : 1;
    save::Bytes& obj = g.Ptr(0x5508);
    for (int a = x; (uint8_t)a <= (uint8_t)(x + w - 1); a++)
        for (int c = y; (uint8_t)c <= (uint8_t)(y + hh - 1); c++)
            if (save::MapFile::InMap(a, c)) obj[C(a, c)] = (uint8_t)b;
    if (!e) return;                                                      // Original: Schreiben ueber Nullzeiger
    (*e)[0] = (uint8_t)b;
    if (Active(b)) {
        const int island = IslandAt(map, R16(*e, 3), R16(*e, 5));       // seg7:1e62, seg14:2591
        int32_t free = 0;
        for (const save::Bytes& r : g.lists[0])
            if (r.size() >= 0xf2 && R16(r, 0) == island) { free = L32(r, 0xee); break; }
        const int32_t cap = (size_t)b < h.info.size() ? (int16_t)h.info[(size_t)b][3] : 0;
        const int32_t v = std::min(cap, free);
        P32(*e, 0xc, v);
        (*e)[0x15] = (uint8_t)(cap != 0 ? (int32_t)((int64_t)v * 100 / cap) : 0);
    } else if (Idle(b)) {
        P32(*e, 0xc, 0);
        (*e)[0x15] = 0;
    }
    // seg11:21f9, seg24:1624: neu zeichnen (Oberflaeche)
}

int SpecialDay(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng) {
    save::SaveGame& g = map.game;
    for (int k = 0; k < SLOTS; k++) {
        const size_t o = (size_t)k * SLOT;
        {
            const save::Bytes& t = g.Ptr(0x705e);
            if (o + SLOT > t.size() || t[o + P_ACTIVE] == 0) continue;
        }
        const save::Bytes& t = g.Ptr(0x705e);
        const int kind = t[o + P_KIND], x = R16(t, o + P_X), y = R16(t, o + P_Y), rest = (uint16_t)R16(t, o + P_REST);
        const int ob = save::MapFile::InMap(x, y) ? g.Ptr(0x5508)[C(x, y)] : 0;
        SpawnStats st;
        if (kind == 0 && (ob == 0x6f || ob == 0x70)) {
            switch (rest) {
            case 0x37: ChangeSpecial(map, gd, h, 0x70, x, y); break;
            case 0x36: LageEffect(map, false, 1, 0xa0, x, y); break;
            case 0x35: RaiseReputation(g, x, y, 0x32); break;
            case 0x34: Msg(map, rng, 0x58, x, y); break;
            case 2: LageEffect(map, true, 1, 0xa0, x, y); break;
            case 1: ChangeSpecial(map, gd, h, 0x6f, x, y); break;
            default: break;
            }
        } else if (kind == 1 && ob >= 0x71 && ob <= 0x78) {
            switch (rest) {
            case 0x38: ChangeSpecial(map, gd, h, ob + 4, x, y); break;
            case 0x37: LageEffect(map, false, 1, 0xa0, x, y); break;
            case 0x36: case 0x35: case 0x34: case 0x33: case 0x32: case 0x31:
            case 0x24: case 0x1e: case 0x14: case 0xa:
                SpecialBoats(map, gd, rng, x, y, st); break;
            case 0x2b: RaiseReputation(g, x, y, 0x32); break;
            case 0x2a: Msg(map, rng, 0x57, x, y); break;
            case 3: LageEffect(map, true, 1, 0xa0, x, y); break;
            case 2: RemoveVehiclesOf(map, gd, rng, x, y, st); break;
            case 1: ChangeSpecial(map, gd, h, ob - 4, x, y); break;
            default: break;
            }
        } else if (kind == 2 && ob >= 0x79 && ob <= 0x7c) {
            switch (rest) {
            case 0x19: ChangeSpecial(map, gd, h, ob + 2, x, y); break;
            case 0x18: LageEffect(map, false, 1, 0xa0, x, y); break;
            case 0x17: RaiseReputation(g, x, y, 0x1e); break;
            case 0x14: Msg(map, rng, 0x59, x, y); break;
            case 2: LageEffect(map, true, 1, 0xa0, x, y); break;
            case 1: ChangeSpecial(map, gd, h, ob - 2, x, y); break;
            default: break;
            }
        }
        save::Bytes& t2 = g.Ptr(0x705e);
        const int r2 = (uint16_t)R16(t2, o + P_REST);
        if (r2 == 0) t2[o + P_ACTIVE] = 0;
        else W16(t2, o + P_REST, r2 - 1);
    }
    return 0;
}

}
