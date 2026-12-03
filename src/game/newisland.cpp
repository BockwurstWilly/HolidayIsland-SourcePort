// Neues Spiel ("Start" im Startdialog seg12:021a). Nach dem Code des Originals uebertragen, am Original noch
// nicht verglichen.
//
// Ablauf im Original (Zustandsautomat im Zeitgeber von seg1, Zustandswort Form DS:6456 +0x184/+0xC):
//   seg12:021a  Start: Name -> DS:0102 und DS:0A02, Zustand 0x3E8, +0x190 = 0 (kein geladenes Spiel),
//               +0x191 = (DS:6ECE = 1) = Szenarioansicht. Die Regler schreiben vorher DS:008A..0092, 008C,
//               1478/1479 (seg12:00xx..0209), die Farbwahl tauscht in DS:0074..007B (seg12:0db1).
//   0x3E8..0x460 Film, seg21:254f, seg7:2b7e/2b19 (Paletten, Oberflaeche)
//   0x4B0/0x4BA  Fortschrittsfenster DS:722E
//   0x4C4  seg7:390e -> seg23:52d4 (Generator), danach seg7:3932 -> 2e48 (Datendateien), 307a (Bilder),
//          36e5 (Spielwerte, siehe unten)
//   0x5DC  seg5:2501; nur fuer Szenarien (+0x191) seg3:26ea, SZENARIO-Datei (seg10:2a19), Schwierigkeitsgrad
//          seg1:369d.., Computerzahl je Szenario, seg22:0002 - nachgebaut in Scenario() (unten).
// Vor dem Startdialog (Programmstart seg1:247e bzw. Neues Spiel im Dateimenue seg3:25dc) laufen seg7:38a3
// (Randomize seg34:1e21, seg3:064a -> seg3:000e MODATYP.DAT und Namen der Computerspieler mit zwei Random-
// Aufrufen, seg23:5788 MAPERSTE.DAT, seg7:2bdc) und im Dateimenue seg10:2a05 -> seg1:1ea0 (Grundwerte).
//
// seg23:52d4 Generator (die Sprungmarke 52a4 davor ist seg23:52a4 = Lage-Durchlauf):
//   3030  Karten leeren, Inselfeld -1.. (s. u.), Lagekarte 0x7F
//   3c5c  Atoll (DS:008A = 0) | 41b5(20) Inselgruppe (1) | 412c eine Insel (2); Grundbaustein 3904 (Vieleck heben)
//   4fd1  Glaetten, 354c Hangformen + Bodenart (seg23:3199), 4dae Bodenvarianten und Palmen,
//   4d79  DS:0092 Fluesse (4d19), 29c0 Inseln numerieren (DS:5528, DS:552C), 52a4 Lagekarte (seg7:1daa/1d10)
// seg7:36e5 danach, soweit nachgebaut: seg18:868c (Sprite-Karten, Sprite-Saetze), seg22:3558 (Computerspieler,
// aus seg22:388b), seg16:3271 (Geld, Schwierigkeitsgrad, Listen, Inseldatensaetze seg14:2bba/25fd, Summen 08b2,
// Spielertabelle 0918), seg3:3ab4 (EREIGNIS.DAT). Nicht nachgebaut (Werte bleiben aus der Vorlage): seg3:2fa9, seg7:000d (ausser Datum), seg2:57dc,
// Rest von seg22:388b (Tabelle DS:70EA), seg18:80a7, seg6:361f, seg9:154d, seg10:1ffd, seg6:2449, seg4:2fa2,
// seg24:4538, seg8:1f69, seg15:2e6c, seg11:2d4c, seg21:0f6c, seg4:37de, seg9:3d02, seg9:3183,
// seg8:2c04, seg5:2501. Keiner davon ruft Random (statisch geprueft), die Zufallsfolge bleibt also gleich.
#include "newisland.h"
#include "build.h"
#include "demolish.h"
#include "../data/files.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace game {

using save::MAPN;

namespace {

enum : uint16_t {
    DS_HEIGHT = 0x5500, DS_GROUND = 0x5504, DS_OBJECT = 0x5508, DS_SHAPE = 0x550c, DS_VARIANT = 0x5510,
    DS_OWNER = 0x5514, DS_OCC = 0x5518, DS_SPRITEMAP1 = 0x551c, DS_SPRITEMAP2 = 0x5520, DS_LAGE = 0x5524,
    DS_ISLAND = 0x5528, DS_ISLAND_COUNT = 0x552c, DS_PALM_DENSITY = 0x0094, DS_RIVERS = 0x0092
};
enum { CELLS = MAPN * MAPN, ISLAND_WORDS = 126 * MAPN, RIVER = 0x37, PALM_OBJ = 0x0c, EMPTY = 0xff };

// DS:1226: Hangform k (0..18) aus den Eckhoehen relativ zur Sued-Ecke H[x][y]: O = H[x][y-1], N = H[x-1][y-1],
// W = H[x-1][y]. Eintrag 19 liegt schon hinter der Tabelle (Bytes des Datensegments), passt nie.
const int kShapeTab[20][3] = {
    { 0, 1, 1 }, { -1, -1, 0 }, { 0, -1, -1 }, { 1, 1, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { -1, -1, -1 },
    { 1, 0, 0 }, { 1, 2, 1 }, { -1, 0, 1 }, { -1, -2, -1 }, { 1, 0, -1 }, { 1, 1, 1 }, { -1, 0, 0 },
    { 0, -1, 0 }, { 0, 0, -1 }, { 0, 0, 0 }, { -1, 0, -1 }, { 1, 0, 1 }, { 405, 0, 24 } };
// DS:3CF4: zwoelf Felder (minA, minB, maxA, maxB) fuer die Eckpunkte des Atollrings, DS:3D54 das Innenfeld
const int kAtollBox[12][4] = {
    { 180, 180, 220, 220 }, { 190, 125, 249, 180 }, { 190, 70, 249, 125 }, { 180, 30, 220, 70 },
    { 125, 1, 180, 60 }, { 70, 1, 125, 60 }, { 30, 30, 70, 70 }, { 1, 70, 60, 125 }, { 1, 125, 60, 180 },
    { 30, 180, 70, 220 }, { 70, 190, 125, 249 }, { 125, 190, 180, 249 } };
const int kAtollInner[4] = { 55, 55, 195, 195 };

// MAPERSTE.DAT (seg23:56ce), Zeiger DS:71F2..721A, je [Relief DS:008E][Landmenge DS:0090]
enum { IG_MIN_LEERE, IG_MIN_RADIUS, GI_RADIUS, GI_LEERE1, GI_LEERE2, AT_ANZAHL1, AT_ANZAHL2, AT_GROESSE1,
       AT_GROESSE2, AT_VARIATION1, AT_VARIATION2, MAPERSTE_TABLES };

// Textdatei wie Read/ReadLn der Pascal-Laufzeit
struct Text {
    std::vector<uint8_t> d; size_t p = 0;
    void ReadLn() { while (p < d.size() && d[p] != '\n') p++; if (p < d.size()) p++; }
    long ReadInt() {
        while (p < d.size() && (d[p] == ' ' || d[p] == '\t' || d[p] == '\r' || d[p] == '\n')) p++;
        bool neg = false;
        if (p < d.size() && (d[p] == '-' || d[p] == '+')) neg = d[p++] == '-';
        long v = 0;
        while (p < d.size() && d[p] >= '0' && d[p] <= '9') v = v * 10 + (d[p++] - '0');
        return neg ? -v : v;
    }
};

int16_t S16(int v) { return (int16_t)(uint16_t)v; }

// ------------------------------------------------------------------ Spielstand-Helfer
// Schreibt in jedes DS-Feld, das die Adresse enthaelt (einige Variablen stehen zweimal im Spielstand).
void Poke(save::SaveGame& g, uint16_t addr, uint32_t v, int bytes) {
    for (int i = 0; i < save::SaveGame::FieldCount(); i++) {
        const save::FieldDef& d = save::SaveGame::Def(i);
        if (d.kind != save::T_DS || addr < d.addr || (uint32_t)addr + (uint32_t)bytes > (uint32_t)d.addr + d.size) continue;
        save::Bytes& f = g.fields[(size_t)i];
        for (int k = 0; k < bytes; k++)
            if ((size_t)(addr - d.addr + k) < f.size()) f[(size_t)(addr - d.addr + k)] = (uint8_t)(v >> (8 * k));
    }
}
uint32_t Peek(const save::SaveGame& g, uint16_t addr, int bytes) {
    for (int i = save::SaveGame::FieldCount() - 1; i >= 0; i--) {
        const save::FieldDef& d = save::SaveGame::Def(i);
        if (d.kind != save::T_DS || addr < d.addr || (uint32_t)addr + (uint32_t)bytes > (uint32_t)d.addr + d.size) continue;
        const save::Bytes& f = g.fields[(size_t)i];
        uint32_t v = 0;
        for (int k = 0; k < bytes; k++)
            if ((size_t)(addr - d.addr + k) < f.size()) v |= (uint32_t)f[(size_t)(addr - d.addr + k)] << (8 * k);
        return v;
    }
    return 0;
}
void PutB(save::Bytes& b, size_t o, uint32_t v, int bytes) {
    for (int k = 0; k < bytes; k++) if (o + k < b.size()) b[o + k] = (uint8_t)(v >> (8 * k));
}

// ------------------------------------------------------------------ Generator seg23
struct Gen {
    save::MapFile& map; const data::GameData& gd; const data::HouseTables& hs; Random& rng;
    save::Bytes &H, &Gr, &Ob, &Sh, &Va, &Isl;
    int tab[MAPERSTE_TABLES][5][5] = {};
    int relief = 0, land = 0;
    // DS:7226 / DS:722A: Wortfelder [-50..50, -50..50] (GetMem 0x4FB2), Inhalt bleibt zwischen den Aufrufen
    std::vector<int16_t> A, B;

    Gen(save::MapFile& m, const data::GameData& g, const data::HouseTables& h, Random& r)
        : map(m), gd(g), hs(h), rng(r), H(m.game.Ptr(DS_HEIGHT)), Gr(m.game.Ptr(DS_GROUND)), Ob(m.game.Ptr(DS_OBJECT)),
          Sh(m.game.Ptr(DS_SHAPE)), Va(m.game.Ptr(DS_VARIANT)), Isl(m.game.Ptr(DS_ISLAND)),
          A(101 * 101, 0), B(101 * 101, 0) {}

    int T(int t) const { return tab[t][relief][land]; }
    int Rnd(int n) { return rng.Int((uint16_t)n); }

    // Felder [0..250, 0..250] mit Index x*251 + y wie im Original. Ausserhalb des Feldes liest das Original
    // fremden Speicher; hier 0 bzw. kein Schreiben (kommt bei den Hoehengrenzen des Generators nicht vor).
    static int C(int x, int y) { return x * MAPN + y; }
    static int At(const save::Bytes& b, int c) { return (unsigned)c < (unsigned)CELLS ? b[(size_t)c] : 0; }
    static void Set(save::Bytes& b, int c, int v) { if ((unsigned)c < (unsigned)CELLS) b[(size_t)c] = (uint8_t)v; }
    int h(int x, int y) const { return At(H, C(x, y)); }
    int gr(int x, int y) const { return At(Gr, C(x, y)); }
    int IslW(int idx) const {
        return (unsigned)idx < (unsigned)ISLAND_WORDS ? (int16_t)(Isl[(size_t)idx * 2] | Isl[(size_t)idx * 2 + 1] << 8) : 0;
    }
    void IslSet(int idx, int v) {
        if ((unsigned)idx < (unsigned)ISLAND_WORDS) { Isl[(size_t)idx * 2] = (uint8_t)v; Isl[(size_t)idx * 2 + 1] = (uint8_t)(v >> 8); }
    }
    int16_t& Aw(int i, int j) { static int16_t dummy; dummy = 0; return (i >= -50 && i <= 50 && j >= -50 && j <= 50) ? A[(size_t)((i + 50) * 101 + j + 50)] : dummy; }
    int16_t& Bw(int i, int j) { static int16_t dummy; dummy = 0; return (i >= -50 && i <= 50 && j >= -50 && j <= 50) ? B[(size_t)((i + 50) * 101 + j + 50)] : dummy; }

    // seg7:208d / seg7:1fdb: kleinste / groesste Eckhoehe, 0 ausserhalb 1..249
    int MinH(int x, int y) const {
        if (x <= 0 || x >= 250 || y <= 0 || y >= 250) return 0;
        return std::min(std::min(h(x, y), h(x - 1, y)), std::min(h(x, y - 1), h(x - 1, y - 1)));
    }
    int MaxH(int x, int y) const {
        if (x <= 0 || x >= 250 || y <= 0 || y >= 250) return 0;
        return std::max(std::max(h(x, y), h(x - 1, y)), std::max(h(x, y - 1), h(x - 1, y - 1)));
    }

    // seg23:3030
    void Clear() {
        std::fill(H.begin(), H.end(), (uint8_t)0);
        std::fill(Sh.begin(), Sh.end(), (uint8_t)0x10);
        std::fill(Ob.begin(), Ob.end(), (uint8_t)EMPTY);
        std::fill(Gr.begin(), Gr.end(), (uint8_t)2);
        std::fill(Va.begin(), Va.end(), (uint8_t)0);
        save::Bytes& own = map.game.Ptr(DS_OWNER); std::fill(own.begin(), own.end(), (uint8_t)0);
        save::Bytes& occ = map.game.Ptr(DS_OCC); std::fill(occ.begin(), occ.end(), (uint8_t)0);
        std::fill(Isl.begin(), Isl.end(), (uint8_t)0);
        Poke(map.game, DS_ISLAND_COUNT, 0, 2);
        save::Bytes& lage = map.game.Ptr(DS_LAGE); std::fill(lage.begin(), lage.end(), (uint8_t)0x7f);
    }

    // seg23:0002 (in seg23:0130 eingebettet): Ecke heben, zu steile Nachbarn mitziehen
    void Raise(int x, int y) {
        Set(H, C(x, y), h(x, y) + 1);
        if (h(x, y) - h(x + 1, y) == 2) Raise(x + 1, y);
        if (h(x, y) - h(x, y + 1) == 2) Raise(x, y + 1);
        if (h(x, y) - h(x - 1, y) == 2) Raise(x - 1, y);
        if (h(x, y) - h(x, y - 1) == 2) Raise(x, y - 1);
    }
    // seg23:0130: 0 = gehoben, 1 = nicht (zu hoch oder zu nah am Rand)
    int Lift(int x, int y) {
        const int v = h(x, y);
        if (v < 0x14 && v <= 248 - x && v <= y - 2 && v <= x - 2 && v <= 248 - y) { Raise(x, y); return 0; }
        return 1;
    }
    // seg23:1162 / 1290: Ecke senken
    void Lower(int x, int y) {
        Set(H, C(x, y), h(x, y) - 1);
        if (h(x + 1, y) - h(x, y) == 2) Lower(x + 1, y);
        if (h(x, y + 1) - h(x, y) == 2) Lower(x, y + 1);
        if (h(x - 1, y) - h(x, y) == 2) Lower(x - 1, y);
        if (h(x, y - 1) - h(x, y) == 2) Lower(x, y - 1);
    }
    int LowerTop(int x, int y) {
        if (h(x, y) > 0) { Lower(x, y); return 0; }
        return 1;
    }

    // seg34:0ea0 (frndint, Rundung zur naechsten geraden Zahl) auf ein Wort
    static int16_t Round16(double t) { return (int16_t)(int32_t)std::nearbyint(t); }

    // seg23:375a: Strecke von (a0,a1) nach (b0,b1) im Feld DS:7226 mit 1 markieren (Real-Arithmetik des 8087)
    void Line(int a0, int a1, int b0, int b1) {
        if (std::abs(b1 - a1) > std::abs(b0 - a0)) {
            if (a1 > b1) { std::swap(a0, b0); std::swap(a1, b1); }   // seg23:371e tauscht den ganzen Punkt
            const double slope = (double)(b0 - a0) / (double)(b1 - a1);
            double t = (double)a0;
            Aw(a0, a1) = 1;
            for (int k = a1 + 1; k <= b1; k++) { t += slope; Aw(Round16(t), k) = 1; }
        } else {
            if (a0 > b0) { std::swap(a0, b0); std::swap(a1, b1); }
            const double slope = (double)(b1 - a1) / (double)(b0 - a0);
            double t = (double)a1;
            Aw(a0, a1) = 1;
            for (int k = a0 + 1; k <= b0; k++) { t += slope; Aw(k, Round16(t)) = 1; }
        }
    }

    // seg23:3904: zufaelliges Viereck mit Halbmesser r um (a,b) ausfuellen und darin jede Ecke um 1 heben
    void Quad(int a, int b, int r) {
        r = std::min(r, 50);                                          // seg7:0f53 Min(r, 50)
        if (!(a > r && b > r && 250 - r > a && 250 - r > b)) return;
        for (int i = -r; i <= r; i++)
            for (int j = -r; j <= r; j++) { Aw(i, j) = 0; Bw(i, j) = (int16_t)h(i + a, j + b); }
        const int n0 = -(Rnd(r) + 1), n1 = -(Rnd(r) + 1);           // [bp-4], [bp-2]
        const int e0 = Rnd(r) + 1, e1 = -(Rnd(r) + 1);              // [bp-8], [bp-6]
        const int w0 = -(Rnd(r) + 1), w1 = Rnd(r) + 1;              // [bp-0xC], [bp-0xA]
        const int s0 = Rnd(r) + 1, s1 = Rnd(r) + 1;                 // [bp-0x10], [bp-0xE]
        Line(n0, n1, w0, w1);
        Line(e0, e1, s0, s1);
        Line(n0, n1, e0, e1);
        Line(w0, w1, s0, s1);
        for (int j = -r; j <= r; j++) {                               // je Spalte von der ersten bis zur letzten Marke
            int i = -r;
            while (i <= r && Aw(i, j) == 0) i++;
            if (i < r) {
                const int lo = i;
                i = r;
                while (Aw(i, j) == 0 && i > lo) i--;
                for (int k = lo; k <= i; k++) Aw(k, j) = 1;
            }
        }
        for (int i = -r; i <= r; i++)
            for (int j = -r; j <= r; j++)
                for (;;) {
                    const int cur = h(i + a, j + b);
                    if (Aw(i, j) + Bw(i, j) > cur && cur < 0x14 && Lift(i + a, j + b) == 0) continue;
                    break;
                }
    }

    // seg23:3c5c: Atoll
    void Atoll() {
        int pa[13], pb[13];
        for (int k = 0; k < 12; k++) {
            pa[k] = S16(kAtollBox[k][0] + Rnd(kAtollBox[k][2] - kAtollBox[k][0]));
            pb[k] = S16(kAtollBox[k][1] + Rnd(kAtollBox[k][3] - kAtollBox[k][1]));
        }
        pa[12] = pa[0]; pb[12] = pb[0];
        // Punkt auf der Strecke k..k+1 bei p Prozent: Wortprodukt (mul), dann cdq/idiv 100
        auto along = [](int from, int to, int p) { return (int16_t)(uint16_t)((uint32_t)(uint16_t)(to - from) * (uint32_t)p) / 100 + from; };
        for (int k = 0; k < 12; k++) {
            for (int c = 1, n = T(AT_ANZAHL1); c <= n; c++) {
                const int p = Rnd(101);
                const int half = (int16_t)T(AT_VARIATION1) / 2;
                const int a = S16(along(pa[k], pa[k + 1], p) + Rnd(T(AT_VARIATION1)) - half);
                const int b = S16(along(pb[k], pb[k + 1], p) + Rnd(T(AT_VARIATION1)) - half);
                Quad(a, b, Rnd(T(AT_GROESSE1)) + 1);
            }
            for (int c = 1, n = T(AT_ANZAHL2); c <= n; c++) {
                const int p = Rnd(101);
                const int half = (int16_t)T(AT_VARIATION1) / 2;        // Original: Haelfte aus ATVariation1
                const int a = S16(along(pa[k], pa[k + 1], p) + Rnd(T(AT_VARIATION2)) - half);
                const int b = S16(along(pb[k], pb[k + 1], p) + Rnd(T(AT_VARIATION2)) - half);
                Quad(a, b, Rnd(T(AT_GROESSE2)) + 1);
            }
        }
        const int n = Rnd(30) + 20;
        for (int c = 1; c <= n; c++) {
            const int a = S16(kAtollInner[0] + (int32_t)Rnd(101) * (kAtollInner[2] - kAtollInner[0]) / 100);
            const int b = S16(kAtollInner[1] + (int32_t)Rnd(101) * (kAtollInner[3] - kAtollInner[1]) / 100);
            Quad(a, b, Rnd(3) + 2);
        }
    }

    // seg23:404c: im Kreis R um (cx,cy) mit Wahrscheinlichkeit 1/chance je Ecke ein Viereck (Halbmesser 4..maxr-1)
    void Circle(int cx, int cy, int R, int chance, int maxr) {
        const int32_t R2 = (int32_t)R * R;                          // Quadrate ueber seg7:0f8d
        maxr = std::min(39, maxr);
        for (int i = cx - R; i <= cx + R; i++)
            for (int j = cy - R; j <= cy + R; j++) {
                const int32_t d = (int32_t)(j - cy) * (j - cy) + (int32_t)(i - cx) * (i - cx);
                if (d > R2 || Rnd(chance) != 0) continue;
                const int r = S16(Rnd(maxr - 4) + 4);
                if (r >= 1 && r <= 49) Quad(i, j, r);
            }
    }
    // seg23:41b5(n): Inselgruppe
    void Group(int n) {
        for (int c = 1; c <= n; c++) {
            const int cx = Rnd(200) + 25, cy = Rnd(200) + 25;
            const int R = S16(T(IG_MIN_RADIUS) + Rnd(10));
            const int chance = S16(T(IG_MIN_LEERE) + Rnd(15));
            Circle(cx, cy, R, chance, 15);
        }
    }
    // seg23:412c: eine Insel
    void One() {
        Circle(125, 125, T(GI_RADIUS), T(GI_LEERE1), 35);
        const int cx = Rnd(50) + 100, cy = Rnd(50) + 100;
        Circle(cx, cy, T(GI_RADIUS) - 30, T(GI_LEERE2), 20);
    }

    // seg23:4fd1: Spitzen senken, Mulden heben (vorwaerts, dann rueckwaerts)
    void Smooth() {
        auto cell = [&](int x, int y) {
            const int L = 4 * h(x, y) - h(x - 1, y) - h(x, y - 1) - h(x + 1, y) - h(x, y + 1);
            if (L >= 3) LowerTop(x, y);
            else if (L <= -3) Lift(x, y);
        };
        for (int x = 1; x <= 249; x++) for (int y = 1; y <= 249; y++) cell(x, y);
        for (int x = 249; x >= 1; x--) for (int y = 249; y >= 1; y--) cell(x, y);
    }

    // Hangform-Suche aus seg23:354c / 33bc
    int ShapeIndex(int x, int y) const {
        const int s = h(x, y);
        int k = 0;
        for (;;) {
            if (h(x, y - 1) == s + kShapeTab[k][0] && h(x - 1, y - 1) == s + kShapeTab[k][1] &&
                h(x - 1, y) == s + kShapeTab[k][2]) break;
            if (k > 0x12) break;
            k++;
        }
        return k;
    }
    // seg23:354c
    void Shapes() {
        for (int y = 1; y <= 249; y++)
            for (int x = 1; x <= 249; x++) {
                if (MaxH(x, y) == 0) { Set(Sh, C(x, y), 0x10); Set(Gr, C(x, y), 2); continue; }
                Set(Sh, C(x, y), ShapeIndex(x, y));
                ResetGround(map, gd, x, y);                                // seg23:3199
            }
    }
    // seg23:33bc(minX, minY, maxX, maxY): Hangformen und Bodenart (nur Boden < 10) im Rechteck + 1 neu
    void Region(int minX, int minY, int maxX, int maxY) {
        for (int y = minY; y <= maxY + 1; y++)
            for (int x = minX; x <= maxX + 1; x++) {
                Set(Sh, C(x, y), ShapeIndex(x, y));
                if (gr(x, y) < 0xa) ResetGround(map, gd, x & 0xff, y & 0xff);
            }
    }

    // seg23:4dae: Bodenvarianten, Palmen
    void Palms() {
        const int density = (int)Peek(map.game, DS_PALM_DENSITY, 2);
        const data::Row& palm = gd.hausNr.at(PALM_OBJ);
        for (int y = 1; y <= 249; y++)
            for (int x = 1; x <= 249; x++) {
                const int c = C(x, y), g = Gr[(size_t)c];
                if (g != 1 && g != 0 && g != 4) continue;
                if (g != 4) {
                    if (Sh[(size_t)c] == 0x10) {
                        static const uint8_t kVar[6] = { 0, 0, 0, 1, 2, 3 };    // Sprungtabelle cs:4da2
                        Va[(size_t)c] = kVar[Rnd(6)];
                    } else Va[(size_t)c] = (uint8_t)Rnd(2);
                }
                if (Ob[(size_t)c] != EMPTY) continue;
                if (Rnd(100) >= (uint16_t)density) continue;
                Ob[(size_t)c] = PALM_OBJ;
                const int r = Rnd(palm.at(0));
                Va[(size_t)c] = (uint8_t)(r + (int)((uint32_t)Va[(size_t)c] * (uint16_t)palm.at(6)));
            }
    }

    // ---------------------------------------------------------- Gelaende heben/senken mit Fenster 41x41
    // seg23:0e0c / 2053 mit den eingebetteten seg23:0ba3/0b04 bzw. 1c54. Fenster = Felder DS:721E (Hoehen)
    // und DS:7222 (Objekte) [-20..20, -20..20]. Palmen verschwinden, Fluesse (Boden 0x37..0x5E) sperren.
    struct Win {
        uint8_t hh[41 * 41], oo[41 * 41];
        int x = 0, y = 0, err = 0;
        uint8_t minX = 0, maxX = 0, minY = 0, maxY = 0;
        static bool In(int dx, int dy) { return dx >= -20 && dx <= 20 && dy >= -20 && dy <= 20; }
        int H(int dx, int dy) const { return In(dx, dy) ? hh[(dx + 20) * 41 + dy + 20] : 0; }
        void SetH(int dx, int dy, int v) { if (In(dx, dy)) hh[(dx + 20) * 41 + dy + 20] = (uint8_t)v; }
        int O(int dx, int dy) const { return In(dx, dy) ? oo[(dx + 20) * 41 + dy + 20] : EMPTY; }
        void SetO(int dx, int dy, int v) { if (In(dx, dy)) oo[(dx + 20) * 41 + dy + 20] = (uint8_t)v; }
        void Box(int cx, int cy) {
            minX = (uint8_t)std::min((int)minX, cx); minY = (uint8_t)std::min((int)minY, cy);
            maxX = (uint8_t)std::max((int)maxX, cx); maxY = (uint8_t)std::max((int)maxY, cy);
        }
    };
    void WinLoad(Win& w, int x, int y) {
        w.x = x; w.y = y; w.err = 0;
        for (int dx = -20; dx <= 20; dx++)
            for (int dy = -20; dy <= 20; dy++) {
                const bool in = x + dx >= 0 && x + dx <= 250 && y + dy >= 0 && y + dy <= 250;
                w.SetH(dx, dy, in ? h(x + dx, y + dy) : 0);
                w.SetO(dx, dy, in ? At(Ob, C(x + dx, y + dy)) : EMPTY);
            }
        w.minX = w.maxX = (uint8_t)x; w.minY = w.maxY = (uint8_t)y;
    }
    void WinStore(const Win& w) {
        for (int i = std::max(w.x - 20, 0); i <= std::min(w.x + 20, 250); i++)
            for (int j = std::max(w.y - 20, 0); j <= std::min(w.y + 20, 250); j++) {
                Set(H, C(i, j), w.H(i - w.x, j - w.y));
                Set(Ob, C(i, j), w.O(i - w.x, j - w.y));
            }
        Region(w.minX, w.minY, w.maxX, w.maxY);
    }
    bool IsRiver(int x, int y) const { const int g = gr(x, y); return g >= RIVER && g <= 0x5e; }
    // seg23:0b04
    int RaiseCheck(Win& w, int dx, int dy) {
        if (w.O(dx, dy) == PALM_OBJ) w.SetO(dx, dy, EMPTY);
        return IsRiver(w.x + dx, w.y + dy) ? 0x10 : 0;
    }
    // seg23:0ba3
    void RaiseRec(Win& w, int dx, int dy) {
        if (w.err == 0) w.err = RaiseCheck(w, dx, dy);
        if (w.err == 0) w.err = RaiseCheck(w, dx + 1, dy);
        if (w.err == 0) w.err = RaiseCheck(w, dx, dy + 1);
        if (w.err == 0) w.err = RaiseCheck(w, dx + 1, dy + 1);
        if (w.err != 0) return;
        w.SetH(dx, dy, w.H(dx, dy) + 1);
        w.Box(w.x + dx, w.y + dy);
        // seg23:0ace: Ecken, die von 0 auf 1 steigen, kommen in eine Liste (Puffer 0xA2), die hier niemand liest
        if (w.H(dx, dy) - w.H(dx + 1, dy) == 2) RaiseRec(w, dx + 1, dy);
        if (w.H(dx, dy) - w.H(dx, dy + 1) == 2) RaiseRec(w, dx, dy + 1);
        if (w.H(dx, dy) - w.H(dx - 1, dy) == 2) RaiseRec(w, dx - 1, dy);
        if (w.H(dx, dy) - w.H(dx, dy - 1) == 2) RaiseRec(w, dx, dy - 1);
    }
    // seg23:0e0c: 0 = gehoben, sonst Fehler (4..8 Hoehe/Rand, 0x0D ausserhalb, 0x10 Fluss)
    int TryRaise(int x, int y) {
        if (x < 0 || x > 250 || y < 0 || y > 250) return 0xd;
        const int v = h(x, y);
        if (v >= 0x14) return 4;
        if (v > 248 - x) return 5;
        if (v > y - 2) return 6;
        if (v > x - 2) return 7;
        if (v > 248 - y) return 8;
        Win w; WinLoad(w, x, y);
        RaiseRec(w, 0, 0);
        if (w.err == 0) WinStore(w);
        return w.err;
    }
    // seg23:1c54
    void LowerRec(Win& w, int dx, int dy) {
        if (w.O(dx, dy) == PALM_OBJ) w.SetO(dx, dy, EMPTY);
        if (w.O(dx + 1, dy) == PALM_OBJ) w.SetO(dx + 1, dy, EMPTY);
        if (w.O(dx, dy + 1) == PALM_OBJ) w.SetO(dx, dy + 1, EMPTY);
        if (w.O(dx + 1, dy + 1) == PALM_OBJ) w.SetO(dx + 1, dy + 1, EMPTY);
        if (w.err == 0 && IsRiver(w.x + dx, w.y + dy)) w.err = 0x10;
        if (w.err == 0 && IsRiver(w.x + dx + 1, w.y + dy)) w.err = 0x10;
        if (w.err == 0 && IsRiver(w.x + dx, w.y + dy + 1)) w.err = 0x10;
        if (w.err == 0 && IsRiver(w.x + dx + 1, w.y + dy + 1)) w.err = 0x10;
        if (w.err != 0) return;
        w.SetH(dx, dy, w.H(dx, dy) - 1);
        w.Box(w.x + dx, w.y + dy);
        if (w.H(dx + 1, dy) - w.H(dx, dy) == 2) LowerRec(w, dx + 1, dy);
        if (w.H(dx, dy + 1) - w.H(dx, dy) == 2) LowerRec(w, dx, dy + 1);
        if (w.H(dx - 1, dy) - w.H(dx, dy) == 2) LowerRec(w, dx - 1, dy);
        if (w.H(dx, dy - 1) - w.H(dx, dy) == 2) LowerRec(w, dx, dy - 1);
    }
    // seg23:2053: 0 = gesenkt, 3 = ausserhalb oder schon 0, 0x10 Fluss
    int TryLower(int x, int y) {
        if (x < 0 || x > 250 || y < 0 || y > 250) return 3;
        if (h(x, y) == 0) return 3;
        Win w; WinLoad(w, x, y);
        LowerRec(w, 0, 0);
        if (w.err == 0) WinStore(w);
        return w.err;
    }
    // seg23:2d70: Ecke (a,b) auf Hoehe t bringen; 0x16 = Ecke am Rand
    int SetVertex(int a, int b, int t) {
        if (!(a > 0 && b > 0 && a < 250 && b < 250)) return 0x16;
        int res = 0;
        while (h(a, b) < t && res == 0) res = TryRaise(a, b);
        while (h(a, b) > t && res == 0) res = TryLower(a, b);
        return res;
    }
    // seg23:2e03: alle vier Ecken der Zelle (x,y) auf t
    int Flatten(int x, int y, int t) {
        int r = SetVertex(x, y, t);
        if (r == 0) r = SetVertex(x - 1, y, t);
        if (r == 0) r = SetVertex(x, y - 1, t);
        if (r == 0) r = SetVertex(x - 1, y - 1, t);
        return r;
    }
    // seg23:2e6f: Zelle als Gefaelle in Fliessrichtung dir (zwei Ecken t, zwei t-1)
    int Slope(int x, int y, int t, int dir) {
        static const int kDrop[4][4] = {   // Absenkung fuer die Ecken (x,y), (x-1,y), (x,y-1), (x-1,y-1)
            { 1, 1, 0, 0 }, { 1, 0, 1, 0 }, { 0, 0, 1, 1 }, { 0, 1, 0, 1 } };
        if (dir < 0 || dir > 3) return 0;
        int r = SetVertex(x, y, t - kDrop[dir][0]);
        if (r == 0) r = SetVertex(x - 1, y, t - kDrop[dir][1]);
        if (r == 0) r = SetVertex(x, y - 1, t - kDrop[dir][2]);
        if (r == 0) r = SetVertex(x - 1, y - 1, t - kDrop[dir][3]);
        return r;
    }

    // ---------------------------------------------------------- Fluesse seg23:4506..4d79
    struct Pt { int x, y; };
    static void Step(Pt& p, int d) {                       // seg23:4560
        if (d == 0) p.y = S16(p.y + 1); else if (d == 1) p.x = S16(p.x + 1);
        else if (d == 2) p.y = S16(p.y - 1); else if (d == 3) p.x = S16(p.x - 1);
    }
    // seg23:4506: Quelle mit tiefster Ecke >= 4 suchen (hoechstens 1500 Versuche; liefert immer 1)
    bool FindSource(Pt& p) {
        int cnt = 0;
        do {
            cnt++;
            p.x = Rnd(249) + 1; p.y = Rnd(249) + 1;
        } while (cnt < 1500 && MinH(p.x, p.y) < 4);
        return cnt <= 1500;
    }
    // seg23:459a: 0 = beide Zellen eben auf die tiefere Hoehe gebracht
    int CanStep(const Pt& cur, const Pt& nw) {
        const int m = std::min(MinH(cur.x, cur.y), MinH(nw.x, nw.y));
        if (m < 3) return 1;
        int r = Flatten(cur.x, cur.y, m);
        if (r == 0) r = Flatten(nw.x, nw.y, m);
        return r == 0 ? 0 : 1;
    }
    // seg23:4618: Quellstueck (zwei Zellen) in Zufallsrichtung
    int RiverStart(Pt& p, int& dir) {
        dir = Rnd(4);
        Pt q = p; Step(q, dir);
        if (CanStep(p, q) != 0) return 1;
        Set(Ob, C(p.x, p.y), EMPTY); Set(Ob, C(q.x, q.y), EMPTY);
        Set(Gr, C(p.x, p.y), dir * 2 + 0x57); Set(Gr, C(q.x, q.y), dir * 2 + 0x58);
        p = q; Step(p, dir);
        return 0;
    }
    int Sum4(int x, int y) const { return h(x - 1, y) + h(x, y - 1) + h(x, y) + h(x - 1, y - 1); }   // seg23:470c
    bool NearRiver(int x, int y) const {                   // seg23:4786
        return gr(x - 1, y) >= RIVER || gr(x + 1, y) >= RIVER || gr(x, y - 1) >= RIVER || gr(x, y + 1) >= RIVER;
    }
    int CountRiver(int x, int y) const {                   // seg23:47ff
        return (gr(x - 1, y) >= RIVER) + (gr(x, y - 1) >= RIVER) + (gr(x + 1, y) >= RIVER) + (gr(x, y + 1) >= RIVER);
    }
    uint16_t Eval(int x, int y) const {                    // seg23:4885
        if (x < 1 || y < 1 || x > 249 || y > 249) return 0xffff;
        return NearRiver(x, y) ? 0xffff : (uint16_t)Sum4(x, y);
    }
    // seg23:48d7: Richtung zum tiefsten Gelaende, schrittweise weiter hinaus, bis eine uebrig bleibt
    int ChooseDir(int x, int y, int dir) {
        bool a0 = true, a1 = true, a2 = true, a3 = true;   // 0: y-d, 1: x-d, 2: y+d, 3: x+d
        uint16_t v0 = 0, v1 = 0, v2 = 0, v3 = 0;
        if (dir == 0) { a0 = false; v0 = 0xffff; } else if (dir == 1) { a1 = false; v1 = 0xffff; }
        else if (dir == 2) { a2 = false; v2 = 0xffff; } else if (dir == 3) { a3 = false; v3 = 0xffff; }
        for (int d = 1; ; d++) {
            if (a0) v0 = Eval(x, y - d);
            if (a1) v1 = Eval(x - d, y);
            if (a2) v2 = Eval(x, y + d);
            if (a3) v3 = Eval(x + d, y);
            const uint16_t mn = std::min(v0, std::min(v1, std::min(v2, v3)));
            if (v0 > mn) { a0 = false; v0 = 0xffff; }
            if (v1 > mn) { a1 = false; v1 = 0xffff; }
            if (v3 > mn) { a3 = false; v3 = 0xffff; }
            if (v2 > mn) { a2 = false; v2 = 0xffff; }
            if (a0 + a1 + a2 + a3 <= 1) break;
            // Bleiben zwei gleichwertige Richtungen bis ueber den Rand, laeuft das Original endlos.
            if (d > 1000) break;
        }
        int r = dir;                                        // Original: nicht gesetztes Stackbyte
        if (a1) r = 3;
        if (a0) r = 2;
        if (a2) r = 0;
        if (a3) r = 1;
        return r;
    }
    // seg23:424f: Flussstueck fuer eine Biegung bzw. einen Hang setzen
    void Bend(int x, int y, int dir, int nd) {
        const int g = gr(x, y), s = At(Sh, C(x, y));
        auto pick = [&](int v0, int v1, int v4, int v2) {   // nach Boden 0, 1, 4, 2
            return g == 0 ? v0 : g == 1 ? v1 : g == 4 ? v4 : g == 2 ? v2 : 0xff;
        };
        int v = 0xff;
        switch (dir) {
        case 0:
            if (nd == 0) { if (s == 0x10) v = pick(4, 5, 0xff, 0xff); else if (s == 3) v = pick(0x19, 0x1a, 0x1b, 0x1f); }
            else if (nd == 1) v = pick(0xc, 0xd, 0xff, 0xff);
            else if (nd == 3) v = pick(0xa, 0xb, 0xff, 0xff);
            break;
        case 1:
            if (nd == 0) v = pick(8, 9, 0xff, 0xff);
            else if (nd == 1) { if (s == 0x10) v = pick(6, 7, 0xff, 0xff); else if (s == 0) v = pick(0x10, 0x11, 0x12, 0x1c); }
            else if (nd == 2) v = pick(0xa, 0xb, 0xff, 0xff);
            break;
        case 2:
            if (nd == 1) v = pick(0xe, 0xf, 0xff, 0xff);
            else if (nd == 2) { if (s == 0x10) v = pick(4, 5, 0xff, 0xff); else if (s == 1) v = pick(0x13, 0x14, 0x15, 0x1d); }
            else if (nd == 3) v = pick(8, 9, 0xff, 0xff);
            break;
        case 3:
            if (nd == 0) v = pick(0xe, 0xf, 0xff, 0xff);
            else if (nd == 2) v = pick(0xc, 0xd, 0xff, 0xff);
            else if (nd == 3) { if (s == 0x10) v = pick(6, 7, 0xff, 0xff); else if (s == 2) v = pick(0x16, 0x17, 0x18, 0x1e); }
            break;
        }
        if (v == 0xff) return;
        Set(Ob, C(x, y), EMPTY);
        Set(Gr, C(x, y), v + 0x37);
    }
    // seg23:4a7d: einen Schritt fliessen; 0 = weiter
    int Flow(Pt& p, int& dir) {
        int hh = 0;
        if (dir == 0 || dir == 1) hh = h(p.x - 1, p.y - 1);
        else if (dir == 2 || dir == 3) hh = h(p.x, p.y);
        int t;
        if (MaxH(p.x, p.y) > hh) t = hh;
        else t = std::max(hh - 1, 0);
        int res = 0, nd = dir;
        if (t == hh) {
            res = Flatten(p.x, p.y, hh);
            if (res == 0) nd = ChooseDir(p.x, p.y, dir);
        } else {
            res = Slope(p.x, p.y, hh, dir);
            nd = dir;
        }
        if (res != 0) return res;
        if (CountRiver(p.x, p.y) > 1) return 1;
        Bend(p.x, p.y, dir, nd);
        Step(p, nd);
        dir = nd;
        return 0;
    }
    // seg23:4c06: Nachbar mit Fluss suchen und dorthin gehen; 1 = keiner
    int Back(Pt& p) {
        if (gr(p.x, p.y - 1) >= RIVER) { p.y--; return 0; }
        if (gr(p.x - 1, p.y) >= RIVER) { p.x--; return 0; }
        if (gr(p.x, p.y + 1) >= RIVER) { p.y++; return 0; }
        if (gr(p.x + 1, p.y) >= RIVER) { p.x++; return 0; }
        return 1;
    }
    // seg23:4cb1: gescheiterten Fluss rueckwaerts wieder loeschen (Hoehen bleiben)
    void Erase(Pt p, int dir) {
        Step(p, (dir + 2) % 4);                              // seg23:4bea
        if (gr(p.x, p.y) >= RIVER) ResetGround(map, gd, p.x & 0xff, p.y & 0xff);
        int res = Back(p);
        for (int guard = 0; res == 0 && guard < CELLS; guard++) {
            ResetGround(map, gd, p.x & 0xff, p.y & 0xff);
            res = Back(p);
        }
    }
    // seg23:4d19
    void River() {
        Pt p{ 0, 0 }; int dir = 0;
        if (!FindSource(p)) return;
        if (RiverStart(p, dir) != 0) return;
        int w;
        do { w = Flow(p, dir); } while (MaxH(p.x, p.y) != 0 && w == 0);
        if (w != 0) Erase(p, dir);
    }

    // ---------------------------------------------------------- Inseln seg23:29c0 / seg23:23c3 (Fuellen mit eigenem
    // Stapel: seg23:239a anlegen, seg23:22dd ablegen, seg23:233b abheben)
    // Inselfeld DS:5528: Wort je (x/2, y), Index (x>>1)*251 + y. -1 = noch offen, 0 = Meer.
    void Flood(int F0, int G0, int n) {
        struct E { uint8_t f, g, s; };
        std::vector<E> st;                                   // drei Puffer zu 35001 Bytes im Original
        uint8_t F = (uint8_t)F0, G = (uint8_t)G0, S = 0;
        auto set = [&](int f, int g) { F = (uint8_t)f; G = (uint8_t)g; S = 0; };
        auto push = [&](uint8_t s) { st.push_back(E{ F, G, s }); };
        auto I = [&](int row, int col) { return row * MAPN + col; };
        for (;;) {
            const int f = F, g = G, row = F >> 1;
            const bool even = F % 2 == 0;
            switch (S) {
            case 0: IslSet(I(row, g), n); S = 1; break;
            case 1:
                if (h(f, g - 1) > 0 && IslW(I(row, g - 1)) == -1) { push(2); set(f, g - 1); }
                else if (even && h(f + 1, g) > 0 && h(f + 1, g - 1) > 0 && IslW(I(row, g - 1)) == -1) { push(2); set(f + 1, g - 1); }
                else if (!even && h(f - 1, g) > 0 && h(f - 1, g - 1) > 0 && IslW(I(row, g - 1)) == -1) { push(2); set(f - 1, g - 1); }
                else S = 2;
                break;
            case 2:
                if (h(f, g + 1) > 0 && IslW(I(row, g + 1)) == -1) { push(3); set(f, g + 1); }
                else if (even && h(f + 1, g) > 0 && h(f + 1, g + 1) > 0 && IslW(I(row, g + 1)) == -1) { push(3); set(f + 1, g + 1); }
                else if (!even && h(f - 1, g) > 0 && h(f - 1, g + 1) > 0 && IslW(I(row, g + 1)) == -1) { push(3); set(f - 1, g + 1); }
                else S = 3;
                break;
            case 3:
                if (even && h(f - 1, g) > 0 && IslW(I(row - 1, g)) == -1) { push(4); set(f - 1, g); }
                else if (!even && h(f - 1, g) > 0 && h(f - 2, g) > 0 && IslW(I(row - 1, g)) == -1) { push(4); set(f - 2, g); }
                else S = 4;
                break;
            case 4:
                if (even && h(f + 1, g) > 0 && h(f + 2, g) > 0 && IslW(I(row + 1, g)) == -1) { push(5); set(f + 2, g); }
                else if (!even && h(f + 1, g) > 0 && IslW(I(row + 1, g)) == -1) { push(5); set(f + 1, g); }
                else S = 5;
                break;
            default:
                if (st.empty()) return;
                F = st.back().f; G = st.back().g; S = st.back().s; st.pop_back();
                break;
            }
        }
    }
    void Islands() {
        for (int i = 0; i < ISLAND_WORDS; i++) IslSet(i, -1);
        int n = 1;
        for (int g = 0; g <= 250; g++)
            for (int f = 0; f <= 250; f++) {
                const int idx = (f >> 1) * MAPN + g;
                if (f % 2 == 0) {
                    if (h(f, g) == 0 && IslW(idx) == -1) IslSet(idx, 0);
                    if (h(f, g) > 0 && IslW(idx) == -1) { Flood(f, g, n); n++; }
                } else if (h(f, g) > 0 && IslW(idx) == 0) { Flood(f, g, n); n++; }
            }
        Poke(map.game, DS_ISLAND_COUNT, (uint32_t)(n - 1), 2);
    }

    // seg23:52a4 / seg23:517b: Lagekarte aus Fluessen, Kuesten, Strand und Objekten
    void Lage() {
        for (int x = 0; x <= 250; x++)
            for (int y = 0; y <= 250; y++) {
                const int c = C(x, y);
                if (Gr[(size_t)c] >= RIVER) LageEffect(map, false, 3, 0x70, x, y);
                if (Gr[(size_t)c] == 2 && Sh[(size_t)c] != 0x10) LageEffect(map, false, 3, 0x6c, x, y);
                if (Gr[(size_t)c] == 0 && H[(size_t)c] <= 1) LageEffect(map, false, 3, 0x65, x, y);
                if (Ob[(size_t)c] != EMPTY) BuildingEffect(map, gd, hs, false, Ob[(size_t)c], x, y);
            }
    }

    // seg23:52d4 ohne die Fortschrittsanzeige (seg9:3748/376e)
    void Run(int form, int rivers) {
        Clear();
        if (form == 0) Atoll();
        else if (form == 1) Group(20);
        else if (form == 2) One();
        Smooth();
        Shapes();
        Palms();
        for (int k = 1; k <= rivers; k++) River();          // seg23:4d79(DS:0092), Zaehler als Wort ohne Vorzeichen
        Islands();
        Lage();
    }
};

bool LoadMaperste(Gen& g) {
    Text t; t.d = data::ReadFile("DATA\\MAPERSTE.DAT");
    t.ReadLn();                                              // erste Ueberschrift (Read(s) + ReadLn)
    for (int k = 0; k < MAPERSTE_TABLES; k++) {
        for (int r = 0; r < 5; r++) {
            for (int c = 0; c < 5; c++) g.tab[k][r][c] = (int16_t)t.ReadInt();
            t.ReadLn();
        }
        t.ReadLn();
    }
    return true;
}

// seg3:000e: Zahlenwerte aus MODATYP.DAT (die Vorlage kann sie durch den Schwierigkeitsgrad veraendert haben)
void LoadModatyp(save::SaveGame& g) {
    static const struct { uint16_t addr; int bytes; } kVals[] = {
        { 0x64bf, 1 }, { 0x64c0, 1 }, { 0x64c2, 4 }, { 0x64c6, 4 }, { 0x64ca, 4 }, { 0x64ce, 4 }, { 0x64d2, 4 },
        { 0x64d6, 4 }, { 0x64da, 4 }, { 0x64de, 4 }, { 0x64e2, 4 }, { 0x64e6, 4 }, { 0x64ea, 4 }, { 0x64ee, 4 },
        { 0x64f2, 4 }, { 0x64f6, 4 }, { 0x64fa, 4 }, { 0x64fe, 4 } };
    Text t; t.d = data::ReadFile("DATA\\MODATYP.DAT");
    t.ReadLn();                                              // "Land: ..."
    t.ReadLn();                                              // Landeskennung (DS:64BE, nicht im Spielstand)
    for (const auto& v : kVals) { t.ReadLn(); Poke(g, v.addr, (uint32_t)t.ReadInt(), v.bytes); t.ReadLn(); }
}

// seg3:0414 (aus seg3:064a, zweiter Teil): Spielernamen aus TEXTE\NAMEN.TXT. Zeile 1 -> DS:0902 (Spieler 0, "keiner"),
// Zeile 2 -> DS:0A02 (Spieler 1), die uebrigen Zeilen bis zur ersten leeren sind die Namen der Computerspieler
// (hoechstens 12 Zeichen). Schrittweite = DS:147A[Random(10)] (Primzahlen), Start = Random(Anzahl); Spieler 2..8
// bekommen Liste[Start], Start = (Start + Schritt) mod Anzahl. Zuletzt DS:0A02.. (Spieler 1..8) nach DS:0102...
// Die Strings werden wie seg34:15e7 kopiert (Laenge und Zeichen, der Rest des Felds bleibt).
// Der erste Teil von seg3:0414 liest TEXTE\MODATYP.TXT nach DS:64B0/64B4 (Texte der Oberflaeche, nicht im Spielstand).
void LoadPlayerNames(save::SaveGame& g, Random& rng) {
    static const int kStep[10] = { 53, 59, 61, 67, 71, 73, 79, 83, 87, 89 };   // DS:147A
    const std::vector<std::string> lines = data::ReadTextLines("TEXTE\\NAMEN.TXT");
    save::Bytes& all = g.Ds(0x0902);                         // 9 x 256, Spieler 0..8
    save::Bytes& copy = g.Ds(0x0102);                        // 8 x 256, Spieler 1..8
    auto assign = [](save::Bytes& b, size_t at, const std::string& s, size_t maxLen) {
        const size_t n = std::min(s.size(), maxLen);
        if (at + 1 + n > b.size()) return;
        b[at] = (uint8_t)n;
        for (size_t k = 0; k < n; k++) b[at + 1 + k] = (uint8_t)s[k];
    };
    auto line = [&](size_t k) { return k < lines.size() ? lines[k] : std::string(); };
    assign(all, 0, line(0), 255);
    assign(all, 256, line(1), 255);
    std::vector<std::string> names;
    for (size_t k = 2; ; k++) { names.push_back(line(k)); if (names.back().empty()) break; }
    const int n = (int)names.size() - 1;                     // ohne die leere Zeile am Ende
    const int step = kStep[rng.Int(10)];
    int idx = rng.Int((uint16_t)n);
    for (int p = 2; p <= 8; p++) {
        assign(all, (size_t)p * 256, names[(size_t)idx].substr(0, 12), 255);
        idx = n > 0 ? (idx + step) % n : 0;                  // n = 0: Division durch 0 im Original
    }
    for (int k = 0; k <= 7; k++) {
        const size_t from = (size_t)(k + 1) * 256;
        assign(copy, (size_t)k * 256, std::string(all.begin() + (long)from + 1, all.begin() + (long)from + 1 + all[from]), 255);
    }
}

// seg1:1ea0 Grundwerte (Optionen und Startdialog), soweit im Spielstand
void Defaults(save::SaveGame& g) {
    static const uint16_t kOne[] = { 0x54, 0x55, 0x56, 0x57, 0x59, 0x5b, 0x5c, 0x5d, 0x5e, 0x5f, 0x60, 0x61, 0x63, 0x64, 0x65 };
    static const uint16_t kZero[] = { 0x58, 0x5a, 0x67, 0x6c, 0x6e, 0x6f, 0x70, 0x71, 0x72, 0x7c, 0x86, 0x87, 0x88, 0xa6 };
    for (uint16_t a : kOne) Poke(g, a, 1, 1);
    for (uint16_t a : kZero) Poke(g, a, 0, 1);
    Poke(g, 0x68, 0, 2); Poke(g, 0x6a, 0, 2);
    for (int k = 0; k < 8; k++) Poke(g, (uint16_t)(0x74 + k), (uint32_t)(k + 1), 1);
    Poke(g, 0x8a, 1, 2); Poke(g, 0x8e, 2, 2); Poke(g, 0x90, 2, 2); Poke(g, 0x92, 5, 2); Poke(g, 0x8c, 0, 2);
    Poke(g, 0x94, 0x14, 2); Poke(g, 0x96, 4, 2); Poke(g, 0x98, 0, 2); Poke(g, 0x9a, 0, 2); Poke(g, 0x9c, 0, 2);
    Poke(g, 0x9e, 0, 2); Poke(g, 0xa0, 0, 1); Poke(g, 0xa2, 0x14, 2); Poke(g, 0xa4, 1, 2); Poke(g, 0xa8, 8, 2);
    Poke(g, 0xaa, 0, 2); Poke(g, 0x12bc, 0x270, 2); Poke(g, 0x12be, 0x195, 2);
}

void PutName(save::SaveGame& g, uint16_t addr, const std::string& name) {
    const size_t n = std::min(name.size(), (size_t)255);
    Poke(g, addr, (uint32_t)n, 1);
    for (size_t k = 0; k < n; k++) Poke(g, (uint16_t)(addr + 1 + k), (uint8_t)name[k], 1);
}

// seg18:868c (ohne seg18:80a7): Sprite-Karten DS:551C/5520 leer, Sprite-Saetze 1..1600 zurueckgesetzt
void ResetSprites(save::SaveGame& g) {
    save::Bytes& m1 = g.Ptr(DS_SPRITEMAP1); std::fill(m1.begin(), m1.end(), (uint8_t)0xff);
    save::Bytes& m2 = g.Ptr(DS_SPRITEMAP2); std::fill(m2.begin(), m2.end(), (uint8_t)0xff);
    save::Bytes& sp = g.Ptr(0x6fd6);
    const size_t R = save::MapFile::SPRITE_BYTES;
    for (size_t k = 1; k <= 1600 && (k + 1) * R <= sp.size(); k++) {
        uint8_t* r = &sp[k * R];
        std::fill(r, r + 0x14, (uint8_t)0);
        r[0x16] = 0; r[0x17] = 0; r[0x18] = 0; r[0x19] = 0;
        r[0x1a] = 100; r[0x1b] = 0; r[0x1c] = 0; r[0x1d] = 0;
        if (k <= 0x23) r[0x17] = 6;
    }
    for (size_t k = 0; k <= 1600 && (k + 1) * R <= sp.size(); k++) { sp[k * R + 0x14] = 1; sp[k * R + 0x15] = 0; }
    Poke(g, 0x6ff4, 0x2f, 2); Poke(g, 0x6ff0, 0, 2); Poke(g, 0x6fee, 0, 2);
}

// seg22:3558 (aus seg22:388b): Computerspieler 2..DS:1479
void InitComputers(save::SaveGame& g, Random& rng) {
    const int n = g.U8(0x1479);
    for (int p = 2; p <= n; p++) {
        Poke(g, (uint16_t)(0x7060 + 2 * p), 0, 2);
        Poke(g, (uint16_t)(0x7070 + 2 * p), 0, 2);
        Poke(g, (uint16_t)(0x7080 + 2 * p), 0, 2);
        Poke(g, (uint16_t)(0x7091 + p), 0, 1);
        Poke(g, (uint16_t)(0x7099 + p), 0, 1);
        const int px = rng.Int(200) + 25, py = rng.Int(200) + 25;
        PutB(g.Ptr(0x70a2), (size_t)(4 * p - 8), (uint32_t)px, 2); PutB(g.Ptr(0x70a2), (size_t)(4 * p - 6), (uint32_t)py, 2);
        PutB(g.Ptr(0x70a6), (size_t)(4 * p - 8), (uint32_t)px, 2); PutB(g.Ptr(0x70a6), (size_t)(4 * p - 6), (uint32_t)py, 2);
        const int r7 = rng.Int(7);
        PutB(g.Ptr(0x70b2), (size_t)(2 * p - 4), (uint32_t)r7, 2);
        PutB(g.Ptr(0x70b6), (size_t)(2 * p - 4), 1, 2);
        PutB(g.Ptr(0x70ba), (size_t)(2 * p - 4), (uint32_t)(rng.Int(2) + 7), 2);
        PutB(g.Ptr(0x70be), (size_t)(2 * p - 4), (uint32_t)r7, 2);
        PutB(g.Ptr(0x70c6), (size_t)(p - 2), 9, 1);
        PutB(g.Ptr(0x70ca), (size_t)(p - 2), 2, 1);
        PutB(g.Ptr(0x70ce), (size_t)(p - 2), 0, 1);
        PutB(g.Ptr(0x70da), (size_t)(p - 2), 0xff, 1);
        for (int k = 0; k <= 12; k++) PutB(g.Ptr(0x6512), (size_t)(p * 0x34 - 0x68 + 4 * k), 0, 4);
        PutB(g.Ptr(0x70d2), (size_t)(p - 2), 0, 1);
        PutB(g.Ptr(0x70d6), (size_t)(p - 2), 0, 1);
        // seg7:0e15 auf DS:70E6/70E2 + 12p - 0x18: je drei 256-Byte-Felder, nur das erste Byte wird 0. Sie stehen
        // als "KI-Tabellen" im Spielstand; der Rest ist frischer Heap-Inhalt, hier 0.
        PutB(g.Ptr(0x70aa), (size_t)(4 * p - 8), (uint32_t)px, 2); PutB(g.Ptr(0x70aa), (size_t)(4 * p - 6), (uint32_t)py, 2);
        PutB(g.Ptr(0x70ae), (size_t)(p - 2), 0, 1);
        for (int k = 4; k <= 11; k++) PutB(g.Ptr(0x70de), (size_t)(p * 12 - 0x18 + k), 0, 1);
    }
    Poke(g, 0x70c2, 0, 4);
    g.aiBlocks.assign((size_t)std::max(n - 1, 0), save::Bytes(save::SaveGame::AI_BLOCK_BYTES, 0));
}

// seg16:0466(p, v): Geldkonten DS:6F50 und DS:6F70 (Zins je Monat)
void SetAccount(save::SaveGame& g, int p, int32_t v) {
    Poke(g, (uint16_t)(0x6f4c + 4 * p), (uint32_t)v, 4);
    const int32_t rate = (int32_t)Peek(g, 0x64d2, 4);
    Poke(g, (uint16_t)(0x6f6c + 4 * p), (uint32_t)(v / 24 * rate / 50), 4);
}

// seg16:3271: Startgeld, Schwierigkeitsgrad, Listen und Inseldatensaetze
void InitPlayers(save::MapFile& map, Random& rng) {
    save::SaveGame& g = map.game;
    const int32_t start = (int32_t)Peek(g, 0x64d6, 4);
    for (int p = 2; p <= 8; p++) { Poke(g, (uint16_t)(0x6f2c + 4 * p), (uint32_t)start, 4); SetAccount(g, p, start); }
    int32_t debt = (int32_t)Peek(g, 0x64ce, 4);
    const int diff = (int16_t)Peek(g, 0x8c, 2);
    if (diff == 0 || diff == 1 || diff == 2) {
        if (diff == 0) debt = debt * 2;
        else if (diff == 2) debt = debt / 2;
        Poke(g, 0x64ce, (uint32_t)debt, 4);
        Poke(g, 0x64d6, (uint32_t)(debt / 2), 4);
        Poke(g, 0x65, diff == 0 ? 0 : 1, 1);
        Poke(g, 0x133c, diff == 0 ? 1 : 0, 1);
    }
    const int32_t money = (int32_t)Peek(g, 0x64d6, 4);
    Poke(g, 0x6f30, (uint32_t)money, 4);
    SetAccount(g, 1, money);
    for (int p = 1; p <= 8; p++) { Poke(g, (uint16_t)(0x6f8c + 4 * p), 0, 4); Poke(g, (uint16_t)(0x6f27 + p), 0, 1); }
    Poke(g, 0x6fb0, (uint32_t)(rng.Int(2000) + 2000), 2);  // seg16:075f
    Poke(g, 0x6fb2, (uint32_t)(rng.Int(200) + 300), 2);
    for (int l = 1; l < save::SaveGame::NUM_LISTS; l++) g.lists[l].clear();   // seg14:19d0/19ac/19be
    // seg14:2bba: Inseldatensaetze 1..DS:552C, jeder vorn in die Kette DS:6F0C (Liste 0 also absteigend)
    const int n = (int16_t)Peek(g, DS_ISLAND_COUNT, 2);
    std::vector<save::Bytes> recs;
    for (int k = 1; k <= n; k++) {
        save::Bytes r(save::SaveGame::kListRecordSize[0], 0);
        r[0] = (uint8_t)k; r[1] = (uint8_t)(k >> 8);
        r[3] = 0x32; r[4] = 0x32; r[0xf] = 0x32;
        for (int m = 0; m <= 9; m++) { r[5 + (size_t)m] = 0x32; r[0x10 + (size_t)m] = 0x32; }
        recs.push_back(r);
    }
    map.Bind();
    // seg14:25fd: Groesse (+0x352) und Palmen (+0x354) je Insel
    for (int y = 0; y <= 250; y++)
        for (int x = 0; x <= 250; x++) {
            const int isl = IslandAt(map, x, y);
            if (isl <= 0 || isl > n || map.height[x * MAPN + y] == 0) continue;
            save::Bytes& r = recs[(size_t)isl - 1];
            const int size = (r[0x352] | r[0x353] << 8) + 1; r[0x352] = (uint8_t)size; r[0x353] = (uint8_t)(size >> 8);
            if (map.object[x * MAPN + y] == PALM_OBJ) {
                const int pc = (r[0x354] | r[0x355] << 8) + 1; r[0x354] = (uint8_t)pc; r[0x355] = (uint8_t)(pc >> 8);
            }
        }
    g.lists[0].assign(recs.rbegin(), recs.rend());
    // seg16:08b2: Summen DS:6F20 (411 Bytes), Byte +0x19A = seg16:0692(0) = Round(Sin(0)*90 + 127 + Sin(0)*37)
    save::Bytes& tot = g.Ptr(0x6f20); std::fill(tot.begin(), tot.end(), (uint8_t)0);
    if (tot.size() > 0x19a) tot[0x19a] = 127;
    // seg16:0918: Spielertabelle DS:6F24 (136 Bytes)
    save::Bytes& pt = g.Ptr(0x6f24);
    const int players = g.U8(0x1479);
    for (int p = 1; p <= 8; p++) {
        PutB(pt, (size_t)(p + 0x37), 0x32, 1);
        PutB(pt, (size_t)(p + 0x2f), 0x32, 1);
        PutB(pt, (size_t)(p - 1), 7, 1);
        PutB(pt, (size_t)(p + 0x27), 0x32, 1);
        PutB(pt, (size_t)(4 * p + 4), 0x32, 4);
        PutB(pt, (size_t)(4 * p + 0x3c), 0, 4);
        PutB(pt, (size_t)(4 * p + 0x5c), 0, 4);
        PutB(pt, (size_t)(p + 0x7f), players >= p ? 0 : 1, 1);
    }
    PutB(pt, 0, 0, 1);
}

}

namespace {

// seg3:36f8(Pfad): Ereignistabelle DS:6536 (41 Saetze zu 52 Bytes) aus einer EREIGNk.DAT. Je Zeile zwoelf
// Longints in Spalten zu 10 Zeichen (Copy(s, 1, 10), StrToInt seg33:0795, Delete); das 13. Langwort (+0x30)
// bleibt. Rest der Zeile (Name) und Zeilen ab 42 werden nicht gelesen.
void LoadEvents(save::SaveGame& g, const std::string& rel) {
    std::vector<uint8_t> d = data::ReadFile(rel);
    save::Bytes& t = g.Ptr(0x6536);
    size_t p = 0;
    for (int k = 0; k <= 40; k++) {
        std::string line;
        while (p < d.size() && d[p] != '\r' && d[p] != '\n') line += (char)d[p++];   // ReadLn(s)
        if (p < d.size() && d[p] == '\r') p++;
        if (p < d.size() && d[p] == '\n') p++;
        for (int m = 0; m < 12; m++) {
            const std::string f = line.substr(0, std::min<size_t>(10, line.size()));
            line.erase(0, std::min<size_t>(10, line.size()));
            // StrToInt: fuehrende Leerzeichen erlaubt; bei ungueltigem Text loest das Original eine Ausnahme aus
            const long v = std::strtol(f.c_str(), nullptr, 10);
            PutB(t, (size_t)k * 0x34 + 4 * (size_t)m, (uint32_t)v, 4);
        }
    }
}

// seg7:0af2: Byte an eine Liste (Laenge im ersten Byte, hoechstens 0xFE Eintraege) haengen; 0xFF = voll
int Append(save::Bytes& b, size_t list, int v) {
    uint8_t& n = b[list];
    if (n >= 0xfe) return 0xff;
    n++;
    b[list + n] = (uint8_t)v;
    return n;
}

// seg22:0002: Computerspieler eines Szenarios: Startpunkt = erste eigene Zelle, Strassenzellen mit
// Wahrscheinlichkeit 1/3 in die Strassenliste (Satz DS:70E6 + 12p - 0x18, im Spielstand Byte 768.. des KI-Blocks:
// drei 256-Byte-Listen Richtung, x, y)
void ScenarioComputers(save::MapFile& map, Random& rng) {
    save::SaveGame& g = map.game;
    const save::Bytes& own = g.Ptr(DS_OWNER);
    const save::Bytes& gr = g.Ptr(DS_GROUND);
    const int n = g.U8(0x1479);
    for (int p = 2; p <= n; p++) {
        PutB(g.Ptr(0x70d6), (size_t)(p - 2), 0, 1);
        PutB(g.Ptr(0x70c6), (size_t)(p - 2), 0, 1);
        PutB(g.Ptr(0x70d2), (size_t)(p - 2), 0, 1);
        bool found = false;
        for (int x = 1; x <= 250 && !found; x++)
            for (int y = 1; y <= 250 && !found; y++)
                if (own[(size_t)(x * MAPN + y)] == p) {
                    PutB(g.Ptr(0x70a2), (size_t)(4 * p - 8), (uint32_t)x, 2);
                    PutB(g.Ptr(0x70a2), (size_t)(4 * p - 6), (uint32_t)y, 2);
                    found = true;
                }
    }
    for (int x = 1; x <= 250; x++)
        for (int y = 1; y <= 250; y++) {
            const int o = own[(size_t)(x * MAPN + y)], gg = gr[(size_t)(x * MAPN + y)];
            if (o < 2 || o > n || gg < 0xa || gg > 0x3a) continue;
            if (rng.Int(3) != 1) continue;
            const int dir = rng.Int(4);
            if ((size_t)(o - 2) >= g.aiBlocks.size()) continue;
            save::Bytes& b = g.aiBlocks[(size_t)(o - 2)];
            // seg7:0caf(Satz, y, x, dir) -> seg7:0af2 je Liste
            const int idx = Append(b, 768, dir);
            if (idx != 0xff && Append(b, 1024, x) == idx) Append(b, 1280, y);
        }
}

// Feld eines Objekts im Spielstand ueber die Lesestelle im Original (save::SaveGame::FindFieldByCode)
save::Bytes* ObjField(save::SaveGame& g, uint8_t seg, uint16_t code) {
    const int f = save::SaveGame::FindFieldByCode(seg, code);
    return f >= 0 ? &g.fields[(size_t)f] : nullptr;
}
void PutObj(save::SaveGame& g, uint8_t seg, uint16_t code, size_t off, uint32_t v, int bytes) {
    if (save::Bytes* b = ObjField(g, seg, code)) PutB(*b, off, v, bytes);
}
int GetObj16(save::SaveGame& g, uint8_t seg, uint16_t code, size_t off) {
    save::Bytes* b = ObjField(g, seg, code);
    return b && off + 1 < b->size() ? (int16_t)((*b)[off] | (*b)[off + 1] << 8) : 0;
}

// Hauptansicht (Form DS:6532, seg5): Bildschirmlage +0x408/+0x40A und die gedrehte Lage +0x1C0/+0x1C6
// stehen im Spielstand als Objektfelder (Lesestellen seg5:2b34, 2bb1, 2bfc; +0x1BC 2b7f, +0x1C2 2bca).
void SetScreenView(save::SaveGame& g, int s408, int s40a) {
    PutObj(g, 5, 0x2b34, 0, (uint16_t)s408, 2);
    PutObj(g, 5, 0x2b34, 2, (uint16_t)s40a, 2);
}
// seg5:0697 (DS:133E = 0): Kartenlage DS:5530/5532/5534 aus der Bildschirmlage
void ViewFromScreen(save::SaveGame& g, int s408, int s40a) {
    Poke(g, 0x5532, (uint16_t)S16(S16(s40a + 1000 - s408) / 2 + 125 - 500), 2);
    Poke(g, 0x5530, (uint16_t)S16(S16(s408 + 1000 + s40a + 1) / 2 - 126 - 500), 2);
    Poke(g, 0x5534, (uint16_t)S16(S16(s408 + 250 + s40a) % 2), 2);
}
// seg5:05a7 nach 0697: gedrehte Lage je Blickrichtung DS:007C
void RotatedView(save::SaveGame& g, int s408, int s40a) {
    const int w = GetObj16(g, 5, 0x2b7f, 0), hgt = GetObj16(g, 5, 0x2bca, 0);   // +0x1BC, +0x1C2
    int c0 = 0, c6 = 0;
    switch (Peek(g, 0x7c, 1)) {
    case 0: c0 = s40a; c6 = s408; break;
    case 1: c0 = w - s408; c6 = s40a; break;
    case 2: c0 = w - s40a; c6 = hgt - s408; break;
    case 3: c0 = s408; c6 = hgt - s40a; break;
    default: return;
    }
    PutObj(g, 5, 0x2bb1, 0, (uint16_t)S16(c0), 2);
    PutObj(g, 5, 0x2bfc, 0, (uint16_t)S16(c6), 2);
}
// seg5:2501 (Zustand 0x5DC, vor einem Szenario wie im Standardspiel): Schalter +0x1CC..+0x1D1 = 0,
// Bildschirmlage (240, 237), daraus seg5:0697 die Kartenlage (113, 123, 1)
void InitMainView(save::SaveGame& g) {
    static const uint16_t kFlags[6] = { 0x2c2e, 0x2c47, 0x2c60, 0x2c79, 0x2c92, 0x2cab };
    for (uint16_t c : kFlags) PutObj(g, 5, c, 0, 0, 1);
    SetScreenView(g, 0xf0, 0xed);
    ViewFromScreen(g, 0xf0, 0xed);
    RotatedView(g, 0xf0, 0xed);   // Original: spaeter beim Anzeigen (seg5:05a7), Werte wie im Vergleich
}

// seg2:55ee (aus seg2:57dc in seg7:36e5): ABRECHNE.DAT, 38 Viererzeilen nach je einer Textzeile in die
// Felder DS:4C6E/4C72/4C76/4C7A, dann MinMiete DS:4A8A, MaxMiete DS:4A8E, Differenz DS:4A92, je zehn Werte
// MinPreis DS:4A96 und MaxPreis DS:4AC2 (das elfte Langwort bleibt). seg2:581b: DS:4A88 = DS:4A84 = AX nach
// dem Aufruf (im Vergleich 0).
void LoadAbrechne(save::SaveGame& g) {
    Text t; t.d = data::ReadFile("DATA\\ABRECHNE.DAT");
    save::Bytes* col[4] = { &g.Ptr(0x4c6e), &g.Ptr(0x4c72), &g.Ptr(0x4c76), &g.Ptr(0x4c7a) };
    for (int k = 0; k <= 0x25; k++) {
        t.ReadLn();                                          // Textzeile (beim ersten Mal Rest der Ueberschrift)
        for (int c = 0; c < 4; c++) PutB(*col[c], (size_t)k * 4, (uint32_t)t.ReadInt(), 4);
        t.ReadLn();
    }
    t.ReadLn(); const int32_t mn = (int32_t)t.ReadInt(); t.ReadLn();
    t.ReadLn(); const int32_t mx = (int32_t)t.ReadInt(); t.ReadLn();
    Poke(g, 0x4a8a, (uint32_t)mn, 4); Poke(g, 0x4a8e, (uint32_t)mx, 4); Poke(g, 0x4a92, (uint32_t)(mx - mn), 4);
    t.ReadLn();
    for (int k = 0; k <= 9; k++) Poke(g, (uint16_t)(0x4a96 + 4 * k), (uint32_t)t.ReadInt(), 4);
    t.ReadLn(); t.ReadLn();
    for (int k = 0; k <= 9; k++) Poke(g, (uint16_t)(0x4ac2 + 4 * k), (uint32_t)t.ReadInt(), 4);
    Poke(g, 0x4a84, 0, 4);
    Poke(g, 0x4a88, 0, 2);
}

// seg22:37da (aus seg22:388b): Regeln der Gebaeudeklassen der Computerspieler aus DATA\COMPBAU.DAT nach DS:70EE -
// 13 Zeilen zu 7 Zahlen, negative Werte werden 0xFF (= beliebig)
void LoadCompbau(save::SaveGame& g) {
    Text t; t.d = data::ReadFile("DATA\\COMPBAU.DAT");
    save::Bytes& R = g.Ptr(0x70ee);
    for (int k = 0; k <= 12; k++)
        for (int c = 0; c <= 6; c++) {
            const long v = t.ReadInt();
            PutB(R, (size_t)(k * 7 + c), v < 0 ? 0xff : (uint32_t)v, 1);
        }
}

// seg22:388b, Schleife ab 39ed: je Bauart t = 0..10 die Gebaeude b (0..0x7E), die seg22:03a6(b, t) erfuellt und
// HAUSDATA Spalte 6 = 0 haben; Tabelle DS:70EA [t*41]: Anzahl, dann die Nummern. Regeln je t in DS:70EE (7 Bytes).
void AiBuildTable(save::SaveGame& g, const data::HouseTables& hs) {
    const save::Bytes& R = g.Ptr(0x70ee);
    save::Bytes& T = g.Ptr(0x70ea);
    std::fill(T.begin(), T.end(), (uint8_t)0);                // GetMem in seg22:388b, frisch 0
    auto info = [&](int b, int col) { return b < (int)hs.info.size() && col < (int)hs.info[(size_t)b].size() ? hs.info[(size_t)b][(size_t)col] : 0; };
    auto r = [&](int t, int k) -> int { return (size_t)(t * 7 + k) < R.size() ? R[(size_t)(t * 7 + k)] : 0xff; };
    for (int t = 0; t <= 10; t++) {
        int n = 0;
        for (int b = 0; b <= 0x7e; b++) {
            bool ok = true;                                   // seg22:03a6
            if (r(t, 0) != 0xff && r(t, 0) != info(b, 4)) ok = false;
            if (ok && r(t, 1) != 0xff && r(t, 1) != info(b, 5) && r(t, 2) != 0xff && r(t, 2) != info(b, 5)) ok = false;
            if (ok) {
                ok = false;
                for (int k = 3; k <= 6 && !ok; k++) if (r(t, k) == 0xff || r(t, k) == b) ok = true;
            }
            if (ok && info(b, 6) == 0) { n++; PutB(T, (size_t)(t * 41 + n), (uint32_t)b, 1); }
        }
        PutB(T, (size_t)(t * 41), (uint32_t)n, 1);
    }
}

// seg18:80a7 (aus seg18:868c): ANIMDAT3.DAT in DS:6FE2 (16 Schienen zu 0xBA Bytes): je Schiene k
// DS:3620[k]+1 Zeilen mit drei Worten in Spalten zu 5 Zeichen (Copy/StrToInt/Delete), Satz 6 Bytes.
void LoadAnimdat3(save::SaveGame& g) {
    static const int kCount[16] = { 7, 15, 7, 15, 7, 15, 7, 15, 7, 14, 7, 7, 14, 7, 14, 14 };   // DS:3620 + 4k
    std::vector<uint8_t> d = data::ReadFile("DATA\\ANIMDAT3.DAT");
    save::Bytes& t = g.Ptr(0x6fe2);
    std::fill(t.begin(), t.end(), (uint8_t)0);               // GetMem in seg18:868c, frisch 0
    size_t p = 0;
    for (int k = 0; k <= 15; k++)
        for (int m = 0; m <= kCount[k]; m++) {
            std::string line;
            while (p < d.size() && d[p] != '\r' && d[p] != '\n') line += (char)d[p++];
            if (p < d.size() && d[p] == '\r') p++;
            if (p < d.size() && d[p] == '\n') p++;
            for (int c = 0; c < 3; c++) {
                const std::string f = line.substr(0, std::min<size_t>(5, line.size()));
                line.erase(0, std::min<size_t>(5, line.size()));
                PutB(t, (size_t)k * 0xba + (size_t)m * 6 + 2 * (size_t)c, (uint32_t)std::strtol(f.c_str(), nullptr, 10), 2);
            }
        }
}

// seg10:1ffd (seg7:36e5): Meldungsspeicher DS:663A (26 Saetze zu 0x11C Bytes, frischer GetMem): je Satz
// Langwort +0 = -1 (frei), +4..+0x13 = 0, +0x14 = 'kein Datum'; DS:667C = 1, 6663 = 1, 6662 = 0, 6664 = 0,
// 6638 = 0. DS:664A/664C (Fensterlage aus der Bildschirmgroesse) bleiben der Oberflaeche.
void InitMessages(save::SaveGame& g) {
    save::Bytes& m = g.Ptr(0x663a);
    std::fill(m.begin(), m.end(), (uint8_t)0);
    static const char kText[] = "kein Datum";
    for (int k = 0; k <= 0x19; k++) {
        const size_t o = (size_t)k * 0x11c;
        if (o + 0x14 + sizeof kText > m.size()) break;
        PutB(m, o, 0xffffffffu, 4);
        m[o + 0x14] = (uint8_t)(sizeof kText - 1);
        for (size_t i = 0; i + 1 < sizeof kText; i++) m[o + 0x15 + i] = (uint8_t)kText[i];
    }
    Poke(g, 0x667c, 1, 1); Poke(g, 0x6663, 1, 1); Poke(g, 0x6662, 0, 1); Poke(g, 0x6664, 0, 2); Poke(g, 0x6638, 0, 2);
}

// seg3:2820 -> seg5:074d (Bildschirmlage aus DS:5530/5532) / 05a7 -> 0697 (DS:133E = 0): Blickposition
// zurueckrechnen. Verschiebt DS:5530 um -1 und setzt DS:5534.
void NormalizeView(save::SaveGame& g) {
    const int a = (int16_t)Peek(g, 0x5530, 2), b = (int16_t)Peek(g, 0x5532, 2);
    const int s408 = S16(a + 250 - b), s40a = S16(a + b);
    SetScreenView(g, s408, s40a);
    ViewFromScreen(g, s408, s40a);
    RotatedView(g, s408, s40a);
}

// Szenario k (Zustand 0x5DC in seg1, ab seg1:359e). Davor ist die Standardkette gelaufen, aber ohne Insel.
void Scenario(save::MapFile& map, const NewIslandSettings& s, Random& rng) {
    static const char* const kFile[6] = { "Geld.his", "Urlauber.his", "Koenig.his", "Luxus.his", "Surfer.his", "Oeko.his" };  // cs:23c7..
    static const int kComputers[6] = { 1, 3, 7, 2, 3, 0 };                                                              // seg1:379c..
    // Extended version, scenarios 8..13 (1997 EXE seg3:16bf, tables cs:0x4B0 / cs:0x55D): UPGRADE\<name>.his,
    // computers DS:1478, events UPGRADE\ereign7..12.dat
    static const char* const kExtFile[6] = { "Weltwund.his", "Camper.his", "BBonly.his", "PRWunder.his", "Hurryup.his", "Challeng.his" };
    static const int kExtComputers[6] = { 4, 3, 7, 4, 0, 5 };
    const int k = s.scenario;
    const bool ext = k >= 8;
    // Zustand 0x3E8 (seg1:2f89): Name -> DS:6356, Farben DS:0074 -> DS:634E, Schwierigkeitsgrad -> DS:1330
    uint8_t colors[8];
    for (int k = 0; k < 8; k++) colors[k] = (uint8_t)Peek(map.game, (uint16_t)(0x74 + k), 1);
    if (ext) save::LoadMap(std::string("UPGRADE\\") + kExtFile[k - 8], map);   // 1997: DS:5404 + name
    else save::LoadMap(std::string("SZENARIO\\") + kFile[s.scenario - 1], map);   // seg10:2a19(DS:514E + Name)
    save::SaveGame& g = map.game;
    PutName(g, 0x0a02, s.name);                                // seg1:367a: DS:6356 -> DS:0A02 (DS:0102 bleibt aus der Datei)
    for (int k = 0; k < 8; k++) Poke(g, (uint16_t)(0x74 + k), colors[k], 1);   // Move(DS:634E, DS:0074, 8)
    Poke(g, 0x8c, (uint32_t)s.difficulty, 2);                  // DS:008C := DS:1330
    int32_t debt = (int32_t)Peek(g, 0x64ce, 4);
    if (s.difficulty == 0 || s.difficulty == 1 || s.difficulty == 2) {
        if (s.difficulty == 0) debt = debt * 2;
        else if (s.difficulty == 2) debt = debt / 2;
        Poke(g, 0x64ce, (uint32_t)debt, 4);
        Poke(g, 0x64d6, (uint32_t)(debt / 2), 4);
        Poke(g, 0x65, s.difficulty == 0 ? 0 : 1, 1);
        Poke(g, 0x133c, s.difficulty == 0 ? 1 : 0, 1);
        g.penalty = s.difficulty == 0;
    }
    Poke(g, 0x64d2, 6, 4);
    const int32_t money = (int32_t)Peek(g, 0x64d6, 4);
    Poke(g, 0x6f30, (uint32_t)money, 4);
    SetAccount(g, 1, money);                                   // seg16:0466(1, DS:64D6)
    const int computers = ext ? kExtComputers[k - 8] : kComputers[k - 1];
    Poke(g, 0x1478, (uint32_t)computers, 1);
    if (ext) LoadEvents(g, "UPGRADE\\ereign" + std::to_string(k - 1) + ".dat");   // 1997: seg6:06f4(DS:5404 + ...)
    else LoadEvents(g, "DATA\\ereign" + std::to_string(k) + ".dat");   // seg3:36f8(DS:4DE2 + 'ereignk.dat')
    // seg1:21a0 (Szenarien 1, 4, 6) nimmt Gebaeude aus dem Baumenue: Oberflaeche, siehe ScenarioMenuRemovals
    if (k == 6 && data::Extended()) {
        // 1997 EXE seg3:1a79: scenario 6 also clears DS:0072, byte +0 of the player table DS:6F24 (1997: DS:7750)
        // and DS:1334
        Poke(g, 0x72, 0, 1);
        PutB(g.Ptr(0x6f24), 0, 0, 1);
        Poke(g, 0x1334, 0, 1);
    }
    if (k == 10) {                                             // 1997 seg23:0002: AI build table DS:70EA, class 10 count = 7
        save::Bytes& t = g.Ptr(0x70ea);
        if (t.size() > 0x19a) t[0x19a] = 7;
    }
    const int n = computers + 1;
    Poke(g, 0x1479, (uint32_t)n, 1);
    save::Bytes& pt = g.Ptr(0x6f24);
    for (int p = 1; p <= 8; p++) PutB(pt, (size_t)(p + 0x7f), p <= n ? 0 : 1, 1);
    // seg15:2653(DS:6F04): Langwoerter +0x49 + 4i fuer i = 0x52..0x6B, das ist Byte 0..0x67 des Feldes Objekt+0x191
    const int f = save::SaveGame::FindFieldByCode(15, 0x3c28);
    if (f >= 0) { save::Bytes& b = g.fields[(size_t)f]; for (size_t i = 0; i < 0x68 && i < b.size(); i++) b[i] = 0; }
    Poke(g, 0x66, 1, 1);
    Poke(g, 0x5b, 1, 1);
    // KI-Bloecke: eine Datei mit anderer Spielerzahl liefert weniger oder mehr Bloecke; neue sind 0
    g.aiBlocks.resize((size_t)std::max(n - 1, 0), save::Bytes(save::SaveGame::AI_BLOCK_BYTES, 0));
    if (k != 9 && k != 10 && k != 12) ScenarioComputers(map, rng);   // seg22:0002 (1997 table cs:0x577: not for 9, 10, 12)
    NormalizeView(g);                                          // seg3:2820 (Rest: Fenster und Anzeige)
}

}

std::vector<int> ScenarioMenuRemovals(int scenario) {
    // 1997 EXE: the same list (seg3:0201) also for 8, 12, 13; scenario 11 only 0x6F, 0x71, 0x79 (seg3:01d5).
    // Scenario 12 also sets the scroll position of category 14 to 0 (seg4:015f), already 0 after a new game here.
    if (scenario == 1 || scenario == 4 || scenario == 6 || scenario == 8 || scenario == 12 || scenario == 13)   // seg1:21a0 -> seg4:26b9(b, DS:6516)
        return { 0x6f, 0x71, 0x79, 0x7e, 0x25, 0x3c, 0x1e, 0x1d, 0x7d, 0x23, 0x6c, 0x6e };
    if (scenario == 11) return { 0x6f, 0x71, 0x79 };
    return {};
}

bool NewIsland(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h,
               const NewIslandSettings& s, Random& rng) {
    const bool extScenario = s.scenario >= 8 && s.scenario <= 13 && data::Extended();   // 1997 scenarios 8..13
    if ((s.scenario < 0 || s.scenario > 6) && !extScenario) return false;
    try {
        save::LoadMap("MAPS\\tutorial.map", map);            // Geruest: alle Felder, die hier nicht gesetzt werden
        save::SaveGame& g = map.game;
        LoadModatyp(g);                                       // seg7:38a3 -> seg3:064a -> seg3:000e
        {
            // seg3:064a -> seg3:0414: Namen der Computerspieler. Im Original laeuft das beim Programmstart bzw. bei
            // "Neues Spiel" gleich nach Randomize, also vor dem Startdialog und mit einem Zufallswert, den der
            // Vergleich nicht kennt. Der Port zieht die zwei Zahlen aus einem eigenen Generator, abgeleitet vom
            // RandSeed beim Druck auf "Start", damit die Zahlenfolge des Inselgenerators unveraendert bleibt.
            Random names; names.seed = rng.seed ^ 0x4e414d45u;
            LoadPlayerNames(g, names);
        }
        // seg7:2bdc: Blickposition und Rautentabelle DS:5536 [0..10, 0..60]. Im Standardspiel rueckt danach
        // nichts mehr den Blick (DS:5534 ist beim Programmstart 0, BSS).
        Poke(g, 0x5530, 20, 2); Poke(g, 0x5532, 20, 2); Poke(g, 0x5534, 0, 2);
        Poke(g, 0x604c, 20, 2); Poke(g, 0x604e, 20, 2);
        for (int m = 0; m <= 60; m++)
            for (int k = 0; k <= 10; k++) {
                Poke(g, (uint16_t)(0x5536 + k * 0xf4 + m * 4), (uint32_t)(uint16_t)((m + 1) / 2 + k), 2);
                Poke(g, (uint16_t)(0x5538 + k * 0xf4 + m * 4), (uint32_t)(uint16_t)(m / 2 - k), 2);
            }
        Defaults(g);                                          // seg10:2a05 -> seg1:1ea0
        // Startdialog
        Poke(g, 0x8a, (uint32_t)s.islandForm, 2); Poke(g, 0x8e, (uint32_t)s.relief, 2); Poke(g, 0x90, (uint32_t)s.land, 2);
        Poke(g, 0x92, (uint32_t)s.rivers, 2); Poke(g, 0x8c, (uint32_t)s.difficulty, 2);
        Poke(g, 0x6e, (uint32_t)s.scenario, 1);
        Poke(g, 0x1478, (uint32_t)s.computers, 1); Poke(g, 0x1479, (uint32_t)(s.computers + 1), 1);
        if (s.color >= 2 && s.color <= 8) {                  // seg12:0db1: Farbe mit dem Spieler tauschen, der sie hat
            Poke(g, (uint16_t)(0x73 + s.color), Peek(g, 0x74, 1), 1);
            Poke(g, 0x74, (uint32_t)s.color, 1);
        }
        PutName(g, 0x0102, s.name);
        PutName(g, 0x0a02, s.name);

        Gen gen(map, gd, h, rng);
        LoadMaperste(gen);                                    // seg23:5788 -> 56ce
        gen.relief = std::max(0, std::min(4, s.relief));
        gen.land = std::max(0, std::min(4, s.land));
        if (s.scenario == 0) gen.Run(s.islandForm, (uint16_t)s.rivers);   // seg23:52d4
        else gen.Clear();                                     // Szenario (Form +0x191): seg23:52d4 nur 3030

        // seg7:36e5, nachgebaute Teile in der Reihenfolge des Originals. Laeuft auch vor einem Szenario; die
        // Zufallszahlen in seg22:3558 zaehlen dann mit der Computerzahl des Reglers.
        Poke(g, 0x6056, 0x16, 2);
        g.raw4 = { 1, 1, 0xcc, 0x07 };                        // seg7:000d -> DS:65D6: Datum 1.1.1996 (Tag, Monat, Jahr)
        ResetSprites(g);                                      // seg18:868c
        InitComputers(g, rng);                                // seg22:388b -> 3558
        InitPlayers(map, rng);                                // seg16:3271
        g.penalty = (int16_t)Peek(g, 0x8c, 2) == 0;           // DS:133C wie in seg16:3271 (Laufzeitfeld im Port)
        // seg3:3ab4: Ereignistabelle neu (GetMem, das 13. Langwort +0x30 bleibt frischer Heap-Inhalt, hier 0)
        { save::Bytes& ev = g.Ptr(0x6536); std::fill(ev.begin(), ev.end(), (uint8_t)0); }
        Poke(g, 0x653a, 0, 4);
        LoadEvents(g, "DATA\\ereignis.dat");
        // Weitere Teile von seg7:36e5 (ohne Zufallszahlen):
        LoadAbrechne(g);                                      // seg2:57dc -> 55ee, seg2:581b
        LoadCompbau(g);                                       // seg22:388b -> seg22:37da
        AiBuildTable(g, h);                                   // seg22:388b (Tabelle DS:70EA)
        InitMessages(g);                                      // seg10:1ffd
        { save::Bytes& m = g.Ptr(0x705a); std::fill(m.begin(), m.end(), (uint8_t)0); }   // seg21:0f6c: FillChar 0
        { save::Bytes& m = g.Ptr(0x705e); std::fill(m.begin(), m.end(), (uint8_t)0); }
        if (save::Bytes* m = ObjField(g, 21, 0x23f5)) std::fill(m->begin(), m->end(), (uint8_t)0);   // seg21:23c9: Stackpuffer
        LoadAnimdat3(g);                                      // seg18:868c -> 80a7
        for (int k = 0; k < 384; k += 2) Poke(g, (uint16_t)(0x4aee + k), 0, 2);           // BSS, beim Programmstart 0
        for (int k = 0; k < 256; k += 2) Poke(g, (uint16_t)(0x70f2 + k), 0, 2);           // BSS, beim Programmstart 0
        Poke(g, 0x1334, 0, 1);                                // seg3:0f96 bzw. Datensegment
        // seg21:2f5e (seg7:38a3): Lautstaerke = waveOutGetVolume / 655; im Vergleich 100 (volle Lautstaerke)
        Poke(g, 0x6330, 100, 4); Poke(g, 0x6334, 100, 4); Poke(g, 0x6338, 100, 4);
        // seg15:2e6c (DS:6F04): +0x188 = 0, Langwoerter +0x191..+0x1F8 = 0, +0x1F9 = Geld Spieler 1 (seg16:0191),
        // +0x1FD = -Konto (seg16:057a), +0x201 = Geld - Konto; +0x20E (seg15:2b3a beim Anzeigen) frisches Objekt 0
        {
            const int32_t money = (int32_t)Peek(g, 0x6f30, 4), acct = (int32_t)Peek(g, 0x6f50, 4);
            PutObj(g, 15, 0x3c0f, 0, 0, 1);
            if (save::Bytes* b = ObjField(g, 15, 0x3c28)) {
                for (size_t i = 0; i < 0x68 && i < b->size(); i++) (*b)[i] = 0;
                PutB(*b, 0x68, (uint32_t)money, 4); PutB(*b, 0x6c, (uint32_t)-acct, 4); PutB(*b, 0x70, (uint32_t)(money - acct), 4);
            }
            PutObj(g, 15, 0x3c8c, 0, 0, 1);
        }
        InitMainView(g);                                      // Zustand 0x5DC: seg5:2501(DS:6532)
        if (s.scenario != 0) Scenario(map, s, rng);
        map.Bind();
        return true;
    } catch (const data::Error&) {
        return false;
    } catch (const std::out_of_range&) {
        return false;
    }
}

}
