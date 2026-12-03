#include "build.h"
#include "sim.h"
#include "sprites.h"
#include <algorithm>
#include <cstdlib>

namespace game {

using save::MAPN;

// Spielstandvariablen (Adressen im Datensegment des Originals)
enum : uint16_t {
    DS_HEIGHT = 0x5500, DS_GROUND = 0x5504, DS_OBJECT = 0x5508, DS_SHAPE = 0x550c, DS_VARIANT = 0x5510,
    DS_OWNER = 0x5514, DS_LAGE = 0x5524, DS_ISLAND = 0x5528,
    DS_MONEY = 0x6f30,          // acht Longints, Spieler 1..8 (im Code DS:6F2C + 4*Spieler)
    DS_SLOPE_COST = 0x64f6,     // Zuschlag je Hangzelle, Longint
    DS_MAX_LAGE = 0x64bf        // "_MaxLageeinfluss_" aus MODATYP.DAT, Byte
};
enum { LAGE_N = 126, ISLAND_ROW_WORDS = 251, LIST_ISLANDS = 0, LIST_SITES = 3,
       ISLAND_PALMS = 0x354, FLAT = 16 };

static int32_t ReadI32(const save::Bytes& b, size_t o) { return (int32_t)(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24); }
static void WriteI32(save::Bytes& b, size_t o, int32_t v) { for (int k = 0; k < 4; k++) b[o + k] = (uint8_t)((uint32_t)v >> (8 * k)); }
static void WriteU16(save::Bytes& b, size_t o, int v) { b[o] = (uint8_t)v; b[o + 1] = (uint8_t)(v >> 8); }

long Money(const save::MapFile& map, int player) {
    // DS:0070 (unbegrenztes Geld) steht nicht im Spielstand und gilt hier als aus
    if (player < 1 || player > map.game.PlayerCount()) return 100000000L;
    return ReadI32(map.game.Ds(DS_MONEY), (size_t)(player - 1) * 4);
}

// seg7:1fdb / 208d: hoechste bzw. niedrigste der vier Eckhoehen einer Zelle, 0 am Kartenrand
static int HeightMax(const save::MapFile& m, int i, int j) {
    if (i <= 0 || i >= 250 || j <= 0 || j >= 250) return 0;
    const uint8_t* H = m.height;
    return std::max(std::max(H[i * MAPN + j], H[(i - 1) * MAPN + j]), std::max(H[i * MAPN + j - 1], H[(i - 1) * MAPN + j - 1]));
}
static int HeightMin(const save::MapFile& m, int i, int j) {
    if (i <= 0 || i >= 250 || j <= 0 || j >= 250) return 0;
    const uint8_t* H = m.height;
    return std::min(std::min(H[i * MAPN + j], H[(i - 1) * MAPN + j]), std::min(H[i * MAPN + j - 1], H[(i - 1) * MAPN + j - 1]));
}

BuildResult CheckBuild(const save::MapFile& map, const data::GameData& gd, const data::HouseTables& h,
                       int player, int b, int x, int y) {
    BuildResult r;
    if (b < 0 || (size_t)b >= gd.hausNr.size() || b >= data::HouseTables::COUNT) { r.error = 24; return r; }
    const int xb = gd.hausNr[(size_t)b][3], yb = gd.hausNr[(size_t)b][4];
    if (x < 0 || y < 0 || xb + x - 1 > 250 || yb + y - 1 > 250) { r.error = 0x16; return r; }
    const std::vector<int>& info = h.info[(size_t)b];
    r.cost = h.prices[(size_t)b].price;
    const long money = Money(map, player);
    if (money < r.cost && player == 1) { r.error = 0x0e; return r; }
    const int h0 = HeightMax(map, x, y);
    const long slopeCost = ReadI32(map.game.Ds(DS_SLOPE_COST), 0);
    int& err = r.error;
    for (int j = y; j <= y + yb - 1 && !err; j++)
        for (int i = x; i <= x + xb - 1 && !err; i++) {
            const int c = i * MAPN + j, g = map.ground[c], s = map.shape[c], o = map.object[c];
            if (HeightMax(map, i, j) > HeightMin(map, i, j) && info[7] == 2 && b != PALM) {
                r.cost += slopeCost;
                if (money < r.cost && player == 1) err = 0x0e;
            }
            if (!err) {
                if (g >= 10 && g < 0x37) err = 2;                     // Strasse
                else if (g >= 0x37 && g <= 0x3a) err = 0x0f;          // Bruecke
                else if (g > 0x3a) err = 0x10;                        // Fluss
                else if (o != NO_OBJECT && o != PALM) { err = 1; r.blockI = i; r.blockJ = j; }
                else if (HeightMax(map, i, j) != h0) err = 0x0c;      // uneben
                else {
                    // HAUSDATA Spalte 7: verlangte Bodenart (0 Sand, 1 Gras, 2 Wasser)
                    auto need = [&](int want, int code) { if (g != want) err = code; };
                    switch (info[7]) {
                        case 0: need(0, 0x11); break;
                        case 1: need(1, 0x12); break;
                        case 2: if (g == 2) err = 0x0b; break;
                        case 3: need(2, 0x13); break;
                        case 4: if (i == x) need(0, 0x11); else need(2, 0x13); break;   // Ufergebaeude:
                        case 5: if (j == y) need(2, 0x13); else need(0, 0x11); break;   // eine Reihe Sand,
                        case 6: if (i == x) need(2, 0x13); else need(0, 0x11); break;   // der Rest Wasser
                        case 7: if (j == y) need(0, 0x11); else need(2, 0x13); break;
                    }
                }
            }
            if (!err) {
                // HAUSDATA Spalte 8: verlangte Hangform (16 = eben)
                auto need = [&](int want, int code) { if (s != want) err = code; };
                switch (info[8]) {
                    case 0: need(FLAT, 0x14); break;
                    case 1: if (s >= 8 && s <= 11) err = 0x0a; break;
                    case 2: if (s > 3) err = 0x15; break;
                    case 4: if (i == x) need(FLAT, 0x14); else need(0, 0x15); break;
                    case 5: if (j == y) need(1, 0x15); else need(FLAT, 0x14); break;
                    case 6: if (i == x) need(2, 0x15); else need(FLAT, 0x14); break;
                    case 7: if (j == y) need(FLAT, 0x14); else need(3, 0x15); break;
                    case 8: if (o == PALM) err = 0x1b; break;
                }
            }
        }
    return r;
}

// seg7:1ae9: Lagewert-Karte (126 x 126, je zwei Zellen ein Feld) im Rautenumkreis r um (xc,yc) mit dem
// Faktor value/100 skalieren, nach aussen linear abnehmend. remove = 1 nimmt die Wirkung zurueck.
static void ApplyLage(save::Bytes& L, bool remove, long r, long value, int xc, int yc) {
    if (value == 100) return;
    const long cx = xc / 2, cy = yc / 2;
    const long aEnd = std::min(cx + r, 125L);
    for (long a = std::max(cx - r, 0L); a <= aEnd; a++) {
        const long bEnd = std::min(cy + r, 125L);
        for (long bb = std::max(cy - r, 0L); bb <= bEnd; bb++) {
            long d = labs(cy - bb) + labs(cx - a);
            long f = std::max(r + 1 - d, 0L);
            long factor = (value - 100) * f / (r + 1) + 100;
            if (remove) factor = factor ? (factor / 2 + 10000) / factor : 0;
            uint8_t& cell = L[(size_t)(a * LAGE_N + bb)];
            long nv = ((long)cell * factor + 50) / 100;
            cell = (uint8_t)std::max(std::min(nv, 255L), 2L);
        }
    }
}

void LageEffect(save::MapFile& map, bool remove, long r, long value, int x, int y) {
    ApplyLage(map.game.Ptr(DS_LAGE), remove, r, value, x, y);
}

// seg7:1d10: Wirkung von Gebaeudeart obj auf die Lage um die Zelle (i,j)
void BuildingEffect(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h,
                           bool remove, int obj, int i, int j) {
    const long value = h.info[(size_t)obj][9];
    const long maxR = map.game.U8(DS_MAX_LAGE) >> 1;
    const long r = std::max(std::min(labs(value - 100) / 6, maxR), 1L);
    ApplyLage(map.game.Ptr(DS_LAGE), remove, r, value,
              gd.hausNr[(size_t)obj][3] / 2 + i, gd.hausNr[(size_t)obj][4] / 2 + j);
}

// seg7:1e62: Inselnummer einer Zelle (Wortfeld DS:5528, eine Zeile je zwei Kartenzeilen)
int IslandAt(const save::MapFile& map, int x, int y) {
    if (x < 0 || x > 250 || y < 0 || y > 250) return 0;
    const save::Bytes& W = map.game.Ptr(DS_ISLAND);
    auto w = [&](int row, int col) -> int {
        size_t o = ((size_t)row * ISLAND_ROW_WORDS + (size_t)col) * 2;
        return o + 1 < W.size() ? (W[o] | W[o + 1] << 8) : 0;
    };
    if (int v = w(x / 2, y)) return v;
    switch (map.shape[x * MAPN + y]) {
        case 0: return w((x - 1) / 2, y);
        case 1: return w(x / 2, y + 1);
        case 2: return w((x + 1) / 2, y);
        case 3: return w(x / 2, y - 1);
        default: return 0;
    }
}

bool PlaceBuilding(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                   int player, int b, int x, int y, long cost) {
    if (b == PALM) return false;                                   // seg3:1129, noch nicht nachgebaut
    save::SaveGame& g = map.game;
    save::Bytes& object = g.Ptr(DS_OBJECT);
    save::Bytes& variant = g.Ptr(DS_VARIANT);
    save::Bytes& owner = g.Ptr(DS_OWNER);
    const int xb = gd.hausNr[(size_t)b][3], yb = gd.hausNr[(size_t)b][4];

    // seg16:1b5e: Baustelle auf alle Zellen, Palmen darunter verschwinden
    const int island = IslandAt(map, x, y);
    save::Bytes* islandRec = nullptr;
    for (save::Bytes& rec : g.lists[LIST_ISLANDS])
        if (rec.size() > ISLAND_PALMS + 1 && (rec[0] | rec[1] << 8) == island) { islandRec = &rec; break; }
    for (int i = x; i <= x + xb - 1; i++)
        for (int j = y; j <= y + yb - 1; j++) {
            const size_t c = (size_t)i * MAPN + j;
            if (object[c] == PALM) {
                if (islandRec) WriteU16(*islandRec, ISLAND_PALMS, ((*islandRec)[ISLAND_PALMS] | (*islandRec)[ISLAND_PALMS + 1] << 8) - 1);
                BuildingEffect(map, gd, h, true, PALM, i, j);
            }
            object[c] = BUILDING_SITE;
            BuildingEffect(map, gd, h, false, BUILDING_SITE, i, j);
            variant[c] = (uint8_t)rng.Int((uint16_t)gd.hausNr[BUILDING_SITE][0]);
            owner[c] = (uint8_t)player;
        }
    // seg16:15d9 / seg14:1c7d: Bauauftrag vorn in die Liste der Baustellen (13 Bytes: -, x, y,
    // Restbauzeit = HAUSDATA Spalte 0, Gebaeude, 0x0B, Zeiger auf den Nachfolger)
    save::Bytes site(13, 0);
    WriteU16(site, 1, x); WriteU16(site, 3, y);
    WriteU16(site, 5, h.info[(size_t)b][0]);
    site[7] = (uint8_t)b; site[8] = 0x0b;
    // Bytes 9..12 sind im Original ein Speicherzeiger; der Port kann ihn nicht nachbilden und schreibt 0.
    g.lists[LIST_SITES].insert(g.lists[LIST_SITES].begin(), site);

    // seg16:01e7: Geld abziehen, auf den Longint-Bereich begrenzt
    if (player >= 1 && player <= g.PlayerCount()) {
        save::Bytes& money = g.Ds(DS_MONEY);
        long long v = (long long)ReadI32(money, (size_t)(player - 1) * 4) - cost;
        v = std::max<long long>(std::min<long long>(v, 0x7fffffffLL), -0x80000000LL);
        WriteI32(money, (size_t)(player - 1) * 4, (int32_t)v);
    }
    // seg16:1d90: beim Menschen Grundpreis (ohne Hangzuschlag) in Bilanzposten 0x67, dann neu zeichnen (seg15:2617)
    // seg16:1da0: aufsteigender Geldbetrag an der Bauzelle (seg18:0153, Art 1 in den Saetzen 36..46) mit dem vollen Preis
    if (player == 1) {
        BookBalance(g, 0x67, -(int32_t)h.prices[(size_t)b].price); BalanceRefresh(g);
        MoneySprite(map, (int32_t)cost, x, y);
    }
    return h.info[(size_t)b][6] == 1 && player == 1;
}

}
