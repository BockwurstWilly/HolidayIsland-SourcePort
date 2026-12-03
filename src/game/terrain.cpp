#include "terrain.h"
#include "build.h"
#include "demolish.h"
#include "sim.h"
#include "sprites.h"
#include "../audio/audio.h"
#include <algorithm>
#include <utility>
#include <vector>

namespace game {

using save::MAPN;

namespace {

enum : uint16_t {
    DS_VIEW = 0x007c,           // Byte: Blickrichtung 0..3
    DS_HEIGHT = 0x5500, DS_GROUND = 0x5504, DS_OBJECT = 0x5508, DS_SHAPE = 0x550c,
    DS_SPRITE_MAP = 0x551c,     // Byte je Zelle: Sprite-Art in der Zelle, 0xFF = keins
    DS_ISLAND = 0x5528,         // Word je Ecke, eine Zeile je zwei Kartenzeilen (126 x 251)
    DS_ISLAND_COUNT = 0x552c,   // Word: Zahl der Inseln = Nummer des Kopfes der Inselliste
    DS_VIEW_SHAPE = 0x667e,     // Byte [Blickrichtung * 19 + Hangform]: Hangform in der Ansicht
    DS_SPRITES = 0x6fd6, DS_SPRITE_TOP = 0x6ff4,
    // Kosten aus MODATYP.DAT (seg3:0000), im Spielstand mitgespeichert, Longint
    DS_COST_RAISE_WATER = 0x64da,   // LandausWasserhebekosten (Ecke 0 -> 1)
    DS_COST_RAISE = 0x64de,         // Landhebekosten
    DS_COST_LOWER_WATER = 0x64e2,   // LandinWassersenkkosten (Ecke 1 -> 0)
    DS_COST_LOWER = 0x64e6,         // Landsenkkosten
    DS_COST_PALM = 0x64f2           // Palmenabrisskosten
};

// Inseldatensatz (Liste 0, 868 Bytes, seg14:2698)
enum : size_t {
    ISL_NUMBER = 0x00, ISL_CORNERS = 0x352, ISL_PALMS = 0x354, ISL_ROADS = 0x356, ISL_SIZE = 0x364
};
const size_t kIslandBlocks[4] = { 0x22, 0xee, 0x1ba, 0x286 };   // je 51 Longints (seg3:23d6 leeren, 2225 addieren)

enum { WN = 41, WCENTER = 0x348, WSIZE = 0x691 };                 // 41 x 41, Index (dx + 20) * 41 + (dy + 20)
enum { SPR_REC = 40, SPR_FIRST_FREE = 0x2f, SPR_LIMIT = 0x578, MARKER = 0x2a };
enum { LIST_MAX = 80 };                                           // seg23:069f: GetMem(0xA2) = Zaehler + 80 Paare

bool InMap0(int x, int y) { return x >= 0 && x <= 250 && y >= 0 && y <= 250; }          // seg7:1f93
bool Inner(int x, int y) { return x > 0 && x < 250 && y > 0 && y < 250; }
size_t C(int x, int y) { return (size_t)x * MAPN + (size_t)y; }

int S16(const save::Bytes& b, size_t o) { return (int16_t)(b[o] | b[o + 1] << 8); }
void W16(save::Bytes& b, size_t o, int v) { b[o] = (uint8_t)v; b[o + 1] = (uint8_t)(v >> 8); }
int32_t L32(const save::Bytes& b, size_t o) { return (int32_t)(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24); }
void W32(save::Bytes& b, size_t o, int32_t v) { for (int k = 0; k < 4; k++) b[o + (size_t)k] = (uint8_t)((uint32_t)v >> (8 * k)); }

// ---------------------------------------------------------------- Inselkarte und Inselliste

struct Islands {
    save::MapFile& map;
    save::SaveGame& g;
    save::Bytes& cells;     // DS:5528
    const save::Bytes& height;
    int missing = 0;        // Zugriffe des Originals ueber einen Nullzeiger (Insel nicht gefunden)
    explicit Islands(save::MapFile& m)
        : map(m), g(m.game), cells(m.game.Ptr(DS_ISLAND)), height(m.game.Ptr(DS_HEIGHT)) {}

    int Count() const { return (int16_t)g.U16(DS_ISLAND_COUNT); }
    void SetCount(int v) { W16(g.Ds(DS_ISLAND_COUNT), 0, v); }
    // Wortfeld DS:5528 an (row, col) mit row = x shr 1
    int Cell(int row, int col) const { const size_t o = ((size_t)row * MAPN + (size_t)col) * 2; return o + 1 < cells.size() ? (cells[o] | cells[o + 1] << 8) : 0; }
    void SetCell(int row, int col, int v) { const size_t o = ((size_t)row * MAPN + (size_t)col) * 2; if (o + 1 < cells.size()) W16(cells, o, v); }
    void SetCorner(int x, int y, int v) { SetCell(x >> 1, y, v); }
    int H(int x, int y) const { return InMap0(x, y) ? height[C(x, y)] : 0; }

    // seg14:2591: Datensatz der Insel n (vom Kopf DS:6F0C an), nullptr wenn keiner
    save::Bytes* Find(int n) {
        for (save::Bytes& r : g.lists[0]) if (r.size() >= ISL_SIZE && (uint16_t)S16(r, ISL_NUMBER) == (uint16_t)n) return &r;
        return nullptr;
    }
    int Index(int n) const {
        for (size_t k = 0; k < g.lists[0].size(); k++)
            if (g.lists[0][k].size() >= ISL_SIZE && (uint16_t)S16(g.lists[0][k], ISL_NUMBER) == (uint16_t)n) return (int)k;
        return -1;
    }
    void AddCorners(int n, int d) {
        if (save::Bytes* r = Find(n)) W16(*r, ISL_CORNERS, S16(*r, ISL_CORNERS) + d); else missing++;
    }
    static void SetFifty(save::Bytes& r) {                          // seg14:2761 / 2977
        r[3] = 0x32; r[4] = 0x32; r[0xf] = 0x32;
        for (size_t k = 0; k <= 9; k++) { r[5 + k] = 0x32; r[0x10 + k] = 0x32; }
    }
    void Relabel(int from, int to) {                                 // Zeilen 0..0x7D, Spalten 0..0xFA
        for (int row = 0; row <= 0x7d; row++)
            for (int col = 0; col <= 0xfa; col++)
                if (Cell(row, col) == (from & 0xffff)) SetCell(row, col, to);
    }

    // seg14:2698: neue Insel (Nummer = DS:552C + 1) vorn in die Liste. Das Original holt den Speicher mit GetMem und
    // setzt nur die unten genannten Felder; der Port setzt den Rest auf 0. Die Unterlisten +0x358/+0x35C (seg14:19e2,
    // 19f5) und der Nachfolger +0x360 sind Zeiger, der Port schreibt 0.
    int New() {
        SetCount(Count() + 1);
        save::Bytes r(ISL_SIZE, 0);
        W16(r, ISL_NUMBER, Count());
        W16(r, ISL_CORNERS, 1);
        SetFifty(r);
        g.lists[0].insert(g.lists[0].begin(), std::move(r));
        return Count();
    }

    // seg14:2a2b: Insel n loeschen. Ist n nicht der Kopf (Nummer DS:552C), nimmt der Kopf den Platz und die Nummer n
    // ein (in der Liste zwischen n + 1 und n - 1) und seine Ecken in DS:5528 werden umbenannt.
    void Delete(int n) {
        const int count = Count();
        if (n == count) {
            const int k = Index(count);
            if (k >= 0) g.lists[0].erase(g.lists[0].begin() + k); else missing++;
        } else {
            const int head = Index(count), at = Index(n);
            if (head < 0 || at < 0) missing++;
            else {
                save::Bytes moved = g.lists[0][(size_t)head];
                W16(moved, ISL_NUMBER, n);
                g.lists[0][(size_t)at] = std::move(moved);
                g.lists[0].erase(g.lists[0].begin() + head);
            }
            Relabel(count, n);
        }
        SetCount(count - 1);
    }

    // seg14:27a5(a, b): Insel b in Insel a aufgehen lassen, liefert die Nummer der verbliebenen Insel
    int Merge(int a, int b) {
        if (a == 0) return b;
        if (b == 0 || b == a) return a;
        save::Bytes* rb = Find(b);
        save::Bytes* ra = Find(a);
        if (!ra || !rb) { missing++; return a; }
        save::Bytes& d = *ra;
        const save::Bytes& s = *rb;
        d[2] = (uint8_t)(d[2] + s[2]);
        W32(d, 0x1a, L32(d, 0x1a) + L32(s, 0x1a));
        W32(d, 0x1e, L32(d, 0x1e) + L32(s, 0x1e));
        for (size_t blk : kIslandBlocks)                                 // seg3:2225: alle 51 Longints addieren
            for (size_t k = 0; k < 51; k++) W32(d, blk + 4 * k, L32(d, blk + 4 * k) + L32(s, blk + 4 * k));
        W16(d, ISL_ROADS, S16(d, ISL_ROADS) + S16(s, ISL_ROADS));
        W16(d, ISL_PALMS, S16(d, ISL_PALMS) + S16(s, ISL_PALMS));
        W16(d, ISL_CORNERS, S16(d, ISL_CORNERS) + S16(s, ISL_CORNERS));
        // seg14:1da5 / 1e09: Unterlisten (Unterkuenfte +0x358, Betriebe +0x35C) anhaengen - Zeiger, im Port nicht
        // nachgebildet
        SetFifty(d);
        Relabel(b, a);
        const int count = Count();
        Delete(b);
        // Der Datensatz von a behaelt seine Nummer, ausser er war der Kopf: dann hat er jetzt die Nummer b
        return (a == count && b != count) ? b : a;
    }
};

// ---------------------------------------------------------------- Arbeitskopie um die Ecke (seg23:1907 / 069f)

struct Work {
    save::MapFile& map;
    const data::GameData& gd;
    save::SaveGame& g;
    save::Bytes& height; save::Bytes& ground; save::Bytes& object; save::Bytes& shape; save::Bytes& spriteMap;
    int x, y;                       // Ecke (Parameter des Originals)
    int32_t cost = 0;               // var cost
    int result = 0;                 // bp-4
    int hintX, hintY;               // bp-8 / bp-6
    uint8_t minX, maxX, minY, maxY; // geaendertes Rechteck (Bytes im Original)
    std::vector<uint8_t> wh, wo;    // DS:721E Hoehen, DS:7222 Objekte (je 0x691 Bytes)
    std::vector<std::pair<uint8_t, uint8_t>> landed;   // seg23:025b: Ecken, die beim Heben von 0 auf 1 gingen
    int incomplete = 0;
    uint8_t dummy = 0;

    Work(save::MapFile& m, const data::GameData& d, int px, int py)
        : map(m), gd(d), g(m.game), height(g.Ptr(DS_HEIGHT)), ground(g.Ptr(DS_GROUND)), object(g.Ptr(DS_OBJECT)),
          shape(g.Ptr(DS_SHAPE)), spriteMap(g.Ptr(DS_SPRITE_MAP)), x(px), y(py), hintX(px), hintY(py),
          minX((uint8_t)px), maxX((uint8_t)px), minY((uint8_t)py), maxY((uint8_t)py) {}

    int32_t Cost(uint16_t a) const { return (int32_t)g.U32(a); }

    // Index wie im Original ohne Pruefung der Fenstergrenzen: (dx, 21) liegt in der naechsten Zeile. Zugriffe
    // ausserhalb der 0x691 Bytes liest das Original aus fremdem Speicher; der Port liefert Hoehe 0 bzw. Objekt 0xFF.
    static bool InBuf(int dx, int dy) { const long k = (long)dx * WN + dy + WCENTER; return k >= 0 && k < WSIZE; }
    uint8_t& WH(int dx, int dy) {
        if (InBuf(dx, dy)) return wh[(size_t)((long)dx * WN + dy + WCENTER)];
        incomplete++; dummy = 0; return dummy;
    }
    uint8_t& WO(int dx, int dy) {
        if (InBuf(dx, dy)) return wo[(size_t)((long)dx * WN + dy + WCENTER)];
        incomplete++; dummy = 0xff; return dummy;
    }
    // Boden bzw. Sprite-Karte der echten Karte ohne Bereichspruefung im Original (Index a * 251 + b); ausserhalb des
    // Arrays liefert der Port 0 bzw. 0xFF
    int Ground(int a, int b) { const long k = (long)a * MAPN + b; if (k >= 0 && (size_t)k < ground.size()) return ground[(size_t)k]; incomplete++; return 0; }
    int SpriteAt(int a, int b) { const long k = (long)a * MAPN + b; if (k >= 0 && (size_t)k < spriteMap.size()) return spriteMap[(size_t)k]; incomplete++; return 0xff; }

    void Grow(int a, int b) {                                        // seg7:0f53 Min / 0f19 Max
        minX = (uint8_t)std::min((int)minX, a); minY = (uint8_t)std::min((int)minY, b);
        maxX = (uint8_t)std::max((int)maxX, a); maxY = (uint8_t)std::max((int)maxY, b);
    }

    // seg23:1907 / 069f: 41 x 41 Hoehen und Objekte um (x, y) kopieren; ausserhalb der Karte Hoehe 0, Objekt 0xFF
    void Copy() {
        wh.assign(WSIZE, 0); wo.assign(WSIZE, 0xff);
        for (int dx = -20; dx <= 20; dx++)
            for (int dy = -20; dy <= 20; dy++) {
                const size_t k = (size_t)(dx * WN + dy + WCENTER);
                if (InMap0(x + dx, y + dy)) { wh[k] = height[C(x + dx, y + dy)]; wo[k] = object[C(x + dx, y + dy)]; }
                else { wh[k] = 0; wo[k] = 0xff; }
            }
    }

    // ---- Senken: seg23:12c7 (verschachtelt in 1907)
    void Lower(int dx, int dy) {
        static const int kCell[4][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } };
        // Objekte der vier Zellen an der Ecke: Palmen werden (in der Kopie) entfernt und kosten DS:64F2, alles andere
        // blockiert (Ergebnis 1, Hinweis auf die letzte solche Zelle). Alle vier werden geprueft.
        for (const auto& k : kCell) {
            uint8_t& o = WO(dx + k[0], dy + k[1]);
            if (o == 0xff) continue;
            if (o == PALM) { o = 0xff; cost += Cost(DS_COST_PALM); }
            else { result = 1; hintX = x + dx + k[0]; hintY = y + dy + k[1]; }
        }
        // Boden der echten Karte: Strasse (0x0A..0x36) Ergebnis 2, Fluss/Bruecke (ab 0x37) Ergebnis 0x10
        if (result == 0)
            for (const auto& k : kCell) {
                const int gr = Ground(x + dx + k[0], y + dy + k[1]);
                if (gr < 0x0a) continue;
                result = gr >= 0x37 ? 0x10 : 2;
                hintX = x + dx + k[0]; hintY = y + dy + k[1];
                break;
            }
        if (result != 0) return;
        uint8_t& hc = WH(dx, dy);
        hc = (uint8_t)(hc - 1);
        Grow(x + dx, y + dy);
        cost += hc == 0 ? Cost(DS_COST_LOWER_WATER) : Cost(DS_COST_LOWER);
        // Nachbarn, die jetzt um genau 2 hoeher sind, mitnehmen (Reihenfolge x+1, y+1, x-1, y-1)
        static const int kNb[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
        for (const auto& n : kNb)
            if ((int)WH(dx + n[0], dy + n[1]) - (int)WH(dx, dy) == 2) Lower(dx + n[0], dy + n[1]);
    }

    // ---- Heben: seg23:0291 Pruefung einer Zelle (Fensterkoordinaten), liefert das Ergebnis
    int CheckRaise(int cx, int cy) {
        int r = 0;
        uint8_t& o = WO(cx, cy);
        if (o != 0xff) {
            if (o == PALM) { o = 0xff; cost += Cost(DS_COST_PALM); }
            else r = 1;
        }
        if (r == 0) {
            const int gr = Ground(x + cx, y + cy);
            if (gr >= 0x0a && gr < 0x37) r = 2;
            if (r == 0 && gr >= 0x37) r = 0x10;
        }
        if (r == 0 && SpriteAt(x + cx, y + cy) != 0xff) r = 0x1c;
        if (r != 0) { hintX = x + cx; hintY = y + cy; }
        return r;
    }
    // seg23:03fa (verschachtelt in 069f)
    void Raise(int dx, int dy) {
        if (result == 0) result = CheckRaise(dx, dy);
        if (result == 0) result = CheckRaise(dx + 1, dy);
        if (result == 0) result = CheckRaise(dx, dy + 1);
        if (result == 0) result = CheckRaise(dx + 1, dy + 1);
        if (result != 0) return;
        uint8_t& hc = WH(dx, dy);
        hc = (uint8_t)(hc + 1);
        Grow(x + dx, y + dy);
        if (hc == 1) {
            cost += Cost(DS_COST_RAISE_WATER);
            if (landed.size() >= LIST_MAX) incomplete++;            // Original schreibt hinter den Speicherblock
            landed.emplace_back((uint8_t)(x + dx), (uint8_t)(y + dy));
        } else cost += Cost(DS_COST_RAISE);
        // Nachbarn, die jetzt um genau 2 niedriger sind, mitnehmen (Reihenfolge x+1, y+1, x-1, y-1)
        static const int kNb[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
        for (const auto& n : kNb)
            if ((int)WH(dx, dy) - (int)WH(dx + n[0], dy + n[1]) == 2) Raise(dx + n[0], dy + n[1]);
    }
    bool Landed(int a, int b) const {                                 // seg23:01f0
        for (const auto& p : landed) if (p.first == (uint8_t)a && p.second == (uint8_t)b) return true;
        return false;
    }

    // Spieler 1: Kosten muessen bezahlbar sein (seg16:0191), sonst 0x0E - auch wenn schon ein anderes Ergebnis steht
    void CheckMoney(int player) {
        if (player == 1 && Money(map, player) < (long)cost) result = 0x0e;
    }

    // Kopie zurueckschreiben (auf die Karte beschnitten); beim Heben fuer jede Ecke, die neu Land ist, seg16:09f6
    // (in derselben Schleife, die spaeteren Ecken stehen dabei noch auf dem alten Wert)
    void WriteBack(bool raise, Islands* isl) {
        const int x0 = std::max(x - 20, 0), x1 = std::min(x + 20, 250);
        const int y0 = std::max(y - 20, 0), y1 = std::min(y + 20, 250);
        for (int i = x0; i <= x1; i++)
            for (int j = y0; j <= y1; j++) {
                const size_t k = (size_t)((i - x) * WN + (j - y) + WCENTER);
                height[C(i, j)] = wh[k];
                object[C(i, j)] = wo[k];
                if (raise && height[C(i, j)] == 1 && Landed(i, j)) IslandCornerRaisedImpl(*isl, i, j);
            }
    }

    static void IslandCornerRaisedImpl(Islands& isl, int x, int y);
};

// seg16:09f6
void Work::IslandCornerRaisedImpl(Islands& isl, int x, int y) {
    // Hoehen der vier Nachbarecken (ausserhalb 0)
    int a = x >= 1 ? isl.H(x - 1, y) : 0;       // bp-1
    int b = y <= 249 ? isl.H(x, y + 1) : 0;     // bp-2
    int c = y >= 1 ? isl.H(x, y - 1) : 0;       // bp-3
    int d = x <= 249 ? isl.H(x + 1, y) : 0;     // bp-4
    if (a + b + c + d == 0) { isl.SetCorner(x, y, isl.New()); return; }   // seg14:2698
    // Inselnummern der Nachbarn mit Land (seg7:1e62, als Byte gemerkt)
    if (a > 0) a = IslandAt(isl.map, x - 1, y) & 0xff;
    if (b > 0) b = IslandAt(isl.map, x, y + 1) & 0xff;
    if (c > 0) c = IslandAt(isl.map, x, y - 1) & 0xff;
    if (d > 0) d = IslandAt(isl.map, x + 1, y) & 0xff;
    const int m = std::max(std::max(std::max(a, d), b), c);
    if ((a == 0 || a == m) && (d == 0 || d == m) && (b == 0 || b == m) && (c == 0 || c == m)) {
        isl.AddCorners(m, 1);                                        // seg14:2591, +0x352
        isl.SetCorner(x, y, m);
        return;
    }
    isl.SetCorner(x, y, isl.Merge(a, d));
    isl.SetCorner(x, y, isl.Merge(IslandAt(isl.map, x, y), IslandAt(isl.map, x, y - 1)));
    isl.SetCorner(x, y, isl.Merge(IslandAt(isl.map, x, y), IslandAt(isl.map, x, y + 1)));
    isl.AddCorners(IslandAt(isl.map, x, y), 1);
}

// seg16:0d00
void IslandLowered(Islands& isl, int x, int y) {
    const int a = x >= 1 ? isl.H(x - 1, y) : 0, c = y >= 1 ? isl.H(x, y - 1) : 0;
    const int d = x <= 249 ? isl.H(x + 1, y) : 0, b = y <= 249 ? isl.H(x, y + 1) : 0;
    const int n = IslandAt(isl.map, x, y);
    if (n == 0) return;
    save::Bytes* r = isl.Find(n);
    if (!r) { isl.missing++; return; }
    if (a + b + c + d == 0 && (uint16_t)S16(*r, ISL_CORNERS) <= 1) {
        isl.Delete(n);                                               // seg14:2a2b
        isl.SetCorner(x, y, 0);
        return;
    }
    W16(*r, ISL_CORNERS, S16(*r, ISL_CORNERS) - 1);
    // Das Wort gilt fuer die Ecken x und x xor 1; nur loeschen, wenn die andere auch Wasser ist
    if (x % 2 == 0) { if (x < 250 && isl.H(x + 1, y) == 0) isl.SetCorner(x, y, 0); }
    else if (isl.H(x - 1, y) == 0) isl.SetCorner(x, y, 0);
}

// seg23:33bc(x1, y1, x2, y2): Hangform aller Zellen x1..x2+1, y1..y2+1 aus den vier Eckhoehen (Tabelle DS:1226:
// Hoehe(x, y-1), Hoehe(x-1, y-1), Hoehe(x-1, y) relativ zu Hoehe(x, y); 19 = keine passt), danach fuer Zellen mit
// Boden < 0x0A seg23:3199 (Bodenart neu, nur leere Zellen)
int RecomputeShapes(save::MapFile& map, const data::GameData& gd, int x1, int y1, int x2, int y2) {
    static const int8_t kShape[19][3] = {
        { 0, 1, 1 }, { -1, -1, 0 }, { 0, -1, -1 }, { 1, 1, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { -1, -1, -1 },
        { 1, 0, 0 }, { 1, 2, 1 }, { -1, 0, 1 }, { -1, -2, -1 }, { 1, 0, -1 }, { 1, 1, 1 }, { -1, 0, 0 },
        { 0, -1, 0 }, { 0, 0, -1 }, { 0, 0, 0 }, { -1, 0, -1 }, { 1, 0, 1 } };
    save::SaveGame& g = map.game;
    const save::Bytes& height = g.Ptr(DS_HEIGHT);
    save::Bytes& shape = g.Ptr(DS_SHAPE);
    const save::Bytes& ground = g.Ptr(DS_GROUND);
    int incomplete = 0;
    // Zugriffe wie im Original ueber den flachen Index a * 251 + b ((x, -1) ist also (x - 1, 250)); ausserhalb des
    // Arrays liest der Port 0 und schreibt nichts
    auto In = [&](int a, int b) { const long k = (long)a * MAPN + b; return k >= 0 && (size_t)k < height.size(); };
    auto H = [&](int a, int b) -> int {
        if (In(a, b)) return height[(size_t)((long)a * MAPN + b)];
        incomplete++; return 0;
    };
    for (int yy = y1; yy <= y2 + 1; yy++)
        for (int xx = x1; xx <= x2 + 1; xx++) {
            if (!In(xx, yy)) { incomplete++; continue; }
            const size_t c = (size_t)((long)xx * MAPN + yy);
            const int h0 = H(xx, yy);
            int k = 0;
            for (;;) {
                if (k < 19 && H(xx, yy - 1) == h0 + kShape[k][0] && H(xx - 1, yy - 1) == h0 + kShape[k][1] &&
                    H(xx - 1, yy) == h0 + kShape[k][2]) break;
                // DS:1226 + 19 * 8 sind andere Daten (405, 0, 24): passt nie, da Hoehe + 405 > 255
                if (k > 0x12) break;
                k++;
            }
            shape[c] = (uint8_t)k;
            if (ground[c] < 0x0a) ResetGround(map, gd, xx, yy);       // prueft selbst 0..250 (seg7:1f93)
        }
    return incomplete;
}

// seg18:0324(y, x, 0x2A): Markierung am Hindernis. Ueber den Sprungtabellen-Nachlauf seg18:2364 auch ohne DS:0055:
// seg18:0025 mit Bild seg18:4bfa(x, y) + 0x17C, Kennzeichen 1/1/1, Zaehler 10. Der Port-Nachbau in sprites.cpp
// laesst Art 0x2A aus, daher hier.
void CreateMarker(save::MapFile& map, int x, int y) {
    save::SaveGame& g = map.game;
    save::Bytes& spr = g.Ptr(DS_SPRITES);
    const int top = (int16_t)g.U16(DS_SPRITE_TOP);
    auto setW = [&](size_t p, int v) { spr[p] = (uint8_t)v; spr[p + 1] = (uint8_t)(v >> 8); };
    bool grew = false;
    for (int i = SPR_FIRST_FREE; i <= top; i++) {
        const size_t p = (size_t)i * SPR_REC;
        if (p + SPR_REC > spr.size()) break;
        if (spr[p + SPR_KIND] != 0 || i >= SPR_LIMIT) continue;
        // seg18:4bfa: Hangform (seg1:3e8d, ausserhalb 1..249: 0x10) in der Ansicht DS:007C
        const int sh = Inner(x, y) ? g.Ptr(DS_SHAPE)[C(x, y)] : 0x10;
        const save::Bytes& vs = g.Ptr(DS_VIEW_SHAPE);
        const size_t vk = (size_t)((int8_t)g.U8(DS_VIEW) * 19 + sh);
        const int frame = (vk < vs.size() ? vs[vk] : 0) + 0x17c;
        setW(p + SPR_X, x); setW(p + SPR_Y, y); setW(p + SPR_OFF_X, 0); setW(p + SPR_OFF_Y, 0);
        setW(p + SPR_DIR, 0); setW(p + SPR_FRAME, frame);
        spr[p + SPR_FLAG_A] = 1; spr[p + SPR_FLAG_B] = 1; spr[p + SPR_FLAG_C] = 1; spr[p + SPR_KIND] = MARKER;
        setW(p + SPR_STATE, 0); setW(p + SPR_COUNT, 10); setW(p + SPR_COUNT + 2, 0);
        setW(p + SPR_GOAL_X, 0); setW(p + SPR_GOAL_Y, 0); setW(p + SPR_HOME_X, 0); setW(p + SPR_HOME_Y, 0);
        setW(p + SPR_EXTRA, 0);
        if (i == top) grew = true;
        break;
    }
    if (grew && top < SPR_LIMIT) W16(g.Ds(DS_SPRITE_TOP), 0, top + 1);
}

// seg23:1907(x, y, player, var cost) bzw. seg23:069f; liefert das Ergebnis, Kosten in w.cost
int Core(Work& w, bool raise, int player) {
    save::MapFile& map = w.map;
    const int x = w.x, y = w.y;
    if (raise) {
        if (!InMap0(x, y)) w.result = 0x0d;
        else {
            const int h0 = w.height[C(x, y)];
            if (h0 >= 0x14) w.result = 4;
            else if (h0 > 248 - x) w.result = 5;
            else if (h0 > y - 2) w.result = 6;
            else if (h0 > x - 2) w.result = 7;
            else if (h0 > 248 - y) w.result = 8;
            else {
                w.Copy();
                w.Raise(0, 0);
                w.CheckMoney(player);
                if (w.result == 0) {
                    Islands isl(map);
                    w.WriteBack(true, &isl);
                    w.incomplete += isl.missing;
                    w.incomplete += RecomputeShapes(map, w.gd, w.minX, w.minY, w.maxX, w.maxY);
                    // seg11:264d / seg24:1504(x1, y1, x2 + 1, y2 + 1): Neuzeichnen, Oberflaeche
                }
            }
        }
    } else {
        if (!InMap0(x, y) || w.height[C(x, y)] == 0) w.result = 3;
        else {
            w.Copy();
            w.Lower(0, 0);
            w.CheckMoney(player);
            if (w.result == 0) {
                w.WriteBack(false, nullptr);
                w.incomplete += RecomputeShapes(map, w.gd, w.minX, w.minY, w.maxX, w.maxY);
                // seg11:264d / seg24:1504: Neuzeichnen, Oberflaeche
                if (w.height[C(x, y)] == 0) {
                    Islands isl(map);
                    IslandLowered(isl, x, y);                          // seg16:0d00
                    w.incomplete += isl.missing;
                }
            }
        }
    }
    if (w.result != 0) CreateMarker(map, w.hintX, w.hintY);          // DS:64BA/64BC := Zelle
    return w.result;
}

// seg6:3a68 / 3b7c nach dem Aufruf
TerrainResult Tool(save::MapFile& map, const data::GameData& gd, bool raise, int player, int x, int y, int cx, int cy) {
    TerrainResult r;
    save::SaveGame& g = map.game;
    Work w(map, gd, x, y);
    const int res = Core(w, raise, player);
    g.Ptr(DS_SPRITES)[SPR_KIND] = 0;                                  // Hilfssprite 0 (Drahtgitter) loeschen
    r.message = res; r.cost = w.cost; r.incomplete = w.incomplete;
    if (res == 0) {
        ChangeMoney(g, player, -w.cost);                               // seg16:01e7
        BookBalance(g, 0x6a, -w.cost);                                 // seg15:1419
        BalanceRefresh(g);                                             // seg15:2617
        MoneySprite(map, w.cost, cx < 0 ? x : cx, cy < 0 ? y : cy);    // seg18:0153, Zelle unter der Maus
        audio::Sound(audio::SND_KLONGA);                               // seg6:3b54 / 3c68 (0x1F)
        r.done = true;
    } else {
        r.hintX = w.hintX; r.hintY = w.hintY;
        // 1: seg7:235a(DS:64BA, DS:64BC) Hinweis auf das Gebaeude, sonst seg7:232d(res) Meldung - Oberflaeche
    }
    return r;
}

}

void TerrainCellForView(int view, int& x, int& y) {
    switch (view) {
    case 1: x -= 1; break;
    case 2: x -= 1; y -= 1; break;
    case 3: y -= 1; break;
    default: break;                                                    // 0 und andere Werte: unveraendert
    }
}

TerrainResult RaiseTerrain(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                           int player, int x, int y, int cursorX, int cursorY) {
    (void)h; (void)rng;
    return Tool(map, gd, true, player, x, y, cursorX, cursorY);
}

TerrainResult LowerTerrain(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                           int player, int x, int y, int cursorX, int cursorY) {
    (void)h; (void)rng;
    return Tool(map, gd, false, player, x, y, cursorX, cursorY);
}

TerrainResult TerrainTool(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                          bool raise, int player, int cursorX, int cursorY) {
    int x = cursorX, y = cursorY;
    TerrainCellForView(map.game.U8(DS_VIEW), x, y);
    return raise ? RaiseTerrain(map, gd, h, rng, player, x, y, cursorX, cursorY)
                 : LowerTerrain(map, gd, h, rng, player, x, y, cursorX, cursorY);
}

int TerrainStep(save::MapFile& map, const data::GameData& gd, bool raise, int player, int x, int y, long& cost) {
    Work w(map, gd, x, y);
    const int res = Core(w, raise, player);
    cost = w.cost;
    return res;
}

int IslandCornerRaised(save::MapFile& map, int x, int y) {
    Islands isl(map);
    Work::IslandCornerRaisedImpl(isl, x, y);
    return isl.missing;
}

int IslandCornerLowered(save::MapFile& map, int x, int y) {
    Islands isl(map);
    IslandLowered(isl, x, y);
    return isl.missing;
}

}
