#include "road.h"
#include "build.h"
#include "demolish.h"
#include "sim.h"
#include "sprites.h"
#include "../audio/audio.h"
#include <algorithm>
#include <cstdlib>
#include <string>

namespace game {

using save::MAPN;

namespace {

enum : uint16_t {
    DS_HEIGHT = 0x5500, DS_GROUND = 0x5504, DS_OBJECT = 0x5508, DS_SHAPE = 0x550c, DS_VARIANT = 0x5510,
    DS_OWNER = 0x5514, DS_SPRITE_MAP = 0x551c, DS_SPRITE_MAP2 = 0x5520,
    DS_DRAW_SPRITES = 0x0056,   // Byte: Sprites im Takt zeichnen (seg19:2373); seg17:3216 setzt 0, am Ende 1
    DS_START = 0x6344,          // 2 Words: Startzelle x, y
    DS_END = 0x6348,            // 2 Words: Zielzelle x, y (Vorschau)
    DS_DRAGGING = 0x634c,       // Byte: Strassenwerkzeug gezogen
    DS_ROAD_VALUE = 0x6508,     // 6 Bytes: Strassenwert je Abstand -1..4 (DS:6509[Abstand])
    DS_START_GROUND = 0x704e,   // Byte: Boden der Startzelle (seg17:3195)
    DS_START_SHAPE = 0x704f     // Byte: Hangform der Startzelle
};
enum { LIST_ISLANDS = 0, LIST_LODGING = 1, LIST_BUSINESS = 2, ISLAND_ROADS = 0x356 };
enum { CELLS = MAPN * MAPN };

bool InMap0(int x, int y) { return x >= 0 && x <= 250 && y >= 0 && y <= 250; }      // seg7:1f93 / 1fc2
bool Inner(int x, int y) { return x > 0 && x < 250 && y > 0 && y < 250; }

int S16(const save::Bytes& b, size_t o) { return (int16_t)(b[o] | b[o + 1] << 8); }
void W16(save::Bytes& b, size_t o, int v) { b[o] = (uint8_t)v; b[o + 1] = (uint8_t)(v >> 8); }

struct Ctx {
    save::MapFile& map; const data::GameData& gd; const data::HouseTables& h;
    save::Bytes& ground; save::Bytes& object; save::Bytes& shape; save::Bytes& variant; save::Bytes& owner;
    save::Bytes& spr1; save::Bytes& spr2;
    int startX = 0, startY = 0;   // DS:6344 / DS:6346
    int startGround = 0;          // DS:704E
    int incomplete = 0;
    Ctx(save::MapFile& m, const data::GameData& g, const data::HouseTables& hh)
        : map(m), gd(g), h(hh), ground(m.game.Ptr(DS_GROUND)), object(m.game.Ptr(DS_OBJECT)),
          shape(m.game.Ptr(DS_SHAPE)), variant(m.game.Ptr(DS_VARIANT)), owner(m.game.Ptr(DS_OWNER)),
          spr1(m.game.Ptr(DS_SPRITE_MAP)), spr2(m.game.Ptr(DS_SPRITE_MAP2)) {}

    static size_t C(int x, int y) { return (size_t)x * MAPN + (size_t)y; }
    // seg1:3dc9 / 3e0d / 3e8d / 3ed1 / 3f15: Objekt, Boden, Hangform, Variante, Besitzer; ausserhalb 1..249
    // 0xFF, 2 (Wasser), 0x10 (eben), 0, 0
    int Obj(int x, int y) const { return Inner(x, y) ? object[C(x, y)] : 0xff; }
    int Gnd(int x, int y) const { return Inner(x, y) ? ground[C(x, y)] : 2; }
    int Shp(int x, int y) const { return Inner(x, y) ? shape[C(x, y)] : 0x10; }
    int Var(int x, int y) const { return Inner(x, y) ? variant[C(x, y)] : 0; }
    int Own(int x, int y) const { return Inner(x, y) ? owner[C(x, y)] : 0; }
    // Direkter Zugriff wie im Original (ohne Randpruefung). Das Original kann bei der Meeresbruecke mit Bytewerten
    // 251..255 hinter die Arrays greifen; der Port liest dort 0 und schreibt nicht.
    bool InArray(int x, int y) const { return x >= 0 && y >= 0 && C(x, y) < (size_t)CELLS; }
    void Put(save::Bytes& a, int x, int y, int v) { if (InArray(x, y)) a[C(x, y)] = (uint8_t)v; else incomplete++; }
    int Get(const save::Bytes& a, int x, int y) const { return InArray(x, y) ? a[C(x, y)] : 0; }
};

bool IsRoadOrRiverBridge(int g) { return g >= 0x0a && g <= 0x3a; }
bool ShapeOk(int s) { return s == 0x10 || (s >= 0 && s <= 3); }   // eben oder einfache Rampe 0..3

// seg17:22be: Grundwert der Strassenart nach dem Boden der Zelle
int RoadBase(const Ctx& c, int x, int y) {
    switch (c.Gnd(x, y)) { case 1: return 0x0f; case 2: case 3: return 0x5f; case 4: case 5: return 0x1e; default: return 0; }
}

// seg17:232a: Strassenart der Zelle aus ihren Nachbarn. Gleich dem Nachbau in demolish.cpp (RoadTile, dort static).
int RoadTile(Ctx& c, int x, int y) {
    const int g = c.Gnd(x, y);
    if (g < 0x37) {
        ResetGround(c.map, c.gd, x, y);                                   // seg23:3199
        auto road = [&](int a, int b) { const int v = c.Gnd(a, b); return (v >= 0x0a && v <= 0x3a) || (v >= 0x5f && v <= 0x64); };
        const int n = (road(x + 1, y) ? 1 : 0) + (road(x, y + 1) ? 2 : 0) + (road(x - 1, y) ? 4 : 0) + (road(x, y - 1) ? 8 : 0);
        static const uint8_t kTile[16] = { 10, 0xb, 10, 0x13, 0xb, 0xb, 0x12, 0xd, 10, 0x14, 10, 0xe, 0x11, 0xf, 0xc, 0x10 };
        return RoadBase(c, x, y) + kTile[n];
    }
    // Strasse ueber einen Fluss (0x3B..0x3E): Bruecke 0x0B mit Variante je Richtung
    switch (g) {
    case 0x3b: c.Put(c.object, x, y, 0xb); c.Put(c.variant, x, y, 0); return 0x37;
    case 0x3c: c.Put(c.object, x, y, 0xb); c.Put(c.variant, x, y, 2); return 0x39;
    case 0x3d: c.Put(c.object, x, y, 0xb); c.Put(c.variant, x, y, 1); return 0x38;
    case 0x3e: c.Put(c.object, x, y, 0xb); c.Put(c.variant, x, y, 3); return 0x3a;
    default: return g;
    }
}

// seg17:2831: darf in (x, y) eine Strasse liegen? Frei (leer oder Palme), kein Wasser, Startzelle kein Wasser
// (DS:704E in {0, 1, 4, 5, 0x0A..0x3E}); auf einer Rampe bzw. ueber einem Fluss nur in Laengsrichtung, also in
// der Zeile bzw. Spalte der Startzelle (DS:6344 / DS:6346).
bool CanRoad(const Ctx& c, int x, int y) {
    const int o = c.Obj(x, y);
    if (o != 0xff && o != 0x0c) return false;
    const int g = c.Gnd(x, y);
    if (g == 3 || g == 2) return false;
    const int s0 = c.startGround;
    if (!(s0 == 0 || s0 == 1 || s0 == 4 || s0 == 5 || (s0 >= 0x0a && s0 <= 0x3e))) return false;
    const int s = c.Shp(x, y);
    if (s != 0x10) {
        switch (s) {
        case 0: case 2: return c.startY == y;
        case 1: case 3: return c.startX == x;
        default: return false;
        }
    }
    if (g < 0x3a) return true;
    switch (g) {
    case 0x3b: case 0x3c: return c.startY == y;
    case 0x3d: case 0x3e: return c.startX == x;
    default: return false;                                                // auch 0x3A
    }
}

// seg17:29d8: wie 2831 ohne Startzelle und Richtung (Pruefung in seg17:2b0c)
bool CanRoadHere(const Ctx& c, int x, int y) {
    const int o = c.Obj(x, y);
    if (o != 0xff && o != 0x0c) return false;
    const int g = c.Gnd(x, y);
    if (g == 3 || g == 2) return false;
    return ShapeOk(c.Shp(x, y));
}

// seg17:2a82: Wasser (Boden 2/3), eben oder einfache Rampe - hier darf eine Meeresbruecke liegen
bool CanBridge(const Ctx& c, int x, int y) {
    const int g = c.Gnd(x, y);
    if (g != 3 && g != 2) return false;
    return ShapeOk(c.Shp(x, y));
}

// seg17:2b0c: Strasse in (x, y) legen. Palme bzw. Objekt weg, Variante 0; eben: Strassenart aus den Nachbarn
// (seg17:232a), Rampe 0..3: Grundwert + 0x15..0x18. Danach die vier Nachbarstrassen (wie seg17:302a) und beide
// Sprite-Karten der Zelle := 0xFF.
void LayRoad(Ctx& c, int x, int y) {
    if (!CanRoadHere(c, x, y)) return;
    const int s = c.Shp(x, y);
    if (s == 0x10) {
        c.Put(c.variant, x, y, 0); c.Put(c.object, x, y, 0xff);
        const int t = RoadTile(c, x, y);
        c.Put(c.ground, x, y, t);
    }
    for (int k = 0; k < 4; k++)
        if (c.Shp(x, y) == k) {
            c.Put(c.variant, x, y, 0); c.Put(c.object, x, y, 0xff);
            c.Put(c.ground, x, y, RoadBase(c, x, y) + 0x15 + k);
        }
    FixRoadNeighbours(c.map, c.gd, x, y);                                  // gleiche Schritte wie seg17:302a
    c.Put(c.spr1, x, y, 0xff); c.Put(c.spr2, x, y, 0xff);
}

// seg17:261a: Bodenart der Meeresbruecke. Eben: Laengsstueck 0x63 (Variante 4), wenn der Nachbar x+1 oder x-1
// schon Bruecke (0x5F..0x64) mit Variante 0, 2 oder 4 ist, sonst 0x64 (Variante 5); Rampe 0..3: Auffahrt
// 0x5F..0x62 (Variante 0..3). Objekt immer 0x34; andere Hangformen: Boden unveraendert.
int BridgeTile(Ctx& c, int x, int y) {
    const int g = c.Gnd(x, y);
    const int s = c.Shp(x, y);
    auto along = [&](int a) {
        const int v = c.Var(a, y), n = c.Gnd(a, y);
        return (v == 4 || v == 0 || v == 2) && n >= 0x5f && n <= 0x64;
    };
    if (s == 0x10) {
        c.Put(c.object, x, y, 0x34);
        if (along(x + 1) || along(x - 1)) { c.Put(c.variant, x, y, 4); return 0x63; }
        c.Put(c.variant, x, y, 5); return 0x64;
    }
    if (s >= 0 && s <= 3) { c.Put(c.object, x, y, 0x34); c.Put(c.variant, x, y, s); return 0x5f + s; }
    return g;
}

// seg17:2e6a (near): Meeresbruecke in (x, y) legen, Sprite-Karten := 0xFF, dann die Nachbarstrassen
void LayBridge(Ctx& c, int x, int y) {
    if (CanBridge(c, x, y)) {
        const int t = BridgeTile(c, x, y);
        c.Put(c.ground, x, y, t);
        c.Put(c.spr1, x, y, 0xff); c.Put(c.spr2, x, y, 0xff);
    }
    FixRoadNeighbours(c.map, c.gd, x, y);
}

// seg17:3216(player, x1, y1, x2, y2, &endX, &endY, &count). Nur die Hauptrichtung (groessere Differenz; bei
// Gleichstand y) wird gelegt, die Linie bleibt in Zeile y1 bzw. Spalte x1. Zaehlvariablen sind im Original Bytes.
bool Lay(Ctx& c, int player, int x1, int y1, int x2, int y2, uint8_t& ex, uint8_t& ey, long& count) {
    save::SaveGame& g = c.map.game;
    count = 0;
    g.Ds(DS_DRAW_SPRITES)[0] = 0;
    bool built = false;
    W16(g.Ds(DS_START), 0, x1); W16(g.Ds(DS_START), 2, y1);
    c.startX = x1; c.startY = y1;
    c.startGround = g.U8(DS_START_GROUND);
    const bool alongX = std::abs(x2 - x1) > std::abs(y2 - y1);
    const bool bridge = c.startGround == 2 || c.startGround == 3;
    auto check = [&](int x, int y) { return bridge ? CanBridge(c, x, y) : CanRoad(c, x, y); };

    // eine Zelle der Linie: nur wenn dort noch keine Strasse liegt und sie niemandem bzw. dem Spieler gehoert
    auto cell = [&](int x, int y) {
        if (IsRoadOrRiverBridge(c.Gnd(x, y))) return;
        const int own = c.Own(x, y);
        if (own != 0 && own != player) return;
        if (c.Get(c.owner, x, y) == 0) count++;
        if (bridge) LayBridge(c, x, y); else LayRoad(c, x, y);
        c.Put(c.owner, x, y, player);
        built = true;
    };
    // Schleife wie im Original mit Byte-Zaehler; Abbruch nach 256 Schritten nur als Schutz (das Original liefe bei
    // einer Meeresbruecke mit Ziel 0 ueber den Rand weiter)
    auto run = [&]() {
        uint8_t p = (uint8_t)(alongX ? x1 : y1);
        const int to = alongX ? x2 : y2, from = alongX ? x1 : y1;
        uint8_t& out = alongX ? ex : ey;
        if (alongX) ey = (uint8_t)y1; else ex = (uint8_t)x1;
        for (int guard = 0; guard < 256; guard++) {
            const int x = alongX ? p : x1, y = alongX ? y1 : p;
            if (!check(x, y)) return;
            if (from < to ? p > to : p < to) return;
            cell(x, y);
            out = p;
            if (from < to) p++; else p--;
        }
        c.incomplete++;
    };

    if (!bridge) {
        if (CanRoad(c, x1, y1)) run();
    } else {
        // Gegenueberliegendes Ufer suchen: so weit Wasser, wie die Linie reicht
        uint8_t bx = (uint8_t)x1, by = (uint8_t)y1;
        uint8_t& p = alongX ? bx : by;
        const int to = alongX ? x2 : y2, from = alongX ? x1 : y1;
        int guard = 0;
        if (from < to) { while (guard++ < 256 && check(bx, by) && p <= to) p++; p--; }
        else { while (guard++ < 256 && check(bx, by) && p >= to) p--; p++; }
        if (guard > 256) c.incomplete++;
        const int s1 = c.Shp(x1, y1), s2 = c.Shp(bx, by);
        // nur zwischen zwei gegenlaeufigen Rampen (0/2 bzw. 1/3)
        const bool ramps = (s1 == 0 && s2 == 2) || (s1 == 2 && s2 == 0) || (s1 == 1 && s2 == 3) || (s1 == 3 && s2 == 1);
        if (ramps && CanBridge(c, x1, y1)) run();
    }
    if (player == 1 && built) audio::Sound(audio::SND_STRASSE);           // seg17:3c20 (0x11)
    g.Ds(DS_DRAGGING)[0] = 0;
    g.Ds(DS_DRAW_SPRITES)[0] = 1;
    return built;
}

// seg7:15d2: zaehlt (x, y) als Anschluss fuer Insel island? Strasse 0x0A..0x3A oder Gebaeude der Bauart 9/10.
bool IsConnection(const Ctx& c, int island, int x, int y) {
    if (!InMap0(x, y) || IslandAt(c.map, x, y) != island) return false;
    const size_t k = Ctx::C(x, y);
    if (c.ground[k] >= 0x0a && c.ground[k] <= 0x3a) return true;
    const int o = c.object[k];
    if (o > 0x7f || o >= data::HouseTables::COUNT) return false;          // 0x7F liest im Original hinter HAUSDATA
    const int kind = c.h.info[(size_t)o][5];
    return kind == 9 || kind == 10;
}

// seg7:1706(x1, y1, x2, y2): Abstand 1..4 des Rechtecks zum naechsten Anschluss, -1 wenn keiner. Die Insel ist die
// der Zelle (x1, y1).
int ConnectionDistance(const Ctx& c, int x1, int y1, int x2, int y2) {
    const int island = IslandAt(c.map, x1, y1);
    for (int d = 1; d < 5; d++) {
        bool found = false;
        for (int a = x1 - d; a <= x2 + d; a++)
            if (IsConnection(c, island, a, y1 - d) | IsConnection(c, island, a, y2 + d)) found = true;
        for (int b = y1 - d + 1; b <= y2 + d - 1; b++)
            if (IsConnection(c, island, x1 - d, b) | IsConnection(c, island, x2 + d, b)) found = true;
        if (found) return d;
    }
    return -1;
}

// seg16:1a66(y, x, value): Strassenwert in den Eintrag des Gebaeudes mit Teil (x, y) schreiben (Byte 2 des Eintrags
// in Liste 1 bei Buchungsklasse 0, in Liste 2 bei Klasse 1/2; erster Eintrag mit passendem Anker)
void SetRoadValue(Ctx& c, int x, int y, int value) {
    // seg7:154c: Anker des Gebaeudes
    const int o = c.object[Ctx::C(x, y)];
    if ((size_t)o >= c.gd.hausNr.size()) return;
    const auto& nr = c.gd.hausNr[(size_t)o];
    const int per = nr.size() > 5 ? nr[5] : 0, wide = nr.size() > 3 ? nr[3] : 0;
    if (per <= 0 || wide <= 0) { c.incomplete++; return; }                // Original: Division durch 0
    const int part = c.variant[Ctx::C(x, y)] % per;
    const int ax = x - part % wide, ay = y - part / wide;
    if (!c.InArray(ax, ay)) { c.incomplete++; return; }
    const int ao = c.object[Ctx::C(ax, ay)];
    if (ao >= data::HouseTables::COUNT) { c.incomplete++; return; }
    const int cls = BookingClass(c.h.info[(size_t)ao][5]);                 // DS:1341
    int list = -1;
    if (cls == 0) list = LIST_LODGING; else if (cls == 1 || cls == 2) list = LIST_BUSINESS;
    if (list < 0) return;
    for (save::Bytes& e : c.map.game.lists[list])
        if (e.size() > 6 && S16(e, 3) == ax && S16(e, 5) == ay) { e[2] = (uint8_t)value; break; }
}

// seg16:2178(x1, y1, endX, endY): Strassenzellen der Insel zaehlen und den Strassenwert aller Gebaeude im Umkreis neu
// bestimmen
void UpdateConnections(Ctx& c, int x1, int y1, int ex, int ey) {
    save::SaveGame& g = c.map.game;
    const int island = IslandAt(c.map, x1, y1);
    save::Bytes* rec = nullptr;                                            // seg14:2591
    for (save::Bytes& r : g.lists[LIST_ISLANDS])
        if (r.size() >= ISLAND_ROADS + 2 && S16(r, 0) == island) { rec = &r; break; }
    if (c.startGround != 2 && c.startGround != 3) {
        // Word +0x356: Zahl der Strassenzellen der Insel += Laenge der Linie (unabhaengig davon, was gelegt wurde)
        if (rec) W16(*rec, ISLAND_ROADS, S16(*rec, ISLAND_ROADS) + std::max(std::abs(x1 - ex), std::abs(y1 - ey)) + 1);
        else c.incomplete++;                                               // Original: Schreiben ueber Nullzeiger
    }
    const int xLo = std::min(std::max(std::min(x1, ex) - 8, 0), 250), xHi = std::max(std::min(std::max(x1, ex) + 4, 250), 0);
    const int yLo = std::min(std::max(std::min(y1, ey) - 8, 0), 250), yHi = std::max(std::min(std::max(y1, ey) + 4, 250), 0);
    const save::Bytes& value = g.Ds(DS_ROAD_VALUE);
    for (int a = xLo; a <= xHi; a++)
        for (int b = yLo; b <= yHi; b++) {
            const size_t k = Ctx::C(a, b);
            const int o = c.object[k];
            if (o >= 0x7f || c.variant[k] != 0) continue;
            if ((size_t)o >= c.gd.hausNr.size() || c.gd.hausNr[(size_t)o].size() < 5) { c.incomplete++; continue; }
            const auto& nr = c.gd.hausNr[(size_t)o];                       // Spalten 3/4: Breite, Tiefe (DS:54F2)
            const int d = ConnectionDistance(c, a, b, a + nr[3] - 1, b + nr[4] - 1);
            SetRoadValue(c, a, b, value[(size_t)(d + 1)]);                 // DS:6509[d]
        }
}

}

long RoadBuildCost() {
    static long cost = -1;
    if (cost < 0) {
        // seg3:0000 liest MODATYP.DAT der Reihe nach; "Strassenbaukosten" ist der Wert nach DS:64EA (Abriss)
        const std::vector<std::string> lines = data::ReadTextLines("DATA\\MODATYP.DAT");
        cost = 2000;
        for (size_t i = 0; i + 1 < lines.size(); i++)
            if (lines[i].compare(0, 17, "Strassenbaukosten") == 0) { cost = std::strtol(lines[i + 1].c_str(), nullptr, 10); break; }
    }
    return cost;
}

void RoadMouseDown(save::MapFile& map, int x, int y) {
    // seg4:39b3 (Zelle unter der Maus nach DS:605A/605C) ist Oberflaeche
    if (!InMap0(x, y)) return;
    save::SaveGame& g = map.game;
    W16(g.Ds(DS_START), 0, x); W16(g.Ds(DS_START), 2, y);
    W16(g.Ds(DS_END), 0, x); W16(g.Ds(DS_END), 2, y);
    g.Ds(DS_DRAGGING)[0] = 1;
    const size_t c = (size_t)x * MAPN + (size_t)y;
    g.Ds(DS_START_GROUND)[0] = Inner(x, y) ? g.Ptr(DS_GROUND)[c] : 2;     // seg1:3e0d
    g.Ds(DS_START_SHAPE)[0] = Inner(x, y) ? g.Ptr(DS_SHAPE)[c] : 0x10;    // seg1:3e8d
}

RoadResult BuildRoad(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                     int player, int x1, int y1, int x2, int y2) {
    (void)rng;                                                             // keine Zufallszahlen in diesem Weg
    RoadResult r;
    save::SaveGame& g = map.game;
    r.endX = x1; r.endY = y1;
    if (!InMap0(x1, y1) || !InMap0(x2, y2)) { g.Ds(DS_DRAGGING)[0] = 0; return r; }
    const int32_t perCell = (int32_t)RoadBuildCost();
    if (player == 1) {
        // Hoechstkosten: laengere Seite des Rechtecks * DS:64EE (seg7:0f19 Max, 0f53 Min, seg34:14a4)
        const int32_t len = std::max(std::abs(y1 - y2) + 1, std::abs(x1 - x2) + 1);
        const int32_t maxCost = (int32_t)((uint32_t)len * (uint32_t)perCell);
        if (maxCost > (int32_t)Money(map, 1)) {
            r.message = 0x0e;                                              // seg7:232d (setzt auch DS:009A = 0x14)
            g.Ds(DS_DRAGGING)[0] = 0;
            return r;                                                      // *out bleibt im Original uninitialisiert
        }
    }
    Ctx c(map, gd, h);
    uint8_t ex = (uint8_t)x1, ey = (uint8_t)y1;   // im Original uninitialisierte lokale Variablen von seg16:2396
    long count = 0;
    if (Lay(c, player, x1, y1, x2, y2, ex, ey, count)) {
        r.built = true;
        UpdateConnections(c, x1, y1, ex, ey);                              // seg16:2178
        // seg24:15f4 und seg11:264d: Karte neu zeichnen (Oberflaeche)
        const int32_t cost = (int32_t)((uint32_t)perCell * (uint32_t)count);   // seg34:14a4
        ChangeMoney(g, player, -cost);                                     // seg16:01e7
        if (player == 1) {
            BookBalance(g, 0x6a, -cost);                                   // seg15:1419
            BalanceRefresh(g);                                             // seg15:2617
            MoneySprite(map, cost, x2, y2);                                // seg18:0153
        }
        r.cost = cost;
    } else if (player == 1) {
        const size_t k = (size_t)x1 * MAPN + (size_t)y1;
        const int o = g.Ptr(DS_OBJECT)[k];
        if (o != 0xff && o != 0x0b && o != 0x34) {
            // seg7:235a: Hinweis in der Statuszeile - Objekt >= 0x7F: Meldung 1; Palme: nichts; sonst Kurzname des
            // Gebaeudes und FEHLER.TXT Zeile 0x1E
            if (o >= 0x7f) r.message = 1;
            else if (o != 0x0c) { r.message = 0x1e; r.hintObject = o; }
        } else {
            const int gr = g.Ptr(DS_GROUND)[k];
            // DS:13F8 = {0x3B..0x3E} (Fluesse)
            if (gr >= 0x37 && gr <= 0x5e && !(gr >= 0x3b && gr <= 0x3e)) r.message = 0x1f;
        }
    }
    r.cells = count;
    r.endX = ex; r.endY = ey;
    r.incomplete = c.incomplete;
    return r;
}


static void LoadStart(Ctx& c) {
    const save::SaveGame& g = c.map.game;
    c.startX = (int16_t)g.U16(DS_START);
    c.startY = (int16_t)(g.Ds(DS_START)[2] | g.Ds(DS_START)[3] << 8);
    c.startGround = g.U8(DS_START_GROUND);
}

bool RoadCellAllowed(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int x, int y) {
    Ctx c(map, gd, h);
    LoadStart(c);
    return CanRoad(c, x, y);
}

bool BridgeCellAllowed(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int x, int y) {
    Ctx c(map, gd, h);
    LoadStart(c);
    return CanBridge(c, x, y);
}

bool RoadHereAllowed(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int x, int y) {
    Ctx c(map, gd, h);
    return CanRoadHere(c, x, y);
}

}
