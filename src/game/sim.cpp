#include "sim.h"
#include "ai.h"
#include "build.h"
#include "sprites.h"
#include "actions.h"
#include <string>
#include "demolish.h"
#include "sabotage.h"
#include "specials.h"
#include "../render/sprite_draw.h"
#include "../data/files.h"
#include <algorithm>
#include <climits>
#include <cstdint>
#include <vector>

namespace game {

using save::MAPN;

enum : uint16_t {
    DS_PAUSE = 0x0067,          // Byte, != 0: Spiel angehalten (erstes Feld des Spielstands)
    DS_SPEED = 0x0096,          // Longint, Geschwindigkeit: ein Tag = 6 x Wert Takte
    DS_MESSAGE_TICKS = 0x009a,  // Integer, Resttakte der Meldung in der Infoleiste
    DS_QUAKE = 0x0087,          // Byte, 1: Erdbeben laeuft (Fenster wackelt)
    DS_PHASE30 = 0x009e,        // Integer, laeuft je Takt 0..29 (auch in der Pause)
    DS_SITE_DAY = 0x4a88,       // Word, Tag des letzten Durchlaufs von seg2:5212
    DS_DAY_STEP = 0x4a84,       // Longint, Zaehler der uebrigen Aufrufe von seg2:5307 im Monat
    DS_OBJECT = 0x5508, DS_VARIANT = 0x5510, DS_GROUND = 0x5504
};
enum { LIST_SITES = 3, SITE_X = 1, SITE_Y = 3, SITE_REST = 5, SITE_BUILDING = 7 };

static int S16(const save::Bytes& b, size_t o) { return (int16_t)(b[o] | b[o + 1] << 8); }
static void W16(save::Bytes& b, size_t o, int v) { b[o] = (uint8_t)v; b[o + 1] = (uint8_t)(v >> 8); }
static int32_t S32(const save::Bytes& b) { return (int32_t)(b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24); }
static void W32(save::Bytes& b, int32_t v) { for (int k = 0; k < 4; k++) b[(size_t)k] = (uint8_t)((uint32_t)v >> (8 * k)); }

// seg7:0382 / seg7:0397 / seg7:03ac: Tag, Monat, Jahr aus dem Datumssatz DS:65D6 (+4, +5, +6)
Date GetDate(const save::SaveGame& g) {
    const save::Bytes& r = g.raw4;
    return Date{ r[0], r[1], r[2] | r[3] << 8 };
}

void NextDay(save::SaveGame& g) {
    // DS:174B, Index (Jahr mod 4) * 12 + Monat; im Original aus dem Datensegment gelesen
    static const uint8_t kMonthDays[49] = {
        0, 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31,
           31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31,
           31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31,
           31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    save::Bytes& r = g.raw4;
    r[0]++;
    const unsigned year = (unsigned)(r[2] | r[3] << 8);
    const unsigned idx = (year % 4) * 12 + r[1];
    const uint8_t len = idx < 49 ? kMonthDays[idx] : 0;   // groessere Monatswerte kommen im Original nicht vor
    if (len < r[0]) {
        r[0] = 1;
        if (++r[1] > 12) {
            const unsigned y = year + 1;
            r[2] = (uint8_t)y; r[3] = (uint8_t)(y >> 8);
            r[1] = 1;
        }
    }
}

// ---------------------------------------------------------------- seg16:0eda, Buchfuehrung je Insel
// Listen im Spielstand: 0 = Inseln (868 Bytes), 1 = Unterkuenfte (44 Bytes), 2 = uebrige Betriebe (27 Bytes).
// Zeiger in den Datensaetzen (Nachfolger, Unterlisten der Insel) kann der Port nicht nachbilden; er schreibt 0.
enum { LIST_ISLANDS = 0, LIST_LODGING = 1, LIST_BUSINESS = 2 };
enum { ISLAND_COUNT_9_10 = 2, ISLAND_LODGING_SUM = 0x22, ISLAND_CLASS1 = 0x4e, ISLAND_CLASS2 = 0xc6,
       ISLAND_SIZE_KIND6 = 0x354, ISLAND_SIZE_OTHER = 0x356 };
enum : uint16_t { DS_TOTALS = 0x6f20,        // Zeiger auf die Summen ueber alle Inseln (411 Bytes)
                  DS_ROAD_VALUE = 0x6508 };  // 6 Bytes: Wert je Abstand zur naechsten Strasse, Index -1..4
enum { TOTALS_COUNT_9_10 = 0, TOTALS_LODGING_SUM = 2, TOTALS_CLASS1 = 0x2e, TOTALS_CLASS2 = 0xa6 };

static int32_t S32At(const save::Bytes& b, size_t o) { return (int32_t)(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24); }
static void W32At(save::Bytes& b, size_t o, int32_t v) { for (int k = 0; k < 4; k++) b[o + (size_t)k] = (uint8_t)((uint32_t)v >> (8 * k)); }

// DS:1341: Buchungsklasse je Bauart 0..10 (HAUSDATA Spalte 5)
int BookingClass(int kind) {
    // Bauart 11 liest im Original das Byte hinter der Tabelle (DS:134C[0] = 2), zaehlt also zur Klasse 2.
    static const uint8_t t[12] = { 0, 0, 1, 1, 2, 2, 2, 3, 1, 2, 2, 2 };
    return kind >= 0 && kind <= 11 ? t[kind] : 3;
}
// seg3:2493: Spalte der Summentabellen fuer Gebaeude b (10 = keine eigene Spalte)
int BookingColumn(const data::HouseTables& h, int b) {
    static const uint8_t byKind[11] = { 2, 0, 0, 1, 3, 4, 5, 10, 2, 6, 6 };   // DS:134C[Bauart], benutzt fuer 2..10
    const int kind = h.info[(size_t)b][5], cls = BookingClass(kind);
    if (cls < 1 || cls > 2) return 10;
    if (kind >= 2 && kind <= 10) return byKind[kind];
    if (kind == 11) return b == 0x1c ? 9 : b == 0x20 ? 7 : b == 0x21 ? 8 : 10;
    return 10;
}

// seg7:15d2: Zaehlt die Zelle als Anschluss? Auf derselben Insel und entweder Strasse (Bodentyp 10..58)
// oder ein Gebaeude der Bauart 9 oder 10.
static bool IsConnection(const save::MapFile& map, const data::HouseTables& h, int island, int cx, int cy) {
    if (!save::MapFile::InMap(cx, cy) || IslandAt(map, cx, cy) != island) return false;
    const size_t c = (size_t)cx * MAPN + cy;
    if (map.ground[c] >= 0x0a && map.ground[c] <= 0x3a) return true;
    const int o = map.object[c];
    if (o > 0x7f) return false;
    const int kind = h.info[(size_t)o][5];
    return kind == 9 || kind == 10;
}

// seg7:1706: Abstand 1..4 des Rechtecks (x1,y1)-(x2,y2) zum naechsten Anschluss, -1 wenn keiner in Reichweite.
// Der Ring wird immer ganz abgesucht; fuer das Ergebnis zaehlt nur, in welchem Ring etwas liegt.
static int ConnectionDistance(const save::MapFile& map, const data::HouseTables& h, int x1, int y1, int x2, int y2) {
    const int island = IslandAt(map, x1, y1);                   // seg7:1706: Insel der linken oberen Zelle (seg7:1e62)
    for (int r = 1; r < 5; r++) {
        bool found = false;
        for (int a = x1 - r; a <= x2 + r; a++)
            if (IsConnection(map, h, island, a, y1 - r) || IsConnection(map, h, island, a, y2 + r)) found = true;
        for (int b = y1 - r + 1; b <= y2 + r - 1; b++)
            if (IsConnection(map, h, island, x1 - r, b) || IsConnection(map, h, island, x2 + r, b)) found = true;
        if (found) return r;
    }
    return -1;
}

// Gemeinsamer Anfang der Eintraege in Liste 1 (seg14:1a08) und Liste 2 (seg14:1b3e)
static void InitEntry(save::Bytes& e, const save::MapFile& map, const data::GameData& gd, const data::HouseTables& h,
                      int b, int x, int y) {
    const std::vector<int>& nr = gd.hausNr[(size_t)b];
    const int dist = ConnectionDistance(map, h, x, y, x + nr[3] - 1, y + nr[4] - 1);
    e[0] = (uint8_t)b;
    e[1] = (uint8_t)h.info[(size_t)b][4];
    e[2] = map.game.Ds(DS_ROAD_VALUE)[(size_t)(dist + 1)];        // DS:6509[dist], dist = -1..4
    W16(e, 3, x); W16(e, 5, y);
    e[7] = 0x7f;
    // Bytes 8..11: Zeiger auf den Nachfolger (im Port 0); Words 12, 14, 16 = 0
}

// seg16:0eda ohne die Lage-Wirkung am Ende. island = Inselnummer der Ankerzelle (nicht 0).
static void RegisterBuilding(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h,
                             int island, int b, int x, int y) {
    save::SaveGame& g = map.game;
    save::Bytes* rec = nullptr;                                    // seg14:2591
    for (save::Bytes& r : g.lists[LIST_ISLANDS])
        if (r.size() >= 868 && (r[0] | r[1] << 8) == island) { rec = &r; break; }
    if (!rec) return;                                              // das Original setzt die Insel voraus
    save::Bytes& totals = g.Ptr(DS_TOTALS);
    const int kind = h.info[(size_t)b][5], capacity = (int16_t)h.info[(size_t)b][3];
    const int32_t income = (int32_t)h.prices[(size_t)b].income;

    // bebaute Flaeche (HAUSNR Word 5), getrennt nach Bauart 6 und Rest; 16-Bit-Ablage wie im Original
    const size_t sizeOfs = kind == 6 ? ISLAND_SIZE_KIND6 : ISLAND_SIZE_OTHER;
    W16(*rec, sizeOfs, (uint16_t)S16(*rec, sizeOfs) + (int16_t)gd.hausNr[(size_t)b][5]);

    switch (BookingClass(kind)) {
    case 0: {                                                      // Unterkunft: Liste 1
        save::Bytes e(44, 0);                                      // Bytes 0x17..0x2a laesst das Original unbelegt
        InitEntry(e, map, gd, h, b, x, y);
        W32At(e, 0x12, income); e[0x16] = 0x50; e[0x2b] = 0;
        g.lists[LIST_LODGING].insert(g.lists[LIST_LODGING].begin(), e);
        g.newLodgingFront++;
        W32At(*rec, ISLAND_LODGING_SUM, S32At(*rec, ISLAND_LODGING_SUM) + capacity);
        W32At(totals, TOTALS_LODGING_SUM, S32At(totals, TOTALS_LODGING_SUM) + capacity);
        break; }
    case 1: case 2: {                                              // Betrieb: Liste 2, Summen je Spalte
        save::Bytes e(27, 0);
        InitEntry(e, map, gd, h, b, x, y);
        W32At(e, 0x16, income);
        g.lists[LIST_BUSINESS].insert(g.lists[LIST_BUSINESS].begin(), e);
        g.newBusinessFront++;
        const size_t col = (size_t)BookingColumn(h, b);
        const bool wide = BookingClass(kind) == 1;                 // Klasse 1: Datensaetze zu 44 Bytes, Klasse 2: Longints
        const size_t io = wide ? ISLAND_CLASS1 + col * 0x2c : ISLAND_CLASS2 + col * 4;
        const size_t to = wide ? TOTALS_CLASS1 + col * 0x2c : TOTALS_CLASS2 + col * 4;
        if (io + 4 <= rec->size()) W32At(*rec, io, S32At(*rec, io) + capacity);
        if (to + 4 <= totals.size()) W32At(totals, to, S32At(totals, to) + capacity);
        break; }
    default: break;
    }
    if (kind == 9 || kind == 10) {                                 // erstes Gebaeude dieser Art auf der Insel zaehlt global
        (*rec)[ISLAND_COUNT_9_10]++;
        if ((*rec)[ISLAND_COUNT_9_10] == 1) W16(totals, TOTALS_COUNT_9_10, (uint16_t)S16(totals, TOTALS_COUNT_9_10) + 1);
    }
}

void UnregisterBuilding(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, int b, int x, int y) {
    save::SaveGame& g = map.game;
    const int island = IslandAt(map, x, y);
    if (island == 0) return;
    save::Bytes* rec = nullptr;                                    // seg14:2591
    for (save::Bytes& r : g.lists[LIST_ISLANDS])
        if (r.size() >= 868 && (r[0] | r[1] << 8) == island) { rec = &r; break; }
    if (!rec) return;
    save::Bytes& totals = g.Ptr(DS_TOTALS);
    const int kind = h.info[(size_t)b][5], capacity = (int16_t)h.info[(size_t)b][3];
    const size_t sizeOfs = kind == 6 ? ISLAND_SIZE_KIND6 : ISLAND_SIZE_OTHER;
    W16(*rec, sizeOfs, (uint16_t)S16(*rec, sizeOfs) - (int16_t)gd.hausNr[(size_t)b][5]);
    auto unlink = [&](std::vector<save::Bytes>& list) {          // seg14:1e6d / 1fe0: erster Eintrag mit dieser Zelle
        size_t& front = &list == &g.lists[LIST_LODGING] ? g.newLodgingFront : g.newBusinessFront;
        for (size_t k = 0; k < list.size(); k++)
            if (S16(list[k], 3) == x && S16(list[k], 5) == y) {
                list.erase(list.begin() + (long)k);
                if (k < front) front--;
                return;
            }
    };
    switch (BookingClass(kind)) {
    case 0:
        unlink(g.lists[LIST_LODGING]);
        W32At(*rec, ISLAND_LODGING_SUM, S32At(*rec, ISLAND_LODGING_SUM) - capacity);
        W32At(totals, TOTALS_LODGING_SUM, S32At(totals, TOTALS_LODGING_SUM) - capacity);
        break;
    case 1: case 2: {
        unlink(g.lists[LIST_BUSINESS]);
        const size_t col = (size_t)BookingColumn(h, b);
        const bool wide = BookingClass(kind) == 1;
        const size_t io = wide ? ISLAND_CLASS1 + col * 0x2c : ISLAND_CLASS2 + col * 4;
        const size_t to = wide ? TOTALS_CLASS1 + col * 0x2c : TOTALS_CLASS2 + col * 4;
        if (io + 4 <= rec->size()) W32At(*rec, io, S32At(*rec, io) - capacity);
        if (to + 4 <= totals.size()) W32At(totals, to, S32At(totals, to) - capacity);
        break; }
    default: break;
    }
    if (kind == 9 || kind == 10) {
        (*rec)[ISLAND_COUNT_9_10]--;
        if ((*rec)[ISLAND_COUNT_9_10] == 0) W16(totals, TOTALS_COUNT_9_10, (uint16_t)S16(totals, TOTALS_COUNT_9_10) - 1);
    }
    BuildingEffect(map, gd, h, true, b, x, y);                     // seg7:1d10(1, b, x, y)
}

// ---------------------------------------------------------------- seg3:129e, Palmen (Teilschritte 3 und 5)
// 30 zufaellige Zellen (x, y je 0..249). Die Variante einer Palmenzelle ist Bodenvariante * 10 + Stufe:
// Stufe 8 und 9 sind die beiden Jungpalmen, 0..7 die ausgewachsenen Arten (10 = HAUSNR Word 6 der Palme).
//   Palme, Stufe 8          -> Stufe 9
//   Palme, Stufe 9          -> eine der Arten 0..7 (Random(8))
//   Palme, ausgewachsen     -> stirbt mit 60 %: Zelle wieder leer, Bodenvariante zurueck, Lage-Wirkung weg
//   leere Zelle auf Sand, Gras oder Uebergang (Bodentyp 0, 1, 4; Menge DS:13B8) -> mit 30 % neue Jungpalme
// Die Palmenzahl der Insel (+0x354) zaehlt das Original nur beim Pflanzen hoch, beim Sterben nicht herunter.
void PalmStep(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng) {
    save::SaveGame& g = map.game;
    save::Bytes& object = g.Ptr(DS_OBJECT);
    save::Bytes& variant = g.Ptr(DS_VARIANT);
    const save::Bytes& ground = g.Ptr(DS_GROUND);
    const int per = (int16_t)gd.hausNr[PALM][6];
    if (per <= 0) return;
    for (int n = 1; n <= 30; n++) {
        const int x = rng.Int(250), y = rng.Int(250);
        const size_t c = (size_t)x * MAPN + y;
        if (object[c] == PALM) {
            const int stage = variant[c] % per;
            if (stage == 8) variant[c]++;
            else if (stage == 9) variant[c] = (uint8_t)(variant[c] - 9 + rng.Int(8));
            else if (rng.Int(100) < 60) {
                variant[c] = (uint8_t)(variant[c] / per);
                object[c] = NO_OBJECT;
                BuildingEffect(map, gd, h, true, PALM, x, y);          // seg7:1dc6(x, y, 12, 1)
            }
            // seg11:21f9: Zelle neu zeichnen (Oberflaeche)
        } else if (object[c] == NO_OBJECT) {
            const int t = ground[c];
            if (!(t == 0 || t == 1 || t == 4)) continue;
            if (rng.Int(100) >= 30) continue;
            // seg3:1129(y, x): Jungpalme pflanzen
            const int island = IslandAt(map, x, y);
            for (save::Bytes& r : g.lists[LIST_ISLANDS])
                if (r.size() >= 868 && (r[0] | r[1] << 8) == island) {
                    W16(r, ISLAND_SIZE_KIND6, (uint16_t)S16(r, ISLAND_SIZE_KIND6) + 1);
                    break;
                }
            object[c] = PALM;
            BuildingEffect(map, gd, h, false, PALM, x, y);             // seg7:1d10(x, y, 12, 0)
            variant[c] = (uint8_t)(variant[c] * per + 8);
            // seg11:21f9 Zelle neu zeichnen, seg24:1624 Uebersichtskarte (Oberflaeche)
        }
    }
}

// ---------------------------------------------------------------- seg2:1b4b, Strandleben (Teilschritt 4)
// Jede Unterkunft (Liste 1) hat bis zu fuenf Plaetze mit Strandleben (Objekt 36) in ihrer Naehe:
// Byte 0x2B = Anzahl, Plaetze k = 1..Anzahl als (x, y) bei 0x13 + 4k. Word 0x10 (Belegung) bestimmt die
// Sollzahl 0..5. Je Aufruf wird jede Unterkunft mit Random(30) = 0 um einen Schritt nachgestellt.
enum { STRANDLEBEN = 0x24, LODGE_GUESTS = 0x10, LODGE_SPOTS = 0x13, LODGE_SPOT_COUNT = 0x2b };
enum : uint16_t { DS_HEIGHT = 0x5500, DS_SHAPE = 0x550c, DS_OWNER = 0x5514 };

// seg2:179f: freier Strandplatz? Gleiche Insel, Sand, flach, leer, ohne Besitzer, Hoehe 1.
static bool IsBeachSpot(const save::MapFile& map, int island, int X, int Y) {
    if (!save::MapFile::InMap(X, Y) || IslandAt(map, X, Y) != island) return false;
    const size_t c = (size_t)X * MAPN + Y;
    return map.ground[c] == 0 && map.shape[c] == 16 && map.object[c] == NO_OBJECT && map.owner[c] == 0 && map.height[c] == 1;
}

// seg2:1848: naechster freier Strandplatz in den Ringen 1..6 um das Gebaeude bei (x,y). Reihenfolge wie im
// Original: je Ring erst die Spalten X = x-r .. x2+r (oben Y = y-r, dann unten Y = y2+r), danach die
// Zeilen Y = y-r+1 .. y2+r-1 (links X = x-r, dann rechts X = x2+r).
bool FindBeachSpot(const save::MapFile& map, const data::GameData& gd, int x, int y, int& outX, int& outY) {
    const int b = map.object[(size_t)x * MAPN + y];
    if ((size_t)b >= gd.hausNr.size()) return false;
    const int x2 = x + gd.hausNr[(size_t)b][3] - 1, y2 = y + gd.hausNr[(size_t)b][4] - 1;
    const int island = IslandAt(map, x, y);
    for (int r = 1; r <= 6; r++) {
        for (int X = x - r; X <= x2 + r; X++) {
            if (IsBeachSpot(map, island, X, y - r)) { outX = X; outY = y - r; return true; }
            if (IsBeachSpot(map, island, X, y2 + r)) { outX = X; outY = y2 + r; return true; }
        }
        for (int Y = y - r + 1; Y <= y2 + r - 1; Y++) {
            if (IsBeachSpot(map, island, x - r, Y)) { outX = x - r; outY = Y; return true; }
            if (IsBeachSpot(map, island, x2 + r, Y)) { outX = x2 + r; outY = Y; return true; }
        }
    }
    return false;
}

// ---- Teilschritt 1: Ereignistabelle des Szenarios (seg3:3084) ------------------------------------------------

enum : uint16_t {
    DS_EVENT_FLAG = 0x0065,     // Byte, != 0: Ereignisse der Art 2 (Katastrophen) sind eingeschaltet
    DS_EVENT_DAY = 0x653a,      // Longint, Tageszaehler der Ereignistabelle
    DS_EVENTS = 0x6536,         // Zeiger: 41 Eintraege zu 0x34 Bytes
    DS_ACTIONS = 0x705a,        // Zeiger: 5 laufende Aktionen zu 10 Bytes
    DS_SPECIALS = 0x705e        // Zeiger: 3 laufende Sonderereignisse zu 8 Bytes
};
enum { EVENT_COUNT = 41, EVENT_SIZE = 0x34,
       EV_CHANCE = 0x00, EV_FROM = 0x04, EV_TO = 0x08, EV_RUNNING = 0x0c, EV_DURATION = 0x10, EV_KIND = 0x28 };

static int32_t L32(const save::Bytes& b, size_t o) { return (int32_t)(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24); }
static void PutL32(save::Bytes& b, size_t o, int32_t v) { for (int k = 0; k < 4; k++) b[o + (size_t)k] = (uint8_t)((uint32_t)v >> (8 * k)); }

// seg1:3d9e: wahr, wenn Random(65000) + 1 < n. n >= 65001 trifft immer, n <= 1 nie.
static bool Chance(Random& rng, int32_t n) {
    const int32_t r = (int32_t)rng.Int(65000) + 1;
    return r < n;
}

// seg10:0a54: Meldung ins Meldungsbuch (Ptr DS:663A, 26 Eintraege zu 0x11C Bytes) und je nach Rubrik Fenster mit Pause.
// Rubrik je Textnummer aus DS:199E (0..3: nur wenn der Schalter DS:005C+Rubrik gesetzt ist, 4: immer, sonst nie).
// Liefert 1, wenn eine Wirkung fehlt (Text 0x15: seg10:12e9 legt Sprites 0x46 ueber dem Gebaeude an).
static int Message(save::MapFile& map, Random& rng, int flag, int x, int y, int p4, int p5, int32_t amount, int p8, int p9, int text) {
    static const int16_t kRubric[96] = { 0, 0, 0, 255, 2, 4, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 255, 255, 255, 0, 0, 4, 0, 0, 0, 4, 4, 3, 3, 2, 2, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 4, 4, 4, 0, 0, 352, 319, 107, 278 };
    save::SaveGame& g = map.game;
    g.Ds(0x667c)[0] = 0;                                                     // seg10:0a58
    g.Ds(0x662e)[0] = (uint8_t)flag;                                         // seg10:0c45: Ort zeigen (Ansicht zentrieren)
    save::Bytes& log = g.Ptr(0x663a);
    enum { REC = 0x11c, LAST = 0x19 };
    if (log.size() < (size_t)(LAST + 1) * REC) return 1;
    int k = 0;
    for (;; k++) {
        const size_t o = (size_t)k * REC;
        const bool freeSlot = log[o] == 0xff && log[o + 1] == 0xff && log[o + 2] == 0xff && log[o + 3] == 0xff;
        if (freeSlot || k == LAST) {
            if (k == LAST)                                                   // voll: alle eins nach vorn
                for (int j = 0; j < LAST; j++) std::copy(log.begin() + (j + 1) * REC, log.begin() + (j + 2) * REC, log.begin() + j * REC);
            break;
        }
    }
    W16(g.Ds(0x6638), 0, k); W16(g.Ds(0x6664), 0, k);
    const size_t o = (size_t)k * REC;
    const save::Bytes& day = g.Ds(DS_EVENT_DAY);
    for (int b = 0; b < 4; b++) log[o + (size_t)b] = day[(size_t)b];
    W16(log, o + 4, p9); W16(log, o + 6, p8);
    W32At(log, o + 8, amount);
    W16(log, o + 0xc, p4); W16(log, o + 0xe, p5);
    W16(log, o + 0x10, text * 3 + rng.Int(3));
    W16(log, o + 0x12, text);
    {   // seg7:0148: Datumstext als Pascal-String, z. B. "23. August 1996". Endung nach dem Tag je Land (DS:64BE):
        // deutsch "." (CS:0144); die englischen Endungen st/nd/rd/th (DS:64BE = 1, 2) baut der Port nicht nach.
        // Monatsnamen wie in HOLIDAY.EXE (Windows-1252)
        static const char* kMonth[12] = { "Januar", "Februar", "März", "April", "Mai", "Juni", "Juli", "August",
                                          "September", "Oktober", "November", "Dezember" };
        const Date d = GetDate(g);
        const std::string t = std::to_string(d.day) + ". " + (d.month >= 1 && d.month <= 12 ? kMonth[d.month - 1] : "") +
                              " " + std::to_string(d.year);
        log[o + 0x14] = (uint8_t)t.size();
        for (size_t i = 0; i < t.size(); i++) log[o + 0x15 + i] = (uint8_t)t[i];
    }
    W16(log, o + 0x114, x); W16(log, o + 0x116, y);
    const save::Bytes& view = g.Ds(0x5530);
    for (int b = 0; b < 4; b++) log[o + 0x118 + (size_t)b] = view[(size_t)b];
    const int rubric = text >= 0 && text < 96 ? kRubric[text] : -1;
    const bool shown = rubric == 4 || (rubric >= 0 && rubric <= 3 && g.U8((uint16_t)(0x005c + rubric)) != 0);
    if (!shown) return 0;
    g.Ds(DS_PAUSE)[0] = 1;                                                   // seg10:12e9: Fenster auf, Spiel steht
    g.messageOpened = true;
    if (text == 0x15) g.messageMarks.push_back({ x, y });                    // Marken legt der Takt an
    return 0;
}

int PostMessage(save::MapFile& map, Random& rng, int flag, int x, int y, int p4, int p5, int32_t amount, int p8, int p9, int text) {
    return Message(map, rng, flag, x, y, p4, p5, amount, p8, p9, text);
}

// seg6:08ac: Angebot (Betrag und Text in DS:654A/659C/656E; das Fenster selbst ist Oberflaeche)
static void Offer(save::SaveGame& g, int32_t amount, int text) {
    PutL32(g.Ds(0x654a), 0, amount);
    PutL32(g.Ds(0x659c), 0, amount);
    W16(g.Ds(0x656e), 0, text);
    g.offerPosted = true;                                                    // Timer2 des Versteigerungsfensters an
}

int EventStep(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng) {
    save::SaveGame& g = map.game;
    save::Bytes& dayField = g.Ds(DS_EVENT_DAY);
    const int32_t day = L32(dayField, 0) + 1;
    PutL32(dayField, 0, day);
    save::Bytes& t = g.Ptr(DS_EVENTS);
    int open = 0;
    for (int i = 0; i < EVENT_COUNT && (size_t)(i + 1) * EVENT_SIZE <= t.size(); i++) {
        const size_t e = (size_t)i * EVENT_SIZE;
        const int kind = t[e + EV_KIND] | t[e + EV_KIND + 1] << 8;
        if (L32(t, e + EV_RUNNING) == 0) {
            // Die Zufallszahl wird nur gezogen, wenn der Tag im Zeitfenster liegt.
            if (L32(t, e + EV_FROM) > day || L32(t, e + EV_TO) < day) continue;
            if (!Chance(rng, L32(t, e + EV_CHANCE))) continue;
            PutL32(t, e + EV_CHANCE, 0);
            // Sprungtabelle seg3:3076. Meldung = seg10:0a54 (Message), Angebot = seg6:08ac (Offer); Katastrophen
            // (seg21) und Freigaben (seg21:0691) fehlen noch und zaehlen als offene Wirkung.
            const save::Bytes& vo = g.Ds(0x5530);
            const int vx = vo[0] | vo[1] << 8, vy = vo[2] | vo[3] << 8;                // Meldung am Ausschnitt
            const int px = t[e + 0x30] | t[e + 0x31] << 8, py = t[e + 0x32] | t[e + 0x33] << 8;   // Ort +0x30
            const int32_t amount = L32(t, e + 0x14);
            const int text1 = t[e + 0x18] | t[e + 0x19] << 8, p9 = t[e + 0x2c] | t[e + 0x2d] << 8;
            switch (kind) {
            case 0:                                                  // 316c: Meldung, Angebot
                open += Message(map, rng, 0, vx, vy, 0, 0, amount, 0, p9, text1);
                Offer(g, amount, text1);
                break;
            case 1:                                                  // 31e8: Meldung, laeuft
                open += Message(map, rng, 0, vx, vy, 0, 0, amount, 0, p9, text1);
                PutL32(t, e + EV_RUNNING, 1);
                break;
            case 2:                                                  // 324e: Katastrophe (seg21:0b49/0d09/074d)
                if (g.U8(DS_EVENT_FLAG) != 0) {                   // Ort der Meldung setzt seg21:074d bei Text 5
                    PutL32(t, e + EV_RUNNING, 1);
                    int mx = vx, my = vy;
                    if (text1 == 0x2b) { g.Ds(0x0086)[0] = 1; StormFlood(map, gd, h, rng); }   // Sturmflut
                    else if (text1 == 6) { g.Ds(0x0087)[0] = 1; QuakeStart(map); }            // Erdbeben
                    else if (text1 == 5) OilSpill(map, gd, h, rng, mx, my);                    // Oelpest (DS:0088)
                    open += Message(map, rng, 0, mx, my, 0, 0, amount, 0, p9, text1);
                }
                break;
            case 3:                                                  // 3326: Meldung am Ort +0x30, laeuft
                open += Message(map, rng, 0, px, py, 0, 0, amount, 0, p9, text1);
                PutL32(t, e + EV_RUNNING, 1);
                break;
            case 4: open += Message(map, rng, 0, vx, vy, 0, 0, amount, 0, p9, text1); break;   // 33a7: Meldung
            case 5:                                                  // 33f4: Meldung am Ort +0x30 (mit Zentrieren), laeuft
                open += Message(map, rng, 1, px, py, 0, 0, amount, 0, p9, text1);
                PutL32(t, e + EV_RUNNING, 1);
                break;
            case 6:                                                  // 3474: Meldung, seg21:0691(Gebaeude +0x24, 0)
                open += Message(map, rng, 0, vx, vy, 0, 0, 0, 0, 0, text1);
                // Zweig 0 (seg21:06a9): ins Baumenue (seg4:23f8, Oberflaeche ueber g.unlocks) und fuer die
                // Computergegner (seg22:0523, DS:70EA)
                g.unlocks.push_back(t[e + 0x24]);
                AiUnlock(g, h, t[e + 0x24]);
                open++;
                break;
            default: break;
            }
        } else {
            // 34ba: laufendes Ereignis weiterzaehlen; bei Dauer +0x10 das Ende ausfuehren
            const int32_t run = L32(t, e + EV_RUNNING) + 1;
            PutL32(t, e + EV_RUNNING, run);
            if (run != L32(t, e + EV_DURATION)) continue;
            const save::Bytes& vo = g.Ds(0x5530);
            const int vx = vo[0] | vo[1] << 8, vy = vo[2] | vo[3] << 8;
            const int text2 = t[e + 0x1c] | t[e + 0x1d] << 8, text1 = t[e + 0x18] | t[e + 0x19] << 8;
            switch (kind) {
            case 1:                                                  // 351d: Meldung, Angebot
                open += Message(map, rng, 0, vx, vy, 0, 0, 0, 0, 0, text2);
                Offer(g, L32(t, e + 0x14), text2);
                break;
            case 2:                                                  // 357d: Katastrophe beenden (seg21:0cce/0ddc/0915)
                if (g.U8(0x0086) || g.U8(0x0087) || g.disaster.oil) {
                    open += Message(map, rng, 0, vx, vy, 0, 0, 0, 0, 0, text2);
                    if (text1 == 0x2b) { g.Ds(0x0086)[0] = 0; DisasterEnd(map, gd, rng, 0x2b); }
                    else if (text1 == 6) { g.Ds(0x0087)[0] = 0; DisasterEnd(map, gd, rng, 6); }
                    else if (text1 == 5) { g.disaster.oil = false; DisasterEnd(map, gd, rng, 5); }
                }
                break;
            case 3: case 5:                                          // 3655 / 36a2: Angebot, wieder frei
                Offer(g, L32(t, e + 0x14), text1);
                PutL32(t, e + EV_RUNNING, 0);
                break;
            default: break;
            }
        }
    }
    return open;
}

// ---- Teilschritt 2: laufende Aktionen und Sonderereignisse (seg21:117e) --------------------------------------

int ActionStep(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng) {
    save::SaveGame& g = map.game;
    int open = 0;
    // Tabelle 1 (seg21:1182): Byte 0 Spieler, 1 Besitzer des Ziels, 2 Art 0..7, Word 3/5 Ort, Word 7 Resttage,
    // Byte 9 aktiv. Eintraege legt seg21:1e3c an (Aktion eines Spielers, seg21:1f65).
    open += SabotageDay(map, gd, h, rng);                            // Wirkungen je Art: sabotage.cpp
    // Tabelle 2 (seg21:144b): Sonderereignisse der Gebaeude 0x6F..0x7C, specials.cpp
    open += SpecialDay(map, gd, h, rng);
    (void)g;
    return open;
}

void BeachStep(save::MapFile& map, const data::GameData& gd, Random& rng) {
    save::SaveGame& g = map.game;
    const uint16_t looks = (uint16_t)gd.hausNr[STRANDLEBEN][0];          // HAUSNR Word 0: Zahl der Bilder
    for (save::Bytes& e : g.lists[LIST_LODGING]) {
        if (e.size() < 44 || rng.Int(30) != 0) continue;
        const int guests = S16(e, LODGE_GUESTS);
        const int level = guests < 0 ? 5 : guests <= 2 ? 0 : guests <= 10 ? 1 : guests <= 30 ? 2 : guests <= 60 ? 3 : guests <= 110 ? 4 : 5;
        // Die Felder werden bei jedem Zugriff neu geholt: Bind() haengt an den Bloecken des Spielstands.
        save::Bytes& object = g.Ptr(DS_OBJECT);
        save::Bytes& variant = g.Ptr(DS_VARIANT);
        save::Bytes& owner = g.Ptr(DS_OWNER);
        auto add = [&]() {                                               // seg2:19ea
            int X, Y;
            if (!FindBeachSpot(map, gd, S16(e, 3), S16(e, 5), X, Y)) return;
            const size_t c = (size_t)X * MAPN + Y;
            object[c] = STRANDLEBEN;                                     // seg3:11cd
            variant[c] = (uint8_t)rng.Int(looks);
            e[LODGE_SPOT_COUNT]++;
            const size_t o = LODGE_SPOTS + (size_t)e[LODGE_SPOT_COUNT] * 4;
            if (o + 4 <= e.size()) { W16(e, o, X); W16(e, o + 2, Y); }   // mehr als 5 Plaetze kommen nicht vor (Stufe <= 5)
        };
        auto remove = [&]() {                                            // seg2:1a52 -> seg3:122f
            const size_t o = LODGE_SPOTS + (size_t)e[LODGE_SPOT_COUNT] * 4;
            const int X = S16(e, o), Y = S16(e, o + 2);
            if (save::MapFile::InMap(X, Y)) {
                const size_t c = (size_t)X * MAPN + Y;
                object[c] = NO_OBJECT;
                variant[c] = (uint8_t)rng.Int(1);                        // immer 0, verbraucht aber eine Zufallszahl
                owner[c] = 0;
            } else rng.Int(1);
            e[LODGE_SPOT_COUNT]--;
        };
        auto shuffle = [&]() {                                           // seg2:1a81: ein Platz bekommt ein anderes Bild
            const size_t o = LODGE_SPOTS + ((size_t)rng.Int(e[LODGE_SPOT_COUNT]) + 1) * 4;
            const uint8_t look = (uint8_t)rng.Int(looks);
            if (o + 4 > e.size()) return;
            const int X = S16(e, o), Y = S16(e, o + 2);
            if (save::MapFile::InMap(X, Y)) variant[(size_t)X * MAPN + Y] = look;
        };
        // seg2:1aea
        const int count = e[LODGE_SPOT_COUNT];
        if (count < level) add();
        else if (count > level) remove();
        else {
            const int r = rng.Int(5);
            if (r == 0) { if (level < 5) add(); }
            else if (r == 1) { if (level > 0) remove(); }
            else if (level > 0) shuffle();
        }
    }
}

// seg16:1de9: Gebaeude b auf seine Zellen setzen
static void SetBuilding(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng,
                        int b, int x, int y) {
    save::SaveGame& g = map.game;
    save::Bytes& object = g.Ptr(DS_OBJECT);
    save::Bytes& variant = g.Ptr(DS_VARIANT);
    const save::Bytes& ground = g.Ptr(DS_GROUND);
    const std::vector<int>& nr = gd.hausNr[(size_t)b];    // HAUSNR.DAT (DS:54F2, 8 Words je Haus)
    const int xb = nr[3], yb = nr[4];

    // Grundvariante: Zufall nur bei Zeltplatz (0), Palme (12) und Gebaeude 21, Gebaeude 59 nach dem Boden
    int base = 0;
    if ((int16_t)nr[0] > 1) {
        if (b == 12 || b == 0 || b == 21) base = (uint8_t)((int32_t)rng.Int((uint16_t)nr[0]) * (int16_t)nr[5]);
        else if (b == 59) base = ground[(size_t)x * MAPN + y] == 0 ? 1 : 0;
    }
    // Zeilen j aussen, Spalten i innen
    for (int j = y; j <= y + yb - 1; j++)
        for (int i = x; i <= x + xb - 1; i++) {
            BuildingEffect(map, gd, h, true, BUILDING_SITE, i, j);        // seg7:1d10(1, 31, j, i)
            const size_t c = (size_t)i * MAPN + j;
            object[c] = (uint8_t)b;
            variant[c] = (uint8_t)(i + base - x + (j - y) * xb);
        }

    // seg16:0eda(b, y, x): Insel- und Kapazitaetswerte, danach die Lage-Wirkung des Gebaeudes.
    // Ohne Insel (seg7:1e62 = 0) laeuft davon nichts, auch nicht die Lage-Wirkung.
    const int island = IslandAt(map, x, y);
    if (island == 0) return;
    RegisterBuilding(map, gd, h, island, b, x, y);
    BuildingEffect(map, gd, h, false, b, x, y);                           // seg7:1d10(0, b, y, x)
}

void CountDownSites(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng) {
    std::vector<save::Bytes>& sites = map.game.lists[LIST_SITES];
    // Die Liste ist im Original verkettet, Kopf DS:6F08 = Eintrag 0 im Port; der Nachfolger wird vor der
    // Bearbeitung gelesen, ein fertiger Eintrag also gefahrlos entfernt.
    for (size_t k = 0; k < sites.size();) {
        save::Bytes& s = sites[k];
        const int rest = (int16_t)(S16(s, SITE_REST) - 1);
        W16(s, SITE_REST, rest);
        if (rest > 0) { k++; continue; }
        // seg16:203d. Fenster (seg8:1ee0) aktualisieren entfaellt.
        const int x = S16(s, SITE_X), y = S16(s, SITE_Y), b = s[SITE_BUILDING];
        const int owner = map.game.Ptr(DS_OWNER)[(size_t)x * MAPN + (size_t)y];   // seg16:2054, vor dem Setzen gelesen
        SetBuilding(map, gd, h, rng, b, x, y);
        AiSiteFinished(map.game, h, owner, s);                               // seg16:206b: DS:6512 senken
        FreeWorkerSprites(map, gd, b, x, y);                                   // seg16:20f7 -> seg18:6bac
        if (b >= 0x6f && b <= 0x7c) CreateSpecial(map, b, x, y);              // seg16:2103 -> seg21:02ad
        // seg16:211f: Gebaeude aus der Menge DS:1458 {0x1D, 0x1E, 0x23, 0x25, 0x3C, 0x6C, 0x6E, 0x7D, 0x7E}:
        // Ruf des Besitzers DS:6F24 + 0x2F + Besitzer := Min(Ruf + 30, 100)
        if (b == 0x1d || b == 0x1e || b == 0x23 || b == 0x25 || b == 0x3c || b == 0x6c || b == 0x6e || b == 0x7d || b == 0x7e) {
            save::Bytes& pv = map.game.Ptr(0x6f24);                          // DS_PLAYER_VALUES
            if (0x2f + (size_t)owner < pv.size()) pv[0x2f + (size_t)owner] = (uint8_t)std::min(pv[0x2f + (size_t)owner] + 0x1e, 100);
        }
        sites.erase(sites.begin() + (std::ptrdiff_t)k);                  // seg14:2153
    }
}

// ---- Monatsrechnung (seg2:1bf7) ------------------------------------------------------------------------------
// Das Original verteilt die Rechnung ueber den Monat: seg2:5307 zaehlt DS:4A84 hoch und ruft seg2:1bf7 mit dem
// Zaehlerstand; jeder Stand ist eine Scheibe. Nachgebaut sind bisher die Scheiben 0x38 bis 0x52 (Gaeste auf die
// Betriebe verteilen, Auslastung, Einnahmen, Unterhalt, Geld, Abnutzung). Die uebrigen stehen in NOTES.

enum : uint16_t {
    DS_PRICE_LEVEL = 0x004c,    // Byte, geht in die Kapazitaetsrechnung ein (seg2:35c6)
    DS_COL_LOW = 0x4a96,        // 11 Longints je Spalte: unterer Preis
    DS_COL_HIGH = 0x4ac2,       // 11 Longints je Spalte: oberer Preis
    DS_STATS = 0x4aee,          // 12 Felder zu 8 Longints (Spieler 1..8); Feld k liegt im Code bei DS:4AEA + k*0x20
    DS_WEIGHT_A = 0x4c6e, DS_WEIGHT_B = 0x4c72, DS_WEIGHT_LOW = 0x4c76, DS_WEIGHT_HIGH = 0x4c7a,   // Zeiger, je 38 Longints
    DS_WEAR = 0x650e,           // 3 Bytes: Abnutzungschance in Prozent fuer Klasse 0, 1, 2
    DS_PLAYER_VALUES = 0x6f24,  // Zeiger, 136 Bytes: Werte je Spieler
    DS_OCCUPANCY = 0x5518, DS_PLAYER_MONEY = 0x6f30
};
enum { ISL_CAPACITY = 0x22, ISL_DEMAND = 0x1ba, ISL_ALLOC = 0x286,     // drei gleich gebaute Bloecke im Inseldatensatz:
       BLK_TOTAL = 0, BLK_LEVEL = 4, BLK_COL = 0x2c, BLK_COL_LEVEL = 0x30, BLK_COL_SIZE = 0x2c, BLK_CLASS2 = 0xa4,
       BIZ_STATE = 7, BIZ_GUESTS = 0x0c, BIZ_CAPACITY = 0x10, BIZ_LEVEL = 0x14, BIZ_OCCUPANCY = 0x15,
       BIZ_INCOME = 0x16, BIZ_PRICE_SCORE = 0x1a,
       STAT_INCOME_KIND2 = 2, STAT_INCOME_OTHER = 3, STAT_UPKEEP_KIND2 = 6, STAT_UPKEEP_OTHER = 7, STAT_RESULT = 11 };

static int32_t Mul32(int32_t a, int32_t b) { return (int32_t)((int64_t)a * b); }           // seg34:14a4, laeuft ueber
static int32_t Div32(int32_t a, int32_t b) { return b == 0 || (a == INT32_MIN && b == -1) ? 0 : a / b; }   // seg34:14e1
static int32_t Clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static int32_t LongAt(const save::Bytes& b, size_t i) { return i * 4 + 4 <= b.size() ? L32(b, i * 4) : 0; }

// seg2:06b6: a im Verhaeltnis zu b, 50 = gleich
static int32_t Ratio50(int32_t a, int32_t b) { return b > 0 ? Clamp(Div32(Mul32(a, 50), b), 0, 100) : 0; }
// seg2:0d10: Wert v auf den Bereich der Gewichtung n abbilden (0..100)
static int32_t WeightRange(const save::SaveGame& g, int32_t v, int n) {
    const int32_t lo = LongAt(g.Ptr(DS_WEIGHT_LOW), (size_t)n), hi = LongAt(g.Ptr(DS_WEIGHT_HIGH), (size_t)n);
    if (lo == 0 && hi == 100) return Clamp(v, 0, 100);
    return Clamp(Div32(Mul32(v - lo, 100), hi - lo), 0, 100);
}
// seg2:0de9: a mit dem Einfluss b (50 = neutral) nach Gewichtung n verrechnen
static int32_t WeightMix(const save::SaveGame& g, int32_t a, int32_t b, int n) {
    const int32_t A = LongAt(g.Ptr(DS_WEIGHT_A), (size_t)n), B = LongAt(g.Ptr(DS_WEIGHT_B), (size_t)n);
    return Clamp(Div32(Mul32(B - A, a) + Div32(Mul32(Mul32(A, a), b), 50), B), 0, 100);
}
// seg2:0709 / 0776: Preisnote 0..100 eines Betriebs (Preis je Platz gegen den Preisrahmen seiner Spalte)
static uint8_t PriceScore(const save::SaveGame& g, int32_t base, int pct, int col) {
    const int32_t lo = LongAt(g.Ds(DS_COL_LOW), (size_t)col), hi = LongAt(g.Ds(DS_COL_HIGH), (size_t)col);
    const int32_t p = lo + Div32(Mul32(hi - lo, pct), 100);
    const int32_t r = base > 0 ? Div32(Mul32(p, 50), base) : 100;
    return (uint8_t)(r >= 50 ? Clamp(r, 0, 100) : Clamp(Mul32(r - 25, 2), 0, 100));
}
// seg2:0907: Preisstufe 0..9
static uint8_t PriceLevel(const save::SaveGame& g, int32_t base, int col) {
    const int32_t lo = LongAt(g.Ds(DS_COL_LOW), (size_t)col), hi = LongAt(g.Ds(DS_COL_HIGH), (size_t)col);
    return (uint8_t)Clamp(Div32(Mul32(base - lo, 10), hi) - lo, 0, 9);
}
// seg2:09c8: Spalten 0..2 (Summe und zehn Stufen) und die Felder der Klasse 2 (Spalten 3..9) leeren
static void ClearBlock(save::Bytes& isl, size_t blk) {
    for (int c = 0; c < 3; c++) {
        PutL32(isl, blk + BLK_COL + (size_t)c * BLK_COL_SIZE, 0);
        for (int l = 0; l < 10; l++) PutL32(isl, blk + BLK_COL_LEVEL + (size_t)c * BLK_COL_SIZE + (size_t)l * 4, 0);
    }
    for (int c = 3; c <= 9; c++) PutL32(isl, blk + BLK_CLASS2 + (size_t)c * 4, 0);
}
static void AddL32(save::Bytes& b, size_t o, int32_t v) { PutL32(b, o, (int32_t)((uint32_t)L32(b, o) + (uint32_t)v)); }

// seg16:01e7: Geld eines Spielers aendern. DS:0070 (unbegrenztes Geld, nicht im Spielstand) gilt als aus.
// Begrenzt auf den Longint-Bereich (Plus auf Plus hoechstens 0x7FFFFFFF, Minus auf Minus hoechstens 0x80000000).
// Computerspieler (2..n) bekommen bei Ausgaben je nach Schwierigkeit DS:008C einen Nachlass: Stufe 1 ein Sechstel,
// Stufe 2 ein Drittel des Betrags zurueck (seg16:03b6).
static void AddMoney(save::SaveGame& g, int player, int32_t amount);
void ChangeMoney(save::SaveGame& g, int player, int32_t amount) { AddMoney(g, player, amount); }
static void AddMoney(save::SaveGame& g, int player, int32_t amount) {
    if (player < 1 || player > g.PlayerCount()) return;
    save::Bytes& m = g.Ds(DS_PLAYER_MONEY);
    const size_t o = (size_t)(player - 1) * 4;
    const int64_t v = (int64_t)L32(m, o) + amount;
    PutL32(m, o, v > INT32_MAX ? INT32_MAX : v < INT32_MIN ? INT32_MIN : (int32_t)v);
    if (player > 1 && amount < 0) {
        const int diff = (int16_t)g.U16(0x008c);
        const int32_t back = diff == 1 ? amount / 6 : diff == 2 ? amount / 3 : 0;      // seg34:14e1, Richtung 0
        PutL32(m, o, (int32_t)((uint32_t)L32(m, o) - (uint32_t)back));
    }
}

// ---- Hilfen der Scheiben 2..0x36 ---------------------------------------------------------------------------
enum : uint16_t {
    DS_RENT_BASE = 0x4a8a,      // Longint: Miete der Stufe 0 (seg2:097f / 0829)
    DS_RENT_STEP = 0x4a92,      // Longint: Mietspanne ueber zehn Stufen
    DS_INTEREST = 0x6f70,       // 8 Longints (Spieler 1..8), im Code DS:6F6C + 4*Spieler (seg16:05a0)
    DS_GUESTS = 0x6f90,         // 8 Longints (Spieler 1..8), im Code DS:6F8C + 4*Spieler (seg16:014c/0172)
    DS_ASSET_FACTOR = 0x64c6,   // Longint (seg2:05d9)
    DS_ASSET_SWITCH = 0x0072,   // Byte (seg2:062c)
    DS_FIXED_COST = 0x64fa,     // Longint, monatlicher Abzug beim Menschen (Scheibe 4)
    DS_DEMAND_DIV = 0x64fe,     // Longint, Teiler in seg16:0780
    DS_DEMAND_TABLE = 0x6502,   // Zeiger, 10 x 10 Integer (seg16:0780)
    DS_LAGE_MAP = 0x5524        // Zeiger, Lagewert 126 x 126
};
enum { LODGE_QUALITY = 1, LODGE_ROAD = 2, LODGE_STATE = 7, LODGE_WANTED = 0x0c, LODGE_STAYING = 0x10,
       LODGE_RENT = 0x12, LODGE_SCORE = 0x16,
       ISL_PALMS_AREA = 0x352, ISL_LODGE_WANTED = 0x1a, ISL_LODGE_LIMIT = 0x1e, ISL_STAY = 0xee, ISL_TRANSPORT = 0xde };

// Longint im Datensegment ueber seine Adresse im Original. Das Original rechnet Felder je Spieler als
// Basis + 4*Spieler; mit Spieler 0 trifft es die Variable davor. Bekannt sind die Bloecke, in die das bei
// den Scheiben 2..0x36 faellt; alles andere bleibt unveraendert (ok = false).
static bool DsLongRef(save::SaveGame& g, uint32_t addr, save::Bytes*& blk, size_t& ofs) {
    static const uint16_t kBlocks[] = { 0x4ac2, 0x4aee, 0x6f30, 0x6f50, 0x6f70, 0x6f90 };
    for (uint16_t b : kBlocks) {
        save::Bytes& d = g.Ds(b);
        if (addr >= b && addr + 4 <= b + d.size()) { blk = &d; ofs = addr - b; return true; }
    }
    return false;
}
static int32_t GetDsLong(save::SaveGame& g, uint32_t addr) {
    save::Bytes* b; size_t o; return DsLongRef(g, addr, b, o) ? L32(*b, o) : 0;
}
static void SetDsLong(save::SaveGame& g, uint32_t addr, int32_t v) {
    save::Bytes* b; size_t o; if (DsLongRef(g, addr, b, o)) PutL32(*b, o, v);
}
static void AddDsLong(save::SaveGame& g, uint32_t addr, int32_t v) { SetDsLong(g, addr, (int32_t)((uint32_t)GetDsLong(g, addr) + (uint32_t)v)); }
// seg16:04ce: Kredit von Spieler p (DS:6F4C + 4p) um amount aendern, nicht unter 0; Zinsen je Monat
// DS:6F6C + 4p := Kredit / 24 * DS:64D2 / 50
static void ChangeCredit(save::SaveGame& g, int p, int32_t amount) {
    const uint32_t a = 0x6f4cu + 4u * (uint32_t)p;
    int32_t c = (int32_t)((uint32_t)GetDsLong(g, a) + (uint32_t)amount);
    if (c < 0) c = 0;
    SetDsLong(g, a, c);
    SetDsLong(g, 0x6f6cu + 4u * (uint32_t)p,
              Div32(Mul32(c / 24, (int32_t)g.U32(0x64d2)), 50));                 // seg34:14e1, 14a4 (laeuft ueber), 14e1
}

bool Borrow(save::SaveGame& g, int p, int32_t amount) {
    if (p < 1 || p > 8) return false;
    save::Bytes& refused = g.Ds(0x6f28);                                // DS:6F27 + p
    if ((int64_t)(int32_t)g.U32(0x64ce) - amount >= GetDsLong(g, 0x6f4cu + 4u * (uint32_t)p)) {
        AddMoney(g, p, amount);
        ChangeCredit(g, p, amount);
        return true;
    }
    refused[(size_t)p - 1] = 1;
    return false;
}

bool Repay(save::SaveGame& g, int p, int32_t amount) {
    if (p < 1 || p > 8 || p > g.PlayerCount()) return false;
    const int32_t money = L32(g.Ds(DS_PLAYER_MONEY), (size_t)(p - 1) * 4);   // seg16:0191
    if (money < amount || GetDsLong(g, 0x6f4cu + 4u * (uint32_t)p) <= 0) return false;
    AddMoney(g, p, -amount);
    ChangeCredit(g, p, -amount);
    g.Ds(0x6f28)[(size_t)p - 1] = 0;
    return true;
}

// Statistikfeld k (0..11) von Spieler p: DS:4AEA + k*0x20 + p*4
static uint32_t StatAddr(int k, int p) { return 0x4aeau + (uint32_t)k * 0x20u + (uint32_t)p * 4u; }

static int32_t Min32(int32_t a, int32_t b) { return b < a ? b : a; }   // seg7:0f53
static int32_t Max32(int32_t a, int32_t b) { return a > b ? a : b; }   // seg7:0f19

// seg2:097f: Mietstufe 0..9 einer Miete
static int RentLevel(const save::SaveGame& g, int32_t rent) {
    return Min32(Max32(Div32(Mul32(rent - (int32_t)g.U32(DS_RENT_BASE), 10), (int32_t)g.U32(DS_RENT_STEP)), 0), 9);
}
// seg2:0863 (mit seg2:0829: Miete der Stufe = Stufe * DS:4A92 / 100 + DS:4A8A): Mietnote 0..100 einer Unterkunft der Qualitaet q mit Miete rent
static uint8_t RentScore(const save::SaveGame& g, int q, int32_t rent) {
    if (rent == 0) return 100;
    const int32_t fair = Div32(Mul32(q, (int32_t)g.U32(DS_RENT_STEP)), 100) + (int32_t)g.U32(DS_RENT_BASE);
    const int32_t r = Div32(Mul32(fair, 50), rent);
    return (uint8_t)(r >= 50 ? Min32(Max32(r, 0), 100) : Min32(Max32(Mul32(r - 25, 2), 0), 100));
}
// seg7:180d: Lagewert an der Zelle (x, y), 0 ausserhalb der Karte
static int LageAt(const save::SaveGame& g, int x, int y) {
    if (x < 0 || x > 250 || y < 0 || y > 250) return 0;
    return g.Ptr(DS_LAGE_MAP)[(size_t)(x / 2) * 126 + (size_t)(y / 2)];
}
// seg2:0a56: Wert eines Gebaeudes der Liste 1 oder 2 (Preis nach Qualitaet bzw. Zustand)
static int32_t BuildingValue(const data::HouseTables& h, const save::Bytes& e) {
    const int b = e[0]; const int32_t price = (int32_t)h.prices[(size_t)b].price;
    const int q = (int16_t)h.info[(size_t)b][4];
    return q > 0 ? Div32(Mul32(price, e[1]), q) : Div32(Mul32(price, e[7]), 0x7f);
}
// seg2:0b0b: Wert aller Gebaeude und Baustellen eines Spielers
static int32_t PlayerAssets(const save::MapFile& map, const data::HouseTables& h, int p) {
    const save::SaveGame& g = map.game;
    const save::Bytes& owner = g.Ptr(DS_OWNER);
    auto own = [&](int x, int y) { return owner[(size_t)x * MAPN + (size_t)y]; };
    int32_t sum = 0;
    for (const save::Bytes& e : g.lists[LIST_LODGING]) if (own(S16(e, 3), S16(e, 5)) == p) sum += BuildingValue(h, e);
    for (const save::Bytes& e : g.lists[LIST_BUSINESS]) if (own(S16(e, 3), S16(e, 5)) == p) sum += BuildingValue(h, e);
    for (const save::Bytes& s : g.lists[3]) if (own(S16(s, 1), S16(s, 3)) == p) sum += (int32_t)h.prices[s[7]].price;
    return sum;
}
int32_t PlayerAssetValue(const save::MapFile& map, const data::HouseTables& h, int player) { return PlayerAssets(map, h, player); }
// seg16:0780: Gaeste je Stufe (Block mit Summe und zehn Stufen) ueber die Tabelle DS:6502 umverteilen
static void SpreadDemand(const save::SaveGame& g, save::Bytes& blk, size_t at) {
    const save::Bytes& tab = g.Ptr(DS_DEMAND_TABLE);
    const int32_t div = (int32_t)g.U32(DS_DEMAND_DIV);
    int32_t out[10] = {}, total = 0, rest = 0;
    for (int t = 0; t < 10; t++) {
        for (int l = 0; l < 10; l++) {
            const int32_t m = Mul32(S16(tab, (size_t)t * 0x14 + (size_t)l * 2), L32(blk, at + 4 + (size_t)l * 4));
            out[t] += Div32(m, div);
            rest += div ? m % div : 0;
            if (rest >= div) { out[t]++; rest -= div; }
        }
        total += out[t];
    }
    PutL32(blk, at, total);
    for (int t = 0; t < 10; t++) PutL32(blk, at + 4 + (size_t)t * 4, out[t]);
}

// ---- Hilfen des Monatsabschlusses (0x58..0x8B) ---------------------------------------------------------------
// Werte je Spieler im Block DS:6F24 (136 Bytes): Byte p-1, Longint 4+4p mittlere Preisnote der Betriebe,
// Byte 0x27+p Angebot je Bett, Byte 0x2F+p Ruf, Longint 0x3C+4p Betten, Longint 0x5C+4p Betriebsplaetze,
// Byte 0x7F+p Pleite gemeldet.
enum { PV_SCORE = 4, PV_OFFER = 0x27, PV_FAME = 0x2f, PV_BEDS = 0x3c, PV_SEATS = 0x5c };

// seg2:0ea1: a in Richtung b bewegen, Anteil A[n]/B[n] (Tabellen DS:4C6E/4C72), gerundet, begrenzt 0..100
static int32_t WeightStep(const save::SaveGame& g, int32_t a, int32_t b, int n) {
    const int32_t A = LongAt(g.Ptr(DS_WEIGHT_A), (size_t)n), B = LongAt(g.Ptr(DS_WEIGHT_B), (size_t)n);
    return Max32(Min32(Div32(Mul32(b - a, A) + Div32(B, 2), B) + a, 100), 0);
}
// seg2:0c6e: Wert eines Spielers = max(Gebaeudewert, 0) + Geld - Kredit, nach oben begrenzt
static int32_t PlayerWorth(save::MapFile& map, const data::HouseTables& h, int p) {
    save::SaveGame& g = map.game;
    const int64_t assets = Max32(PlayerAssets(map, h, p), 0);                     // seg2:0b0b, seg7:0ee7
    const int64_t cash = (int64_t)GetDsLong(g, 0x6f2cu + 4u * (uint32_t)p) - GetDsLong(g, 0x6f4cu + 4u * (uint32_t)p);
    const int64_t v = assets + (int32_t)cash;
    return (int32_t)cash >= 1 && v > INT32_MAX ? INT32_MAX : (int32_t)v;
}
// seg3:1d62 / 1e05: Miete einer Unterkunft hoch- bzw. heruntersetzen
static int32_t RentUp(int32_t v) { return v < 80 ? v + 4 : v < 200 ? v + 8 : v < 400 ? v + 20 : v < 1561 ? v + 40 : 1600; }
static int32_t RentDown(int32_t v) { return v > 400 ? v - 40 : v > 200 ? v - 20 : v > 80 ? v - 8 : v >= 4 ? v - 4 : 0; }
// seg3:1ae2 / 1c86: Umsatz eines Betriebs hoch- bzw. heruntersetzen
static int32_t IncomeUp(const data::HouseTables& h, int b, int32_t v) {
    v = v < 0x280 ? v + 0x28 : v < 0xa00 ? v + 0xa0 : v < 0x2800 ? v + 0x280 : v < 0xa000 ? v + 0xa00
      : v < 0x28000 ? v + 0x2800 : Min32(v + 0xa000, 1000000);
    const int kind = h.info[(size_t)b][5];
    const int32_t base = (int32_t)h.prices[(size_t)b].income;
    const bool inSet = b == 112 || (b >= 117 && b <= 120) || b == 123 || b == 124;   // DS:1418 (seg34:1899)
    if (kind == 9 || kind == 10 || kind == 11 || inSet) return Min32(base, v);
    return Min32(Mul32(base, 3), v);
}
static int32_t IncomeDown(int32_t v) {
    return v > 0x28000 ? v - 0xa000 : v > 0xa000 ? v - 0x2800 : v > 0x2800 ? v - 0xa00 : v > 0xa00 ? v - 0x280
         : v > 0x280 ? v - 0xa0 : Max32(v - 0x28, 0);
}
// seg15:210a: je Spieler ein Monatswert in vier Ringpuffer zu 120 Monaten (Block 15400 Bytes im Spielstand,
// Formular Bilanz +0x24B). Je Kurve: 120 x 8 Longints, dann Grenzen (+0xF00 oben, +0xF04 unten), Anzahl +0xF08,
// Anfang +0xF09. Kurven: Geld - Kredit, Wert (seg2:0c6e), Gaeste (DS:6F8C+4p), Ruf (DS:6F24 +0x2F+p).
static void BalanceHistory(save::MapFile& map, const data::HouseTables& h) {
    save::SaveGame& g = map.game;
    const int fi = save::SaveGame::FindFieldByCode(15, 0x3cc0);
    if (fi < 0 || g.fields[(size_t)fi].size() < 0x3c28) return;
    save::Bytes& blk = g.fields[(size_t)fi];
    const save::Bytes& pv = g.Ptr(DS_PLAYER_VALUES);
    const int players = g.PlayerCount();
    for (int c = 0; c < 4; c++) {
        const size_t base = (size_t)c * 0xf0a;
        const size_t slot = (size_t)((blk[base + 0xf08] + blk[base + 0xf09]) % 120);
        for (int p = 1; p <= players; p++) {
            int32_t v;
            switch (c) {
            case 0: v = GetDsLong(g, 0x6f2cu + 4u * (uint32_t)p) - GetDsLong(g, 0x6f4cu + 4u * (uint32_t)p); break;
            case 1: v = PlayerWorth(map, h, p); break;
            case 2: v = GetDsLong(g, 0x6f8cu + 4u * (uint32_t)p); break;
            default: v = pv[PV_FAME + (size_t)p]; break;
            }
            const size_t o = base + slot * 0x20 + (size_t)p * 4 - 4;
            PutL32(blk, o, v);
            if (c == 0 || c == 1) {
                int32_t hi = Max32(L32(blk, base + 0xf00), v), lo = Min32(L32(blk, base + 0xf04), v);
                hi = Max32(hi, -lo); lo = Min32(-hi, lo);
                PutL32(blk, base + 0xf00, hi); PutL32(blk, base + 0xf04, lo);
            } else if (c == 2) {
                PutL32(blk, base + 0xf00, Mul32(Div32(Max32(v, L32(blk, base + 0xf00)) + 1, 2), 2));
            }
        }
        if (blk[base + 0xf08] < 120) blk[base + 0xf08]++;
        else blk[base + 0xf09] = (uint8_t)((blk[base + 0xf09] + 1) % 120);
    }
}

int MonthStep(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng, int32_t step) {
    save::SaveGame& g = map.game;
    std::vector<save::Bytes>& islands = g.lists[LIST_ISLANDS];
    std::vector<save::Bytes>& biz = g.lists[LIST_BUSINESS];
    auto capacityOf = [&](int b) { return (int32_t)(int16_t)h.info[(size_t)b][3]; };
    auto kindOf = [&](int b) { return h.info[(size_t)b][5]; };
    auto valid = [&](const save::Bytes& e) { return e.size() >= 27 && (size_t)e[0] < h.info.size(); };
    // Die Betriebe einer Insel: im Original die Unterliste Insel +0x35C (Zeiger auf Eintraege der Liste 2)
    auto onIsland = [&](const save::Bytes& isl, const save::Bytes& e) {
        return valid(e) && IslandAt(map, S16(e, 3), S16(e, 5)) == (isl[0] | isl[1] << 8);
    };
    auto statOfs = [](int field, int player) { return (size_t)(field * 0x20 + player * 4 - 4); };
    std::vector<save::Bytes>& lodges = g.lists[LIST_LODGING];
    const save::Bytes& ownerMap = g.Ptr(DS_OWNER);
    auto ownerOf = [&](const save::Bytes& e) { return (int)ownerMap[(size_t)S16(e, 3) * MAPN + (size_t)S16(e, 5)]; };
    auto lodgeOk = [&](const save::Bytes& e) { return e.size() >= 44 && (size_t)e[0] < h.info.size(); };
    auto lodgeOnIsland = [&](const save::Bytes& isl, const save::Bytes& e) {
        return lodgeOk(e) && IslandAt(map, S16(e, 3), S16(e, 5)) == (isl[0] | isl[1] << 8);
    };
    auto pvAt = [&](int i) { const save::Bytes& pv = g.Ptr(DS_PLAYER_VALUES); return i >= 0 && (size_t)i < pv.size() ? (int32_t)pv[(size_t)i] : 0; };
    // Qualitaet einer Unterkunft (Scheibe 0xC, Gewichtungen 0..2) bzw. eines Betriebs (0x36, 10..12)
    auto quality = [&](save::Bytes& e, int n) {
        int32_t x = WeightMix(g, (int16_t)h.info[e[0]][4], WeightRange(g, e[LODGE_STATE], n), n);
        x = WeightMix(g, x, WeightRange(g, e[LODGE_ROAD], n + 1), n + 1);
        x = WeightMix(g, x, WeightRange(g, LageAt(g, S16(e, 3), S16(e, 5)), n + 2), n + 2);
        e[LODGE_QUALITY] = (uint8_t)x;
    };
    const int players = g.PlayerCount();
    switch (step) {
    case 0x02:                                                       // Statistik leeren
        for (int p = 1; p <= players; p++)
            for (int k = 0; k < 12; k++) SetDsLong(g, StatAddr(k, p), 0);
        return 0;
    case 0x04: {                                                     // Vermoegen, Kosten und Zinsen buchen
        save::Bytes& pv = g.Ptr(DS_PLAYER_VALUES);
        // seg2:05d9(1): Wert 0x3C + 4*Spieler mal Byte Spieler-1 mal DS:64C6
        const int32_t assets = Mul32(Mul32(L32(pv, 0x40), pv[0]), (int32_t)g.U32(DS_ASSET_FACTOR));
        SetDsLong(g, StatAddr(8, 1), assets);
        // seg2:062c: Gebaeudewert / 120, nur wenn DS:0072 gesetzt
        SetDsLong(g, StatAddr(9, 1), -(g.U8(DS_ASSET_SWITCH) ? Div32(PlayerAssets(map, h, 1), 0x78) : 0));
        SetDsLong(g, StatAddr(10, 1), GetDsLong(g, 0x6f6cu + 4));
        for (int p = 2; p <= players; p++) SetDsLong(g, StatAddr(10, p), Div32(GetDsLong(g, 0x6f6cu + 4u * (uint32_t)p), 6));
        SetDsLong(g, StatAddr(9, 1), GetDsLong(g, StatAddr(9, 1)) - (int32_t)g.U32(DS_FIXED_COST));
        for (int p = 1; p <= players; p++) {
            const int32_t net = -GetDsLong(g, StatAddr(10, p)) + GetDsLong(g, StatAddr(9, p)) - GetDsLong(g, StatAddr(8, p));
            AddDsLong(g, StatAddr(11, p), net);
            AddMoney(g, p, net);
        }
        BookBalance(g, 0x68, -GetDsLong(g, StatAddr(8, 1)));         // seg15:1419; neu zeichnen seg15:2617
        BookBalance(g, 0x69, -GetDsLong(g, StatAddr(10, 1)));
        BookBalance(g, 0x6a, GetDsLong(g, StatAddr(9, 1)));
        BalanceRefresh(g);
        return 0;
    }
    case 0x06:                                                       // Betten je Insel und Mietstufe
        for (save::Bytes& isl : islands) {
            if (isl.size() < 868) continue;
            for (int l = 0; l < 10; l++) PutL32(isl, ISL_CAPACITY + BLK_LEVEL + (size_t)l * 4, 0);
            for (const save::Bytes& e : lodges)
                if (lodgeOnIsland(isl, e))
                    AddL32(isl, ISL_CAPACITY + BLK_LEVEL + (size_t)RentLevel(g, L32(e, LODGE_RENT)) * 4, capacityOf(e[0]));
            int32_t sum = 0;
            for (int l = 0; l < 10; l++) sum += L32(isl, ISL_CAPACITY + BLK_LEVEL + (size_t)l * 4);
            PutL32(isl, ISL_CAPACITY + BLK_TOTAL, sum);
        }
        return 0;
    case 0x08:                                                       // seg2:0f37: Kennzahlen je Insel
        for (save::Bytes& isl : islands) {
            if (isl.size() < 868) continue;
            const int area = isl[ISL_PALMS_AREA] | isl[ISL_PALMS_AREA + 1] << 8;
            if (area > 0) {
                const int32_t d = (int32_t)(isl[0x354] | isl[0x355] << 8) - (int32_t)(isl[0x356] | isl[0x357] << 8);
                isl[3] = (uint8_t)Max32(Min32(Div32(Mul32(d, 50), area) + 50, 100), 0);
            } else isl[3] = 50;
            int32_t lv[10] = {}, cap[10] = {}, s2 = 0, c2 = 0;
            for (const save::Bytes& e : biz) {
                if (!onIsland(isl, e)) continue;
                const int cls = BookingClass(kindOf(e[0]));
                if (cls == 1 && e[BIZ_LEVEL] < 10) { lv[e[BIZ_LEVEL]] += Mul32(capacityOf(e[0]), e[BIZ_LEVEL]); cap[e[BIZ_LEVEL]] += capacityOf(e[0]); }
                else if (cls == 2) { s2 += Mul32(capacityOf(e[0]), e[BIZ_PRICE_SCORE]); c2 += capacityOf(e[0]); }
            }
            isl[0xf] = (uint8_t)(c2 > 0 ? Div32(s2, c2) : 50);
            // Das Original schreibt in der Schleife ueber die Stufen jedes Mal dasselbe Byte +0x0F: es gilt Stufe 9.
            for (int l = 0; l < 10; l++) isl[0xf] = (uint8_t)(cap[l] > 0 ? Div32(lv[l], cap[l]) : 50);
            const int32_t beds = L32(isl, ISL_CAPACITY + BLK_TOTAL);
            if (beds > 0) {
                int32_t x = WeightMix(g, 50, isl[3], 0x18);
                x = WeightMix(g, x, WeightRange(g, isl[0xf], 0x19), 0x19);
                static const uint16_t kCols[6] = { 0xd6, 0xd2, 0xda, 0xe2, 0xe6, 0xea };   // Klasse-2-Spalten 4, 3, 5, 7, 8, 9
                for (int k = 0; k < 6; k++)
                    x = WeightMix(g, x, WeightRange(g, Div32(Mul32(L32(isl, kCols[k]), 50), beds), 0x1a + k), 0x1a + k);
                isl[4] = (uint8_t)x;
            } else isl[4] = isl[3];
            // Die Kopien der Spalten, die das Original hier mit seg16:0780 umrechnet, verwendet es danach nicht.
            for (int l = 0; l < 10; l++) {
                const int32_t b = L32(isl, ISL_CAPACITY + BLK_LEVEL + (size_t)l * 4);
                if (beds <= 0 || b <= 0) { isl[5 + l] = 50; continue; }
                int32_t x = WeightMix(g, 50, WeightRange(g, isl[0x10 + l], 0x20), 0x20);
                for (int c = 0; c < 3; c++)
                    x = WeightMix(g, x, WeightRange(g, Div32(Mul32(L32(isl, ISL_CAPACITY + BLK_COL_LEVEL + (size_t)c * BLK_COL_SIZE + (size_t)l * 4), 50), b),
                                                    0x21 + c), 0x21 + c);
                isl[5 + l] = (uint8_t)x;
            }
        }
        return 0;
    case 0x0a:
        for (save::Bytes& isl : islands)
            if (isl.size() >= 868) { PutL32(isl, ISL_LODGE_WANTED, 0); PutL32(isl, ISL_LODGE_LIMIT, 0); }
        return 0;
    case 0x0c:                                                       // Qualitaet der Unterkuenfte
        for (save::Bytes& e : lodges) if (lodgeOk(e)) quality(e, 0);
        return 0;
    case 0x0e:                                                       // Mietnote
        for (save::Bytes& e : lodges) if (lodgeOk(e)) e[LODGE_SCORE] = RentScore(g, e[LODGE_QUALITY], L32(e, LODGE_RENT));
        return 0;
    case 0x10: {                                                     // gewuenschte Gaeste je Unterkunft
        const save::Bytes& totals = g.Ptr(DS_TOTALS);
        const int32_t world = totals.size() > 0x19a ? totals[0x19a] : 0;
        for (save::Bytes& isl : islands) {
            if (isl.size() < 868) continue;
            for (save::Bytes& e : lodges) {
                if (!lodgeOnIsland(isl, e)) continue;
                const int own = ownerOf(e);
                int32_t x = WeightMix(g, 50, isl[4], 3);
                x = WeightMix(g, x, isl[5 + RentLevel(g, L32(e, LODGE_RENT))], 4);
                x = WeightMix(g, x, WeightRange(g, pvAt(own + 0x2f), 5), 5);
                x = WeightMix(g, x, WeightRange(g, pvAt(own - 1), 6), 6);
                x = WeightMix(g, x, WeightRange(g, world, 7), 7);
                const int32_t y = WeightMix(g, g.U8(DS_PRICE_LEVEL), x, 9);
                const int32_t z = WeightMix(g, y, e[LODGE_SCORE], 8);
                const int32_t cap = capacityOf(e[0]);
                PutL32(e, LODGE_WANTED, Min32(cap, Div32(Mul32(cap, z) + 50, 100)));
            }
        }
        return 0;
    }
    case 0x12:
        for (save::Bytes& isl : islands) {
            if (isl.size() < 868) continue;
            for (const save::Bytes& e : lodges) if (lodgeOnIsland(isl, e)) AddL32(isl, ISL_LODGE_WANTED, L32(e, LODGE_WANTED));
        }
        return 0;
    case 0x14:                                                       // Anreise begrenzt durch Flughafen/Hafen (Spalte 6)
        for (save::Bytes& isl : islands)
            if (isl.size() >= 868) PutL32(isl, ISL_LODGE_LIMIT, Min32(L32(isl, ISL_LODGE_WANTED), L32(isl, ISL_TRANSPORT)));
        return 0;
    case 0x16:                                                       // Gaeste anteilig kuerzen
        for (save::Bytes& isl : islands) {
            if (isl.size() < 868) continue;
            const int32_t want = L32(isl, ISL_LODGE_WANTED), lim = L32(isl, ISL_LODGE_LIMIT);
            int32_t rest = 0;                                        // DS:4C9E
            // Unterliste Insel +0x358: neue Eintraege vorwaerts, geladene rueckwaerts (SaveGame::newLodgingFront)
            for (size_t i = 0; i < lodges.size(); i++) {
                const size_t nf = std::min(g.newLodgingFront, lodges.size());
                const size_t k = i < nf ? i : lodges.size() - 1 - (i - nf);
                save::Bytes& e = lodges[k];
                if (!lodgeOnIsland(isl, e)) continue;
                if (lim >= want) { W16(e, LODGE_STAYING, L32(e, LODGE_WANTED)); continue; }
                if (want <= 0) { W16(e, LODGE_STAYING, 0); continue; }
                const int32_t t = Mul32(L32(e, LODGE_WANTED), lim);
                rest += t % want;
                int16_t n = (int16_t)Div32(t, want);
                if (rest >= want) { n++; rest -= want; }
                W16(e, LODGE_STAYING, Min32(capacityOf(e[0]), n));
            }
        }
        return 0;
    case 0x18: return 0;                                             // leere Schleife ueber Liste 1
    case 0x1a:                                                       // Mieteinnahmen
    case 0x1c:                                                       // Unterhalt der Unterkuenfte
        for (const save::Bytes& e : lodges) {
            if (!lodgeOk(e)) continue;
            const bool k0 = kindOf(e[0]) == 0;
            if (step == 0x1a) AddDsLong(g, StatAddr(k0 ? 0 : 1, ownerOf(e)), Mul32(S16(e, LODGE_STAYING), L32(e, LODGE_RENT)));
            else AddDsLong(g, StatAddr(k0 ? 4 : 5, ownerOf(e)), (int32_t)h.prices[e[0]].upkeep);
        }
        return 0;
    case 0x1d: return 0;                                             // seg17:0123, Anzeige
    case 0x1e: {                                                     // Auslastung der Unterkuenfte in die Karte
        save::Bytes& occ = g.Ptr(DS_OCCUPANCY);
        for (const save::Bytes& e : lodges) {
            if (!lodgeOk(e) || (size_t)e[0] >= gd.hausNr.size()) continue;
            const int16_t cap = (int16_t)capacityOf(e[0]);
            const int16_t v = cap ? (int16_t)((int16_t)(S16(e, LODGE_STAYING) * 100) / cap) : 0;   // 16 Bit wie im Original
            const int x0 = S16(e, 3), y0 = S16(e, 5);
            for (int x = x0; x <= x0 + gd.hausNr[e[0]][3] - 1; x++)
                for (int y = y0; y <= y0 + gd.hausNr[e[0]][4] - 1; y++)
                    if (save::MapFile::InMap(x, y)) occ[(size_t)x * MAPN + (size_t)y] = (uint8_t)v;
        }
        return 0;                                                    // neu zeichnen: seg24:1534, seg11:264d
    }
    case 0x20:                                                       // Ergebnis der Unterkuenfte buchen
        for (int p = 1; p <= players; p++) {
            const int32_t net = GetDsLong(g, StatAddr(0, p)) - GetDsLong(g, StatAddr(4, p))
                              + GetDsLong(g, StatAddr(1, p)) - GetDsLong(g, StatAddr(5, p));
            AddDsLong(g, StatAddr(11, p), net);
            AddMoney(g, p, net);
        }
        BookBalance(g, 0x5f, GetDsLong(g, StatAddr(0, 1)));
        BookBalance(g, 0x63, -GetDsLong(g, StatAddr(4, 1)));
        BookBalance(g, 0x60, GetDsLong(g, StatAddr(1, 1)));
        BookBalance(g, 0x64, -GetDsLong(g, StatAddr(5, 1)));
        BalanceRefresh(g);
        return 0;
    case 0x22:                                                       // Gaeste je Insel und Mietstufe
        for (save::Bytes& isl : islands) {
            if (isl.size() < 868) continue;
            for (int l = 0; l < 10; l++) PutL32(isl, ISL_STAY + 4 + (size_t)l * 4, 0);
            for (const save::Bytes& e : lodges)
                if (lodgeOnIsland(isl, e)) AddL32(isl, ISL_STAY + 4 + (size_t)RentLevel(g, L32(e, LODGE_RENT)) * 4, S16(e, LODGE_STAYING));
        }
        return 0;
    case 0x24:
        for (save::Bytes& isl : islands) {
            if (isl.size() < 868) continue;
            int32_t sum = 0;
            for (int l = 0; l < 10; l++) sum += L32(isl, ISL_STAY + 4 + (size_t)l * 4);
            PutL32(isl, ISL_STAY, sum);
        }
        return 0;
    case 0x26: {                                                     // Gaeste aller Inseln
        save::Bytes& totals = g.Ptr(DS_TOTALS);
        for (int l = 0; l <= 10; l++) PutL32(totals, 0xce + (size_t)l * 4, 0);
        for (const save::Bytes& isl : islands) {
            if (isl.size() < 868) continue;
            for (int l = 0; l <= 10; l++) AddL32(totals, 0xce + (size_t)l * 4, L32(isl, ISL_STAY + (size_t)l * 4));
        }
        return 0;
    }
    case 0x28:                                                       // Gaeste je Spieler (DS:6F8C + 4*Spieler)
        for (int p = 1; p <= 8; p++) SetDsLong(g, 0x6f8cu + 4u * (uint32_t)p, 0);
        for (const save::Bytes& e : lodges) {
            if (!lodgeOk(e)) continue;
            const uint32_t a = 0x6f8cu + 4u * (uint32_t)ownerOf(e);
            SetDsLong(g, a, GetDsLong(g, a) + S16(e, LODGE_STAYING));
        }
        return 0;
    case 0x32:                                                       // Gaeste je Stufe werden die Nachfrage des Monats
        for (save::Bytes& isl : islands)
            if (isl.size() >= 868) std::copy(isl.begin() + ISL_STAY, isl.begin() + ISL_STAY + 0x2c, isl.begin() + ISL_DEMAND);
        return 0;
    case 0x34:
        for (save::Bytes& isl : islands) if (isl.size() >= 868) SpreadDemand(g, isl, ISL_DEMAND);
        return 0;
    case 0x36:                                                       // Qualitaet der Betriebe
        for (save::Bytes& e : biz) if (valid(e)) quality(e, 10);
        return 0;
    case 0x38:                                                     // Preisnote und Preisstufe je Betrieb
        for (save::Bytes& e : biz) {
            if (!valid(e)) continue;
            const int b = e[0], col = BookingColumn(h, b);
            const int32_t base = Div32(Mul32(L32(e, BIZ_INCOME), 100), Mul32(capacityOf(b), 30));
            e[BIZ_PRICE_SCORE] = PriceScore(g, base, e[1], col);
            e[BIZ_LEVEL] = PriceLevel(g, base, col);
        }
        return 0;
    case 0x39:                                                       // Plaetze je Insel, Spalte und Preisstufe
        for (save::Bytes& isl : islands) {
            if (isl.size() < 868) continue;
            ClearBlock(isl, ISL_CAPACITY);
            for (const save::Bytes& e : biz) {
                if (!onIsland(isl, e)) continue;
                const int b = e[0], cls = BookingClass(kindOf(b)), col = BookingColumn(h, b);
                if (cls == 1 && col < 3 && e[BIZ_LEVEL] < 10)
                    AddL32(isl, ISL_CAPACITY + BLK_COL_LEVEL + (size_t)col * BLK_COL_SIZE + (size_t)e[BIZ_LEVEL] * 4, capacityOf(b));
                else if (cls == 2 && col < 10)
                    AddL32(isl, ISL_CAPACITY + BLK_CLASS2 + (size_t)col * 4, capacityOf(b));
            }
            for (int c = 0; c < 3; c++)
                for (int l = 0; l < 10; l++)
                    AddL32(isl, ISL_CAPACITY + BLK_COL + (size_t)c * BLK_COL_SIZE,
                           L32(isl, ISL_CAPACITY + BLK_COL_LEVEL + (size_t)c * BLK_COL_SIZE + (size_t)l * 4));
        }
        return 0;
    case 0x3a: {                                                     // nutzbare Plaetze je Betrieb
        const save::Bytes& pv = g.Ptr(DS_PLAYER_VALUES);
        const save::Bytes& totals = g.Ptr(DS_TOTALS);
        const save::Bytes& owner = g.Ptr(DS_OWNER);
        auto pvAt = [&](int i) { return i >= 0 && (size_t)i < pv.size() ? (int32_t)pv[(size_t)i] : 0; };
        const int32_t world = totals.size() > 0x19a ? totals[0x19a] : 0;
        int32_t x = 0;                                               // DS:4D48 bleibt bei anderen Klassen stehen
        for (save::Bytes& isl : islands) {
            if (isl.size() < 868) continue;
            for (save::Bytes& e : biz) {
                if (!onIsland(isl, e)) continue;
                const int b = e[0], cls = BookingClass(kindOf(b)), col = BookingColumn(h, b), q = e[BIZ_LEVEL];
                const int own = owner[(size_t)S16(e, 3) * MAPN + (size_t)S16(e, 5)];
                const int32_t demand = L32(isl, ISL_DEMAND + BLK_TOTAL);
                if (cls == 1 && col < 3 && q < 10) {
                    x = WeightMix(g, 50, WeightRange(g, Ratio50(demand, L32(isl, ISL_CAPACITY + BLK_COL + (size_t)col * BLK_COL_SIZE)), 0xd), 0xd);
                    x = WeightMix(g, x, WeightRange(g, Ratio50(L32(isl, ISL_DEMAND + BLK_LEVEL + (size_t)q * 4),
                                  L32(isl, ISL_CAPACITY + BLK_COL_LEVEL + (size_t)col * BLK_COL_SIZE + (size_t)q * 4)), 0xe), 0xe);
                    x = WeightMix(g, x, WeightRange(g, pvAt(own + 0x2f), 0xf), 0xf);
                    x = WeightMix(g, x, WeightRange(g, pvAt(own - 1), 0x10), 0x10);
                    x = WeightMix(g, x, WeightRange(g, world, 0x11), 0x11);
                } else if (cls == 2 && col < 10) {
                    x = WeightMix(g, 50, WeightRange(g, Ratio50(demand, L32(isl, ISL_CAPACITY + BLK_CLASS2 + (size_t)col * 4)), 0x12), 0x12);
                    x = WeightMix(g, x, WeightRange(g, pvAt(own + 0x2f), 0x13), 0x13);
                    x = WeightMix(g, x, WeightRange(g, pvAt(own - 1), 0x14), 0x14);
                    x = WeightMix(g, x, WeightRange(g, world, 0x15), 0x15);
                }
                const int32_t y = WeightMix(g, g.U8(DS_PRICE_LEVEL), e[BIZ_PRICE_SCORE], 0x16);
                const int32_t z = WeightMix(g, y, x, 0x17);
                const int32_t cap = capacityOf(b);
                const int32_t use = Div32(Mul32(cap, z) + 50, 100);
                PutL32(e, BIZ_CAPACITY, use < cap ? use : cap);
            }
        }
        return 0;
    }
    case 0x3c:
        for (save::Bytes& isl : islands)
            if (isl.size() >= 868) { ClearBlock(isl, ISL_DEMAND); ClearBlock(isl, ISL_ALLOC); }
        return 0;
    case 0x3e:                                                       // Angebot je Insel
        for (save::Bytes& isl : islands) {
            if (isl.size() < 868) continue;
            for (const save::Bytes& e : biz) {
                if (!onIsland(isl, e)) continue;
                const int b = e[0], cls = BookingClass(kindOf(b)), col = BookingColumn(h, b), q = e[BIZ_LEVEL];
                const int32_t use = L32(e, BIZ_CAPACITY);
                if (cls == 1 && col < 3 && q < 10) {
                    AddL32(isl, ISL_DEMAND + BLK_COL + (size_t)col * BLK_COL_SIZE, use);
                    AddL32(isl, ISL_DEMAND + BLK_COL_LEVEL + (size_t)col * BLK_COL_SIZE + (size_t)q * 4, use);
                } else if (cls == 2 && col < 10)
                    AddL32(isl, ISL_DEMAND + BLK_CLASS2 + (size_t)col * 4, use);
            }
        }
        return 0;
    case 0x40:                                                       // Gaeste je Stufe zuteilen, von der hoechsten abwaerts
        for (save::Bytes& isl : islands) {
            if (isl.size() < 868) continue;
            for (int c = 0; c < 3; c++) {
                int32_t carry = 0;
                for (int l = 9; l >= 0; l--) {
                    const int32_t want = L32(isl, ISL_DEMAND + BLK_LEVEL + (size_t)l * 4) + carry;
                    const int32_t have = L32(isl, ISL_DEMAND + BLK_COL_LEVEL + (size_t)c * BLK_COL_SIZE + (size_t)l * 4);
                    const int32_t got = have < want ? have : want;
                    PutL32(isl, ISL_ALLOC + BLK_COL_LEVEL + (size_t)c * BLK_COL_SIZE + (size_t)l * 4, got);
                    carry = want - got;
                }
            }
        }
        return 0;
    case 0x42:
        for (save::Bytes& isl : islands) {
            if (isl.size() < 868) continue;
            const int32_t guests = L32(isl, ISL_DEMAND + BLK_TOTAL);
            for (int c = 3; c <= 9; c++) {
                const int32_t have = L32(isl, (c >= 6 ? ISL_CAPACITY : ISL_DEMAND) + BLK_CLASS2 + (size_t)c * 4);
                PutL32(isl, ISL_ALLOC + BLK_CLASS2 + (size_t)c * 4, have < guests ? have : guests);
            }
        }
        return 0;
    case 0x44:                                                       // Zuteilung anteilig auf die Betriebe
        for (save::Bytes& isl : islands) {
            if (isl.size() < 868) continue;
            int32_t rest1[3][10] = {}, rest2[10] = {};               // DS:4CB0, DS:4D1C
            // Die Unterliste der Insel laeuft umgekehrt zur Liste 2 (am Original gemessen: der Rest der
            // Teilung geht zuerst an die spaeteren Eintraege).
            // Fertiggestellte Betriebe stellt seg14:1d55 voran: erst die neuen vorwaerts (SaveGame::newBusinessFront),
            // dann die geladenen rueckwaerts (am Original gemessen: Takt 727 im Lauf run2, 2026-11-22)
            for (size_t i = 0; i < biz.size(); i++) {
                const size_t nf = std::min(g.newBusinessFront, biz.size());
                const size_t k = i < nf ? i : biz.size() - 1 - (i - nf);
                save::Bytes& e = biz[k];
                if (!onIsland(isl, e)) continue;
                const int b = e[0];
                if (b >= 111 && b <= 124) continue;                  // Mengen DS:1418 und DS:1438
                const int cls = BookingClass(kindOf(b)), col = BookingColumn(h, b), q = e[BIZ_LEVEL];
                int32_t got, have, *rest;
                if (cls == 1 && col < 3 && q < 10) {
                    got = L32(isl, ISL_ALLOC + BLK_COL_LEVEL + (size_t)col * BLK_COL_SIZE + (size_t)q * 4);
                    have = L32(isl, ISL_DEMAND + BLK_COL_LEVEL + (size_t)col * BLK_COL_SIZE + (size_t)q * 4);
                    rest = &rest1[col][q];
                } else if (cls == 2 && col < 10) {
                    got = L32(isl, ISL_ALLOC + BLK_CLASS2 + (size_t)col * 4);
                    have = L32(isl, ISL_DEMAND + BLK_CLASS2 + (size_t)col * 4);
                    rest = &rest2[col];
                } else continue;
                if (got == have) { PutL32(e, BIZ_GUESTS, L32(e, BIZ_CAPACITY)); continue; }
                if (have <= 0) continue;
                const int32_t t = Mul32(got, L32(e, BIZ_CAPACITY));
                *rest += t % have;
                int32_t n = Div32(t, have);
                if (*rest >= have) { n++; *rest -= have; }
                const int32_t cap = capacityOf(b);
                PutL32(e, BIZ_GUESTS, n < cap ? n : cap);
            }
        }
        return 0;
    case 0x46:
        for (save::Bytes& e : biz)
            if (valid(e)) e[BIZ_OCCUPANCY] = (uint8_t)Div32(Mul32(L32(e, BIZ_GUESTS), 100), capacityOf(e[0]));
        return 0;
    case 0x47: return 0;                                             // seg17:0123, Anzeige
    case 0x48: {                                                     // Auslastung in die Karte (DS:5518)
        save::Bytes& occ = g.Ptr(DS_OCCUPANCY);
        for (const save::Bytes& e : biz) {
            if (!valid(e) || (size_t)e[0] >= gd.hausNr.size()) continue;
            const int x0 = S16(e, 3), y0 = S16(e, 5);
            for (int x = x0; x <= x0 + gd.hausNr[(size_t)e[0]][3] - 1; x++)
                for (int y = y0; y <= y0 + gd.hausNr[(size_t)e[0]][4] - 1; y++)
                    if (save::MapFile::InMap(x, y)) occ[(size_t)x * MAPN + (size_t)y] = e[BIZ_OCCUPANCY];
        }
        return 0;                                                    // neu zeichnen: seg24:1534, seg11:264d
    }
    case 0x4a:                                                       // Einnahmen je Besitzer
    case 0x4c: {                                                     // Unterhalt je Besitzer
        save::Bytes& st = g.Ds(DS_STATS);
        const save::Bytes& owner = g.Ptr(DS_OWNER);
        for (const save::Bytes& e : biz) {
            if (!valid(e)) continue;
            const int b = e[0], own = owner[(size_t)S16(e, 3) * MAPN + (size_t)S16(e, 5)];
            const bool kind2 = kindOf(b) == 2;
            int32_t amount; int field;
            if (step == 0x4a) {
                amount = Div32(Mul32(e[BIZ_OCCUPANCY], L32(e, BIZ_INCOME)) + 50, 100);
                field = kind2 ? STAT_INCOME_KIND2 : STAT_INCOME_OTHER;
            } else {
                amount = (int32_t)h.prices[(size_t)b].upkeep;
                field = kind2 ? STAT_UPKEEP_KIND2 : STAT_UPKEEP_OTHER;
            }
            const size_t o = statOfs(field, own);
            if (o + 4 <= st.size()) AddL32(st, o, amount);
        }
        return 0;
    }
    case 0x4e: {                                                     // Ergebnis buchen
        save::Bytes& st = g.Ds(DS_STATS);
        for (int p = 1; p <= g.PlayerCount() && p <= 8; p++) {
            const int32_t net = L32(st, statOfs(STAT_INCOME_KIND2, p)) - L32(st, statOfs(STAT_UPKEEP_KIND2, p))
                              + L32(st, statOfs(STAT_INCOME_OTHER, p)) - L32(st, statOfs(STAT_UPKEEP_OTHER, p));
            AddL32(st, statOfs(STAT_RESULT, p), net);
            AddMoney(g, p, net);
        }
        BookBalance(g, 0x61, L32(st, statOfs(STAT_INCOME_KIND2, 1)));
        BookBalance(g, 0x65, -L32(st, statOfs(STAT_UPKEEP_KIND2, 1)));
        BookBalance(g, 0x62, L32(st, statOfs(STAT_INCOME_OTHER, 1)));
        BookBalance(g, 0x66, -L32(st, statOfs(STAT_UPKEEP_OTHER, 1)));
        BalanceRefresh(g);
        return 0;
    }
    case 0x50: {                                                     // Abnutzung der Unterkuenfte
        const save::Bytes& wear = g.Ds(DS_WEAR);
        for (save::Bytes& e : g.lists[LIST_LODGING])
            if (e.size() > BIZ_STATE && e[BIZ_STATE] > 0 && (int)wear[0] > (int)rng.Int(100)) e[BIZ_STATE]--;
        return 0;
    }
    case 0x52: {                                                     // Abnutzung der Betriebe
        const save::Bytes& wear = g.Ds(DS_WEAR);
        for (save::Bytes& e : biz) {
            if (!valid(e) || e[BIZ_STATE] == 0) continue;
            const uint32_t r = rng.Int(100);
            const int cls = BookingClass(kindOf(e[0]));
            if ((size_t)cls < wear.size() && (uint32_t)wear[(size_t)cls] > r) e[BIZ_STATE]--;
        }
        return 0;
    }
    // ---- Monatsabschluss -----------------------------------------------------------------------------------
    case 0x58: {                                                     // Betten und Betriebsplaetze je Spieler
        save::Bytes& pv = g.Ptr(DS_PLAYER_VALUES);
        auto add = [&](size_t o, int32_t v) { if (o + 4 <= pv.size()) AddL32(pv, o, v); };
        for (int p = 1; p <= players; p++) { PutL32(pv, PV_BEDS + (size_t)p * 4, 0); PutL32(pv, PV_SEATS + (size_t)p * 4, 0); }
        for (const save::Bytes& e : lodges) if (lodgeOk(e)) add(PV_BEDS + (size_t)ownerOf(e) * 4, capacityOf(e[0]));
        for (const save::Bytes& e : biz) if (valid(e)) add(PV_SEATS + (size_t)ownerOf(e) * 4, capacityOf(e[0]));
        return 0;
    }
    case 0x5a: {                                                     // mittlere Preisnote der Betriebe je Spieler
        save::Bytes& pv = g.Ptr(DS_PLAYER_VALUES);
        for (int p = 1; p <= players; p++) PutL32(pv, PV_SCORE + (size_t)p * 4, 0);
        for (const save::Bytes& e : biz)
            if (valid(e)) AddL32(pv, PV_SCORE + (size_t)ownerOf(e) * 4, Mul32(capacityOf(e[0]), e[BIZ_PRICE_SCORE]));
        for (int p = 1; p <= players; p++) {
            const int32_t seats = L32(pv, PV_SEATS + (size_t)p * 4);
            PutL32(pv, PV_SCORE + (size_t)p * 4, seats > 0 ? Div32(L32(pv, PV_SCORE + (size_t)p * 4), seats) : 50);
        }
        return 0;
    }
    case 0x5c: {                                                     // Angebot je Bett, Ruf des Spielers
        save::Bytes& pv = g.Ptr(DS_PLAYER_VALUES);
        for (int p = 1; p <= players; p++) {
            const int32_t beds = L32(pv, PV_BEDS + (size_t)p * 4);
            pv[PV_OFFER + (size_t)p] = (uint8_t)(beds > 0 ? Max32(Min32(Div32(Mul32(L32(pv, PV_SEATS + (size_t)p * 4), 5), beds), 100), 0) : 50);
            const int32_t x = WeightStep(g, pv[PV_FAME + (size_t)p], WeightRange(g, L32(pv, PV_SCORE + (size_t)p * 4), 0x24), 0x24);
            pv[PV_FAME + (size_t)p] = (uint8_t)WeightStep(g, x, pv[PV_OFFER + (size_t)p], 0x25);
        }
        return 0;
    }
    case 0x64: {                                                     // Pruefung der Spieler, Praemien
        // seg2:4b7b: Computerspieler 2..n (DS:1479) pleite (seg2:0002: Vermoegen < -Kreditgrenze DS:64CE) und noch
        // nicht markiert: Ereignis 10 (Uebernahme, Angebotstext 0x16) belegen - seg3:3006(10, p, -, Anlagewert(p) / 5 * 3
        // + 1000, -, Ausschnitt DS:5530/5532) - und DS:6F24 + 0x7F + p := 1
        {
            save::Bytes& pv = g.Ptr(DS_PLAYER_VALUES);
            const int n = g.U8(0x1479);
            for (int p = 2; p <= n; p++) {
                if (0x7f + (size_t)p >= pv.size() || pv[0x7f + (size_t)p] != 0) continue;
                if (!((int64_t)PlayerWorth(map, h, p) < -(int64_t)(int32_t)g.U32(0x64ce))) continue;
                const int32_t price = Mul32(Div32(PlayerAssetValue(map, h, p), 5), 3) + 1000;
                const int32_t view = (int32_t)g.U32(0x5530);                                 // x | y << 16
                SetEvent(map, 10, p, price, view);
                pv[0x7f + (size_t)p] = 1;
                if (data::Extended()) break;                         // 1997 seg2:4fd0: at most one per check
            }
        }
        if (g.U8(0x006f) != 0) return 0;                             // DS:0070 (Geld ohne Ende) gilt als aus
        const int32_t worth = PlayerWorth(map, h, 1);                // seg2:0c6e
        if (worth <= 100000) return 0;
        save::Bytes& t = g.Ptr(DS_EVENTS);
        // seg3:3006(DS:5530, Betrag, 1, Eintrag): Ereignis sofort faellig machen
        auto arm = [&](int k, int32_t amount) {
            const size_t e = (size_t)k * EVENT_SIZE;
            if (e + EVENT_SIZE > t.size()) return;
            PutL32(t, e + EV_CHANCE, 0x3fffc); PutL32(t, e + 0x14, amount); PutL32(t, e + 0x2c, 1);
            PutL32(t, e + 0x30, (int32_t)g.U32(0x5530));
        };
        auto armed = [&](int k) { const size_t e = (size_t)k * EVENT_SIZE; return e + 4 <= t.size() && L32(t, e) == 1; };
        if (armed(12)) arm(12, 100000);
        else if (worth > 1000000) {
            if (armed(16)) arm(16, 1000000);
            else if (worth > 10000000 && armed(18)) arm(18, 10000000);
        }
        return 0;
    }
    case 0x78: {                                                     // Autos und Boote der Betriebe (seg2:15dd/16be)
        SpawnStats st;
        VehicleSlice(map, gd, rng, st);
        return st.incomplete;
    }
    case 0x82:                                                       // Mieten der Unterkuenfte anderer Besitzer anpassen
        for (save::Bytes& e : lodges) {
            if (!lodgeOk(e) || ownerOf(e) == 1) continue;
            const int32_t rent = L32(e, LODGE_RENT);
            if (capacityOf(e[0]) == S16(e, LODGE_STAYING)) PutL32(e, LODGE_RENT, RentUp(rent));
            else if (e[LODGE_SCORE] < 100) PutL32(e, LODGE_RENT, RentDown(rent));
        }
        return 0;
    case 0x84:                                                       // Umsatz der Betriebe anderer Besitzer anpassen
        for (save::Bytes& e : biz) {
            if (!valid(e) || ownerOf(e) == 1) continue;
            const int32_t inc = L32(e, BIZ_INCOME);
            if (e[BIZ_OCCUPANCY] == 100) PutL32(e, BIZ_INCOME, IncomeUp(h, e[0], inc));
            else if (e[BIZ_PRICE_SCORE] < 100) PutL32(e, BIZ_INCOME, IncomeDown(inc));
        }
        return 0;
    case 0x8b:                                                       // Verlaufskurven des Bilanzfensters (seg15:210a)
        BalanceHistory(map, h);
        BalanceRefresh(g);                                           // seg15:2617
        return 0;
    default:
        // Alle anderen Zaehlerstaende: Computerspieler (seg2:4f54 -> seg22:302e, wenn DS:0057 gesetzt)
        if (g.U8(0x57) != 0) AiStep(map, gd, h, rng);
        return 0;
    }
}

// ---- Bilanzkonten (Formular Bilanz, DS:6F04) ----------------------------------------------------------------
// Konto k liegt im Formular bei +0x49 + 4k; die Konten 0x52..0x6E (116 Bytes ab +0x191) stehen im Spielstand
// (Feld seg15:3c28). 0x52..0x5E Vorjahr, 0x5F..0x6A laufendes Jahr, 0x6B Saldo (seg15:1452).
// Posten: 0x5F/0x60 Mieten (Bauart 0/1), 0x61/0x62 Umsatz der Betriebe, 0x63/0x64 Unterhalt der Unterkuenfte,
// 0x65/0x66 Unterhalt der Betriebe, 0x67 Bauen, 0x68 Vermoegen, 0x69 Zinsen, 0x6A Sonstiges.
static save::Bytes* BalanceAccounts(save::SaveGame& g) {
    const int fi = save::SaveGame::FindFieldByCode(15, 0x3c28);
    return fi >= 0 && g.fields[(size_t)fi].size() >= 116 ? &g.fields[(size_t)fi] : nullptr;
}
// seg15:1419: Konto k += Betrag
void BookBalance(save::SaveGame& g, int k, int32_t amount) {
    save::Bytes* a = BalanceAccounts(g);
    if (!a || k < 0x52 || k > 0x6e) return;
    const size_t o = (size_t)(k - 0x52) * 4;
    PutL32(*a, o, (int32_t)((uint32_t)L32(*a, o) + (uint32_t)amount));
}
int32_t BalanceAccount(save::SaveGame& g, int k) {                    // seg15:13f1
    save::Bytes* a = BalanceAccounts(g);
    return a && k >= 0x52 && k <= 0x6e ? L32(*a, (size_t)(k - 0x52) * 4) : 0;
}
// seg15:1452 (mit seg15:2ab8): Saldo 0x6B = Summe 0x5F..0x6A, 0x6C = Geld, 0x6D = -Kredit, 0x6E = Geld - Kredit.
static void BalanceTotals(save::SaveGame& g) {
    save::Bytes* a = BalanceAccounts(g);
    if (!a) return;
    auto at = [](int k) { return (size_t)(k - 0x52) * 4; };
    int32_t sum = 0;
    for (int k = 0x5f; k <= 0x6a; k++) sum = (int32_t)((uint32_t)sum + (uint32_t)L32(*a, at(k)));
    PutL32(*a, at(0x6b), sum);
    const int32_t money = GetDsLong(g, 0x6f30), loan = GetDsLong(g, 0x6f50);
    PutL32(*a, at(0x6c), money);
    PutL32(*a, at(0x6d), -loan);
    PutL32(*a, at(0x6e), (int32_t)((uint32_t)money - (uint32_t)loan));
}
// seg15:2617: nach einem Buchungsblock - rechnet nur, wenn das Bilanzfenster schon einmal angezeigt wurde
void BalanceRefresh(save::SaveGame& g) { if (g.balanceShown) BalanceTotals(g); }
// seg15:269d: Saldo bilden, dann laufendes Jahr 0x5F..0x6B ins Vorjahr 0x52..0x5E schieben und leeren, neu zeichnen
static void BalanceNewYear(save::SaveGame& g) {
    save::Bytes* a = BalanceAccounts(g);
    if (!a) return;
    BalanceTotals(g);
    for (int k = 0x52; k < 0x5f; k++) {
        PutL32(*a, (size_t)(k - 0x52) * 4, L32(*a, (size_t)(k + 0xd - 0x52) * 4));
        PutL32(*a, (size_t)(k + 0xd - 0x52) * 4, 0);
    }
    BalanceRefresh(g);
    // seg15:2b11 (wenn DS:0064): Jahresbilanz anzeigen; seg15:2b3a rechnet dabei neu und das Fenster gilt als gezeigt
    if (g.U8(0x0064) != 0) { g.balanceShown = true; BalanceTotals(g); }
}

// ---- Jahresanfang ------------------------------------------------------------------------------------------
// seg2:4f64 (1. Januar). Vorher bucht das Original die Bilanzkonten ins Vorjahr um (seg15:269d) und zeichnet das
// Bilanzfenster neu (seg15:2b11, wenn DS:0064) - die Bilanzbuchungen hat der Port noch nicht.
// Renovierung: Intervall in Jahren je Besitzer, Tabelle DS:1333 (0, Spieler 1 = DS:1334, 2..8 = 1). DS:1334 stellt
// der Spieler im Geldfenster ein (seg15:05e2 ff.); es steht nicht im Spielstand, nach dem Laden gilt 0 (nie).
int32_t RenovationCost(const save::SaveGame& g, const data::HouseTables& h, int b, int state) {
    return Div32(Mul32(Mul32(0x7f - state, (int32_t)g.U32(0x64c2)), (int32_t)h.prices[(size_t)b].price), 1000);
}

static void YearStart(save::MapFile& map, const data::HouseTables& h) {
    save::SaveGame& g = map.game;
    BalanceNewYear(g);                                                 // seg15:269d, seg15:2b11
    static const uint8_t kRenovate[9] = { 0, 0, 1, 1, 1, 1, 1, 1, 1 };
    const save::Bytes& owner = g.Ptr(DS_OWNER);
    const int year = GetDate(g).year;
    auto renovate = [&](save::Bytes& e) {
        if (e.size() < 8 || (size_t)e[0] >= h.info.size()) return;
        const int own = owner[(size_t)S16(e, 3) * MAPN + (size_t)S16(e, 5)];
        const int k = own < 9 ? kRenovate[own] : 0;
        if (k == 0 || (int16_t)year % k != 0) return;
        if (own == 1) {                                                // seg2:0660: Kosten, Bilanzposten 0x6A
            const int32_t cost = RenovationCost(g, h, e[0], e[7]);
            AddMoney(g, 1, -cost);
            BookBalance(g, 0x6a, -cost);
        }
        e[7] = 0x7f;
    };
    for (save::Bytes& e : g.lists[LIST_LODGING]) renovate(e);
    for (save::Bytes& e : g.lists[LIST_BUSINESS]) renovate(e);
    // Kreditgrenze nach Schwierigkeit DS:008C
    save::Bytes& limit = g.Ds(0x64ce);
    static const int32_t kRaise[3] = { 100000, 50000, 10000 };
    const int diff = (int16_t)g.U16(0x008c);
    if (diff >= 0 && diff <= 2) PutL32(limit, 0, L32(limit, 0) + kRaise[diff]);
}

// seg15:1345: Summe der Gaestekurve (Bilanzverlauf, dritte Kurve) eines Spielers ueber die letzten bis zu 12 Monate
static int32_t GuestsLastYear(save::SaveGame& g, int p) {
    const int fi = save::SaveGame::FindFieldByCode(15, 0x3cc0);
    if (fi < 0 || g.fields[(size_t)fi].size() < 0x3c28) return 0;
    const save::Bytes& blk = g.fields[(size_t)fi];
    const size_t base = 2 * 0xf0a;
    const int count = blk[base + 0xf08], start = blk[base + 0xf09];
    const int n = count < 12 ? count : 12;
    int32_t sum = 0;
    for (int i = 1; i <= n; i++) sum += L32(blk, base + (size_t)((count + start - i) % 120) * 0x20 + (size_t)p * 4 - 4);
    return sum;
}
// seg2:0134(p): Gaeste (Word +0x10) der Unterkuenfte von Spieler p mit Miete (Longint +0x12) ueber 320
static int32_t GuestsExpensiveLodging(save::SaveGame& g, int p) {
    const save::Bytes& owner = g.Ptr(DS_OWNER);
    int32_t sum = 0;
    for (const save::Bytes& e : g.lists[LIST_LODGING]) {
        if (e.size() < 0x16 || owner[(size_t)S16(e, 3) * MAPN + (size_t)S16(e, 5)] != p) continue;
        if (L32(e, 0x12) > 0x140) sum += S16(e, 0x10);
    }
    return sum;
}
// seg2:00a2(p): Gaeste (Longint +0x0C) der Haefen (Gebaeude 0x6D) von Spieler p
static int32_t GuestsHarbours(save::SaveGame& g, int p) {
    const save::Bytes& owner = g.Ptr(DS_OWNER);
    int32_t sum = 0;
    for (const save::Bytes& e : g.lists[LIST_BUSINESS]) {
        if (e.size() < 0x10 || e[0] != 0x6d || owner[(size_t)S16(e, 3) * MAPN + (size_t)S16(e, 5)] != p) continue;
        sum += L32(e, 0xc);
    }
    return sum;
}
// seg2:01d2: Mittel des Bytes +4 aller Inseln, gewichtet mit dem Word +0x352, gerundet: (Summe w / 2 + Summe w * b) / Summe w
static int32_t IslandAverage(save::SaveGame& g) {
    int32_t sw = 0, swb = 0;
    for (const save::Bytes& r : g.lists[LIST_ISLANDS]) {
        if (r.size() < 0x354) continue;
        const int32_t w = (uint16_t)(r[0x352] | r[0x353] << 8);
        swb += Mul32(w, r[4]); sw += w;
    }
    return Div32(Div32(sw, 2) + swb, sw);
}
// --- Goals of the 1997 scenarios 8..13 (extended version only; 1997 EXE seg2:0555 / seg2:075f) ---
// seg2:0317: exactly one island (list DS:6F0C, 1997 DS:7738) with word +0x352 >= 42 (Nordfriesland)
static bool OneBigIsland(save::SaveGame& g) {
    int n = 0;
    for (const save::Bytes& r : g.lists[LIST_ISLANDS])
        if (r.size() >= 0x354 && (uint16_t)(r[0x352] | r[0x353] << 8) >= 42) n++;
    return n == 1;
}
// seg2:0134(p) (1997, new): guests (word +0x10) of the lodgings of type 0 (camping) of player p
static int32_t GuestsCamping(save::SaveGame& g, int p) {
    const save::Bytes& owner = g.Ptr(DS_OWNER);
    int32_t sum = 0;
    for (const save::Bytes& e : g.lists[LIST_LODGING]) {
        if (e.size() < 0x12 || e[0] != 0 || owner[(size_t)S16(e, 3) * MAPN + (size_t)S16(e, 5)] != p) continue;
        sum += S16(e, 0x10);
    }
    return sum;
}
// seg2:036e(p): at least 9 businesses of player p from the wonder set DS:1458 with byte +0x15 >= 80 (PR-Wunder)
static bool WondersUsed(save::SaveGame& g, int p) {
    const save::Bytes& owner = g.Ptr(DS_OWNER);
    int n = 0;
    for (const save::Bytes& e : g.lists[LIST_BUSINESS]) {
        if (e.size() < 0x16) continue;
        const int b = e[0];
        const bool wonder = b == 0x1d || b == 0x1e || b == 0x23 || b == 0x25 || b == 0x3c || b == 0x6c || b == 0x6e || b == 0x7d || b == 0x7e;
        if (wonder && e[0x15] >= 0x50 && owner[(size_t)S16(e, 3) * MAPN + (size_t)S16(e, 5)] == p) n++;
    }
    return n >= 9;
}
// seg2:03fc: on every island the guests of player 1 (word +0x10 of his lodgings, island seg7:1e62 of the lodging
// cell, 3000 counters) exceed half the island longint +0xEE (Challenge)
static bool LeadOnAllIslands(save::MapFile& map) {
    save::SaveGame& g = map.game;
    const save::Bytes& owner = g.Ptr(DS_OWNER);
    std::vector<int32_t> sum(3000, 0);
    for (const save::Bytes& e : g.lists[LIST_LODGING]) {
        if (e.size() < 0x12) continue;
        const int x = S16(e, 3), y = S16(e, 5);
        if (owner[(size_t)x * MAPN + (size_t)y] != 1) continue;
        const int i = IslandAt(map, x, y);
        if (i >= 0 && i < (int)sum.size()) sum[(size_t)i] += S16(e, 0x10);
    }
    for (const save::Bytes& r : g.lists[LIST_ISLANDS]) {
        if (r.size() < 0xf2) continue;
        const int i = (uint16_t)(r[0] | r[1] << 8);
        const int32_t have = i < (int)sum.size() ? sum[(size_t)i] : 0;
        if (!(Div32(L32(r, 0xee), 2) < have)) return false;
    }
    return true;
}

// seg3:0faa: Punktzahl fuer die Bestenliste (DS:0068, nicht im Spielstand), je Teil auf 0..100 begrenzt
int32_t GoalScore(save::MapFile& map, const data::HouseTables& h) {
    save::SaveGame& g = map.game;
    auto lim = [](int32_t v) { return std::min<int32_t>(100, std::max<int32_t>(0, v)); };   // seg7:0f19 / 0f53
    const int32_t a = lim(Div32(PlayerWorth(map, h, 1), 90000));
    const int32_t b = lim(Div32(GuestsLastYear(g, 1), 1800));
    const int32_t c = lim(g.Ptr(DS_PLAYER_VALUES)[0x30]);                    // Ruf von Spieler 1
    int32_t sc = lim(Div32(a + b + c, 3));
    auto cut = [&](int32_t d) { sc = std::max(Div32(sc, 2), std::max<int32_t>(0, sc - d)); };
    if (g.U8(0x133c) != 0) cut(10);                                         // DS:133C (im Spielstand)
    const int diff = (int16_t)g.U16(0x008c);
    if (diff == 0) cut(20); else if (diff == 1) cut(10);
    return sc;
}
// seg2:0002(1): Pleite des Menschen - Vermoegen unter -Kreditgrenze und Vorjahressaldo (Bilanzposten 0x5E) negativ
static bool HumanBankrupt(save::MapFile& map, const data::HouseTables& h) {
    save::SaveGame& g = map.game;
    if (g.Ptr(DS_PLAYER_VALUES)[0x80] != 0) return false;
    if (PlayerWorth(map, h, 1) >= -(int32_t)g.U32(0x64ce)) return false;
    return BalanceAccount(g, 0x5e) < 0;
}
// seg2:0512 (Januar, Zaehler 5): Spielziel DS:006E erreicht (seg2:0297) oder verloren (seg2:042b)?
// Erreicht: DS:0071 = 1, Punktzahl (seg3:0faa, DS:0068, nicht im Spielstand) und Highscore-Fenster.
// Verloren: DS:0071 bleibt 0, Fenster seg14:1016. Ziele 4 bis 6 ueber die Zaehlroutinen seg2:0134, 00a2, 01d2.
// Liefert 1, wenn das Ziel erreicht oder verloren ist (Fenster fehlen), 2, wenn der Takt dabei abbricht (1996, Ziel 7).
// tutorialEndFix (switch tutorial_ende_1996): 1996 goal 7 ends like 1997 (end screen, no entry) instead of the fault.
static int YearCheck(save::MapFile& map, const data::HouseTables& h, bool tutorialEndFix) {
    save::SaveGame& g = map.game;
    if (g.U8(0x0071) != 0) return 0;
    const int goal = g.U8(0x006e), year = GetDate(g).year;
    save::Bytes& pv = g.Ptr(DS_PLAYER_VALUES);
    bool reached;
    switch (goal) {
    case 0: reached = year == 0x808; break;                              // 2056: im freien Spiel praktisch nie
    case 1: reached = PlayerWorth(map, h, 1) >= 50000000; break;
    case 2: reached = GuestsLastYear(g, 1) >= 120000; break;
    case 3: reached = pv[0x80] == 0 && pv[0x81] && pv[0x82] && pv[0x83] && pv[0x84] && pv[0x85] && pv[0x86] && pv[0x87]; break;
    case 4: reached = GuestsExpensiveLodging(g, 1) >= 4000; break;          // seg2:0379
    case 5: reached = GuestsHarbours(g, 1) >= 4000; break;                  // seg2:0395
    case 6: reached = GuestsLastYear(g, 1) >= 12000 && IslandAverage(g) > 70; break;   // seg2:03b1
    case 7: reached = year > 2000 || PlayerWorth(map, h, 1) >= 1000000; break;
    default: reached = false; break;
    }
    const bool ext = data::Extended() && goal >= 8 && goal <= 13;   // 1996 EXE: no goal above 7
    if (ext) {
        switch (goal) {
        case 8: reached = OneBigIsland(g); break;                            // seg2:06a5
        case 9: reached = GuestsCamping(g, 1) >= 5000; break;                // seg2:06ae
        case 10: reached = year == 2021; break;                              // seg2:06ca
        case 11: reached = WondersUsed(g, 1); break;                         // seg2:06e2
        case 12: reached = year == 2001; break;                              // seg2:06ec
        default: reached = LeadOnAllIslands(map); break;                     // 13: seg2:0704
        }
    }
    if (reached) {                                                       // seg2:052a (1997 seg2:08f8)
        g.Ds(0x0071)[0] = 1;
        g.highscoreEntry = g.U8(0x006f) == 0;                            // DS:0070 (money without end) counts as off
        g.highscorePending = g.highscoreEntry;
        g.highscoreScore = g.highscoreEntry ? GoalScore(map, h) : 0;     // seg3:0faa(1) -> DS:0068
        g.highscoreWorth = g.highscoreEntry ? PlayerWorth(map, h, 1) : 0;   // seg2:0c6e(1), text seg7:11a0
        g.highscoreName.clear();                                         // DS:0A02: name of player 1 (Pascal string)
        for (int i = save::SaveGame::FieldCount() - 1; i >= 0 && g.highscoreEntry; i--) {
            const save::FieldDef& d = save::SaveGame::Def(i);
            if (d.kind != save::T_DS || d.addr > 0x0a02 || (uint32_t)d.addr + d.size <= 0x0a02) continue;
            const save::Bytes& f = g.fields[(size_t)i];
            const size_t o = 0x0a02 - d.addr;
            const size_t n = o < f.size() ? f[o] : 0;
            for (size_t k = 1; k <= n && o + k < f.size(); k++) g.highscoreName += (char)f[o + k];
            break;
        }
        if (g.highscoreEntry && goal == 7 && !data::Extended()) {
            // 1996 seg9:1bdf with DS:6EE8 = 7: slot 7 lies behind the table (DS:6EE4, 0x1252 bytes, own selector); the
            // first write (seg9:1c2f, offset 0x127C) faults ("Allgemeine Schutzverletzung in Modul HOLIDAY.EXE bei
            // 0009:1C30", checked at the original 03.12.). The exception leaves the timer handler: no entry, no file,
            // DS:006C stays 0 (seg2:0592 not reached), no end screen (seg14:1016), rest of the tick skipped. DS:0068 keeps
            // the score. The 1997 EXE has a slot 7 in its table (no fault).
            g.highscoreEntry = g.highscorePending = false;
            if (!tutorialEndFix) return 2;
        }
        g.gameEnded = true;                                              // window seg14:1016 (surface)
        return 1;
    }
    bool lost;
    switch (goal) {
    case 0: case 7: lost = HumanBankrupt(map, h); if (lost) pv[0x80] = 1; break;
    case 1: case 2: case 3: case 6: lost = year == 0x7e1; break;          // 2017
    case 4: lost = year == 0x7eb; break;
    case 5: lost = year == 0x7d7; break;
    default: lost = false; break;
    }
    if (ext) {                                                           // 1997 seg2:075f, table cs:0x743
        switch (goal) {
        case 8: lost = year == 2016; break;
        case 9: lost = year == 2011; break;
        case 11: case 13: lost = year == 2026; break;
        default: lost = HumanBankrupt(map, h); if (lost) pv[0x80] = 1; break;   // 10, 12
        }
    }
    if (lost) {                                                          // seg2:05ba: DS:0068 = 0, DS:006C = 0
        g.highscoreEntry = g.highscorePending = false; g.highscoreScore = 0;
        g.gameEnded = true;                                              // Fenster seg14:1016 (Oberflaeche)
    }
    return lost ? 1 : 0;
}

// seg2:5307, alle 1 x Geschwindigkeit Takte
// Liefert true, wenn der Takt abbricht (Ausnahme in seg2:0512, 1996 Ziel 7)
static bool DayStep(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng, bool tutorialEndFix) {
    save::SaveGame& g = map.game;
    const Date d = GetDate(g);
    save::Bytes& siteDay = g.Ds(DS_SITE_DAY);
    if (d.day != (siteDay[0] | siteDay[1] << 8)) {
        CountDownSites(map, gd, h, rng);
        W16(siteDay, 0, d.day);
        return false;
    }
    save::Bytes& step = g.Ds(DS_DAY_STEP);
    int32_t n = S32(step) + 1;
    W32(step, n);
    if (n > 12 && d.day == 1) {
        n = 0;
        W32(step, n);
        if (d.month == 1) YearStart(map, h);                           // seg2:4f64
    }
    if (d.month == 1 && n == 5 && YearCheck(map, h, tutorialEndFix) == 2) return true;   // seg2:0512
    MonthStep(map, gd, h, rng, n);
    return false;
}

bool Simulation::Tick(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng) {
    save::SaveGame& g = map.game;
    // Meldung in der Infoleiste ablaufen lassen (Text loeschen: seg7:22de, Oberflaeche)
    save::Bytes& msg = g.Ds(DS_MESSAGE_TICKS);
    if ((int16_t)(msg[0] | msg[1] << 8) > 0) W16(msg, 0, (msg[0] | msg[1] << 8) - 1);
    // DS:0060: Hinweistexte unter der Maus (Oberflaeche)

    bool newDay = false;
    // seg5:21ea: DS:0067 haelt an; 1997 (seg5:21f1) nur, wenn das Meldungsfenster [DS:684C]+0x29 sichtbar ist
    const bool wasRunning = g.U8(DS_PAUSE) == 0 || (messageHidden && data::Extended());
    g.messageOpened = false;
    if (wasRunning) {
        subTicks++; dayTicks++;
        // Teilschritte je Tag, Sprungtabelle seg5:1e7f:
        //   1 seg3:3084 (Ereignisse), 2 seg21:117e (Aktionen), 3 und 5 seg3:129e (Palmen), 4 seg2:1b4b (Strandleben)
        if (dayTicks == 1) openEffects += EventStep(map, gd, h, rng);
        else if (dayTicks == 2) openEffects += ActionStep(map, gd, h, rng);
        else if (dayTicks == 3 || dayTicks == 5) PalmStep(map, gd, h, rng);
        else if (dayTicks == 4) BeachStep(map, gd, rng);
        // seg10:12e9 bei Text 0x15: Sprites 0x46 ueber die Flaeche des Gebaeudes am Meldungsort (Anker seg7:154c)
        for (const auto& m : g.messageMarks) {
            int ax = m.first, ay = m.second;
            if (!BuildingAnchor(map, gd, m.first, m.second, ax, ay)) continue;
            const int o = g.Ptr(DS_OBJECT)[(size_t)ax * MAPN + (size_t)ay];
            const auto& nr = gd.hausNr[(size_t)o];
            const int w = nr.size() > 3 ? nr[3] : 1, hh = nr.size() > 4 ? nr[4] : 1;
            for (int i = 0; i < w; i++)
                for (int j = 0; j < hh; j++) CreateSprite(map, gd, rng, 0x46, ax + i, ay + j);
        }
        g.messageMarks.clear();
        const int32_t speed = (int32_t)g.U32(DS_SPEED);
        if ((int64_t)dayTicks >= (int64_t)(int32_t)((uint32_t)speed * 6u)) {
            dayTicks = 0;
            NextDay(g);
            newDay = true;
            // seg7:0148/228d Datum anzeigen, seg4:367e (Oberflaeche)
        }
        if ((int64_t)subTicks >= (int64_t)speed) {
            subTicks = 0;
            if (DayStep(map, gd, h, rng, tutorialEndFix)) return newDay;                 // exception: rest of the timer tick skipped
        }
    }
    save::Bytes& ph = g.Ds(DS_PHASE30);
    W16(ph, 0, ((int16_t)(ph[0] | ph[1] << 8) + 1) % 30);
    // seg16:0002(DS:9E): Besucher-Sprites losschicken (auch in der Pause)
    const SpawnStats st = VisitorStep(map, gd, h, rng, (int16_t)(ph[0] | ph[1] << 8));
    spritesCreated += st.created;
    openEffects += st.incomplete;
    // seg5:22dc Rollen der Ansicht (Oberflaeche). seg5:2367: bei DS:0087 = 1 (Erdbeben) zwei Zufallszahlen fuer
    // das Wackeln des Fensters (nur aus dem Code, am Original nicht geprueft).
    if (g.U8(DS_QUAKE) == 1) {
        rng.Int(7); rng.Int(7);                                          // Fenster wackelt
        if (subTicks == 1) QuakeHits(map, gd, h, rng);                   // seg21:0d1c
    }
    // seg5:23d6: Meldungsfenster sichtbar -> seg10:1b3e; waehrend die Sprache spielt, Sprecherin aus dem Spielzufall
    // (seg10:1c41 Mund Random(5), seg10:1c88 Random(20) = 1 -> Augen Random(3) + 1)
    if (g.tvSpeaking) {
        g.tvMouth = rng.Int(5);
        g.tvEyes = rng.Int(20) == 1 ? rng.Int(3) + 1 : 0;
    } else g.tvMouth = g.tvEyes = 0;
    // seg5:23e6: bei DS:0054 != 0 bewegt seg19:5293 alle Sprites (nach dem Code, am Original noch nicht geprueft).
    // Danach bei DS:0056 = 1 seg19:2373 (Sprites der sichtbaren Gebaeude, Wale, Haie), ebenfalls ungeprueft.
    if (g.U8(0x0054) != 0) {
        SpawnStats ms;
        MoveSprites(map, gd, rng, ms, &h);
        if (g.U8(0x0056) == 1) {
            SpawnVisibleSprites(map, gd, rng, ms);                       // seg19:2373
            render::CollectSprites(map, gd);                             // seg18:385d (schreibt +0x0C..+0x14); Zeichnen seg18:38c4 in der Oberflaeche
        }
        openEffects += ms.incomplete;
        spritesCreated += ms.created;
    }
    if (wasRunning && g.messageOpened) {                             // eine Meldung hat das Spiel angehalten
        messages++;
        if (closeMessages) g.Ds(DS_PAUSE)[0] = 0;                        // Fenster sofort geschlossen
    }
    return newDay;
}

}
