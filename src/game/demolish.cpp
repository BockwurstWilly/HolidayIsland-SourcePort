#include "demolish.h"
#include "build.h"
#include "sim.h"
#include "sprites.h"
#include <algorithm>

namespace game {

using save::MAPN;

namespace {

enum : uint16_t {
    DS_HEIGHT = 0x5500, DS_GROUND = 0x5504, DS_OBJECT = 0x5508, DS_SHAPE = 0x550c, DS_VARIANT = 0x5510,
    DS_OWNER = 0x5514, DS_OCCUPANCY = 0x5518,
    DS_ROAD_DEMOLISH = 0x64ea   // Longint: Kosten fuer den Abriss eines Strassenstuecks
};

bool InMap0(int x, int y) { return x >= 0 && x <= 250 && y >= 0 && y <= 250; }          // seg7:1f93
bool Inner(int x, int y) { return x > 0 && x < 250 && y > 0 && y < 250; }

struct Maps {
    save::Bytes& height; save::Bytes& ground; save::Bytes& object; save::Bytes& shape; save::Bytes& variant;
    save::Bytes& owner; save::Bytes& occ;
    explicit Maps(save::SaveGame& g)
        : height(g.Ptr(DS_HEIGHT)), ground(g.Ptr(DS_GROUND)), object(g.Ptr(DS_OBJECT)), shape(g.Ptr(DS_SHAPE)),
          variant(g.Ptr(DS_VARIANT)), owner(g.Ptr(DS_OWNER)), occ(g.Ptr(DS_OCCUPANCY)) {}
    static size_t C(int x, int y) { return (size_t)x * MAPN + (size_t)y; }
    int Ground(int x, int y) const { return Inner(x, y) ? ground[C(x, y)] : 2; }          // seg1:3e0d
    int Shape(int x, int y) const { return Inner(x, y) ? shape[C(x, y)] : 0x10; }         // seg1:3e8d
    // seg7:208d / 1fdb: kleinste bzw. groesste der vier Eckhoehen, 0 ausserhalb 1..249
    int MinH(int x, int y) const {
        if (!Inner(x, y)) return 0;
        return std::min(std::min(height[C(x, y)], height[C(x - 1, y)]), std::min(height[C(x, y - 1)], height[C(x - 1, y - 1)]));
    }
    int MaxH(int x, int y) const {
        if (!Inner(x, y)) return 0;
        return std::max(std::max(height[C(x, y)], height[C(x - 1, y)]), std::max(height[C(x, y - 1)], height[C(x - 1, y - 1)]));
    }
};

bool IsRoad(int g) { return g > 9 && g < 0x3b; }
bool IsBridge(int g) { return g > 0x5e && g < 0x65; }

// DS:1378: Objekte, die beim Abriss nicht als Gebaeude gelten (Bruecke 0x0B, Palme, Strandleben, Meeresbruecke, leer)
bool NotABuilding(int o) { return o == 0x0b || o == 0x0c || o == 0x24 || o == 0x34 || o == 0xff; }
// DS:1418: Gebaeude, die man nicht abreissen kann (0x70, 0x75..0x78, 0x7B, 0x7C)
bool Undemolishable(int o) { return o == 0x70 || (o >= 0x75 && o <= 0x78) || o == 0x7b || o == 0x7c; }

int32_t L32(const save::Bytes& b, size_t o) { return (int32_t)(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24); }
int S16(const save::Bytes& b, size_t o) { return (int16_t)(b[o] | b[o + 1] << 8); }

// seg17:22be: Grundwert der Strassenart nach dem Boden unter ihr
int RoadBase(int g) {
    switch (g) { case 1: return 0x0f; case 2: case 3: return 0x5f; case 4: case 5: return 0x1e; default: return 0; }
}

}

void ResetGround(save::MapFile& map, const data::GameData& gd, int x, int y) {
    Maps m(map.game);
    if (!InMap0(x, y) || m.object[Maps::C(x, y)] != 0xff) return;
    const size_t c = Maps::C(x, y);
    switch (m.MinH(x, y)) {
    case 0: m.ground[c] = 2; break;
    case 1: if (m.MaxH(x, y) < 3) m.ground[c] = 0; else { m.ground[c] = 4; m.variant[c] = 1; } break;
    case 2: if (m.MaxH(x, y) < 3) m.ground[c] = 0; else { m.ground[c] = 4; m.variant[c] = 0; } break;
    default: m.ground[c] = 1; break;
    }
    if (m.ground[c] != 4) {
        // Zahl der Varianten: GROUNDNR (Ptr DS:54E6) Zeile DS:1202[Boden] + Hangform
        static const uint8_t kBlock[6] = { 0, 19, 38, 38, 57, 57 };
        const int g = m.ground[c];
        const size_t row = (size_t)(g < 6 ? kBlock[g] : 0) + m.shape[c];
        const int count = row < gd.groundNr.size() && !gd.groundNr[row].empty() ? gd.groundNr[row][0] : 0;
        if (count <= m.variant[c]) m.variant[c] = 0;
    }
}

// seg17:232a: Strassenart der Zelle (x, y) aus ihren Nachbarn (Bit 1 x+1, 2 y+1, 4 x-1, 8 y-1)
static int RoadTile(save::MapFile& map, const data::GameData& gd, int x, int y) {
    Maps m(map.game);
    const int g = m.Ground(x, y);
    if (g < 0x37) {
        ResetGround(map, gd, x, y);
        auto road = [&](int a, int b) { const int v = m.Ground(a, b); return IsRoad(v) || IsBridge(v); };
        const int n = (road(x + 1, y) ? 1 : 0) + (road(x, y + 1) ? 2 : 0) + (road(x - 1, y) ? 4 : 0) + (road(x, y - 1) ? 8 : 0);
        static const uint8_t kTile[16] = { 10, 0xb, 10, 0x13, 0xb, 0xb, 0x12, 0xd, 10, 0x14, 10, 0xe, 0x11, 0xf, 0xc, 0x10 };
        return RoadBase(m.Ground(x, y)) + kTile[n];
    }
    // Strasse ueber einem Fluss (0x3B..0x3E): wieder Bruecke 0x0B
    const size_t c = Maps::C(x, y);
    switch (g) {
    case 0x3b: m.object[c] = 0xb; m.variant[c] = 0; return 0x37;
    case 0x3c: m.object[c] = 0xb; m.variant[c] = 2; return 0x39;
    case 0x3d: m.object[c] = 0xb; m.variant[c] = 1; return 0x38;
    case 0x3e: m.object[c] = 0xb; m.variant[c] = 3; return 0x3a;
    default: return g;
    }
}

void FixRoadNeighbours(save::MapFile& map, const data::GameData& gd, int x, int y) {
    Maps m(map.game);
    const int nb[4][2] = { { x + 1, y }, { x - 1, y }, { x, y + 1 }, { x, y - 1 } };   // Reihenfolge wie seg17:302a
    for (const auto& p : nb) {
        if (m.Shape(p[0], p[1]) != 0x10 || !IsRoad(m.Ground(p[0], p[1]))) continue;
        const int t = RoadTile(map, gd, p[0], p[1]);
        if (InMap0(p[0], p[1])) m.ground[Maps::C(p[0], p[1])] = (uint8_t)t;
    }
}

DemolishResult Demolish(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                        int player, int x, int y) {
    DemolishResult r;
    save::SaveGame& g = map.game;
    Maps m(g);
    SpawnStats st;
    if (!InMap0(x, y)) { if (player == 1) r.message = 0x18; return r; }
    const size_t c = Maps::C(x, y);
    const int o = m.object[c];
    auto clearCell = [&](int a, int b) {
        const size_t k = Maps::C(a, b);
        m.object[k] = 0xff; m.variant[k] = 0;
        ResetGround(map, gd, a, b);
        m.owner[k] = 0; m.occ[k] = 0;
    };
    if (!NotABuilding(o)) {
        if (player != 0 && m.owner[c] != player) { if (player == 1) r.message = 0x17; return r; }
        if (o == BUILDING_SITE) {
            // Baustelle: Eintrag der Liste 3 suchen, der die Zelle abdeckt (seg16:1995)
            std::vector<save::Bytes>& sites = g.lists[3];
            size_t si = sites.size();
            for (size_t k = 0; k < sites.size(); k++) {
                const save::Bytes& s = sites[k];
                const int sx = S16(s, 1), sy = S16(s, 3), b = s[7];
                if (sx <= x && sy <= y && (size_t)b < gd.hausNr.size() && x < sx + gd.hausNr[(size_t)b][3] && y < sy + gd.hausNr[(size_t)b][4]) {
                    si = k; break;
                }
            }
            if (si == sites.size()) return r;                        // im Original Zugriff ueber einen Nullzeiger
            const save::Bytes s = sites[si];
            const int sx = S16(s, 1), sy = S16(s, 3), b = s[7], rest = S16(s, 5);
            for (int a = sx; a <= sx + gd.hausNr[(size_t)b][3] - 1; a++)
                for (int bb = sy; bb <= sy + gd.hausNr[(size_t)b][4] - 1; bb++) {
                    ClearCellSprites(map, gd, rng, a, bb, st);
                    clearCell(a, bb);
                    ClearMarkerSprites(map);
                }
            // Erstattung: Preis * Restbauzeit / Bauzeit (HAUSDATA Spalte 0)
            const int32_t days = (int16_t)h.info[(size_t)b][0];
            const int32_t refund = days != 0 ? (int32_t)((int64_t)(int32_t)h.prices[(size_t)b].price * rest / days) : 0;
            ChangeMoney(g, player, refund);
            if (player == 1) {
                BookBalance(g, 0x6a, refund);
                BalanceRefresh(g);
                MoneySprite(map, -refund, sx, sy);
            }
            sites.erase(sites.begin() + (long)si);                    // seg14:2153
            r.done = true; r.cost = -refund;
            return r;
        }
        if (Undemolishable(o)) { if (player == 1) r.message = 0x1d; return r; }
        const int32_t cost = (int32_t)(h.prices[(size_t)o].price / 20);
        if (player == 1 && Money(map, player) < cost) { r.message = 0xe; return r; }
        ChangeMoney(g, player, -cost);
        if (player == 1) { BookBalance(g, 0x6a, -cost); BalanceRefresh(g); }
        // Anker (seg7:154c)
        int ax = x, ay = y;
        {
            const auto& nr = gd.hausNr[(size_t)o];
            const int per = nr.size() > 5 ? nr[5] : 0, wide = nr.size() > 3 ? nr[3] : 0;
            if (per > 0 && wide > 0) { const int part = m.variant[c] % per; ax = x - part % wide; ay = y - part / wide; }
        }
        if (player == 1) MoneySprite(map, cost, ax, ay);
        // seg16:267e: Strandplaetze einer Unterkunft raeumen (seg3:122f, je eine Zufallszahl)
        {
            const int kind = h.info[(size_t)m.object[Maps::C(ax, ay)]][5];
            if (kind == 0 || kind == 1)
                for (const save::Bytes& e : g.lists[1]) {
                    if (S16(e, 3) != ax || S16(e, 5) != ay) continue;
                    for (int k = 1; k <= e[0x2b]; k++) {
                        const int X = S16(e, 0x13 + (size_t)k * 4), Y = S16(e, 0x15 + (size_t)k * 4);
                        if (save::MapFile::InMap(X, Y)) {
                            const size_t q = Maps::C(X, Y);
                            m.object[q] = 0xff; m.variant[q] = (uint8_t)rng.Int(1); m.owner[q] = 0;
                        } else rng.Int(1);
                    }
                    break;
                }
        }
        // seg16:273a: Fahrzeuge der Betriebe 0x1A, 0x0A, 0x1B, 0x6D
        {
            const int ao = m.object[Maps::C(ax, ay)];
            if (ao == 0x1a || ao == 0x0a || ao == 0x1b || ao == 0x6d) RemoveVehiclesOf(map, gd, rng, ax, ay, st);
        }
        ClearCellSprites(map, gd, rng, ax, ay, st);
        UnregisterBuilding(map, gd, h, o, ax, ay);                    // seg16:1684 -> 124e
        const int w = gd.hausNr[(size_t)o][3], hh = gd.hausNr[(size_t)o][4];
        for (int a = ax; a <= ax + w - 1; a++)
            for (int b = ay; b <= ay + hh - 1; b++) clearCell(a, b);
        ClearMarkerSprites(map);
        r.done = true; r.cost = cost; r.incomplete = st.incomplete;
        return r;
    }
    const int gr = m.ground[c];
    if (IsRoad(gr)) {
        if (player != 0 && m.owner[c] != player) { if (player == 1) r.message = 0x17; return r; }
        const int32_t cost = L32(g.Ds(DS_ROAD_DEMOLISH), 0);
        if (player == 1 && Money(map, player) < cost) { r.message = 0xe; return r; }
        ChangeMoney(g, player, -cost);
        ClearCellSprites(map, gd, rng, x, y, st);
        if (player == 1) { BookBalance(g, 0x6a, -cost); BalanceRefresh(g); MoneySprite(map, cost, x, y); }
        m.owner[c] = 0;
        if (gr < 0x37 || gr > 0x3a) ResetGround(map, gd, x, y);
        else {                                                        // Strasse auf Bruecke ueber Fluss -> Fluss
            m.object[c] = 0xff;
            static const uint8_t river[4] = { 0x3b, 0x3d, 0x3c, 0x3e };
            m.ground[c] = river[gr - 0x37];
        }
        FixRoadNeighbours(map, gd, x, y);
        ClearMarkerSprites(map);
        r.done = true; r.cost = cost; r.incomplete = st.incomplete;
        return r;
    }
    if (IsBridge(gr)) {
        // Meeresbruecke: die ganze Bruecke in ihrer Richtung (Variante) abtragen (seg16:276f je Zelle). Die Kosten
        // (DS:64EA je Zelle) sammelt das Original in einer lokalen Variablen [bp-0x1C], die es danach nicht mehr
        // benutzt: Bruecken abreissen kostet nichts und bucht nichts (seg16:2f82..3259 gelesen, 2026-11-22).
        if (player != 0 && m.owner[c] != player) { if (player == 1) r.message = 0x17; return r; }
        auto bridgeCell = [&](int a, int b) {
            ClearCellSprites(map, gd, rng, a, b, st);
            const size_t k = Maps::C(a, b);
            m.object[k] = 0xff; m.variant[k] = 0; m.ground[k] = 2; m.owner[k] = 0; m.occ[k] = 0;
            ClearMarkerSprites(map);
        };
        int x0 = x, y0 = y, x1 = x, y1 = y;
        const int v = m.variant[c];
        if (v == 2 || v == 4) { while (IsBridge(m.ground[Maps::C(x0 - 1, y)])) { bridgeCell(x0 - 1, y); x0--; } }
        else if (v == 3 || v == 5) { while (IsBridge(m.ground[Maps::C(x, y1 + 1)])) { bridgeCell(x, y1 + 1); y1++; } }
        if (v == 0 || v == 4) { while (IsBridge(m.ground[Maps::C(x1 + 1, y)])) { bridgeCell(x1 + 1, y); x1++; } }
        else if (v == 1 || v == 5) { while (IsBridge(m.ground[Maps::C(x, y0 - 1)])) { bridgeCell(x, y0 - 1); y0--; } }
        bridgeCell(x, y);
        FixRoadNeighbours(map, gd, x0, y1);
        FixRoadNeighbours(map, gd, x1, y0);
        r.done = true; r.incomplete = st.incomplete;
        return r;
    }
    if (player == 1) r.message = 0x18;
    return r;
}


// ---------------------------------------------------------------- Katastrophen (seg21)
// DS:1358: Palme, Strandleben, leer - von Katastrophen nicht getroffen
static bool Untouched(int o) { return o == 0x0c || o == 0x24 || o == 0xff; }

// seg21: Schaden (Longint DS:7050), versichert (Byte DS:7054, Kopie von DS:0072), Ort der Oelpest (DS:7056/7058)
static int32_t Damage(const save::SaveGame& g) { return (int32_t)g.U32(0x7050); }
static void SetDamage(save::SaveGame& g, int32_t v) { save::Bytes& b = g.Ds(0x7050); for (int k = 0; k < 4; k++) b[(size_t)k] = (uint8_t)((uint32_t)v >> (8 * k)); }
static void SetInsured(save::SaveGame& g) { g.Ds(0x7054)[0] = g.U8(0x0072) != 0 ? 1 : 0; }
static void SetOilPos(save::SaveGame& g, int x, int y) { save::Bytes& b = g.Ds(0x7056); b[0] = (uint8_t)x; b[1] = (uint8_t)(x >> 8); b[2] = (uint8_t)y; b[3] = (uint8_t)(y >> 8); }

static void AddDamage(save::MapFile& map, const data::HouseTables& h, int x, int y) {
    Maps m(map.game);
    const size_t c = Maps::C(x, y);
    if (m.owner[c] == 1) SetDamage(map.game, Damage(map.game) + (int32_t)(h.prices[m.object[c]].price / 2));
}

void StormFlood(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng) {
    save::SaveGame& g = map.game;
    Maps m(g);
    SetInsured(g);
    SetDamage(g, 0);
    for (int x = 0; x <= 0xfa; x++)
        for (int y = 0; y <= 0xfa; y++) {
            if (Untouched(m.object[Maps::C(x, y)])) continue;
            if (m.MinH(x, y) < 2) {
                AddDamage(map, h, x, y);
                Demolish(map, gd, h, rng, 0, x, y);
            }
            if (m.MinH(x, y) < 2) FreeSpritesAt(map, gd, x, y);        // Sprites der Zelle freigeben (Datensaetze 47..Grenze)
        }
}

void QuakeStart(save::MapFile& map) {
    SetDamage(map.game, 0);
    SetInsured(map.game);
}

void QuakeHits(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng) {
    Maps m(map.game);
    SpawnStats st;
    for (int k = 1; k <= 100; k++) {
        const int x = rng.Int(250), y = rng.Int(250);
        if (Untouched(m.object[Maps::C(x, y)])) continue;
        AddDamage(map, h, x, y);
        ClearCellSprites(map, gd, rng, x, y, st);
        Demolish(map, gd, h, rng, 0, x, y);
    }
}

void OilSpill(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng, int& ox, int& oy) {
    save::SaveGame& g = map.game;
    Maps m(g);
    int a = 0, b = 0;
    for (int k = 0; k <= 1000; k++) {
        a = rng.Int(250); b = rng.Int(250);
        if (m.Ground(a, b) == 2 && m.Shape(a, b) == 0x10 &&
            (m.Ground(a + 2, b) == 0 || m.Ground(a - 2, b) == 0 || m.Ground(a, b + 2) == 0 || m.Ground(a, b - 2) == 0)) {
            for (int s = 0; s <= 0x32; s++) {
                const int na = a + rng.Int(3) - 1, nb = b + rng.Int(3) - 1;
                if (m.Ground(na, nb) != 2 || m.Shape(na, nb) != 0x10) continue;
                a = na; b = nb;
                if (AnySpriteAt(map, na, nb)) continue;
                const int r = rng.Int(3);
                CreateSprite(map, gd, rng, 0x2b + r, na, nb);
            }
            break;
        }
    }
    ox = a; oy = b;
    SetOilPos(g, a, b); g.disaster.oil = true;
    SetInsured(g);
    SetDamage(g, (int32_t)(PlayerAssetValue(map, h, 1) / 100));
    LageEffect(map, false, 0x1e, 0x32, a, b);
}

void DisasterEnd(save::MapFile& map, const data::GameData& gd, Random& rng, int text) {
    save::SaveGame& g = map.game;
    (void)rng;
    if (text == 5) {
        LageEffect(map, true, 0x1e, 0x32, (int16_t)g.U16(0x7056), (int16_t)(g.Ds(0x7056)[2] | g.Ds(0x7056)[3] << 8));
        g.disaster.oil = false;
    }
    if (g.U8(0x7054) != 0) {
        ChangeMoney(g, 1, Damage(g));
        BookBalance(g, 0x6a, Damage(g));
        BalanceRefresh(g);
    }
    if (text == 5) FreeOilSprites(map, gd);
}

}
