#include "sprites.h"
#include "build.h"
#include "demolish.h"
#include "sabotage.h"
#include "../audio/audio.h"
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include "ds_tables.inc"

namespace game {

using save::MAPN;

namespace {

enum : uint16_t {
    DS_SPRITES_ON = 0x0055,     // Byte: Sprites anlegen (seg18:0324 prueft es)
    DS_VIEW = 0x007c,           // Byte: Blickrichtung 0..3
    DS_HEIGHT = 0x5500, DS_OBJECT = 0x5508, DS_VARIANT = 0x5510,
    DS_SPRITE_MAP = 0x551c,     // Karte "Sprite in dieser Zelle" (Byte je Zelle, 0xFF = keines)
    DS_SPRITES = 0x6fd6,        // 1601 Datensaetze zu 40 Bytes
    DS_PATHS_2E = 0x6fe2,       // 16 Bahnen zu 31 Punkten (x, y, ?) fuer die Art 0x2E
    DS_SPRITE_TOP = 0x6ff4      // Word: erster nie benutzter Datensatz (Suchgrenze), hoechstens 0x578
};
enum { REC = 40, FIRST_FREE = 0x2f, LIMIT = 0x578, AIR_LAST = 0x5dc, PARTNER = 100 };
enum { LIST_LODGING = 1, LIST_BUSINESS = 2 };

// DS:34B0: je Blickrichtung drei Versatzpaare (x, y) vom Anker eines Gebaeudes zur Zelle des Sprites
const int8_t kOffset[4][3][2] = {
    { { 1, 1 }, { 2, 2 }, { 3, 3 } }, { { 0, 1 }, { 0, 2 }, { 0, 3 } },
    { { 0, 0 }, { 0, 0 }, { 0, 0 } }, { { 1, 0 }, { 2, 0 }, { 3, 0 } } };
// DS:3BB2, erste zehn Eintraege (Bildfolge der Art 4)
const int16_t kFrames4[10] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
// DS:36A0: je Flugplatz 0x28..0x33 neun Words; benutzt sind 0/1 und 5/6 (Versatz) und 4 (Richtung 0x19 oder 0x1F)
const int16_t kAirport[12][9] = {
    { 2, 1, 3, 5, 25, 2, 1, 3, 5 },    { 1, 2, 1, 5, 31, 1, 2, 1, 5 },    { 3, 2, 8, 11, 25, 3, 0, 0, 3 },
    { 2, 3, 2, 11, 31, 0, 3, 0, 9 },   { 3, 1, 4, 7, 25, 3, 1, 4, 7 },    { 1, 3, 1, 7, 31, 1, 3, 1, 7 },
    { 5, 2, 12, 17, 25, 5, 0, 0, 5 },  { 2, 5, 2, 17, 31, 0, 5, 0, 15 },  { 4, 2, 10, 14, 25, 4, 2, 10, 14 },
    { 2, 4, 2, 14, 31, 2, 4, 2, 14 },  { 6, 4, 28, 34, 25, 6, 0, 0, 6 },  { 4, 6, 4, 34, 31, 0, 6, 0, 30 } };
// DS:3A02 + Gebaeude * 4, fuer die Gebaeude 0x58..0x6B (Periode 4): Versatz zum Ziel der Arten 0x22..0x24
const int8_t kHarbour[4][2] = { { 2, 0 }, { 0, -1 }, { -1, 0 }, { 0, 2 } };
// DS:3622 + Richtung * 4: Zaehler-Startwert der Art 0x2E je Richtung 0..7
const int16_t kCount2e[8] = { 4, 8, 4, 8, 3, 7, 3, 7 };
// DS:3CE4: die vier Kartenecken (seg20:00ef waehlt die naechste)
const int16_t kCorner[4][2] = { { 0, 0 }, { 0, 250 }, { 250, 0 }, { 250, 250 } };

struct Ctx {
    save::MapFile& map;
    const data::GameData& gd;
    Random& rng;
    SpawnStats& st;
    save::Bytes& spr;
    save::Bytes& cellMap;
    const save::Bytes& object;
    const save::Bytes& variant;
    const save::Bytes& height;
    int view;
    save::Bytes& cellMap2;          // Ptr(0x5520): zweite Sprite-Karte (Fahrzeuge der Gegenrichtung)
    const save::Bytes& ground;
    const save::Bytes& shape;
    const data::HouseTables* houses = nullptr;   // nur MoveSprites (Absturz durch Sabotage)

    int W(int slot, int o) const { const size_t p = (size_t)slot * REC + (size_t)o; return (int16_t)(spr[p] | spr[p + 1] << 8); }
    void SetW(int slot, int o, int v) { const size_t p = (size_t)slot * REC + (size_t)o; spr[p] = (uint8_t)v; spr[p + 1] = (uint8_t)(v >> 8); }
    void SetL(int slot, int o, int32_t v) { SetW(slot, o, v & 0xffff); SetW(slot, o + 2, (int)((uint32_t)v >> 16)); }
    uint8_t& B(int slot, int o) { return spr[(size_t)slot * REC + (size_t)o]; }
    int Top() const { return (int16_t)map.game.U16(DS_SPRITE_TOP); }

    static bool Inner(int x, int y) { return x > 0 && x < 0xfa && y > 0 && y < 0xfa; }
    int Obj(int x, int y) const { return Inner(x, y) ? object[(size_t)x * MAPN + y] : 0xff; }      // seg1:3dc9
    int Var(int x, int y) const { return Inner(x, y) ? variant[(size_t)x * MAPN + y] : 0; }        // seg1:3ed1
    // seg1:3e51 / seg7:1fdb: groesste Hoehe der vier Ecken der Zelle
    int MaxHeight(int x, int y) const {
        if (!Inner(x, y)) return 0;
        int m = height[(size_t)(x - 1) * MAPN + (y - 1)];
        auto up = [&](int v) { if (v > m) m = v; };
        up(height[(size_t)x * MAPN + (y - 1)]); up(height[(size_t)(x - 1) * MAPN + y]); up(height[(size_t)x * MAPN + y]);
        return m;
    }
    // Schreiben in die Sprite-Karte wie im Original ohne Bereichspruefung; der Port laesst Zugriffe ausserhalb aus.
    void Mark(int x, int y, int v) {
        const long c = (long)x * MAPN + y;
        if (c >= 0 && (size_t)c < cellMap.size()) cellMap[(size_t)c] = (uint8_t)v;
    }

    // seg18:4ae2(y, x, kind, 0) fuer Arten ausserhalb 0x11..0x16: gibt es ein Sprite dieser Art in der Zelle?
    bool Has(int kind, int x, int y) const {
        const int top = Top();
        for (int i = FIRST_FREE; i <= top; i++)
            if (spr[(size_t)i * REC + SPR_KIND] == kind && W(i, SPR_X) == x && W(i, SPR_Y) == y) return true;
        return false;
    }
    // seg18:4b93(y, x): irgendein Sprite in der Zelle?
    bool Any(int x, int y) const {
        const int top = Top();
        for (int i = FIRST_FREE; i <= top; i++)
            if (spr[(size_t)i * REC + SPR_KIND] != 0 && W(i, SPR_X) == x && W(i, SPR_Y) == y) return true;
        return false;
    }
    // seg7:154c: Ankerzelle des Gebaeudes, zu dem die Zelle (x, y) gehoert
    void Anchor(int x, int y, int& ax, int& ay) const {
        ax = x; ay = y;
        const size_t c = (size_t)x * MAPN + y;
        const int o = object[c];
        if ((size_t)o >= gd.hausNr.size() || gd.hausNr[(size_t)o].size() < 6) return;
        const int per = gd.hausNr[(size_t)o][5], wide = gd.hausNr[(size_t)o][3];
        if (per <= 0 || wide <= 0) return;                     // im Original Division durch 0
        const int part = variant[c] % per;
        ax = x - part % wide; ay = y - part / wide;
    }
    // seg20:00ef: naechste Kartenecke (Betragsabstand), bei Gleichstand die erste
    static void Corner(int x, int y, int& cx, int& cy) {
        int best = 5000, k = 0;
        for (int i = 0; i < 4; i++) {
            const int d = abs(x - kCorner[i][0]) + abs(y - kCorner[i][1]);
            if (d < best) { best = d; k = i; }
        }
        cx = kCorner[k][0]; cy = kCorner[k][1];
    }
    // seg18:0025: alle Felder ausser 0x0C..0x13 setzen
    void Init(int slot, int x, int y, int offX, int offY, int frame, int kind, int32_t count) {
        SetW(slot, SPR_X, x); SetW(slot, SPR_Y, y); SetW(slot, SPR_OFF_X, offX); SetW(slot, SPR_OFF_Y, offY);
        SetW(slot, SPR_DIR, 0); SetW(slot, SPR_FRAME, frame);
        B(slot, SPR_FLAG_A) = 1; B(slot, SPR_FLAG_B) = 0; B(slot, SPR_FLAG_C) = 1; B(slot, SPR_KIND) = (uint8_t)kind;
        SetW(slot, SPR_STATE, 0); SetL(slot, SPR_COUNT, count);
        SetW(slot, SPR_GOAL_X, 0); SetW(slot, SPR_GOAL_Y, 0); SetW(slot, SPR_HOME_X, 0); SetW(slot, SPR_HOME_Y, 0);
        SetW(slot, SPR_EXTRA, 0);
    }
    // Die Faelle der Sprungtabelle seg18:0286, die nur Kennzeichen, Zaehler und Bild setzen (ohne seg18:0025)
    void Plain(int slot, int x, int y, int offX, int offY, int frame, int kind, int32_t count) {
        B(slot, SPR_KIND) = (uint8_t)kind;
        SetW(slot, SPR_X, x); SetW(slot, SPR_Y, y); SetW(slot, SPR_OFF_X, offX); SetW(slot, SPR_OFF_Y, offY);
        B(slot, SPR_FLAG_A) = 1; B(slot, SPR_FLAG_B) = 0; B(slot, SPR_FLAG_C) = 1;
        SetW(slot, SPR_STATE, 0); SetL(slot, SPR_COUNT, count); SetW(slot, SPR_FRAME, frame);
    }

    // Ein Fall der Sprungtabelle seg18:0286 (Art - 2). Nur die Arten, die seg19:1a25 anlegt.
    bool Fill(int slot, int kind, int x, int y) {
        struct Simple { uint8_t kind; int8_t off; int16_t offX, offY, frame, count; };   // off: -1 = Zelle selbst, sonst Versatzpaar ab Anker
        static const Simple t[] = {
            { 0x27, -1, 0x0e, 3, 0x167, 10 },   { 0x28, 0, 0x21, 5, 0x16c, 0x20 },  { 0x29, -1, 0x20, 3, 0x174, 8 },
            { 0x30, -1, 0x19, 0x0f, 0x1b0, 6 }, { 0x31, 0, 0x13, -2, 0x1b6, 9 },    { 0x32, 1, 0x18, -22, 0x1bf, 7 },
            { 0x34, 1, -29, -34, 0x1cd, 0x11 }, { 0x3b, 0, -16, -29, 0x1f6, 0x14 }, { 0x3c, 1, 8, -89, 0x1f8, 0x14 },
            { 0x3d, 1, 7, -15, 0x202, 0x14 },   { 0x3e, 2, 0x36, -33, 0x20c, 0x12 }, { 0x3f, 0, 0, 2, 0x215, 0x28 },
            { 0x40, 1, 10, 2, 0x21f, 0x14 },    { 0x42, -1, 0x13, 0x0c, 0x233, 0xff }, { 0x43, -1, 0x19, 0x0e, 0x23d, 100 },
            { 0x44, 0, 2, -35, 0x247, 100 },    { 0x45, 0, 0x10, -7, 0x251, 10 },   { 0x47, 0, 0x3b, 2, 0x25b, 10 },
            { 0x48, 0, -8, -4, 0x265, 10 },     { 0x49, 0, 0x31, -9, 0x26f, 10 },   { 0x4a, 0, 0x16, 0, 0x279, 10 },
            { 0x4b, 0, 0x1b, 0x0b, 0x283, 10 }, { 0x4c, 0, 10, -12, 0x28d, 10 } };
        struct PlainDef { uint8_t kind; int8_t off; int16_t offX, offY, frame, count; };
        static const PlainDef p[] = {
            { 0x1a, 0, 0x22, -13, 0xe3, 0x0c }, { 0x1b, 0, 6, -11, 0xef, 0x28 }, { 0x1c, 1, 0x32, -7, 0x103, 8 },
            { 0x1d, 1, 0x37, -39, 0x10b, 8 },   { 0x1e, 1, -36, -33, 0x113, 8 }, { 0x1f, 1, 9, -8, 0x11b, 8 } };
        for (const Simple& s : t)
            if (s.kind == kind) {
                int sx = x, sy = y;
                if (s.off >= 0) { Anchor(x, y, sx, sy); sx += kOffset[view][s.off][0]; sy += kOffset[view][s.off][1]; }
                Init(slot, sx, sy, s.offX, s.offY, s.frame, kind, s.count);
                // seg18:1930 Disco (0x2A), seg18:1d0e ff. Minigolf (0x28 putt); nur wenn sichtbar (seg18:000c)
                if ((kind == 0x3b || (kind >= 0x47 && kind <= 0x4c)) && Visible(x, y))
                    audio::Sound(kind == 0x3b ? audio::SND_DISCO : audio::SND_PUTT);
                return true;
            }
        for (const PlainDef& s : p)
            if (s.kind == kind) {
                int sx, sy;
                Anchor(x, y, sx, sy);
                Plain(slot, sx + kOffset[view][s.off][0], sy + kOffset[view][s.off][1], s.offX, s.offY, s.frame, kind, s.count);
                // seg18:0a81 Kraftwerk, 0b84 Klaeranlage, 0c87 Elefant, 0d8a Loewe; nur wenn sichtbar
                static const int kSnd[4] = { audio::SND_ELEKTRIZ, audio::SND_KLAER, audio::SND_ELEFANT, audio::SND_LOEWE };
                if (kind >= 0x1a && kind <= 0x1d && Visible(x, y)) audio::Sound(kSnd[kind - 0x1a]);
                return true;
            }
        if (kind == 4) {
            Plain(slot, x, y, 0, 0, kFrames4[(unsigned)((0 + x + y) % 10)] + 0x18, kind, 0xff);
            return true;
        }
        if (kind >= 0x11 && kind <= 0x16) {                    // Autos (Monatsscheibe 0x78 ueber seg18:2c04)
            if (Get(cellMap, x, y) != 0xff || Get(cellMap2, x, y) != 0xff) return true;   // seg18:4ae2: Zelle belegt
            B(slot, SPR_KIND) = (uint8_t)kind; SetW(slot, SPR_X, x); SetW(slot, SPR_Y, y);
            SetW(slot, SPR_FRAME, (kind - 0x11) * 8 + 0x9d);
            SetW(slot, SPR_DIR, 2); SetW(slot, SPR_STATE, 2); SetL(slot, SPR_COUNT, 0);
            SetW(slot, SPR_OFF_X, Way(2, 0, 0)); SetW(slot, SPR_OFF_Y, Way(2, 0, 1));
            const int g = Ground(x, y);
            static const struct { uint8_t g; uint8_t st; } byGround[] = {
                { 10, 2 }, { 0xc, 2 }, { 0xe, 2 }, { 0x10, 2 }, { 0x19, 2 }, { 0x1b, 2 }, { 0x1d, 2 }, { 0x1f, 2 },
                { 0xb, 0 }, { 0xd, 0 }, { 0xf, 0 }, { 0x1a, 0 }, { 0x1c, 0 }, { 0x1e, 0 },
                { 0x11, 4 }, { 0x20, 4 }, { 0x12, 6 }, { 0x21, 6 }, { 0x13, 8 }, { 0x22, 8 }, { 0x14, 10 }, { 0x23, 10 },
                { 0x15, 0xc }, { 0x24, 0xc }, { 0x33, 0xc }, { 0x16, 0xe }, { 0x25, 0xe }, { 0x34, 0xe },
                { 0x17, 0x11 }, { 0x26, 0x11 }, { 0x35, 0x11 }, { 0x18, 0x12 }, { 0x27, 0x12 }, { 0x36, 0x12 } };
            for (const auto& e : byGround) if (e.g == g) { SetW(slot, SPR_STATE, e.st); break; }
            B(slot, SPR_FLAG_A) = 1; B(slot, SPR_FLAG_B) = 0; B(slot, SPR_FLAG_C) = 1;
            Put(cellMap, x, y, W(slot, SPR_STATE));
            VehicleFrame(slot);
            SetW(slot, SPR_HOME_X, homeX); SetW(slot, SPR_HOME_Y, homeY);
            homeTaken = true;
            return true;
        }
        if (kind == 0x20 || kind == 0x21) {                    // Boote (Monatsscheibe 0x78, Betrieb 0x6D)
            SetW(slot, SPR_OFF_X, 0); SetW(slot, SPR_OFF_Y, 0);
            B(slot, SPR_KIND) = (uint8_t)kind; SetW(slot, SPR_X, x); SetW(slot, SPR_Y, y);
            B(slot, SPR_FLAG_A) = 1; B(slot, SPR_FLAG_B) = 0; B(slot, SPR_FLAG_C) = 1;
            SetW(slot, SPR_STATE, 0); SetL(slot, SPR_COUNT, 0);
            SetW(slot, SPR_FRAME, kind == 0x20 ? 0x123 : 0x12b);
            SetW(slot, SPR_HOME_X, x); SetW(slot, SPR_HOME_Y, y);
            SetW(slot, SPR_GOAL_X, x + rng.Int(5) - 2);
            SetW(slot, SPR_GOAL_Y, y + rng.Int(5) - 2);
            Put(cellMap, x, y, kind);
            SetW(slot, SPR_HOME_X, homeX); SetW(slot, SPR_HOME_Y, homeY);
            homeTaken = true;
            return true;
        }
        if (kind == 2 || kind == 3) {                          // Wal, Hai (aus seg19:2373)
            SetW(slot, SPR_OFF_X, 0); SetW(slot, SPR_OFF_Y, 0);
            B(slot, SPR_KIND) = (uint8_t)kind; SetW(slot, SPR_X, x); SetW(slot, SPR_Y, y);
            B(slot, SPR_FLAG_A) = 1; B(slot, SPR_FLAG_B) = 0; B(slot, SPR_FLAG_C) = 1;
            if (kind == 2) {
                const int s = 0x1c - (x + y) % 0x1c;
                SetW(slot, SPR_STATE, s); SetL(slot, SPR_COUNT, s + 700);
                SetW(slot, SPR_FRAME, DsW(0x3bb2 + ((s + x + y) % 0x1c + 0x16) * 2) + 0x18);
            } else {
                SetW(slot, SPR_STATE, 0); SetL(slot, SPR_COUNT, 0xff);
                SetW(slot, SPR_FRAME, DsW(0x3bb2 + ((x + y) % 0xc + 10) * 2) + 0x18);
            }
            Mark(x, y, kind);
            if (kind == 2 && Visible(x, y)) audio::Sound(audio::SND_WAAL);   // seg18:074b
            return true;
        }
        if (kind == 0x26) {                                    // aus seg19:2373, Gebaeude 0x1F
            Init(slot, x, y, 6, -4, 0x153, kind, 0x14);
            if (Visible(x, y)) {                               // seg18:1453 ff.: Tabelle seg18:027C
                static const int kSnd[5] = { audio::SND_HAMMER, audio::SND_KREISSE, audio::SND_PRESSL, audio::SND_SAEGE, audio::SND_KRAN };
                audio::Sound(kSnd[rng.Int(5)]);
            }
            return true;
        }
        if (kind == 0x33) {
            int ax, ay;
            Anchor(x, y, ax, ay);
            const int o = Obj(x, y);
            Init(slot, DsW(0x31e0 + view * 16 + o * 4) + ax, DsW(0x31e2 + view * 16 + o * 4) + ay, 0x1a, -7, 0x1c6, kind, 7);
            return true;
        }
        if (kind >= 0x35 && kind <= 0x3a) {                    // Rollbahn-Sprites, Laenge in runwayLength (DS:6FCC)
            static const int8_t off[6][3] = { { 4, -1, 0xc }, { 4, 0x1b, 0xc }, { 2, 7, 0xb }, { 2, 0x19, 0xb }, { 0, 0x10, 7 }, { 0, 0x10, 7 } };
            const int8_t* q = off[kind - 0x35];
            Init(slot, x, y, q[1], q[2], DsW(0x3356 + view * 12 + kind * 2), kind, 4);
            SetW(slot, SPR_GOAL_X, runwayLength); SetW(slot, SPR_GOAL_Y, q[0]);
            if (kind <= 0x38) RunwayOffset(slot, kind);
            return true;
        }
        if (kind == 0x41) {
            int ax, ay;
            Anchor(x, y, ax, ay);
            const int o = Obj(x, y);
            Init(slot, DsW(0x3a58 + view * 8 + o * 4) + ax, DsW(0x3a5a + view * 8 + o * 4) + ay, 0x12, 0xc, 0x229, kind, 0xff);
            return true;
        }
        if (kind >= 0x4d && kind <= 0x50) {
            static const int16_t f[4][3] = { { 0x297, 0, -55 }, { 0x2a1, 0x40, -23 }, { 0x297, 0, 9 }, { 0x297, 0, -23 } };
            int ax, ay;
            Anchor(x, y, ax, ay);
            const int16_t* q = f[kind - 0x4d];
            Init(slot, ax + kOffset[view][1][0], ay + kOffset[view][1][1], q[1], q[2], q[0], kind, 0x3c);
            return true;
        }
        if (kind >= 0x22 && kind <= 0x24) {                    // zieht zur naechsten Kartenecke
            int cx, cy;
            Corner(x, y, cx, cy);
            SetW(slot, SPR_X, cx); SetW(slot, SPR_Y, cy);
            const int o = Obj(x, y);
            SetW(slot, SPR_GOAL_X, x + kHarbour[o & 3][0]); SetW(slot, SPR_GOAL_Y, y + kHarbour[o & 3][1]);
            SetW(slot, SPR_HOME_X, cx); SetW(slot, SPR_HOME_Y, cy);
            B(slot, SPR_KIND) = (uint8_t)kind; B(slot, SPR_FLAG_A) = 1; B(slot, SPR_FLAG_B) = 0; B(slot, SPR_FLAG_C) = 1;
            SetW(slot, SPR_STATE, 0); SetL(slot, SPR_COUNT, 0); SetW(slot, SPR_EXTRA, 0);
            SetW(slot, SPR_FRAME, 0x133 + (kind - 0x22) * 8);
            SetW(slot, SPR_OFF_X, 0); SetW(slot, SPR_OFF_Y, 0);
            Mark(cx, cy, kind);
            return true;
        }
        return false;
    }

    // seg18:6975
    void ClearCell(int x, int y) {
        for (int i = 0x24; i <= 0x640; i++)
            if (W(i, SPR_X) == x && W(i, SPR_Y) == y) Free(i);
        const int o = Obj(x, y);
        if (o >= 0xff || o == 0x0c) return;
        int ax, ay;
        Anchor(x, y, ax, ay);
        const int o2 = Obj(ax, ay);
        if ((size_t)o2 >= gd.hausNr.size()) return;
        const int w = gd.hausNr[(size_t)o2][3], h = gd.hausNr[(size_t)o2][4];
        for (int e = 0; e <= w - 1; e++)
            for (int f = 0; f <= h - 1; f++) {
                const int cx = ax + e, cy = ay + f;
                Create(0x25, cx, cy);
                Put(cellMap, cx, cy, 0xff); Put(cellMap2, cx, cy, 0xff);
                for (int i = 0x24; i <= 0x640; i++) {
                    if (W(i, SPR_X) != cx || W(i, SPR_Y) != cy) continue;
                    const int k = Kind(i);
                    if (k == 7 || k == 10 || k == 8 || k == 11 || k == 9 || k == 12) {
                        if (B(i, SPR_FLAG_B) == 0) {
                            B(i, SPR_KIND) = 0;
                            Put(cellMap, W(i, SPR_X), W(i, SPR_Y), 0xff); Put(cellMap2, W(i, SPR_X), W(i, SPR_Y), 0xff);
                        }
                    } else if (k != 0x19 && k != 0x25 && k != 1) B(i, SPR_KIND) = 0;
                }
            }
    }
    // seg18:2d2a
    void RemoveVehiclesAt(int x, int y) {
        const int top = Top();
        for (int i = FIRST_FREE; i <= top; i++) {
            const int k = Kind(i);
            if (W(i, SPR_HOME_X) != x || W(i, SPR_HOME_Y) != y) continue;
            if (k >= 0x11 && k <= 0x16) { ClearWayCell(i); Free(i); }
            else if (k == 0x20 || k == 0x21) { Put(cellMap, W(i, SPR_X), W(i, SPR_Y), 0xff); Free(i); }
        }
    }
    int runwayLength = 0;           // DS:6FCC (Laufzeitvariable, nicht im Spielstand)
    int homeX = -1, homeY = -1;     // DS:7040/7042: Heimat des naechsten Fahrzeugs (seg18:2c04)
    bool homeTaken = false;         // DS:7040 = 0xFFFF: seg18:0324 hat die Heimat verbraucht

    // seg18:2c04: Fahrzeug anlegen, Heimat (hx, hy); true, wenn es angelegt wurde
    bool CreateVehicle(int kind, int x, int y, int hx, int hy) {
        homeX = hx; homeY = hy; homeTaken = false;
        Create(kind, x, y);
        return homeTaken;
    }
    bool InMap0(int x, int y) const { return x >= 0 && x <= 250 && y >= 0 && y <= 250; }
    bool NoVehicle(int x, int y) const {                                       // seg3:1ea5
        return InMap0(x, y) && cellMap[(size_t)x * MAPN + y] == 0xff && cellMap2[(size_t)x * MAPN + y] == 0xff;
    }
    bool RoadSpot(int x, int y, int island) const {                            // seg3:1efa / seg7:16a2
        if (!InMap0(x, y) || IslandAt(map, x, y) != island) return false;
        const int g = ground[(size_t)x * MAPN + y];
        return g > 9 && g < 0x3b && NoVehicle(x, y);
    }
    bool WaterSpot(int x, int y) const {                                       // seg3:1f2d
        return InMap0(x, y) && ground[(size_t)x * MAPN + y] == 2 && shape[(size_t)x * MAPN + y] == 0x10 && NoVehicle(x, y);
    }
    // seg3:1f8f / 20e0: erste passende Zelle in den Ringen 1..10 um das Gebaeude (bx, by)..(bx + 1, by + 1)
    template <class F> bool Ring(int bx, int by, F ok, int& ox, int& oy, int radius = 10) const {
        for (int r = 1; r <= radius; r++) {
            for (int x = bx - r; x <= bx + 1 + r; x++) {
                if (ok(x, by - r)) { ox = x; oy = by - r; return true; }
                if (ok(x, by + 1 + r)) { ox = x; oy = by + 1 + r; return true; }
            }
            for (int y = by - r + 1; y <= by + r; y++) {
                if (ok(bx - r, y)) { ox = bx - r; oy = y; return true; }
                if (ok(bx + 1 + r, y)) { ox = bx + 1 + r; oy = y; return true; }
            }
        }
        return false;
    }
    // seg18:2c3b: ein Fahrzeug mit Heimat (bx, by) entfernen
    void RemoveVehicle(int bx, int by) {
        const int top = Top();
        for (int i = FIRST_FREE; i <= top; i++) {
            const int k = Kind(i);
            const bool car = k >= 0x11 && k <= 0x16, boat = k == 0x20 || k == 0x21;
            if (!(car || boat) || W(i, SPR_HOME_X) != bx || W(i, SPR_HOME_Y) != by) continue;
            if (car) ClearWayCell(i);
            Free(i);
            Put(cellMap, W(i, SPR_X), W(i, SPR_Y), 0xff);
            return;
        }
    }
    // seg2:15dd (Strasse) / seg2:16be (Wasser): Fahrzeuge eines Betriebs nach seiner Auslastung
    void BusinessVehicle(const save::Bytes& e, int kind, bool water) {
        const int bx = (int16_t)(e[3] | e[4] << 8), by = (int16_t)(e[5] | e[6] << 8);
        int n = Get(cellMap, bx, by);
        if (n == 0xff) n = 0;
        const int level = ((int)e[0x15] - 1) / 20;
        if (level >= n) {
            const int island = IslandAt(map, bx, by);
            int x, y;
            const bool found = water ? Ring(bx, by, [&](int a, int b) { return WaterSpot(a, b); }, x, y)
                                     : Ring(bx, by, [&](int a, int b) { return RoadSpot(a, b, island); }, x, y);
            if (found && CreateVehicle(kind, x, y, bx, by)) Put(cellMap, bx, by, n + 1);
        } else if (level < n - 1 && n != 0) RemoveVehicle(bx, by);
    }
    // seg21:10c6: fuenfmal Wasserzelle im Umkreis 15 um (bx, by) suchen (seg3:20e0), dann Random(2): Boot 0x20 oder
    // 0x21 mit Heimat (bx, by) anlegen (seg18:2c04); angelegt: Sprite-Karte an (bx, by) + 1 (Byte, ohne 0xFF-Pruefung)
    void SpecialBoats(int bx, int by) {
        for (int k = 1; k <= 5; k++) {
            int x, y;
            if (!Ring(bx, by, [&](int a, int b) { return WaterSpot(a, b); }, x, y, 15)) continue;
            const int r = rng.Int(2);
            if (r != 0 && r != 1) continue;
            if (CreateVehicle(r == 0 ? 0x20 : 0x21, x, y, bx, by)) Put(cellMap, bx, by, (Get(cellMap, bx, by) + 1) & 0xff);
        }
    }
    // Monatsscheibe 0x78 (seg2:1bf7): Betriebe 0x1A, 0x0A, 0x1B (Autos) und 0x6D (Boote)
    void VehicleSlice() {
        for (const save::Bytes& e : map.game.lists[2]) {
            switch (e[0]) {
            case 0x1a: BusinessVehicle(e, rng.Int(2) == 0 ? 0x11 : 0x12, false); break;
            case 10:   BusinessVehicle(e, rng.Int(2) == 0 ? 0x15 : 0x16, false); break;
            case 0x1b: BusinessVehicle(e, rng.Int(2) == 0 ? 0x13 : 0x14, false); break;
            case 0x6d: BusinessVehicle(e, rng.Int(2) == 0 ? 0x20 : 0x21, true); break;
            default: break;
            }
        }
    }

    // seg19:2373: Wale, Haie und Sprites der sichtbaren Gebaeude (je Takt bei DS:0054, DS:0056 = 1, DS:0055)
    void SpawnVisible() {
        if (map.game.U8(DS_SPRITES_ON) == 0) return;
        const int sx = rng.Int(250), sy = rng.Int(250);
        if (Shape(sx, sy) == 0x10 && Ground(sx, sy) == 2 && (int16_t)map.game.U16(0x6ff0) < 10 && !Has(3, sx, sy)) {
            Create(3, sx, sy); AddDs(0x6ff0, 1);
        }
        const int wx = rng.Int(250), wy = rng.Int(250);
        if (Shape(wx, wy) == 0x10 && Ground(wx, wy) == 2 && (int16_t)map.game.U16(0x6fee) < 10 && !Has(2, wx, wy)) {
            Create(2, wx, wy); AddDs(0x6fee, 1);
        }
        const save::Bytes& cells = map.game.Ds(0x5536);
        const save::Bytes& vo = map.game.Ds(0x5530); const int ox = (int16_t)(vo[0] | vo[1] << 8), oy = (int16_t)(vo[2] | vo[3] << 8);
        for (int a = 0; a <= 0x3c; a++)
            for (int b = 0; b <= 10; b++) {
                const size_t p = (size_t)b * 0xf4 + (size_t)a * 4;
                if (p + 4 > cells.size()) continue;
                const int x = (int16_t)(cells[p] | cells[p + 1] << 8) + ox, y = (int16_t)(cells[p + 2] | cells[p + 3] << 8) + oy;
                if (!(x < 0xfa && x > 0 && y < 0xfa && y > 0)) continue;
                const int o = Obj(x, y);
                if (o == 0x70) {
                    if (Var(x, y) != 0) continue;
                    const int px = kOffset[view][1][0] + x, py = kOffset[view][1][1] + y;
                    for (int k = 0x4d; k <= 0x50; k++) if (!Has(k, px, py)) Create(k, x, y);
                } else if (o == 0x7c || o == 0x7b) {
                    if (Var(x, y) == 0 && !Has(0x41, x, y)) Create(0x41, x, y);
                } else if (o == 0x1f) {
                    if (Var(x, y) == 0 && rng.Int(0x32) == 1 && !Has(0x26, x, y)) Create(0x26, x, y);
                } else if (o < 0x28 || o > 0x33) {
                    if (o > 0x57 && o < 0x6c) {
                        if (rng.Int(500) == 1 && Visible(x, y))                         // seg19:2b58/2b66: Moewe/Brandung
                            audio::Sound(rng.Int(2) == 0 ? audio::SND_MOEWE : audio::SND_BRANDUNG);
                        if (o > 0x67 && Var(x, y) == 0) {
                            const int dx = DsW(0x31e0 + view * 16 + o * 4), dy = DsW(0x31e2 + view * 16 + o * 4);
                            if (rng.Int(10) == 1 && !Has(0x33, dx + x, dy + y)) Create(0x33, x, y);
                        }
                    }
                } else if (rng.Int(100) == 1) {
                    const int v = Var(x, y);
                    auto run = [&](bool cond, int len, int kind) {
                        if (!cond) return;
                        runwayLength = len;
                        if (!Has(kind, x, y)) Create(kind, x, y);
                    };
                    switch (o) {
                    case 0x28: run(v == 5, 3, 0x3a); break;
                    case 0x29: run(v == 5, 3, 0x39); break;
                    case 0x2a: if (rng.Int(2) == 1) run(v == 3, 4, 0x3a); else run(v == 0xb, 4, 0x3a); break;
                    case 0x2b: if (rng.Int(2) == 1) run(v == 9, 4, 0x39); else run(v == 0xb, 4, 0x39); break;
                    case 0x2c: run(v == 7, 4, 0x38); break;
                    case 0x2d: run(v == 7, 4, 0x37); break;
                    case 0x2e: if (rng.Int(2) == 1) run(v == 5, 6, 0x38); else run(v == 0x11, 6, 0x38); break;
                    case 0x2f: if (rng.Int(2) == 1) run(v == 0xf, 6, 0x37); else run(v == 0x11, 6, 0x37); break;
                    case 0x30: run(v == 0xe, 5, 0x36); break;
                    case 0x31: run(v == 0xe, 5, 0x35); break;
                    case 0x32: if (rng.Int(2) == 1) run(v == 6, 7, 0x36); else run(v == 0x22, 7, 0x36); break;
                    case 0x33: if (rng.Int(2) == 1) run(v == 0x1e, 7, 0x35); else run(v == 0x22, 7, 0x35); break;
                    default: break;
                    }
                }
            }
    }

    // seg18:0324(y, x, kind) fuer die gewoehnlichen Arten: erster freier Datensatz ab 0x2F
    void Create(int kind, int x, int y) {
        const int top = Top();
        bool grew = false;
        for (int i = FIRST_FREE; i <= top; i++) {
            if (spr[(size_t)i * REC + SPR_KIND] != 0 || i >= LIMIT) continue;
            const bool tail = kind == 0x19 || kind == 0x25 || kind == 0x2a || kind == 0x46 || (kind >= 0x2b && kind <= 0x2d);
            if (map.game.U8(DS_SPRITES_ON) != 0 && !tail) {
                if (Fill(i, kind, x, y)) st.created++; else st.incomplete++;
            }
            if (kind == 0x19 || kind == 0x25) {                  // Nachlauf von seg18:0324, ohne Pruefung von DS:0055
                const int f = kind == 0x19 ? 0xdb : 0x14b;
                B(i, SPR_KIND) = (uint8_t)kind; SetW(i, SPR_X, x); SetW(i, SPR_Y, y);
                B(i, SPR_FLAG_A) = 1; B(i, SPR_FLAG_B) = 0; B(i, SPR_FLAG_C) = 1;
                SetW(i, SPR_STATE, 0); SetL(i, SPR_COUNT, 8); SetW(i, SPR_FRAME, f);
                SetW(i, SPR_OFF_X, 0x1f - FrameW(f) / 2);
                SetW(i, SPR_OFF_Y, 0x10 - FrameH(f) / 2);
                if (Visible(x, y)) {                            // seg18:2212/2220 Explosion, seg18:234e/235c Abriss
                    const int r = rng.Int(2);
                    audio::Sound(kind == 0x19 ? (r == 0 ? audio::SND_EXPLO1 : audio::SND_EXPLO2) : (r == 0 ? audio::SND_CRASH : audio::SND_ABRISS));
                }
                st.created++;
            } else if (kind >= 0x2b && kind <= 0x2d) {           // Oelflecken (seg21:074d)
                Init(i, x, y, 0, 0, (kind - 0x2b) * 3 + 399, kind, 0x1e);
                B(i, SPR_FLAG_B) = 0;
                Put(cellMap, x, y, kind);
                st.created++;
            } else if (kind == 0x2a || kind == 0x46) {           // Hinweismarke / Meldungsmarke (seg18:2364 / 23a9)
                Init(i, x, y, 0, 0, ViewShape(x, y) + 0x17c, kind, kind == 0x2a ? 10 : 100);
                B(i, SPR_FLAG_B) = 1;
                st.created++;
            }
            if (i == top) grew = true;
            break;
        }
        if (grew && top < LIMIT) {
            save::Bytes& t = map.game.Ds(DS_SPRITE_TOP);
            t[0] = (uint8_t)(top + 1); t[1] = (uint8_t)((top + 1) >> 8);
        }
    }

    // seg18:2496: Flugzeuge (Arten 7..9, Schatten im Datensatz + 100) und Art 0x2E, Datensaetze 0x578..0x5DC
    void CreateAir(int kind, int x, int y) {
        if (map.game.U8(DS_SPRITES_ON) == 0) return;
        for (int i = LIMIT; i <= AIR_LAST; i++) {
            if (spr[(size_t)i * REC + SPR_KIND] != 0) continue;
            const int j = i + PARTNER;
            if (kind == 0x2e) {
                SetW(i, SPR_GOAL_X, 3); B(i, SPR_KIND) = 0x2e; SetW(i, SPR_X, x); SetW(i, SPR_Y, y);
                B(i, SPR_FLAG_A) = 1; B(i, SPR_FLAG_B) = 1; B(i, SPR_FLAG_C) = 1;
                const int dir = rng.Int(8);
                SetW(i, SPR_DIR, dir); SetW(i, SPR_STATE, 0x14); SetL(i, SPR_COUNT, kCount2e[dir]);
                SetW(i, SPR_FRAME, 0x198); SetW(i, SPR_EXTRA, 0);
                B(j, SPR_KIND) = 0x2f; SetW(j, SPR_X, x); SetW(j, SPR_Y, y); SetW(j, SPR_DIR, dir);
                SetW(j, SPR_OFF_X, 0); SetW(j, SPR_STATE, 0); SetL(j, SPR_COUNT, 0); SetW(j, SPR_OFF_Y, 0);
                B(j, SPR_FLAG_A) = 1; B(j, SPR_FLAG_B) = 1; B(j, SPR_FLAG_C) = 1;
                if (Place2e(i)) st.created++; else st.incomplete++;
                Mark(x, y, 1);
                return;
            }
            const int o = Obj(x, y) - 0x28;
            if (o < 0 || o >= 12) return;                      // seg19:1a25 ruft nur fuer 0x28..0x33
            const int16_t* a = kAirport[o];
            SetW(i, SPR_DIR, a[4]);
            if (a[4] == 0x19 || a[4] == 0x1f) {
                const int side = rng.Int(2) == 1 ? 0 : 5;
                const int lift = (0xdc - (MaxHeight(x, y) - 1) * 9) / 0x18;
                if (a[4] == 0x19) { SetW(i, SPR_GOAL_X, lift + x + a[side]); SetW(i, SPR_GOAL_Y, a[side + 1] + y); }
                else              { SetW(i, SPR_GOAL_X, a[side] + x);        SetW(i, SPR_GOAL_Y, lift + y + a[side + 1]); }
                SetW(i, SPR_HOME_X, a[side] + x); SetW(i, SPR_HOME_Y, a[side + 1] + y);
            }
            B(i, SPR_KIND) = (uint8_t)kind;
            int cx, cy;
            Corner(W(i, SPR_GOAL_X), W(i, SPR_GOAL_Y), cx, cy);
            SetW(i, SPR_X, cx); SetW(i, SPR_Y, cy); SetW(i, SPR_OFF_X, 0); SetW(i, SPR_OFF_Y, -5);
            B(i, SPR_FLAG_A) = 1; B(i, SPR_FLAG_B) = 1; B(i, SPR_FLAG_C) = 1;
            SetW(i, SPR_STATE, 0); SetL(i, SPR_COUNT, 0);
            SetW(i, SPR_FRAME, (kind - 7) * 8 + 0x6b); SetW(i, SPR_EXTRA, 0xdc);
            B(j, SPR_KIND) = (uint8_t)(kind + 3);
            SetW(j, SPR_X, cx); SetW(j, SPR_Y, cy); SetW(j, SPR_DIR, a[4]); SetW(j, SPR_OFF_X, 0); SetW(j, SPR_STATE, 0);
            SetW(j, SPR_FRAME, (kind - 7) * 8 + 0x83); SetL(j, SPR_COUNT, 0); SetW(j, SPR_OFF_Y, 0);
            B(j, SPR_FLAG_A) = 1; B(j, SPR_FLAG_B) = 1; B(j, SPR_FLAG_C) = 1;
            st.created++;
            return;
        }
    }

    // seg18:75de(i): Bild und Versatz der Art 0x2E und ihres Partners (Datensatz + 100) aus dem Schritt auf der
    // Schiene. DS:6FC6 (ANIMDAT4) liefert die Richtung des Schritts, Ptr(0x6FE2) die Lage in der Zelle.
    bool Place2e(int i) {
        static const uint8_t kDirView[4][8] = {            // DS:33F0: Richtung je Blickrichtung
            { 0, 1, 2, 3, 4, 5, 6, 7 }, { 6, 7, 0, 1, 2, 3, 4, 5 }, { 4, 5, 6, 7, 0, 1, 2, 3 }, { 2, 3, 4, 5, 6, 7, 0, 1 } };
        static const uint8_t kPathView[4][16] = {          // DS:3430: Bahn in Ptr(0x6FE2) je Blickrichtung
            { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 }, { 6, 7, 0, 1, 2, 3, 4, 5, 6, 14, 2, 0, 9, 4, 15, 12 },
            { 4, 5, 6, 7, 0, 1, 2, 3, 4, 15, 8, 6, 14, 2, 12, 9 },    { 2, 3, 4, 5, 6, 7, 0, 1, 11, 12, 6, 4, 15, 0, 9, 14 } };
        const save::Bytes& paths = map.game.Ptr(DS_PATHS_2E);
        const int j = i + PARTNER, dir = W(i, SPR_DIR), step = W(i, SPR_COUNT);
        const size_t rail = (size_t)dir * 16 + (size_t)step;
        if (dir < 0 || dir > 7 || step < 0 || rail >= gd.animRails.size()) return false;
        const int look = kDirView[view][gd.animRails[rail][2] & 7];
        const int frame = look + 0x198 + ((W(i, SPR_EXTRA) + step) & 1) * 8;
        const size_t p = (size_t)kPathView[view][dir] * 0xba + (size_t)step * 6;
        if ((size_t)frame >= gd.animFrames.size() || p + 4 > paths.size()) return false;
        const int halfW = gd.animFrames[(size_t)frame][1] / 2, halfH = gd.animFrames[(size_t)frame][0] / 2;
        const int px = (int16_t)(paths[p] | paths[p + 1] << 8), py = (int16_t)(paths[p + 2] | paths[p + 3] << 8);
        SetW(i, SPR_FRAME, frame);
        SetW(i, SPR_OFF_X, px - halfW);
        SetW(i, SPR_OFF_Y, py - W(i, SPR_EXTRA) - 5 + MaxHeight(W(i, SPR_X), W(i, SPR_Y)) - halfH);
        SetW(j, SPR_FRAME, look + 0x1a8);
        SetW(j, SPR_OFF_X, px - halfW);
        SetW(j, SPR_OFF_Y, py - halfH + 5);
        return true;
    }

    // Sprite der Art kind fuer das Gebaeude in (x, y), wenn in der Pruefzelle noch keines dieser Art steht
    void Send(int kind, int x, int y, int off) {
        int cx = x, cy = y;
        if (off >= 0) { cx += kOffset[view][off][0]; cy += kOffset[view][off][1]; }
        if (!Has(kind, cx, cy)) Create(kind, x, y);
    }

    void Spawn(int x, int y) {
        st.calls++;
        const int o = Obj(x, y);
        struct Rule { uint8_t obj; uint8_t kind; int8_t off; bool needAnchor; };
        static const Rule rules[] = {
            { 0x07, 0x04, -1, false }, { 0x3a, 0x42, -1, false }, { 0x06, 0x43, -1, false }, { 0x57, 0x30, -1, false },
            { 0x4e, 0x31, 0, true },   { 0x50, 0x32, 1, true },   { 0x46, 0x34, 1, true },   { 0x4a, 0x3b, 0, true },
            { 0x37, 0x3c, 1, true },   { 0x26, 0x3d, 1, true },   { 0x38, 0x3e, 2, true },   { 0x27, 0x40, 1, true },
            { 0x40, 0x3f, 0, true },   { 0x20, 0x1a, 0, true },   { 0x21, 0x1b, 0, true },   { 0x14, 0x27, -1, false },
            { 0x48, 0x28, 0, true },   { 0x39, 0x29, -1, false } };
        for (const Rule& r : rules)
            if (r.obj == o) {
                if (r.needAnchor && Var(x, y) != 0) return;    // nur die Ankerzelle (Variante 0)
                Send(r.kind, x, y, r.off);
                return;
            }
        if (o == 0x49) { if (Var(x, y) == 0) Send(rng.Int(2) == 1 ? 0x44 : 0x45, x, y, 0); return; }
        if (o == 0x41) { if (Var(x, y) == 0) Send(0x47 + rng.Int(6), x, y, 0); return; }
        if (o == 0x45) { if (Var(x, y) == 0) Send(0x1c + rng.Int(4), x, y, 1); return; }
        if (o == 0x17) {                                       // seg1:3d54(0, y, x): Sprite-Karte der Zelle
            if (Inner(x, y) && cellMap[(size_t)x * MAPN + y] == 0xff) CreateAir(0x2e, x, y);
            return;
        }
        if (o >= 0x28 && o <= 0x33) {                          // Flugplaetze
            if (rng.Int(35) != 12) return;
            if (Var(x, y) != 0) return;
            const int kind = 7 + rng.Int(3);
            if (!Has(kind, x, y)) CreateAir(kind, x, y);
            return;
        }
        if (o >= 0x58 && o <= 0x6b) {
            if (rng.Int(30) >= 1) return;
            if (Var(x, y) != 0) return;
            const int kind = 0x22 + rng.Int(3);
            if (!Any(x, y)) Create(kind, x, y);
            return;
        }
    }

#include "sprite_move.inc"
};

int S16(const save::Bytes& b, size_t o) { return (int16_t)(b[o] | b[o + 1] << 8); }

Ctx MakeCtx(save::MapFile& map, const data::GameData& gd, Random& rng, SpawnStats& st) {
    save::SaveGame& g = map.game;
    return Ctx{ map, gd, rng, st, g.Ptr(DS_SPRITES), g.Ptr(DS_SPRITE_MAP), g.Ptr(DS_OBJECT), g.Ptr(DS_VARIANT),
                g.Ptr(DS_HEIGHT), g.U8(DS_VIEW) & 3, g.Ptr(0x5520), g.Ptr(0x5504), g.Ptr(0x550c) };
}

}

void SpawnForBuilding(save::MapFile& map, const data::GameData& gd, Random& rng, int x, int y, SpawnStats& st) {
    Ctx c = MakeCtx(map, gd, rng, st);
    c.Spawn(x, y);
}

SpawnStats VisitorStep(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng, int phase) {
    SpawnStats st;
    Ctx c = MakeCtx(map, gd, rng, st);
    save::SaveGame& g = map.game;
    // Liste 1 (Unterkuenfte): Belegung in Prozent = Gaeste * 100 div Kapazitaet (HAUSDATA Spalte 3)
    for (const save::Bytes& e : g.lists[LIST_LODGING]) {
        const int x = S16(e, 3), y = S16(e, 5);
        if ((x + y) % 30 != phase) continue;
        const int32_t cap = (size_t)e[0] < h.info.size() ? (int32_t)(int16_t)h.info[(size_t)e[0]][3] : 0;
        const int32_t pct = cap != 0 ? (int32_t)S16(e, 0x10) * 100 / cap : 0;     // cap = 0: im Original Laufzeitfehler
        st.rolls++;
        if ((int32_t)rng.Int(100) < pct) c.Spawn(x, y);
    }
    // Liste 2 (Betriebe): Auslastung (Byte 0x15) in Prozent
    for (const save::Bytes& e : g.lists[LIST_BUSINESS]) {
        const int x = S16(e, 3), y = S16(e, 5);
        if ((int32_t)x * y % 30 != phase) continue;
        st.rolls++;
        if (rng.Int(100) < e[0x15]) c.Spawn(x, y);
    }
    return st;
}

void MoveSprites(save::MapFile& map, const data::GameData& gd, Random& rng, SpawnStats& st, const data::HouseTables* h) {
    Ctx c = MakeCtx(map, gd, rng, st);
    c.houses = h;
    c.MoveAll();
}

void ClearCellSprites(save::MapFile& map, const data::GameData& gd, Random& rng, int x, int y, SpawnStats& st) {
    Ctx c = MakeCtx(map, gd, rng, st);
    c.ClearCell(x, y);
}

void RemoveVehiclesOf(save::MapFile& map, const data::GameData& gd, Random& rng, int x, int y, SpawnStats& st) {
    Ctx c = MakeCtx(map, gd, rng, st);
    c.RemoveVehiclesAt(x, y);
}

void MoneySprite(save::MapFile& map, int32_t amount, int x, int y) {
    save::Bytes& spr = map.game.Ptr(DS_SPRITES);
    for (int i = 0x24; i <= 0x2e; i++) {
        const size_t p = (size_t)i * REC;
        if (p + REC > spr.size() || spr[p + SPR_KIND] != 0) continue;
        auto w = [&](int o, int v) { spr[p + (size_t)o] = (uint8_t)v; spr[p + (size_t)o + 1] = (uint8_t)(v >> 8); };
        spr[p + SPR_KIND] = 1; w(SPR_X, x); w(SPR_Y, y); w(SPR_OFF_Y, 0xf);
        spr[p + SPR_FLAG_A] = 1; spr[p + SPR_FLAG_B] = 1; spr[p + SPR_FLAG_C] = 1;
        w(SPR_STATE, 0); w(SPR_COUNT, amount & 0xffff); w(SPR_COUNT + 2, (int)((uint32_t)amount >> 16)); w(SPR_FRAME, 0);
        return;
    }
}

void CreateSprite(save::MapFile& map, const data::GameData& gd, Random& rng, int kind, int x, int y) {
    SpawnStats st;
    Ctx c = MakeCtx(map, gd, rng, st);
    c.Create(kind, x, y);
}

bool AnySpriteAt(save::MapFile& map, int x, int y) {
    const save::Bytes& spr = map.game.Ptr(DS_SPRITES);
    const int top = (int16_t)map.game.U16(DS_SPRITE_TOP);
    for (int i = FIRST_FREE; i <= top && (size_t)(i + 1) * REC <= spr.size(); i++) {
        const size_t p = (size_t)i * REC;
        if (spr[p + SPR_KIND] != 0 && (int16_t)(spr[p] | spr[p + 1] << 8) == x && (int16_t)(spr[p + 2] | spr[p + 3] << 8) == y) return true;
    }
    return false;
}

void FreeSpritesAt(save::MapFile& map, const data::GameData& gd, int x, int y) {
    save::Bytes& c1 = map.game.Ptr(0x551c);
    save::Bytes& c2 = map.game.Ptr(0x5520);
    const size_t c = (size_t)x * MAPN + (size_t)y;
    if (c >= c1.size() || (c1[c] == 0xff && c2[c] == 0xff)) return;
    const int top = (int16_t)map.game.U16(DS_SPRITE_TOP);
    if (top <= 0x2e) return;
    SpawnStats st; Random r;
    Ctx ctx = MakeCtx(map, gd, r, st);
    save::Bytes& spr = map.game.Ptr(DS_SPRITES);
    for (int i = FIRST_FREE; i <= top && (size_t)(i + 1) * REC <= spr.size(); i++) {
        const size_t p = (size_t)i * REC;
        if ((int16_t)(spr[p] | spr[p + 1] << 8) != x || (int16_t)(spr[p + 2] | spr[p + 3] << 8) != y) continue;
        ctx.Free(i);
        c1[c] = 0xff; c2[c] = 0xff;
    }
}

void FreeOilSprites(save::MapFile& map, const data::GameData& gd) {
    SpawnStats st; Random r;
    Ctx ctx = MakeCtx(map, gd, r, st);
    save::Bytes& spr = map.game.Ptr(DS_SPRITES);
    save::Bytes& c1 = map.game.Ptr(0x551c);
    const int top = (int16_t)map.game.U16(DS_SPRITE_TOP);
    for (int i = FIRST_FREE; i <= top && (size_t)(i + 1) * REC <= spr.size(); i++) {
        const size_t p = (size_t)i * REC;
        const int k = spr[p + SPR_KIND];
        if (k < 0x2b || k > 0x2d) continue;
        ctx.Free(i);
        const int x = (int16_t)(spr[p] | spr[p + 1] << 8), y = (int16_t)(spr[p + 2] | spr[p + 3] << 8);
        const long q = (long)x * MAPN + y;
        if (q >= 0 && (size_t)q < c1.size()) c1[(size_t)q] = 0xff;
    }
}

void ReorientSprites(save::MapFile& map, const data::GameData& gd) {
    SpawnStats st; Random r;
    Ctx c = MakeCtx(map, gd, r, st);
    c.Reorient();
}

void SetSpritesShown(save::MapFile& map, bool on) {
    save::Bytes& spr = map.game.Ptr(0x6fd6);
    const int top = (int16_t)map.game.U16(DS_SPRITE_TOP);
    for (int i = 0x2f; i <= top; i++) {
        const size_t p = (size_t)i * 40;
        if (p + 40 > spr.size()) break;
        const int k = spr[p + 0x17];
        if (k == 6 || k == 0x2a || k == 0x46 || k == 1 || k == 0x19 || k == 0x25 || k == 0x2b || k == 0x2c || k == 0x2d) continue;
        spr[p + 0x16] = on ? 1 : 0;
    }
}

void ClearMarkerSprites(save::MapFile& map) {
    save::Bytes& spr = map.game.Ptr(DS_SPRITES);
    for (int i = 0; i <= 0x23 && (size_t)(i + 1) * REC <= spr.size(); i++) spr[(size_t)i * REC + SPR_KIND] = 0;
}

void SpecialBoats(save::MapFile& map, const data::GameData& gd, Random& rng, int x, int y, SpawnStats& st) {
    Ctx c = MakeCtx(map, gd, rng, st);
    c.SpecialBoats(x, y);
}

void FreeWorkerSprites(save::MapFile& map, const data::GameData& gd, int b, int x, int y) {
    SpawnStats st; Random r;
    Ctx c = MakeCtx(map, gd, r, st);
    const auto& nr = (size_t)b < gd.hausNr.size() ? gd.hausNr[(size_t)b] : gd.hausNr[0];
    const int w = nr.size() > 3 ? nr[3] : 1, h = nr.size() > 4 ? nr[4] : 1;
    for (int i = FIRST_FREE; i <= 0x578 && (size_t)(i + 1) * REC <= c.spr.size(); i++) {   // bis 0x578, nicht bis zur Grenze
        const int sx = c.W(i, SPR_X), sy = c.W(i, SPR_Y);
        if (sx < x || sx >= x + w || sy < y || sy >= y + h) continue;
        if (c.Kind(i) == 0x26) c.Free(i);
    }
}

void FreeSpritesOfKind(save::MapFile& map, const data::GameData& gd, int lo, int hi) {
    SpawnStats st; Random r;
    Ctx c = MakeCtx(map, gd, r, st);
    const int top = c.Top();
    for (int i = FIRST_FREE; i <= top; i++)
        if (c.Kind(i) >= lo && c.Kind(i) <= hi) c.Free(i);
}

void VehicleSlice(save::MapFile& map, const data::GameData& gd, Random& rng, SpawnStats& st) {
    Ctx c = MakeCtx(map, gd, rng, st);
    c.VehicleSlice();
}

void SpawnVisibleSprites(save::MapFile& map, const data::GameData& gd, Random& rng, SpawnStats& st) {
    Ctx c = MakeCtx(map, gd, rng, st);
    c.SpawnVisible();
}

}
