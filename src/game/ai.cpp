#include "ai.h"
#include "actions.h"
#include "build.h"
#include "demolish.h"
#include "road.h"
#include "sim.h"
#include "sprites.h"
#include "terrain.h"
#include "../data/files.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace game {

namespace {

using save::MAPN;

enum : uint16_t {
    DS_HEIGHT = 0x5500, DS_GROUND = 0x5504, DS_OBJECT = 0x5508, DS_SHAPE = 0x550c, DS_OWNER = 0x5514, DS_LAGE = 0x5524,
    DS_MAX_HEIGHT = 0x00a2,     // Byte: Startwert der Mindesthoehe in seg22:173b
    DS_COMPUTERS = 0x1478,      // Byte: Zahl der Computerspieler
    DS_PLAYERS = 0x1479,        // Byte: Zahl der Spieler
    DS_DRAGGING = 0x634c,       // Byte: der Mensch zieht gerade eine Strasse (seg17:3195)
    DS_EVENTS = 0x6536,         // Zeiger: Ereignistabelle
    DS_OFFER_TEXT = 0x656e,     // Word: Text des laufenden Angebots
    DS_LOAN_STEP = 0x64ca,      // Longint: Kreditschritt
    DS_LOAN_LIMIT = 0x64ce,     // Longint: Kreditgrenze
    DS_PLAYER_VALUES = 0x6f24,  // Zeiger: +0x7F + p = pleite
    DS_REFUSED = 0x6f28,        // DS:6F27 + p: Kredit verweigert
    DS_CREDIT = 0x6f50,         // DS:6F4C + 4p (seg16:057a)
    DS_WAIT = 0x7062,           // Word DS:7060 + 2p: Wartezaehler (Oberzustand 4)
    DS_SELL_TICK = 0x7072,      // Word DS:7070 + 2p: Zaehler im Oberzustand 5
    DS_LEVEL_STATE = 0x7082,    // Word DS:7080 + 2p: Zustand des Einebnens (173b)
    DS_LEVEL_HEIGHT = 0x7092,   // Byte DS:7091 + p: Zielhoehe des Bauplatzes
    DS_LEVEL_OWNER = 0x709a,    // Byte DS:7099 + p: fremder Besitzer auf dem Bauplatz
    P_POINT = 0x70a2,           // Zeiger, 4 Bytes je Spieler (Index p - 2): Spielerpunkt x, y
    P_SPOT = 0x70a6,            // Zeiger: gefundener Punkt an einer Strasse (13f6)
    P_ROAD_POINT = 0x70aa,      // Zeiger: Strassenpunkt (1ded)
    P_ROAD_DIR = 0x70ae,        // Zeiger, 1 Byte je Spieler: Richtung am Strassenpunkt
    DS_TURN = 0x70c2,           // Longint: Zaehler der Aufrufe von 302e
    P_PLAN = 0x70c6,            // Zeiger, 1 Byte je Spieler: Planungszustand
    P_STATE = 0x70ca,           // Oberzustand
    P_CLASS = 0x70ce,           // gewaehlte Gebaeudeklasse (0..10)
    P_FIRST = 0x70d2,           // != 0: erstes Gebaeude auf einer neuen Insel (ohne Strassenanschluss)
    P_NEWROAD = 0x70d6,         // != 0: Strassenpunkte aus der Liste um das erste Gebaeude (DS:70E2)
    P_BUILDING = 0x70da,        // gewaehltes Gebaeude
    P_COUNTERS = 0x70de,        // 12 Bytes je Spieler
    P_TABLE = 0x70ea,           // 11 x 41 Bytes: Gebaeude je Klasse (Anzahl, Nummern)
    P_RULES = 0x70ee,           // 13 x 7 Bytes: Regeln je Klasse (seg22:03a6)
    P_CAPACITY = 0x6512,        // Zeiger, 13 Longints je Spieler: Kapazitaet im Bau je Klasse
    DS_STATUS = 0x70f2          // Pascal-String, 256 Bytes
};
enum { LIST_ISLANDS = 0, LIST_LODGING = 1, LIST_BUSINESS = 2, LIST_SITES = 3 };
enum { LIST_NEAR = 0, LIST_ROADS = 768 };   // KI-Block: Satz DS:70E2 (Bytes 0..767) und DS:70E6 (768..1535)

int S16(const save::Bytes& b, size_t o) { return o + 1 < b.size() ? (int16_t)(b[o] | b[o + 1] << 8) : 0; }
void W16(save::Bytes& b, size_t o, int v) { if (o + 1 < b.size()) { b[o] = (uint8_t)v; b[o + 1] = (uint8_t)(v >> 8); } }
int32_t L32(const save::Bytes& b, size_t o) {
    return o + 3 < b.size() ? (int32_t)(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24) : 0;
}
void P32(save::Bytes& b, size_t o, int32_t v) {
    if (o + 3 < b.size()) for (int k = 0; k < 4; k++) b[o + (size_t)k] = (uint8_t)((uint32_t)v >> (8 * k));
}
int32_t Mul32(int32_t a, int32_t b) { return (int32_t)((int64_t)a * b); }                          // seg34:14a4
int32_t Div32(int32_t a, int32_t b) { return b == 0 || (a == INT32_MIN && b == -1) ? 0 : a / b; }  // seg34:14e1
bool InMap0(int x, int y) { return x >= 0 && x <= 250 && y >= 0 && y <= 250; }                     // seg7:1f93 / 1fc2
bool FreeObject(int o) { return o == 0x0c || o == 0x24 || o == 0xff; }                            // Menge DS:1358
bool PlainShape(int s) { return s <= 3 || s == 0x10; }                                            // Menge DS:13D8
bool IsRoad(int g) { return g >= 0x0a && g <= 0x3a; }

struct Pt { int x = 0, y = 0; };

struct Ai {
    save::MapFile& map; const data::GameData& gd; const data::HouseTables& h; Random& rng;
    save::SaveGame& g;
    Ai(save::MapFile& m, const data::GameData& d, const data::HouseTables& t, Random& r) : map(m), gd(d), h(t), rng(r), g(m.game) {}

    // ---- Daten
    static size_t C(int x, int y) { return (size_t)x * MAPN + (size_t)y; }
    int Height(int x, int y) const { return g.Ptr(DS_HEIGHT)[C(x, y)]; }
    int Ground(int x, int y) const { return g.Ptr(DS_GROUND)[C(x, y)]; }
    int Object(int x, int y) const { return g.Ptr(DS_OBJECT)[C(x, y)]; }
    int Shape(int x, int y) const { return g.Ptr(DS_SHAPE)[C(x, y)]; }
    int Owner(int x, int y) const { return g.Ptr(DS_OWNER)[C(x, y)]; }
    uint8_t& B(uint16_t ptr, int p) { return g.Ptr(ptr)[(size_t)(p - 2)]; }
    uint8_t& Cnt(int p, int k) { return g.Ptr(P_COUNTERS)[(size_t)(12 * (p - 2) + k)]; }
    Pt Point(uint16_t ptr, int p) { const save::Bytes& b = g.Ptr(ptr); return { S16(b, (size_t)(4 * p - 8)), S16(b, (size_t)(4 * p - 6)) }; }
    void SetPoint(uint16_t ptr, int p, Pt v) { save::Bytes& b = g.Ptr(ptr); W16(b, (size_t)(4 * p - 8), v.x); W16(b, (size_t)(4 * p - 6), v.y); }
    int Word(uint16_t ds, int p) { return (uint16_t)S16(g.Ds(ds), (size_t)(2 * p - 2)); }
    void SetWord(uint16_t ds, int p, int v) { W16(g.Ds(ds), (size_t)(2 * p - 2), v); }
    bool Bankrupt(int p) { const save::Bytes& v = g.Ptr(DS_PLAYER_VALUES); return (size_t)(0x7f + p) < v.size() && v[(size_t)(0x7f + p)] != 0; }
    int32_t Credit(int p) { return L32(g.Ds(DS_CREDIT), (size_t)(4 * (p - 1))); }                  // seg16:057a
    bool Refused(int p) { return g.Ds(DS_REFUSED)[(size_t)(p - 1)] != 0; }
    int SizeX(int b) const { return (size_t)b < gd.hausNr.size() ? (int16_t)gd.hausNr[(size_t)b][3] : 0; }   // DS:54F2 + 6
    int SizeY(int b) const { return (size_t)b < gd.hausNr.size() ? (int16_t)gd.hausNr[(size_t)b][4] : 0; }   // + 8
    int Cells(int b) const { return (size_t)b < gd.hausNr.size() ? (int16_t)gd.hausNr[(size_t)b][5] : 0; }   // + 0x0A
    int Info(int b, int col) const {                                                                // DS:7372 + 2 * col
        return (size_t)b < h.info.size() && (size_t)col < h.info[(size_t)b].size() ? (int16_t)h.info[(size_t)b][(size_t)col] : 0;
    }
    save::Bytes* Island(int id) {                                                                   // seg14:2591
        for (save::Bytes& r : g.lists[LIST_ISLANDS]) if (r.size() >= 868 && (r[0] | r[1] << 8) == id) return &r;
        return nullptr;
    }
    // seg34:15e7: Statustext nach DS:70F2 (nur Laenge und Zeichen, der Rest des Feldes bleibt stehen)
    void Text(const char* s) {
        save::Bytes& t = g.Ds(DS_STATUS);
        const size_t n = std::min(std::strlen(s), t.size() - 1);
        t[0] = (uint8_t)n;
        std::memcpy(&t[1], s, n);
    }
    // seg7:1fdb / 208d: groesste bzw. kleinste der vier Eckhoehen, 0 ausserhalb 1..249
    int HeightMax(int i, int j) const {
        if (i <= 0 || i >= 250 || j <= 0 || j >= 250) return 0;
        return std::max(std::max(Height(i, j), Height(i - 1, j)), std::max(Height(i, j - 1), Height(i - 1, j - 1)));
    }
    int HeightMin(int i, int j) const {
        if (i <= 0 || i >= 250 || j <= 0 || j >= 250) return 0;
        return std::min(std::min(Height(i, j), Height(i - 1, j)), std::min(Height(i, j - 1), Height(i - 1, j - 1)));
    }
    int LageAt(int x, int y) const {                                                                // seg7:180d
        return InMap0(x, y) ? g.Ptr(DS_LAGE)[(size_t)(x / 2) * 126 + (size_t)(y / 2)] : 0;
    }

    // ---- Listen (seg7:0af2..0e15): Satz aus drei 256-Byte-Listen (Richtung, x, y), Laenge im ersten Byte
    uint8_t* List(int p, int rec, int k) { return &g.aiBlocks[(size_t)(p - 2)][(size_t)(rec + 256 * k)]; }
    bool HasLists(int p) const { return p >= 2 && (size_t)(p - 2) < g.aiBlocks.size() && g.aiBlocks[(size_t)(p - 2)].size() >= 1536; }
    static int Append(uint8_t* l, int v) { if (l[0] >= 0xfe) return 0xff; l[0]++; l[l[0]] = (uint8_t)v; return l[0]; }   // 0af2
    static int Take(uint8_t* l, int k) {                                                                              // 0b76
        if (l[0] < k || k <= 0) return 0xff;
        const int v = l[k];
        for (int i = k; i <= l[0] - 1; i++) l[i] = l[i + 1];
        l[0]--;
        return v;
    }
    void ListAdd(int p, int rec, int y, int x, int dir) {                                           // seg7:0caf
        if (!InMap0(x, y) || !HasLists(p)) return;
        const int idx = Append(List(p, rec, 0), dir);
        if (idx != 0xff && Append(List(p, rec, 1), x) == idx) Append(List(p, rec, 2), y);
    }
    int ListCount(int p, int rec) {                                                                 // seg7:0dcb
        if (!HasLists(p)) return 0;
        const int n = List(p, rec, 0)[0];
        return List(p, rec, 1)[0] == n && List(p, rec, 2)[0] == n ? n : 0xff;
    }
    void ListClear(int p, int rec) { if (HasLists(p)) for (int k = 0; k < 3; k++) List(p, rec, k)[0] = 0; }   // seg7:0e15

    // ---- seg22:0582: Punkt um dist in Richtung dir verschieben (0 y+, 1 x+, 2 y-, 3 x-)
    static bool Move(Pt& pt, int dist, int dir) {
        switch (dir) {
        case 0: if (250 - dist >= pt.y) { pt.y += dist; return true; } return false;
        case 1: if (250 - dist >= pt.x) { pt.x += dist; return true; } return false;
        case 2: if (dist <= pt.y) { pt.y -= dist; return true; } return false;
        case 3: if (dist <= pt.x) { pt.x -= dist; return true; } return false;
        default: return false;
        }
    }
    // ---- seg22:064b: Zelle fuer ein neues Strassenstueck: 0 frei, 5 Hang, sonst belegt
    int CellClass(int x, int y) const {
        if (!InMap0(x, y)) return 6;
        if (!FreeObject(Object(x, y))) return 3;
        const int gr = Ground(x, y);
        if (gr == 2) return 1;
        if (IsRoad(gr)) return 4;
        if (gr > 0x3a && gr <= 0x5e && !(gr >= 0x3b && gr <= 0x3e)) return 2;      // Menge DS:13F8 = Fluesse
        if (!PlainShape(Shape(x, y))) return 5;
        return 0;
    }

    // ---- seg22:078a: Gebaeude der Klasse waehlen (eine Zufallszahl)
    bool ChooseBuilding(int p) {
        const int cls = B(P_CLASS, p);
        if (cls > 10) return false;
        const save::Bytes& T = g.Ptr(P_TABLE);
        const int r = rng.Int(T[(size_t)(cls * 41)]) + 1;
        const size_t at = (size_t)(cls * 41 + r);
        B(P_BUILDING, p) = at < T.size() ? T[at] : 0;
        return true;
    }
    // ---- seg22:0987 / 0927: Gebaeudeklasse nach dem Bedarf der Insel des Spielerpunkts
    bool ChooseClass(int p) {
        const Pt pt = Point(P_POINT, p);
        const int isl = IslandAt(map, pt.x, pt.y);
        if (isl == 0) return false;
        if (B(P_FIRST, p) != 0) { B(P_CLASS, p) = 0; return true; }
        const save::Bytes* I = Island(isl);
        if (!I) return true;                                          // das Original setzt den Datensatz voraus
        const save::Bytes& cap = g.Ptr(P_CAPACITY);
        auto attempt = [&](int32_t have, int32_t limit, int cls) {    // seg22:0927
            const int32_t building = L32(cap, (size_t)(p * 0x34 - 0x68 + 4 * cls));
            if ((int32_t)((uint32_t)building + (uint32_t)have) <= limit) { B(P_CLASS, p) = (uint8_t)cls; return true; }
            return false;
        };
        const int32_t beds = L32(*I, 0x22);
        auto share = [&]() { return Div32(Mul32(beds, 3), 5); };
        auto with = [&](int range, size_t ofs) { return (int32_t)((uint32_t)rng.Int((uint16_t)range) + (uint32_t)L32(*I, ofs)); };
        if (attempt(L32(*I, 0xde), beds, 0)) return true;
        if (attempt(with(50, 0xe2), share(), 1)) return true;
        if (attempt(with(50, 0xe6), share(), 2)) return true;
        if (attempt(with(50, 0xea), share(), 3)) return true;
        if (attempt((uint16_t)(rng.Int(20) + (*I)[3]), 0x33, 4)) return true;
        if (attempt(with(40, 0xda), share(), 4)) return true;
        if (attempt(with(40, 0xd6), share(), 5)) return true;
        if (attempt(with(40, 0x7a), share(), 6)) return true;
        if (attempt(with(40, 0xd2), share(), 7)) return true;
        if (attempt(with(40, 0xa6), share(), 9)) return true;
        if (attempt(with(40, 0x4e), share(), 8)) return true;
        B(P_CLASS, p) = 10;
        return true;
    }

    // ---- seg22:0cb6: eigene Strasse laengs oder quer neben dem Bauplatz
    bool RoadBeside(int owner, int x, int y, int sx, int sy) const {
        auto mine = [&](int a, int c) { return InMap0(a, c) && IsRoad(Ground(a, c)) && Owner(a, c) == owner; };
        bool flag = true;
        for (int a = x - 1; a <= x + sx && flag; a++) {
            flag = false;
            for (int c = y - 3; c <= y + sy - 1 + 3 && !flag; c++) if (mine(a, c)) flag = true;
        }
        if (flag) return true;
        flag = true;
        for (int c = y - 1; c <= y + sy && flag; c++) {
            flag = false;
            for (int a = x - 3; a <= x + sx - 1 + 3 && !flag; a++) if (mine(a, c)) flag = true;
        }
        return flag;
    }
    // ---- seg22:0e30: Zufallsschritte vom Spielerpunkt bis zu einer Strassenzelle derselben Insel
    bool FindRoadCell(int p, Pt& pt) {
        int x = pt.x, y = pt.y;
        const int isl = IslandAt(map, x, y);
        for (int n = 0; n < 100; n++) {
            x = std::min(250, std::max(0, (int)rng.Int(5) + x - 2));
            y = std::min(250, std::max(0, (int)rng.Int(5) + y - 2));
            if (IslandAt(map, x, y) != isl) continue;
            if (B(P_FIRST, p) != 0 || IsRoad(Ground(x, y))) { pt.x = x; pt.y = y; return true; }
        }
        return false;
    }
    // ---- seg22:0f67: alle Zellen des Bauplatzes frei und ohne Strasse (Gebaeude 0x58..0x6B: Hoehe 1)
    bool SiteFree(int b, int x, int y) const {
        bool ok = true;
        for (int a = x; a <= x + SizeX(b) - 1; a++)
            for (int c = y; c <= y + SizeY(b) - 1; c++) {
                if (!InMap0(a, c)) ok = false;
                else if (!FreeObject(Object(a, c))) ok = false;
                else if (Ground(a, c) >= 0x0a) ok = false;
                else if (b >= 0x58 && b <= 0x6b && HeightMax(a, c) != 1) ok = false;
            }
        return ok;
    }
    // ---- seg22:1098: eigenes Gebaeude der Bauart 0 oder 1 im Abstand bis 2
    bool OwnLodgingNear(int p, int b, int x, int y) const {
        for (int a = x - 2; a <= x + SizeX(b) - 1 + 2; a++)
            for (int c = y - 2; c <= y + SizeY(b) - 1 + 2; c++) {
                if (!InMap0(a, c) || FreeObject(Object(a, c)) || Owner(a, c) != p) continue;
                const int kind = Info(Object(a, c), 5);
                if (kind == 0 || kind == 1) return true;
            }
        return false;
    }
    // ---- seg22:11f7: Lage (Klasse 10) und Abstand zu eigenen Unterkuenften (Bauart 9 und 11)
    bool SiteSuits(int p, int b, int x, int y) {
        bool ok = true;
        if (B(P_CLASS, p) == 10 && LageAt(x, y) < 0xb4) ok = false;
        const int kind = Info(b, 5);
        if ((kind == 0x0b || kind == 9) && OwnLodgingNear(p, b, x, y)) ok = false;
        return ok;
    }
    // ---- seg22:1269
    bool SiteOk(int p, int b, int isl, int x, int y) {
        if (IslandAt(map, x, y) != isl || !SiteFree(b, x, y)) return false;
        if (B(P_FIRST, p) != 0) return true;
        return RoadBeside(p, x, y, (uint8_t)SizeX(b), (uint8_t)SizeY(b)) && SiteSuits(p, b, x, y);
    }
    // ---- seg22:1309: 51 Zufallsplaetze um den Punkt (je zwei Zufallszahlen)
    bool FindSite(int p, Pt& pt) {
        const int b = B(P_BUILDING, p);
        const int isl = IslandAt(map, pt.x, pt.y);
        if (isl == 0) return false;
        for (int n = 0; n <= 0x32; n++) {
            const int tx = (int16_t)(pt.x - 8 - SizeX(b) + 1 + (int)rng.Int(0x11));
            const int ty = (int16_t)(pt.y - 8 - SizeY(b) + 1 + (int)rng.Int(0x11));
            if (SiteOk(p, b, isl, tx, ty)) { pt.x = tx; pt.y = ty; return true; }
        }
        return false;
    }
    bool StepFindRoad(int p) {                                        // seg22:13f6
        Pt pt = Point(P_POINT, p);
        if (!FindRoadCell(p, pt)) return false;
        SetPoint(P_SPOT, p, pt);
        return true;
    }
    bool StepFindSite(int p) {                                        // seg22:1454
        Pt pt = Point(P_SPOT, p);
        if (!FindSite(p, pt)) return false;
        SetPoint(P_POINT, p, pt);
        return true;
    }
    // ---- seg22:14b2: freie Zellen um das erste Gebaeude als Strassenstartpunkte (alle vier Richtungen)
    void CollectAround(int p, int b, int x, int y) {
        ListClear(p, LIST_NEAR);
        for (int a = x - 2; a <= SizeX(b) + x - 1 + 2; a++)
            for (int c = y - 2; c <= SizeY(b) + y - 1 + 2; c++) {
                if (!InMap0(a, c)) continue;                          // das Original prueft hier nicht
                if (!FreeObject(Object(a, c)) || !PlainShape(Shape(a, c)) || HeightMin(a, c) <= 0) continue;
                for (int dir = 0; dir < 4; dir++) ListAdd(p, LIST_NEAR, c, a, dir);
            }
    }
    // ---- seg22:163b: bauen (seg7:04e3, seg16:1d21)
    int Build(int p) {
        const Pt pt = Point(P_POINT, p);
        const int b = B(P_BUILDING, p);
        const BuildResult r = CheckBuild(map, gd, h, p, b, pt.x, pt.y);
        const int err = r.error == 0x0e ? 0 : r.error;
        if (getenv("HOLIDAY_AI_DEBUG")) fprintf(stderr, "KI %d: bauen %d bei %d,%d -> %d (Info7 %d Info8 %d, Boden %d Form %d Hoehe %d..%d)\n", p, b, pt.x, pt.y, r.error, Info(b, 7), Info(b, 8), InMap0(pt.x, pt.y) ? Ground(pt.x, pt.y) : -1, InMap0(pt.x, pt.y) ? Shape(pt.x, pt.y) : -1, HeightMin(pt.x, pt.y), HeightMax(pt.x, pt.y));
        if (err != 0) return err;
        const int cls = B(P_CLASS, p);
        const size_t sites = g.lists[LIST_SITES].size();
        PlaceBuilding(map, gd, h, rng, p, b, pt.x, pt.y, r.cost);
        if (g.lists[LIST_SITES].size() > sites) AiSiteStarted(map, h, cls);     // seg16:15d9
        if (B(P_NEWROAD, p) != 0 && cls == 0) CollectAround(p, b, pt.x, pt.y);
        return 0;
    }
    // ---- seg23:2c83: ein Schritt Heben oder Senken der Ecke (x, y) auf target zu
    int LevelOnce(int x, int y, int target, int p) {
        if (!(x > 0 && y > 0 && x < 250 && y < 250)) return 0x16;
        long cost = 0;
        const int hgt = Height(x, y);
        if (hgt < target) return TerrainStep(map, gd, true, p, x, y, cost);
        if (hgt > target) return TerrainStep(map, gd, false, p, x, y, cost);
        return 0;
    }
    // ---- seg23:2b9b: Ecke (x, y) auf target bringen, solange es geht
    void LevelTo(int x, int y, int target, int p) {
        if (!(x > 0 && y > 0 && x < 250 && y < 250)) return;
        long cost = 0;
        int r = 0;
        while (Height(x, y) < target && r == 0) r = TerrainStep(map, gd, true, p, x, y, cost);
        while (Height(x, y) > target && r == 0) r = TerrainStep(map, gd, false, p, x, y, cost);
    }
    // ---- seg23:53fe: Zelle (x, y) fuer eine Strasse in Richtung dir herrichten (eben oder gerader Hang)
    bool PrepareRoadCell(int x, int y, int dir, int p) {
        if (!(x > 0 && x < 250 && y > 0 && y < 250)) return false;
        Pt a{ x, y }, b{ x, y };
        int hgt = 0;
        switch (dir) {
        case 1: hgt = Height(x - 1, y); b.y--; break;
        case 0: hgt = Height(x, y - 1); a.x--; break;
        case 2: hgt = Height(x, y); a.x--; a.y--; b.y--; break;
        case 3: hgt = Height(x, y); a.x--; b.x--; b.y--; break;
        default: break;                                               // Hoehe im Original nicht gesetzt
        }
        LevelTo(a.x, a.y, hgt, p);
        LevelTo(b.x, b.y, hgt, p);
        if (HeightMin(x, y) == HeightMax(x, y)) return true;
        const int t = HeightMin(x, y) < hgt ? (uint8_t)(hgt - 1) : (uint8_t)(hgt + 1);
        LevelTo(a.x, a.y, t, p);
        LevelTo(b.x, b.y, t, p);
        return InMap0(a.x, a.y) && InMap0(b.x, b.y) && Height(a.x, a.y) == t && Height(b.x, b.y) == t;
    }
    // ---- seg22:173b: Bauplatz einebnen. true = fertig oder aufgegeben
    bool Level(int p) {
        const int st = Word(DS_LEVEL_STATE, p);
        const Pt pt = Point(P_POINT, p);
        const int b = B(P_BUILDING, p);
        if (st == 0) {
            int mn = g.U8(DS_MAX_HEIGHT), mx = 0;
            for (int a = pt.x - 1; a <= SizeX(b) + pt.x - 1; a++)
                for (int c = pt.y - 1; c <= SizeY(b) + pt.y - 1; c++) {
                    if (!InMap0(a, c)) continue;                      // das Original prueft hier nicht
                    mn = std::min(mn, Height(a, c)); mx = std::max(mx, Height(a, c));
                }
            const int avg = (uint8_t)((mn + mx) >> 1);
            const int need = Info(b, 7);
            if (avg > 0 && avg < 10 && ((need == 0 && avg <= 2) || (need == 1 && avg >= 3) || need == 2)) {
                g.Ds(DS_LEVEL_HEIGHT)[(size_t)(p - 1)] = (uint8_t)avg;
                SetWord(DS_LEVEL_STATE, p, 1);
                return false;
            }
            SetWord(DS_LEVEL_STATE, p, 0);
            return true;
        }
        if (st != 1) return false;                                    // Ergebnis im Original unbestimmt
        bool done = false;
        int res = 0;
        const int W = (int16_t)(SizeX(b) + 1);
        int ox = rng.Int((uint16_t)W);
        for (int i = 1; i <= W && !done; i++) {
            const int H = (int16_t)(SizeY(b) + 1);
            int oy = rng.Int((uint16_t)H);
            for (int j = 1; j <= H && !done; j++) {
                const int cx = ox + pt.x - 1, cy = oy + pt.y - 1;
                if (InMap0(cx, cy)) {
                    const int o = Owner(cx, cy);
                    if (o != 0 && o != p) {
                        g.Ds(DS_LEVEL_OWNER)[(size_t)(p - 1)] = (uint8_t)o;
                        done = true; res = 1;
                    } else {
                        const int target = std::min<int>(10, g.Ds(DS_LEVEL_HEIGHT)[(size_t)(p - 1)]);
                        if (Height(cx, cy) != target) { res = LevelOnce(cx, cy, target, p); done = true; }
                    }
                }
                oy = H != 0 ? (oy + 0x11) % H : 0;
            }
            ox = W != 0 ? (ox + 0x11) % W : 0;
        }
        if (!done || res != 0) { SetWord(DS_LEVEL_STATE, p, 0); return true; }
        return false;
    }
    // ---- seg22:1b0a: fuenf Zellen Strasse vom Strassenpunkt in seiner Richtung (seg16:2396)
    bool BuildRoadPiece(int p) {
        const Pt p0 = Point(P_ROAD_POINT, p);
        const int dir = B(P_ROAD_DIR, p);
        Pt p1 = p0;
        if (!Move(p1, 5, dir)) return false;
        const RoadResult r = BuildRoad(map, gd, h, rng, p, p0.x, p0.y, p1.x, p1.y);
        if (!r.built) return false;
        p1.x = r.endX; p1.y = r.endY;
        SetPoint(P_POINT, p, p1);
        auto flat = [&](const Pt& q) { return HeightMax(q.x, q.y) == HeightMin(q.x, q.y); };
        if (B(P_NEWROAD, p) != 0) {
            ListAdd(p, LIST_ROADS, p0.y, p0.x, (dir + 2) % 4);
            ListAdd(p, LIST_ROADS, p1.y, p1.x, dir);
            if (flat(p1)) { ListAdd(p, LIST_ROADS, p1.y, p1.x, (dir + 1) % 4); ListAdd(p, LIST_ROADS, p1.y, p1.x, (dir + 3) % 4); }
            if (flat(p0)) { ListAdd(p, LIST_ROADS, p0.y, p0.x, (dir + 1) % 4); ListAdd(p, LIST_ROADS, p0.y, p0.x, (dir + 3) % 4); }
        } else {
            ListAdd(p, LIST_ROADS, p1.y, p1.x, dir);
            if ((std::abs(p1.x - p0.x) >= 2 || std::abs(p1.y - p0.y) >= 2) && flat(p1)) {   // seg7:0fb2 = |a - b|
                ListAdd(p, LIST_ROADS, p1.y, p1.x, (dir + 1) % 4);
                ListAdd(p, LIST_ROADS, p1.y, p1.x, (dir + 3) % 4);
            }
        }
        return true;
    }
    // ---- seg22:1ded: zufaelligen Eintrag aus der Liste der Strassenpunkte nehmen
    bool TakeRoadPoint(int p) {
        const int rec = B(P_NEWROAD, p) != 0 ? LIST_NEAR : LIST_ROADS;
        const int n = ListCount(p, rec);
        if (n <= 0) return false;
        const int k = (uint8_t)(rng.Int((uint16_t)n) + 1);
        uint8_t* ld = List(p, rec, 0); uint8_t* lx = List(p, rec, 1); uint8_t* ly = List(p, rec, 2);
        auto get = [&](uint8_t* l) { return l[0] >= k && k > 0 ? (int)l[k] : 0xff; };     // seg7:0b3d
        SetPoint(P_ROAD_POINT, p, { get(lx), get(ly) });                                  // seg7:0d20
        B(P_ROAD_DIR, p) = (uint8_t)get(ld);
        if (Take(ld, k) != 0xff && Take(ly, k) != 0xff) Take(lx, k);                      // seg7:0d71
        return true;
    }
    // ---- seg22:1f44 (ueber seg22:2060, das nur weiterreicht): Strassenpunkt suchen, dessen naechste Zelle bebaubar ist
    bool FindRoadStart(int p) {
        bool found = false, empty = false;
        for (int cnt = 1; cnt <= 10 && !found && !empty;) {
            if (!TakeRoadPoint(p)) { empty = true; continue; }
            Pt pt = Point(P_ROAD_POINT, p);
            const int dir = B(P_ROAD_DIR, p);
            if (B(P_NEWROAD, p) != 0) PrepareRoadCell(pt.x, pt.y, dir, p);
            if (!Move(pt, 1, dir)) { cnt++; continue; }
            const int c = CellClass(pt.x, pt.y);
            if (c == 0) found = true;
            else if (c != 5) cnt++;
            else if (PrepareRoadCell(pt.x, pt.y, dir, p)) found = true;
            else cnt++;
        }
        return found;
    }
    // ---- seg22:207b / 21de: Zufallsschritte zu einer (anderen) Insel mit mindestens 200 Feldern
    void Wander(Pt& pt, int range) {
        switch (rng.Int(4)) {
        case 0: pt.x = std::min(250, pt.x + (int)rng.Int((uint16_t)range)); break;
        case 1: pt.x = std::max(0, pt.x - (int)rng.Int((uint16_t)range)); break;
        case 2: pt.y = std::min(250, pt.y + (int)rng.Int((uint16_t)range)); break;
        case 3: pt.y = std::max(0, pt.y - (int)rng.Int((uint16_t)range)); break;
        default: break;
        }
    }
    bool BigIsland(int isl) { const save::Bytes* I = isl != 0 ? Island(isl) : nullptr; return I && (uint16_t)S16(*I, 0x352) >= 200; }
    bool FindStartIsland(int p) {
        Pt pt = Point(P_POINT, p);
        int n = 0;
        while (!BigIsland(IslandAt(map, pt.x, pt.y)) && n < 100) { n++; Wander(pt, 20); }
        if (n >= 100) return false;
        SetPoint(P_POINT, p, pt);
        return true;
    }
    bool FindOtherIsland(int p) {
        Pt pt = Point(P_POINT, p);
        const int isl0 = IslandAt(map, pt.x, pt.y);
        const bool big0 = BigIsland(isl0);                            // das Original prueft die Groesse der Startinsel
        int n = 0;
        for (;;) {
            const int cur = IslandAt(map, pt.x, pt.y);
            if (cur != 0 && cur != isl0 && big0) break;
            if (n >= 50) break;
            n++;
            Wander(pt, 15);
        }
        if (n >= 50) return false;
        SetPoint(P_POINT, p, pt);
        return true;
    }

    // ---- seg22:2463: Planung
    void NewIslandSetup(int p) { B(P_PLAN, p) = 1; B(P_CLASS, p) = 0; B(P_FIRST, p) = 1; B(P_NEWROAD, p) = 1; }
    void Plan(int p) {
        if (Bankrupt(p)) return;
        switch (B(P_PLAN, p)) {
        case 11: Text("WLBNichtstun"); break;
        case 9:
            Text("WLBStartInselsuchen");
            if (FindStartIsland(p)) NewIslandSetup(p);
            break;
        case 8:
            Text("WLBInselwechseln");
            if (FindOtherIsland(p)) { Cnt(p, 8) = 0; NewIslandSetup(p); }
            else if (++Cnt(p, 8) >= 100) { Cnt(p, 8) = 0; NewIslandSetup(p); }
            break;
        case 0:
            Text("WLBGebaeudeartauswaehlen");
            ChooseClass(p);
            B(P_PLAN, p) = 1;
            break;
        case 1:
            Text("WLBGebaeudewaehlen");
            if (ChooseBuilding(p)) { B(P_PLAN, p) = 2; Cnt(p, 2) = 0; }
            else { B(P_PLAN, p) = 0; B(P_STATE, p) = 4; }
            break;
        case 2: {
            Text("WLBGebaeudeBauPunktsuchen");
            Cnt(p, 2)++;
            const int32_t lim = Mul32(std::min<int32_t>(8, Cells(B(P_BUILDING, p))), 4);
            if ((int32_t)Cnt(p, 2) > lim) {
                B(P_PLAN, p) = 10;
                if (B(P_STATE, p) != 1) B(P_STATE, p) = 2;
            } else if (StepFindRoad(p)) B(P_PLAN, p) = 3;
            break; }
        case 3:
            Text("WLBGebaeudeBauPunktsuchen2");
            if (StepFindSite(p)) { B(P_PLAN, p) = 4; Cnt(p, 4) = 0; }
            else B(P_PLAN, p) = 2;
            break;
        case 4: {
            Text("WLBGebaeudebauen");
            Cnt(p, 4)++;
            const int err = Build(p);
            if (err == 0) {
                if (B(P_FIRST, p) != 0) { B(P_STATE, p) = 2; B(P_PLAN, p) = 10; B(P_FIRST, p) = 0; }
                else { B(P_PLAN, p) = 0; B(P_STATE, p) = 2; }
            } else if (Cnt(p, 4) > 1) B(P_PLAN, p) = 2;
            else if (err == 0x14) B(P_PLAN, p) = 5;
            else if (err == 0x0c) B(P_PLAN, p) = 6;
            else B(P_PLAN, p) = 2;
            break; }
        case 5:
            Text("WLBBauplatzebenmachen");
            if (Level(p)) B(P_PLAN, p) = 4;
            break;
        case 6:
            Text("WLBBauplatzhoeheausgleichen");
            if (Level(p)) B(P_PLAN, p) = 4;
            break;
        case 7:
            Text("WLBStrassebauen");
            if (g.U8(DS_DRAGGING) != 0) break;
            if (BuildRoadPiece(p)) {
                if (B(P_STATE, p) != 1) { B(P_STATE, p) = 2; B(P_PLAN, p) = 0; }
                else { B(P_PLAN, p) = 2; Cnt(p, 2) = 0; }
                Cnt(p, 10) = 0;
                B(P_NEWROAD, p) = 0;
            } else B(P_PLAN, p) = 10;
            break;
        case 10:
            Text("WLBStrassenBauPunktsuchen");
            if (++Cnt(p, 10) > 0x14) { Cnt(p, 10) = 0; B(P_PLAN, p) = 8; }
            else if (FindRoadStart(p)) B(P_PLAN, p) = 7;
            break;
        default: break;
        }
    }

    // ---- seg22:2a60: Kredit aufnehmen, solange das Geld negativ ist, und tilgen, solange es reicht
    void Finance(int p) {
        const int32_t step = (int32_t)g.U32(DS_LOAN_STEP);
        while (Money(map, p) < 0 && !Refused(p)) Borrow(g, p, step);
        while (Money(map, p) > step && Credit(p) >= step) if (!Repay(g, p, step)) break;   // im Original ohne Abbruch
    }
    // ---- seg22:2ade: schwaechstes eigenes Gebaeude, das seinen Unterhalt nicht einspielt
    bool WeakestBuilding(int p, Pt& pt) {
        int best = 100;
        for (const save::Bytes& e : g.lists[LIST_LODGING]) {
            if (e.size() < 0x16) continue;
            const int x = S16(e, 3), y = S16(e, 5), b = e[0];
            if (!InMap0(x, y) || Owner(x, y) != p || (size_t)b >= h.prices.size()) continue;
            if (!((int32_t)h.prices[(size_t)b].upkeep > Mul32(S16(e, 0x10), L32(e, 0x12)))) continue;
            const int cap = Info(b, 3);
            if (cap == 0) continue;                                   // Original: Division durch 0
            const int v = (int16_t)(S16(e, 0x10) * 100) / cap;
            if (v < best) { pt.x = x; pt.y = y; best = v; }
        }
        for (const save::Bytes& e : g.lists[LIST_BUSINESS]) {
            if (e.size() < 0x1a) continue;
            const int x = S16(e, 3), y = S16(e, 5), b = e[0];
            if (!InMap0(x, y) || Owner(x, y) != p || (size_t)b >= h.prices.size()) continue;
            if (!((int32_t)h.prices[(size_t)b].upkeep > Div32(Mul32(e[0x15], L32(e, 0x16)), 100))) continue;
            if (e[0x15] < best && Info(b, 6) != 1) { pt.x = x; pt.y = y; best = e[0x15]; }
        }
        return best < 100;
    }
    // ---- seg22:2d5a: ein Zug von Spieler p
    void Turn(int p) {
        if (Bankrupt(p)) return;
        switch (B(P_STATE, p)) {
        case 0: case 1: Plan(p); break;
        case 2:
            Text("WLTNaechstenSchrittueberlegen");
            Finance(p);
            if (Refused(p) && Money(map, p) < 0) B(P_STATE, p) = rng.Int(100) < 1 ? 5 : 4;
            else B(P_STATE, p) = rng.Int(1000) >= 1 ? 0 : 5;
            break;
        case 5: {
            Text("WLTGebaeudeabreissen");
            SetWord(DS_SELL_TICK, p, Word(DS_SELL_TICK, p) + 1);
            if (Word(DS_SELL_TICK, p) <= 1) break;
            SetWord(DS_SELL_TICK, p, 0);
            Pt pt;
            if (!WeakestBuilding(p, pt)) { B(P_STATE, p) = 4; break; }
            if (rng.Int(100) < 0x14) {                                // zum Verkauf anbieten (Ereignis 9)
                int ax = pt.x, ay = pt.y;
                BuildingAnchor(map, gd, pt.x, pt.y, ax, ay);          // seg7:154c
                const int b = InMap0(ax, ay) ? Object(ax, ay) : 0xff;
                if (b != 0xff && (size_t)b < h.prices.size()) {
                    const int32_t price = (int32_t)h.prices[(size_t)b].price;
                    const int32_t v = price <= 10 ? Mul32((int32_t)h.prices[(size_t)b].income, 2) : Div32(price, 4);
                    SetEvent(map, 9, p, v, (int32_t)((uint32_t)(uint16_t)ax | (uint32_t)(uint16_t)ay << 16));   // seg3:3006
                }
            } else {                                                  // abreissen
                SpawnStats st;
                ClearCellSprites(map, gd, rng, pt.x, pt.y, st);       // seg18:6975
                Demolish(map, gd, h, rng, p, pt.x, pt.y);             // seg16:280b
                ClearMarkerSprites(map);                              // seg18:6c5a
            }
            B(P_STATE, p) = 2;
            break; }
        case 4:
            Text("WLTAbwarten");
            SetWord(DS_WAIT, p, Word(DS_WAIT, p) + 1);
            if (Word(DS_WAIT, p) > 10) { SetWord(DS_WAIT, p, 0); B(P_STATE, p) = 2; }
            break;
        case 3: Text("WLTGebaeudeverkaufen"); break;
        default: break;
        }
    }
};

// seg22:03a6(b, t): passt Gebaeude b zu den Regeln der Klasse t (DS:70EE)?
bool ClassAccepts(const save::SaveGame& g, const data::HouseTables& h, int b, int t) {
    const save::Bytes& R = g.Ptr(P_RULES);
    auto r = [&](int k) -> int { return (size_t)(t * 7 + k) < R.size() ? R[(size_t)(t * 7 + k)] : 0xff; };
    auto info = [&](int col) { return (size_t)b < h.info.size() && (size_t)col < h.info[(size_t)b].size() ? h.info[(size_t)b][(size_t)col] : 0; };
    if (r(0) != 0xff && r(0) != info(4)) return false;
    if (r(1) != 0xff && r(1) != info(5) && r(2) != 0xff && r(2) != info(5)) return false;
    for (int k = 3; k <= 6; k++) if (r(k) == 0xff || r(k) == b) return true;
    return false;
}
// seg22:0523(b)
void Unlock(save::SaveGame& g, const data::HouseTables& h, int b) {
    save::Bytes& T = g.Ptr(P_TABLE);
    for (int t = 0; t <= 10; t++) {
        if (!ClassAccepts(g, h, b, t)) continue;
        const size_t at = (size_t)(t * 41);
        T[at]++;
        if (at + T[at] < T.size()) T[at + T[at]] = (uint8_t)b;
    }
}

}

void AiStep(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng) {
    Ai ai(map, gd, h, rng);
    save::SaveGame& g = map.game;
    ai.Text("Gar nix");
    const int32_t turn = (int32_t)((uint32_t)g.U32(DS_TURN) + 1u);
    P32(g.Ds(DS_TURN), 0, turn);
    const int n = g.U8(DS_COMPUTERS);
    if (n == 0) return;
    const int p = (int)(turn % n) + 2;
    if (p < 2 || p > 8) return;
    ai.Turn(p);
}

void AiUnlock(save::SaveGame& g, const data::HouseTables& h, int b) {
    if (b == 0x60 || b == 0x64 || b == 0x68) { for (int k = 0; k < 4; k++) Unlock(g, h, b + k); }
    else if (b == 0x2c || b == 0x2e || b == 0x30 || b == 0x32) { Unlock(g, h, b); Unlock(g, h, b + 1); }
    else Unlock(g, h, b);
}

void AiOrder(save::SaveGame& g, int b, int player) {                  // seg22:2cc1
    if (player < 2 || player > 7) return;
    g.Ptr(P_STATE)[(size_t)(player - 2)] = 1;
    g.Ptr(P_BUILDING)[(size_t)(player - 2)] = (uint8_t)b;
    g.Ptr(P_PLAN)[(size_t)(player - 2)] = 2;
}

void AiSiteStarted(save::MapFile& map, const data::HouseTables& h, int cls) {
    save::SaveGame& g = map.game;
    if (g.lists[LIST_SITES].empty()) return;
    save::Bytes& s = g.lists[LIST_SITES].front();
    if (s.size() < 9) return;
    s[8] = (uint8_t)cls;
    const int x = S16(s, 1), y = S16(s, 3), b = s[7];
    if (!InMap0(x, y)) return;
    const int o = g.Ptr(DS_OWNER)[(size_t)x * MAPN + (size_t)y];
    if (o < 2 || o > g.U8(DS_PLAYERS) || (size_t)b >= h.info.size()) return;
    save::Bytes& cap = g.Ptr(P_CAPACITY);
    const size_t at = (size_t)(o * 0x34 - 0x68 + 4 * cls);
    P32(cap, at, (int32_t)((uint32_t)L32(cap, at) + (uint32_t)(int32_t)(int16_t)h.info[(size_t)b][3]));
}

void AiSiteFinished(save::SaveGame& g, const data::HouseTables& h, int owner, const save::Bytes& site) {
    if (owner < 2 || owner > g.U8(DS_PLAYERS) || site.size() < 9 || (size_t)site[7] >= h.info.size()) return;
    save::Bytes& cap = g.Ptr(P_CAPACITY);
    const size_t at = (size_t)(owner * 0x34 - 0x68 + 4 * site[8]);
    P32(cap, at, (int32_t)((uint32_t)L32(cap, at) - (uint32_t)(int32_t)(int16_t)h.info[(size_t)site[7]][3]));
}

void AiBids(save::MapFile& map, Random& rng, int32_t base, int32_t bids[9]) {
    save::SaveGame& g = map.game;
    const save::Bytes& ev = g.Ptr(DS_EVENTS);
    const int text = (int16_t)g.U16(DS_OFFER_TEXT);
    const int ex = S16(ev, 0x204), ey = S16(ev, 0x206);
    auto ownCell = [&](int p) { return InMap0(ex, ey) && g.Ptr(DS_OWNER)[(size_t)ex * MAPN + (size_t)ey] == p; };
    auto bid = [&](int p) -> int32_t {                                // seg22:0167 (1997: seg23:0176)
        const int32_t avail = (int32_t)((uint32_t)Money(map, p) - (uint32_t)L32(g.Ds(DS_CREDIT), (size_t)(4 * (p - 1)))
                                        + (uint32_t)g.U32(DS_LOAN_LIMIT));
        if (base > avail) return 0;
        const int32_t top = std::min(avail, Mul32(base, 3));
        if (data::Extended())                                         // 1997: steps of 1/19, Random(20)
            return (int32_t)((uint32_t)Mul32(Div32(top - base, 19), rng.Int(20)) + (uint32_t)base);
        return (int32_t)((uint32_t)Div32(Mul32(top - base, rng.Int(1000)), 999) + (uint32_t)base);
    };
    bids[0] = 0;
    for (int p = 1; p <= 8; p++) {                                    // seg22:0221
        int32_t v = 0;
        if (p >= 2 && p <= g.U8(DS_PLAYERS)) {
            const save::Bytes& pv = g.Ptr(DS_PLAYER_VALUES);
            if ((size_t)(0x7f + p) < pv.size() && pv[(size_t)(0x7f + p)] != 0) v = 0;
            else if (text == 0x15) v = ownCell(p) ? 0 : bid(p);
            else if (text != 0x16) v = g.Ptr(P_NEWROAD)[(size_t)(p - 2)] != 0 ? 0 : bid(p);
            else v = bid(p);
        } else if (p == 1) {
            v = (int32_t)Money(map, 1);
            if (text == 0x15 && ownCell(p)) v = 0;
        }
        bids[p] = v;
    }
}

}
