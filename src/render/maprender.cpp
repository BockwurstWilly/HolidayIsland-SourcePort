#include "maprender.h"
#include "../game/ds_tables.inc"              // DS:00AC (Hoehe je Hangform)
#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

namespace render {

using data::Atlas;
using data::GameData;
using data::Row;
using save::MAPN;

enum { FLAT = 16, LAST = MAPN - 1 };

void ViewToMap(int rot, int I, int J, int& i, int& j) {
    for (int r = rot & 3; r > 0; r--) { int t = LAST - J; J = I; I = t; }       // Umkehrung von (i,j) -> (j, LAST-i)
    i = I; j = J;
}
void MapToView(int rot, int i, int j, int& I, int& J) {
    for (int r = rot & 3; r > 0; r--) { int t = j; j = LAST - i; i = t; }
    I = i; J = j;
}

// Hoehe der Ecke, die bei Blickrichtung rot oben (Bild-Norden) liegt. Das Hoehenfeld ist ein
// Vertex-Gitter: N=H[i-1][j-1], O=H[i][j-1], S=H[i][j], W=H[i-1][j]. Bild-Norden ist bei rot=1 die
// Ost-Ecke der Kartenzelle, bei rot=2 die Sued-Ecke, bei rot=3 die West-Ecke.
static int TopHeight(const save::MapFile& map, int rot, int i, int j) {
    static const int di[4] = { -1, 0, 0, -1 }, dj[4] = { -1, -1, 0, 0 };
    int a = i + di[rot & 3], b = j + dj[rot & 3];
    return (a >= 0 && b >= 0 && a < MAPN && b < MAPN) ? map.height[a * MAPN + b] : 0;
}

// Spalten, auf die Blit gerade beschraenkt ist (nur fuer den Nachlauf unter dem Bildrand, seg11:1f04: das Original
// zeichnet in 32 Pixel breiten Streifen, je Streifen eine Zellhaelfte)
static int gClipX0 = 0, gClipX1 = 1 << 30;
struct ClipX {
    ClipX(int a, int b) { gClipX0 = a; gClipX1 = b; }
    ~ClipX() { gClipX0 = 0; gClipX1 = 1 << 30; }
};

// Maskierter Blit: die Maske liegt als eigenes Rechteck im Atlas (Index 0 = deckend).
static void Blit(Framebuffer& fb, const Atlas& a, int sx, int sy, int w, int h, int mx, int my, int dx, int dy) {
    if (sx < 0 || sy < 0 || mx < 0 || my < 0 || sx + w > a.w || mx + w > a.w) return;
    h = std::min(h, std::min(a.h - sy, a.h - my));
    int x0 = std::max(std::max(0, gClipX0) - dx, 0), x1 = std::min(w, std::min(fb.w, gClipX1) - dx);
    int y0 = std::max(0, -dy), y1 = std::min(h, fb.h - dy);
    for (int y = y0; y < y1; y++) {
        const uint8_t* s = &a.idx[(size_t)(sy + y) * a.w + sx];
        const uint8_t* m = &a.idx[(size_t)(my + y) * a.w + mx];
        uint32_t* d = &fb.px[(size_t)(dy + y) * fb.w + dx];
        for (int x = x0; x < x1; x++) if (m[x] == 0) d[x] = a.pal[s[x]];
    }
}

// GROUNDNR.DAT: Index = Block*19 + Hangform -> (Anzahl Varianten, Start in GROUNPOS.DAT)
static const Row* GroundRow(const GameData& gd, int type, int shape, int var) {
    int block = type == 4 ? 3 : type;          // 0 Sand, 1 Gras, 2 Wasser/Strand, 4 Gras-Sand-Uebergang
    size_t gi = (size_t)block * GameData::SHAPES + shape;
    if (gi >= gd.groundNr.size()) return nullptr;
    int cnt = std::max(1, gd.groundNr[gi][0]);
    size_t pi = (size_t)gd.groundNr[gi][1] + var % cnt;
    return pi < gd.groundPos.size() ? &gd.groundPos[pi] : nullptr;
}

// DS:00AC: Hoehe je Hangform in Blickrichtung (seg11:12c6, 1410, 159e)
static int ShapeLift(int shape) {
    using namespace game::dsconst;
    const int ac = 0xac + shape * 2;
    return ac >= LO2 && ac + 1 < HI2 ? (int)(int16_t)(kBlob2[ac - LO2] | kBlob2[ac - LO2 + 1] << 8) : 0;
}

// Sturmflut (DS:0086 != 0, seg11:1114-120b): das Original zeichnet die Zelle mit veraenderten Werten, ohne die Karte zu
// aendern. Tiefste Ecke (seg7:208d: Min der vier Ecken i/j, i-1/j, i/j-1, i-1/j-1, 0 fuer Zellen ausserhalb 1..249)
// 0: Fluss (Boden >= 0x37) wird Wasser 2, Eckhoehe 1, Hangform in Blickrichtung 8/9/0x0B -> -4, 0x0A -> 6 mit Hoehe 2,
//    sonst flach 0x10; 1: Boden wird Wasser 2, nur die Fluesse 0x47/0x4A/0x4D/0x50 werden 0x53..0x56, Hoehe und Hangform
//    bleiben. In beiden Faellen verschwindet das Objekt (Variante 0), nur eine Palme (0x0C) bleibt mit Variante % gesamt.
// Bodenvariante ist danach immer 0 (seg11:153f-1592). Ab Tiefe 2 aendert sich nichts.
struct FloodCell { bool on = false; int ground = 0, vshape = 0, var = 0, object = 255, dy = 0; };
static FloodCell Flood(const GameData& gd, const save::MapFile& map, int rot, int i, int j) {
    FloodCell f;
    if (!map.game.U8(0x0086) || !save::MapFile::InMap(i, j)) return f;
    auto h = [&](int a, int b) { return (int)map.height[(size_t)a * MAPN + b]; };
    const int low = i > 0 && i < 0xfa && j > 0 && j < 0xfa
                        ? std::min(std::min(h(i, j), h(i - 1, j)), std::min(h(i, j - 1), h(i - 1, j - 1))) : 0;
    if (low > 1) return f;
    const int c = i * MAPN + j;
    int vshape = map.shape[c];
    if (vshape < GameData::SHAPES) vshape = gd.viewShape[(size_t)rot * GameData::SHAPES + vshape];
    f.on = true; f.ground = map.ground[c]; f.vshape = vshape;
    if (low == 0) {
        if (f.ground >= 0x37) f.ground = 2;
        int a = i, b = j;                                                    // seg11:075e: Eckhoehe der Zelle
        switch (rot & 3) {
        case 1: a = i - 1; break;
        case 2: a = i - 1; b = j - 1; break;
        case 3: b = j - 1; break;
        default: break;
        }
        const int h0 = a >= 0 && b >= 0 ? h(a, b) : 0;
        int nh = 1;
        if (vshape == 8 || vshape == 9 || vshape == 0x0b) f.vshape = vshape - 4;
        else if (vshape == 0x0a) { f.vshape = 6; nh = 2; }
        else f.vshape = FLAT;
        // Bildzeile im Original: Basis - Eckhoehe * 9 - DS:00AC[Hangform]; der Port setzt die Zeile ueber die
        // Ecke TopHeight, deshalb nur die Differenz zur ungefluteten Zelle
        f.dy = (h0 - nh) * LEVEL_H + ShapeLift(vshape) - ShapeLift(f.vshape);
    } else {
        const int g = f.ground;
        f.ground = g == 0x47 ? 0x53 : g == 0x4a ? 0x54 : g == 0x4d ? 0x55 : g == 0x50 ? 0x56 : 2;
    }
    if (map.object[c] == 0x0c && gd.hausNr.size() > 0x0c && gd.hausNr[0x0c][6] > 0) {
        f.object = 0x0c; f.var = map.variant[c] % gd.hausNr[0x0c][6];
    }
    return f;
}

// Bodenkachel einer Zelle (GROUNPOS-/STRASPOS-/FLUSSPOS-Zeile: Hoehe, x, y, Breite, Maskex, Maskey)
static const Row* GroundTile(const GameData& gd, const save::MapFile& map, int rot, int i, int j,
                             const FloodCell* fl = nullptr) {
    const Row* r = nullptr;
    if (!save::MapFile::InMap(i, j)) r = GroundRow(gd, 2, FLAT, 0);          // ausserhalb der Karte: offenes Meer
    else if (fl && fl->on) {
        const int t = fl->ground;
        if (t >= 55) {
            int k = t - 55;
            if (k < GameData::RIVERS) k = gd.viewRiver[(size_t)rot * GameData::RIVERS + k];
            if ((size_t)k < gd.flussPos.size()) r = &gd.flussPos[(size_t)k];
        } else if (t >= 10) {
            int k = t - 10;
            if (k < GameData::ROADS) k = gd.viewRoad[(size_t)rot * GameData::ROADS + k];
            if ((size_t)k < gd.strasPos.size()) r = &gd.strasPos[(size_t)k];
        } else r = GroundRow(gd, t, fl->vshape, 0);                         // Variante 0 (seg11:153f-1592)
    } else {
        int c = i * MAPN + j, t = map.ground[c];
        if (t >= 55) {
            int k = t - 55;
            if (k < GameData::RIVERS) k = gd.viewRiver[(size_t)rot * GameData::RIVERS + k];
            if ((size_t)k < gd.flussPos.size()) r = &gd.flussPos[(size_t)k];
        } else if (t >= 10) {
            int k = t - 10;
            if (k < GameData::ROADS) k = gd.viewRoad[(size_t)rot * GameData::ROADS + k];
            if ((size_t)k < gd.strasPos.size()) r = &gd.strasPos[(size_t)k];
        } else {
            int shape = map.shape[c];
            if (shape < GameData::SHAPES) shape = gd.viewShape[(size_t)rot * GameData::SHAPES + shape];
            // Bodenvariante: ohne Objekt die Variante der Zelle. Unter einer Palme (Objekt 12) steckt sie in der
            // Zehnerstelle (Variante = Bodenvariante * 10 + Palmenstufe, seg3:1129), sonst gilt Variante 0.
            int var = 0;
            if (map.object[c] == 255) var = map.variant[c];
            else if (map.object[c] == 12 && gd.hausNr.size() > 12 && gd.hausNr[12][6] > 0) var = map.variant[c] / gd.hausNr[12][6];
            r = GroundRow(gd, t, shape, var);
        }
    }
    return r;
}

static void DrawGround(Framebuffer& fb, const GameData& gd, const save::MapFile& map, int rot, int i, int j, int x, int y,
                       const FloodCell* fl = nullptr) {
    if (fl && fl->on) y += fl->dy;
    else if (!save::MapFile::InMap(i, j) && map.game.U8(0x0086)) y -= LEVEL_H;   // seg11:1e37: Rand eine Stufe hoeher
    const Row* r = GroundTile(gd, map, rot, i, j, fl);
    if (r) Blit(fb, gd.ground, (*r)[1], (*r)[2], (*r)[3], (*r)[0], (*r)[4], (*r)[5], x, y);
}

bool PickCell(const GameData& gd, const save::MapFile& map, int camX, int camY, int rot, int px, int py, int& ci, int& cj) {
    rot &= 3;
    const int wx = px + camX, wy = py + camY;
    // Zeilen von vorn nach hinten: die vorderste Kachel, deren Maske den Punkt deckt, gewinnt
    const int sTop = wy / HALF_H - 2, sBottom = (wy + 12 * LEVEL_H) / HALF_H + 2;
    for (int s = sBottom; s >= sTop; s--)
        for (int d = wx / HALF_W - 1; d <= wx / HALF_W + 2; d++) {
            if ((s + d) & 1) continue;
            int I = (s + d) / 2, J = (s - d) / 2, i, j;
            ViewToMap(rot, I, J, i, j);
            if (!save::MapFile::InMap(i, j)) continue;
            const Row* r = GroundTile(gd, map, rot, i, j);
            if (!r) continue;
            int x = d * HALF_W - HALF_W, y = s * HALF_H - TopHeight(map, rot, i, j) * LEVEL_H;
            int u = wx - x, v = wy - y;
            if (u < 0 || v < 0 || u >= (*r)[3] || v >= (*r)[0]) continue;
            int mx = (*r)[4] + u, my = (*r)[5] + v;
            if (mx >= gd.ground.w || my >= gd.ground.h || gd.ground.idx[(size_t)my * gd.ground.w + mx] != 0) continue;
            ci = i; cj = j;
            return true;
        }
    return false;
}

// seg4:39c2 (Erklaerung in maprender.h). Lokale des Originals: [bp-2] Spalte, [bp-0xE] e, [bp-0xC] f, [bp-4] acc,
// [bp-0x12]/[bp-0x14] Zelle, [bp-0x1B] fertig.
bool PickCellSeg4(const GameData& gd, const save::MapFile& map, int px, int py, int imgW, int imgH, int& ci, int& cj) {
    const save::SaveGame& g = map.game;
    auto word = [](const save::Bytes& b, long o) { return o >= 0 && (size_t)o + 1 < b.size() ? (int)(int16_t)(b[(size_t)o] | b[(size_t)o + 1] << 8) : 0; };
    auto byte = [](const save::Bytes& b, long o) { return o >= 0 && (size_t)o < b.size() ? (int)b[(size_t)o] : 0; };
    const save::Bytes& origin = g.Ds(0x5530);
    const int x0 = word(origin, 0), y0 = word(origin, 2), half = (int)(int16_t)g.U16(0x5534), rot = g.U8(0x007c);
    const save::Bytes &t6692 = g.Ptr(0x6692), &t6696 = g.Ptr(0x6696), &t669a = g.Ptr(0x669a), &t669e = g.Ptr(0x669e);
    const save::Bytes &stepX = g.Ptr(0x668a), &stepY = g.Ptr(0x668e), &viewShape = g.Ptr(0x667e);
    px = std::max(0, std::min(imgW, px));                                          // seg7:0f19 Max, seg7:0f53 Min
    py = std::max(0, std::min(imgH, py));
    const int col = px / 32;
    int e = (col % 2 + half) % 2;
    // DS:6692/669A haben je Richtung und e nur 20 Spalten (0x28 Bytes, 624 Pixel des Originalbilds). Sie steigen streng
    // linear (alle zwei Spalten eine Zelle), daher setzt der Port breitere Bilder genau so fort; innerhalb der 20 Spalten
    // ist das Ergebnis dasselbe wie im Original.
    auto colWord = [&](const save::Bytes& t, int c) {
        const int base = rot * 0x50 + e * 0x28;
        if (c < 20) return word(t, base + c * 2);
        const int p = c % 2, v0 = word(t, base + p * 2);
        return v0 + (c / 2) * (word(t, base + (p + 2) * 2) - v0);
    };
    int x = colWord(t6692, col) + x0 + word(t6696, rot * 0x6c + e * 0x36);
    int y = colWord(t669a, col) + y0 + word(t669e, rot * 0x6c + e * 0x36);
    int f = 1 - e, acc = -16;
    // Hoehe der Kachel (x,y): Eckhoehe * 9 + DS:00AC[Hangform in Blickrichtung]; ausserhalb Hoehe 0, Hangform 0x10
    auto lift = [&](int cx, int cy, int& shape) {
        int h = 0; shape = 0x10;
        if (cx >= 0 && cy >= 0 && cx <= 0xfa && cy <= 0xfa) {
            int a = cx, b = cy;                                                     // seg11:075e
            switch (rot) {
            case 1: a = cx - 1; break;
            case 2: a = cx - 1; b = cy - 1; break;
            case 3: b = cy - 1; break;
            default: break;
            }
            h = (a >= 0 && b >= 0) ? map.height[(size_t)a * MAPN + b] : 0;
            shape = byte(viewShape, rot * 0x13 + map.shape[(size_t)cx * MAPN + cy]);
        }
        using namespace game::dsconst;
        const int ac = 0xac + shape * 2;
        const int tab = ac >= LO2 && ac + 1 < HI2 ? (int)(int16_t)(kBlob2[ac - LO2] | kBlob2[ac - LO2 + 1] << 8) : 0;
        return h * 9 + tab;
    };
    for (int guard = 0; guard < 1000; guard++) {
        int shape;
        if (acc - lift(x, y, shape) > py) {
            acc -= 16;
            f = 1 - f;
            x -= word(stepX, rot * 4 + f * 2);
            y -= word(stepY, rot * 4 + f * 2);
            const int dy = py - (acc - lift(x, y, shape));
            const int dx = f * 32 + px % 32;
            bool black = true;                                                       // GetPixel(DS:5FCE, ...) = 0
            if (shape >= 0 && (size_t)shape < gd.gfxPos.size() && gd.gfxPos[(size_t)shape].size() >= 3) {
                const int gx = gd.gfxPos[(size_t)shape][1] + dx, gy = gd.gfxPos[(size_t)shape][2] + dy;
                if (gx >= 0 && gy >= 0 && gx < gd.ground.w && gy < gd.ground.h)
                    black = (gd.ground.pal[gd.ground.idx[(size_t)gy * gd.ground.w + gx]] & 0xffffff) == 0;
                else black = false;                                                  // ausserhalb: CLR_INVALID
            }
            if (black) { ci = x - word(stepX, rot * 4 + (1 - f) * 2); cj = y - word(stepY, rot * 4 + (1 - f) * 2); }
            else { ci = x; cj = y; }
            return save::MapFile::InMap(ci, cj);
        }
        acc += 16;
        x += word(stepX, rot * 4 + f * 2);
        y += word(stepY, rot * 4 + f * 2);
        f = 1 - f;
    }
    return false;
}

// Welcher HAUSPOS-Eintrag gilt fuer diese Zelle bei Blickrichtung rot? (seg11:0997, gerufen aus seg11:123c)
// HAUSNR-Zeile: Variationen, Gedreht, Hauspos, xBloecke, yBloecke, Bloecke, gesamt, WoistGrafik.
// Sonderfaelle: Objekt 0x0B und 0x34 (Meeresbruecke) ueber die Tabellen DS:1A8E (4 je Richtung) bzw. DS:1A9E
// (6 je Richtung); Objekte 0, 0x0C, 0x15, 0x1F, 0x24 unveraendert. Sonst dreht seg11:0811 den Blockindex
// (Richtung 1: (xB-1-i%xB)*yB + i/xB, 2: xB*yB-1-i, 3: (i%xB)*yB + yB-1-i/xB, als Byte), bei Richtung 1/3 tritt
// das "gedrehte Haus" an die Stelle, Brueckenteile 0x28/0x2C/0x30 werden bei Richtung 1/2 zu 0x51/0x53/0x55,
// 0x29/0x2D/0x31 bei Richtung 2/3 zu 0x52/0x54/0x56, und die Hafenteile in den Vierergruppen ab 0x58, 0x5C,
// 0x60, 0x64, 0x68, 0x71, 0x75 ruecken um die Richtung weiter (Sprungtabellen seg11:08d1/0913/0955).
// Der Index ist das Ergebnis modulo "gesamt" des ungedrehten Objekts.
static const Row* ObjectRow(const GameData& gd, int rot, int o, int variant, const Atlas*& atlas) {
    static const uint8_t k1A8E[16] = { 0, 1, 2, 3, 1, 0, 3, 2, 0, 1, 2, 3, 1, 0, 3, 2 };
    static const uint8_t k1A9E[24] = { 0, 1, 2, 3, 4, 5, 1, 2, 3, 0, 5, 4, 2, 3, 0, 1, 4, 5, 3, 0, 1, 2, 5, 4 };
    rot &= 3;
    if (o < 0 || (size_t)o >= gd.hausNr.size()) return nullptr;
    const int total = std::max(1, gd.hausNr[(size_t)o][6]);
    int r;
    if (o == 0x0b) r = variant >= 0 && variant < 4 ? k1A8E[rot * 4 + variant] : variant;
    else if (o == 0x34) r = variant >= 0 && variant < 6 ? k1A9E[rot * 6 + variant] : variant;
    else if (o == 0 || o == 0x15 || o == 0x0c || o == 0x1f || o == 0x24) r = variant;
    else {
        const Row& n0 = gd.hausNr[(size_t)o];
        const int xb = std::max(1, n0[3]), yb = std::max(1, n0[4]), i = variant % total;
        switch (rot) {                                          // seg11:0811
        case 1: r = (xb - 1 - i % xb) * yb + i / xb; break;
        case 2: r = xb * yb - 1 - i; break;
        case 3: r = (i % xb) * yb + (yb - 1 - i / xb); break;
        default: r = i; break;
        }
        r &= 0xff;
        if (rot == 1 || rot == 3) o = n0[1];                    // gedrehtes Haus
        if (rot == 1 || rot == 2) o = o == 0x28 ? 0x51 : o == 0x2c ? 0x53 : o == 0x30 ? 0x55 : o;
        if (rot == 2 || rot == 3) o = o == 0x29 ? 0x52 : o == 0x2d ? 0x54 : o == 0x31 ? 0x56 : o;
        static const int kGroups[7] = { 0x58, 0x5c, 0x60, 0x64, 0x68, 0x71, 0x75 };
        for (int b : kGroups) if (o >= b && o < b + 4) { o = b + (o - b + rot) % 4; break; }
        if (o < 0 || (size_t)o >= gd.hausNr.size()) return nullptr;
    }
    const int index = (r & 0xff) % total;
    const Row* n = &gd.hausNr[(size_t)o];
    atlas = gd.HouseAtlas((*n)[7]);
    size_t pi = (size_t)(*n)[2] + (size_t)index;
    if (!atlas || pi >= gd.hausPos.size() || gd.hausPos[pi].empty()) return nullptr;
    return &gd.hausPos[pi];
}

// seg11:120c-127c: Boden nur, wenn die Zelle kein Objekt hat oder HAUSPOS-Spalte 10 ("Boden darunter", +0x14) des
// gezeichneten Eintrags 1 ist (Palmen, Strandleben u. a.). Unter allen anderen Objekten zeichnet das Original keinen Boden;
// dort bleibt, was die Zellen dahinter schon gezeichnet haben. Sichtbar an der Flussbruecke 0x0B: deren Zelle liegt im
// Flussbett, ihr Boden (FLUSSPOS 0..3, "nicht mehr in Betrieb") deckte im Port die Uferkacheln dahinter schwarz zu
// (am Original gemessen 02.12., TEST.map/OEKO.HIS mit Bruecke, Richtung 0-3). Bodentyp 95..100 (Meeresbruecke) zeichnet
// das Original deshalb nie (seg11:13dc: ueber 0x5E auch ohne Objekt nichts).
static bool GroundBelowObject(const GameData& gd, const save::MapFile& map, int rot, int i, int j) {
    const int c = i * MAPN + j, o = map.object[c];
    if (o == 255) return true;
    const Atlas* a = nullptr;
    const Row* p = ObjectRow(gd, rot, o, map.variant[c], a);
    return p && p->size() > 10 && (*p)[10] == 1;
}

// fundament: nur das Fundament (im Bodendurchgang gleich nach dem Boden der Zelle, damit der Boden der Zeilen davor es
// verdeckt wie im zeilenweisen Bildaufbau des Originals), sonst Gebaeude und Marke ohne Fundament
static void DrawObject(Framebuffer& fb, const GameData& gd, const save::MapFile& map, int rot, int i, int j, int x, int y,
                       bool fundament, bool marker = true) {
    int c = i * MAPN + j, o = map.object[c];
    if (o == 255 || (size_t)o >= gd.hausNr.size()) return;
    const Atlas* a = nullptr;
    const Row* pr = ObjectRow(gd, rot, o, map.variant[c], a);
    if (!pr) return;
    const Row& p = *pr;                        // Hoehe, Breite, x, y, Maskex, Maskey, ytab, xtab, Besitzer?, ...
    // seg11:16bd-16cc: DS:66A6 = groesste Eckhoehe der Zelle (seg7:1fdb: Max seg7:0f19 der vier Ecken, 0 fuer Zellen
    // ausserhalb 1..249). Jedes Objekt steht darauf, nicht auf der Ecke, nach der der Boden liegt (TopHeight; y kommt
    // mit der Hoehe der Bodenecke herein): seg11:17e4-1847 setzt die Bildzeile DS:66B4 = DS:66B2 - (DS:66A6 * 9 + ytab)
    // ohne Abfrage von Objektnummer oder HAUSPOS "Fundament?" - die Spalte entscheidet nur, ob am Hang vorher das
    // Fundament kommt (seg11:16cf-17ba). Dasselbe im Nachlauf fuer Objekte unter dem Bildrand (seg11:1f8c-1ffa) und
    // fuer die Marke (seg11:19c0, 1c28). Am Original belegt: Gebaeude (TEST.map, Baustelle am Hang; ein Spielstand mit
    // Minigolf Richtung 3) und Palmen am Hang (Objekt 0x0C, Gleichschritt-Laeufe 54_60, 56_60, 58_60: mit der
    // Bodenecke sassen sie 9 Pixel zu tief).
    auto h4 = [&](int a2, int b2) { return a2 >= 0 && b2 >= 0 && a2 < MAPN && b2 < MAPN ? (int)map.height[(size_t)a2 * MAPN + b2] : 0; };
    const bool inner = i > 0 && j > 0 && i < 0xfa && j < 0xfa;                 // seg7:1fdf-1ff7
    const int hm = inner ? std::max(std::max(h4(i - 1, j - 1), h4(i, j - 1)), std::max(h4(i - 1, j), h4(i, j))) : 0;
    y -= (hm - TopHeight(map, rot, i, j)) * LEVEL_H;
    // seg11:16cf-17ba: am Hang (Hangform in Blickrichtung != 0x10) und HAUSPOS "Fundament?" = 1 zuerst das Fundament
    // aus GFXHAUS1 (DS:120C..1218: 25 hoch, 62 breit, Bild 186/70, Maske 124/70, ytab -16); nur 16 hoch, wenn die
    // Eckhoehe seg11:075e schon die groesste ist
    int vshape = map.shape[c];
    if (vshape < GameData::SHAPES) vshape = gd.viewShape[(size_t)rot * GameData::SHAPES + vshape];
    if (fundament) {
        const Atlas* fa = gd.HouseAtlas(1);
        if (fa && vshape != 0x10 && p.size() > 9 && p[9] == 1) {
            int corner;
            switch (rot) {                                                   // seg11:075e
            case 1: corner = h4(i - 1, j); break;
            case 2: corner = h4(i - 1, j - 1); break;
            case 3: corner = h4(i, j - 1); break;
            default: corner = h4(i, j); break;
            }
            Blit(fb, *fa, 186, 70, 62, corner == hm ? 25 - 9 : 25, 124, 70, x, y + 16);
        }
        return;
    }
    if (p[0] > 0) Blit(fb, *a, p[2], p[3], p[1], p[0], p[4], p[5], x + p[7], y - p[6]);
    if (!marker) return;

    // V an den unteren Kachelkanten, nach dem Sprite gezeichnet (seg11:195e). HAUSPOS-Spalte "Besitzer?":
    // 1 = beide Kanten, 2 = linke, 3 = rechte. Was gezeichnet wird, entscheidet der Schalter im Spielstand:
    // DS:0058 Besitzerfarbe (DS:0073 + Besitzer), sonst DS:0059 Auslastung (min(DS:5518 / 10, 10)).
    // Das Original prueft den Besitzer nicht; Besitzer 0 liest DS:0073, im Datensegment 0 und nie beschrieben
    // (seg12:0dd9 setzt nur 1..8). Die Zeile ist Tabelle + Art*0xC0 + Farbe*0x18 - 0xCC (seg11:199d), bei Farbe 0
    // also die Zeile davor: Art 2/3 nimmt Farbe 8 der vorigen Art, Art 1 liest Speicher vor der Tabelle (dort
    // zeichnet der Port nichts).
    int kind = p[8], m[8];
    bool ok = false;
    if (kind >= 1) {
        const int color = map.PlayerColor(map.owner[c]);
        if (map.ShowOwner()) ok = color ? map.OwnerMarker(kind, color, m) : kind >= 2 && map.OwnerMarker(kind - 1, 8, m);
        else if (map.ShowOccupancy()) ok = map.OccupancyMarker(kind, std::min(map.occupancy[c] / 10, 10), m);
    }
    if (ok && m[0] > 0) Blit(fb, gd.ground, m[2], m[3], m[1], m[0], m[4], m[5], x + m[7], y - m[6]);
}

// Ein gespeichertes Sprite an seiner Zelle zeichnen. Stand: Bild und Zelle stammen aus dem Datensatz;
// die Lage innerhalb der Zelle (Kachelursprung plus Versatz) ist noch nicht gegen das Original geprueft.
static void DrawSprite(Framebuffer& fb, const GameData& gd, const save::MapFile::Sprite& s, int x, int y) {
    if (s.frame < 0 || (size_t)s.frame >= gd.animFrames.size()) return;
    const Row& f = gd.animFrames[(size_t)s.frame];
    const Atlas* a = gd.SpritePage(f[10]);
    if (!a || f[0] <= 0) return;
    Blit(fb, *a, f[2], f[3], f[1], f[0], f[4], f[5], x + s.offX, y + s.offY);
}

// Bildaufbau im Original: seg11:0e68 zeichnet Zeilen des Ausschnitts; Huellen seg11:2700 (alles), seg11:2697 / 26ae und
// seg11:26c8 (Zeilen a..b, begrenzt auf 0..0x13, nach dem Rollen und fuer einzelne Zellen aus seg11:21f9). Der Port
// zeichnet den ganzen Ausschnitt in jedem Bild.
void DrawMap(Framebuffer& fb, const GameData& gd, const save::MapFile& map, int camX, int camY, int rot, bool withSprites,
             const std::vector<CellOverlay>* overlays, int imageBottom) {
    rot &= 3;
    if (imageBottom < 0) imageBottom = fb.h;
    // belegte Sprites je Zelle einsammeln (hoechstens 1601, die meisten frei)
    std::vector<std::pair<int, save::MapFile::Sprite>> sprites;
    for (int k = 0; withSprites && k < save::MapFile::SPRITE_COUNT; k++) {
        save::MapFile::Sprite s = map.GetSprite(k);
        if (s.type && save::MapFile::InMap(s.i, s.j)) sprites.push_back({ s.i * MAPN + s.j, s });
    }
    std::sort(sprites.begin(), sprites.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    // Original: seg18:385d sammelt die belegten Sprites ab Nummer 0x24 (Eintrag seg18:3083) in die Liste DS:7000 (6 Bytes je Eintrag, Zahl
    // DS:6FFE), seg18:3727 sortiert sie nach dem Wort +4 (Bubblesort, aufsteigend) und der Bildaufbau zeichnet sie in
    // dieser Folge. Der Port zeichnet die Sprites stattdessen je Zelle in der Zeichenfolge der Karte; ob die
    // Ueberdeckung damit in allen Faellen gleich ist, ist noch nicht verglichen.
    auto drawCellSprites = [&](int cell, bool groundLayer, int x, int y) {
        auto it = std::lower_bound(sprites.begin(), sprites.end(), cell, [](const auto& a, int c) { return a.first < c; });
        for (; it != sprites.end() && it->first == cell; ++it) {
            const save::MapFile::Sprite& s = it->second;
            bool tile = s.frame >= 0 && (size_t)s.frame < gd.animFrames.size() &&
                        (gd.animFrames[(size_t)s.frame][10] == 11 || gd.animFrames[(size_t)s.frame][10] == 7);
            if (tile == groundLayer) DrawSprite(fb, gd, s, x, y);      // Kachelbilder (Wal, Hai, Drahtgitter) liegen auf dem Boden
        }
    };
    std::fill(fb.px.begin(), fb.px.end(), 0);
    // sichtbaren Bereich in Diagonalkoordinaten s = I+J (Bildzeile), d = I-J (Bildspalte) bestimmen
    int sMin = (camY - 64) / HALF_H - 1, sMax = (camY + fb.h + 12 * LEVEL_H) / HALF_H + 1;
    int dMin = (camX - TILE_W) / HALF_W - 2, dMax = (camX + fb.w) / HALF_W + 2;
    // Sturmflut, Nachlauf unter dem Bildrand (seg11:1f04-2186): das Original zeichnet die Karte in 32 Pixel breiten
    // Streifen von oben nach unten, je Bildzeile s eine Zellhaelfte (Streifen t: linke Haelfte der Zelle d = t, rechte
    // der Zelle d = t - 1). Der Streifen endet an der ersten Zelle, von der nichts gezeichnet wird (Oberkante von Boden
    // und Objekt unter DS:66B6, dem Bildrand; DS:608A). Danach zeichnet er nur noch die Objekte der naechsten 15 Zellen,
    // ohne DS:0086 zu pruefen - Objekte ueberfluteter Zellen erscheinen dort ungeflutet. stripEnd[t] = Zeile s, an der
    // der Streifen endet. Am Original gemessen 02.12. (ev11.after.map mit Objekt 0x28 auf ueberfluteten Zellen, Richtung 2:
    // die vier Pixel am unteren Rand gleich). Nicht nachgebaut: Teilbilder (seg11:26c8, z. B. fuer belebte Objekte wie die
    // Baustelle) haben denselben Nachlauf an ihrer Unterkante; dort zeichnet das Original solche Objekte auch mitten im
    // Bild in Streifen ein, abhaengig vom Zeitpunkt. Der Port zeichnet immer das ganze Bild.
    const bool flood = map.game.U8(0x0086) != 0;
    const int tMin = dMin, tMax = dMax + 1;
    std::vector<int> stripEnd;
    auto inRunOut = [&](int t, int s) {
        if (!flood || t < tMin || t > tMax) return false;
        const int e = stripEnd[(size_t)(t - tMin)];
        return e != INT32_MIN && s > e && s <= e + 15;
    };
    if (flood) {
        stripEnd.assign((size_t)(tMax - tMin + 1), INT32_MIN);
        auto h4 = [&](int a2, int b2) { return a2 >= 0 && b2 >= 0 && a2 < MAPN && b2 < MAPN ? (int)map.height[(size_t)a2 * MAPN + b2] : 0; };
        for (int t = tMin; t <= tMax; t++) {
            const int x0 = t * HALF_W - HALF_W - camX;
            if (x0 + HALF_W <= 0 || x0 >= fb.w) continue;
            for (int s = sMin; s <= sMax; s++) {
                const int d = (s + t) & 1 ? t - 1 : t;
                int I = (s + d) / 2, J = (s - d) / 2, i, j;
                ViewToMap(rot, I, J, i, j);
                const int base = s * HALF_H - camY;
                int top = 1 << 30;
                if (!save::MapFile::InMap(i, j)) top = base - LEVEL_H;                       // seg11:1e37
                else {
                    const int y = base - TopHeight(map, rot, i, j) * LEVEL_H;
                    const FloodCell fl = Flood(gd, map, rot, i, j);
                    const bool noObject = fl.on && fl.object == 255;
                    if (noObject || GroundBelowObject(gd, map, rot, i, j)) top = y + (fl.on ? fl.dy : 0);
                    const int c = i * MAPN + j, o = map.object[c];
                    const Atlas* a = nullptr;
                    const Row* p = !noObject && o != 255 ? ObjectRow(gd, rot, o, map.variant[c], a) : nullptr;
                    if (p && p->size() > 6) {
                        const bool inner = i > 0 && j > 0 && i < 0xfa && j < 0xfa;
                        const int hm = inner ? std::max(std::max(h4(i - 1, j - 1), h4(i, j - 1)), std::max(h4(i - 1, j), h4(i, j))) : 0;
                        top = std::min(top, base - hm * LEVEL_H - (*p)[6]);                     // seg11:1ff7
                    }
                }
                if (top > imageBottom) { stripEnd[(size_t)(t - tMin)] = s; break; }
            }
        }
    }
    // Reihenfolge wie geprueft: erst der ganze Boden, dann Objekte von hinten nach vorn
    for (int pass = 0; pass < 2; pass++) {
        for (int s = sMin; s <= sMax; s++) {
            for (int d = dMin; d <= dMax; d++) {
                if ((s + d) & 1) continue;
                int I = (s + d) / 2, J = (s - d) / 2, i, j;
                ViewToMap(rot, I, J, i, j);
                int x = d * HALF_W - HALF_W - camX;
                int y = s * HALF_H - TopHeight(map, rot, i, j) * LEVEL_H - camY;
                bool in = save::MapFile::InMap(i, j);
                // Sturmflut: Boden der gefluteten Zelle, Objekt weg ausser Palmen (seg11:1114); Palmen behalten ihre Lage
                const FloodCell fl = in ? Flood(gd, map, rot, i, j) : FloodCell();
                const bool noObject = fl.on && fl.object == 255;
                if (pass == 0) {
                    if (!in || noObject || GroundBelowObject(gd, map, rot, i, j)) DrawGround(fb, gd, map, rot, i, j, x, y, &fl);
                    if (in && !noObject) DrawObject(fb, gd, map, rot, i, j, x, y, true);
                    if (in) drawCellSprites(i * MAPN + j, true, x, y);
                    if (overlays)
                        for (const CellOverlay& o : *overlays) {
                            if (o.top || o.i != i || o.j != j || o.frame < 0 || (size_t)o.frame >= gd.animFrames.size()) continue;
                            const Row& f = gd.animFrames[(size_t)o.frame];
                            if (const Atlas* a = gd.SpritePage(f[10])) Blit(fb, *a, f[2], f[3], f[1], f[0], f[4], f[5], x + o.offX, y + o.offY);
                        }
                }
                else if (in) {
                    if (!noObject) DrawObject(fb, gd, map, rot, i, j, x, y, false);
                    else if (map.object[(size_t)i * MAPN + j] != 255)
                        for (int t = d; t <= d + 1; t++)                   // Nachlauf: Haelfte je Streifen, ohne Marke
                            if (inRunOut(t, s)) {
                                const ClipX clip(t * HALF_W - HALF_W - camX, t * HALF_W - camX);
                                DrawObject(fb, gd, map, rot, i, j, x, y, false, false);
                            }
                    drawCellSprites(i * MAPN + j, false, x, y);
                }
            }
        }
    }
    // Werkzeugcursor obenauf (am Original: Gelaendepfeil ueber dem Palmenstamm davor). Hoehe wie Sprite 0 in seg18:3496:
    // Eckhoehe seg18:4c27 (Richtung 0: Ecke i/j, 1: i-1/j, 2: i-1/j-1, 3: i/j-1), nicht die Bodenecke TopHeight - am Hang
    // sonst eine Stufe (9 Pixel) daneben
    auto h4 = [&](int a2, int b2) { return a2 >= 0 && b2 >= 0 && a2 < MAPN && b2 < MAPN ? (int)map.height[(size_t)a2 * MAPN + b2] : 0; };
    if (overlays)
        for (const CellOverlay& o : *overlays) {
            if (!o.top || !save::MapFile::InMap(o.i, o.j) || o.frame < 0 || (size_t)o.frame >= gd.animFrames.size()) continue;
            int I, J; MapToView(rot, o.i, o.j, I, J);
            const int corner = rot == 1 ? h4(o.i - 1, o.j) : rot == 2 ? h4(o.i - 1, o.j - 1) : rot == 3 ? h4(o.i, o.j - 1) : h4(o.i, o.j);
            const int x = (I - J) * HALF_W - HALF_W - camX, y = (I + J) * HALF_H - corner * LEVEL_H - camY;
            const Row& f = gd.animFrames[(size_t)o.frame];
            if (const Atlas* a = gd.SpritePage(f[10])) Blit(fb, *a, f[2], f[3], f[1], f[0], f[4], f[5], x + o.offX, y + o.offY);
        }
}

}
