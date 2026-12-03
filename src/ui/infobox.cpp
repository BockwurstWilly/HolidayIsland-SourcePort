#include "infobox.h"
#include "../audio/audio.h"
#include "../data/files.h"
#include "../game/actions.h"
#include "../game/build.h"
#include "../game/sim.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <sstream>

namespace ui {

using save::MAPN;

// ------------------------------------------------------------------ Laden (seg8:0e13, seg8:17f3, seg8:1f69)

namespace {

struct LineReader {
    std::vector<std::string> l; size_t k = 0; std::string file;
    const std::string& Line() {
        static const std::string empty;
        return k < l.size() ? l[k++] : (k++, empty);     // ReadLn am Dateiende liefert im Original einen Leerstring
    }
    void Skip(int n) { while (n-- > 0) Line(); }
    // Read(Integer) ueber eine Zeile, dann ReadLn
    std::vector<int> Ints(int n) {
        std::istringstream s(Line());
        std::vector<int> v((size_t)n, 0);
        for (int x = 0; x < n; x++) if (!(s >> v[(size_t)x])) throw data::Error(file + ": Zahl fehlt in Zeile " + std::to_string(k));
        return v;
    }
};

// Felder zu fuenf Zeichen (Copy(s, 1, 5); Delete(s, 1, step))
std::string Field(std::string& s, size_t step) {
    std::string f = s.substr(0, std::min<size_t>(5, s.size()));
    s.erase(0, std::min(step, s.size()));
    return f;
}

}

InfoboxData LoadInfobox() {
    InfoboxData d;
    d.back = data::LoadBmp("INFOBOX.BMP");
    static const char* names[InfoboxData::IMAGES] = { "IBBUTTON.BMP", "IBBUTPRE.BMP", "IBBLNK.BMP", "IBBLNKPR.BMP",
                                                      "IBBRTS.BMP", "IBBRTSPR.BMP", "IBBUTTON.BMP", "IBBUTPRE.BMP" };
    for (int n = 0; n < InfoboxData::IMAGES; n++) d.images[n] = data::LoadBmp(names[n]);

    LineReader r; r.file = "INFOBOX.DAT"; r.l = data::ReadTextLines("DATA\\INFOBOX.DAT");
    r.Skip(1);
    for (int a = 0; a < InfoboxData::ARTS; a++) {
        std::vector<int> v = r.Ints(InfoboxData::ROWS);
        for (int z = 0; z < InfoboxData::ROWS; z++) d.rows[a][z] = v[(size_t)z] != 0;
    }
    r.Skip(2);
    for (int z = 0; z < InfoboxData::ROWS; z++) {
        std::string s = r.Line();
        int v[9];
        for (int f = 0; f < 9; f++) v[f] = atoi(Field(s, 5).c_str());
        d.layout[z] = { v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8] };
    }
    r.Skip(2); { std::string s = r.Line(); d.maxW = atoi(Field(s, 5).c_str()); }
    r.Skip(2); { std::string s = r.Line(); d.maxH = atoi(Field(s, 5).c_str()); }
    r.Skip(2);
    for (int z = 0; z < InfoboxData::ROWS; z++) {
        std::string s = r.Line();
        for (int k = 0; k < 3; k++) {
            std::string f = Field(s, 6);
            d.align[z][k] = f == "cente" ? 1 : f == " left" ? 0 : 2;
        }
    }
    r.Skip(3);
    for (int b = 0; b < InfoboxData::BUTTON_ROWS; b++) {
        std::vector<int> v = r.Ints(8);
        InfoboxData::ButtonRow& br = d.buttonRows[b];
        br.width = v[0]; br.height = v[1]; br.withText = v[2] != 0; br.textX = v[3]; br.textW = v[4];
        br.withValue = v[5] != 0; br.valueX = v[6]; br.valueW = v[7];
    }
    r.Skip(3);
    // seg8:17f3: Bilder je Knopf (Ruhe, gedrueckt)
    static const int img[InfoboxData::BUTTONS][2] = { {0,1}, {2,3}, {4,5}, {0,1}, {0,1}, {6,7}, {6,7}, {6,7}, {6,7} };
    for (int b = 0; b < InfoboxData::BUTTONS; b++) {
        std::vector<int> v = r.Ints(3);
        d.buttons[b] = { v[0], v[1], v[2], std::string(), img[b][0], img[b][1] };
    }
    r.Skip(2);
    for (int z = 0; z < InfoboxData::BUTTON_ROWS; z++) {
        std::vector<int> v = r.Ints(InfoboxData::BUTTONS);
        for (int b = 0; b < InfoboxData::BUTTONS; b++) d.buttonsInRow[z][b] = v[(size_t)b] != 0;
    }
    r.Skip(2);
    for (int a = 0; a < InfoboxData::ARTS; a++) {
        std::vector<int> v = r.Ints(InfoboxData::BUTTON_ROWS);
        for (int z = 0; z < InfoboxData::BUTTON_ROWS; z++) d.rowsOfArt[a][z] = v[(size_t)z] != 0;
    }

    // INFOBOX.TXT: Kopfzeile, 17 x (Beschriftung, Einheit), Kopfzeile, 10 Bodentexte, 3 Zeilen, 8 Knopfzeilentexte
    // (hoechstens 50 Zeichen), 3 Zeilen, 9 Knopftexte (30), 2 Zeilen, 10 Preisbeschriftungen (25)
    LineReader t; t.file = "INFOBOX.TXT"; t.l = data::ReadTextLines("TEXTE\\INFOBOX.TXT");
    t.Skip(1);
    for (int z = 0; z < InfoboxData::ROWS; z++) { d.rowTexts[z][0] = t.Line(); d.rowTexts[z][1] = t.Line(); }
    t.Skip(1);
    for (int n = 0; n < 10; n++) d.groundTexts[n] = t.Line();
    t.Skip(3);
    for (int b = 0; b < InfoboxData::BUTTON_ROWS; b++) d.buttonRows[b].text = t.Line().substr(0, 50);
    t.Skip(3);
    for (int b = 0; b < InfoboxData::BUTTONS; b++) d.buttons[b].text = t.Line().substr(0, 30);
    t.Skip(2);
    for (int n = 0; n < 10; n++) d.priceLabels[n] = t.Line().substr(0, 25);
    return d;
}

// ------------------------------------------------------------------ Spielstand lesen

namespace {

enum { LIST_ISLANDS = 0, LIST_LODGING = 1, LIST_BUSINESS = 2, LIST_SITES = 3 };
enum { BUILDING_SITE = 0x1f };
enum : uint16_t { DS_PLAYER_NAMES = 0x0902, DS_ISLAND = 0x5528 };

int U16(const save::Bytes& b, size_t o) { return o + 1 < b.size() ? (b[o] | b[o + 1] << 8) : 0; }
int S16(const save::Bytes& b, size_t o) { return (int16_t)U16(b, o); }
int32_t S32(const save::Bytes& b, size_t o) {
    return o + 3 < b.size() ? (int32_t)(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24) : 0;
}
int U8(const save::Bytes& b, size_t o) { return o < b.size() ? b[o] : 0; }

int BookingClass(int kind) { return game::BookingClass(kind); }                        // DS:1341
int PriceColumn(const data::HouseTables& h, int b) { return game::BookingColumn(h, b); }   // seg3:2493
// DS:177D: Infobox-Art je Bauart (DS:177C fuer Bauart -1, die Baustelle)
int ArtOfKind(int kind) {
    static const uint8_t t[13] = { 13, 1, 0, 2, 3, 4, 5, 6, 11, 7, 8, 9, 10 };
    return kind >= -1 && kind <= 11 ? t[kind + 1] : InfoboxData::ART_GROUND;
}
// Objekte, die keine Gebaeude sind (Menge DS:1378): Bruecke, Palme, Strandleben, 52, leer
bool IsNoBuilding(int obj) { return obj == 11 || obj == 12 || obj == 36 || obj == 52 || obj == 255; }

// seg7:1fdb: groesste der vier Eckhoehen, 0 am Rand
int MaxCorner(const save::MapFile& m, int i, int j) {
    if (i < 1 || i > 249 || j < 1 || j > 249) return 0;
    auto H = [&](int a, int b) { return (int)m.height[a * MAPN + b]; };
    return std::max(std::max(H(i - 1, j - 1), H(i, j - 1)), std::max(H(i - 1, j), H(i, j)));
}

int IslandAt(const save::MapFile& map, int x, int y) { return game::IslandAt(map, x, y); }   // seg7:1e62

// Pascal-String an DS:0902 + Spieler * 256
std::string PlayerName(const save::SaveGame& g, int player) {
    const save::Bytes& n = g.Ds(DS_PLAYER_NAMES);
    const size_t o = (size_t)player * 256;
    if (o >= n.size()) return std::string();
    const size_t len = std::min<size_t>(n[o], n.size() - o - 1);
    return std::string(n.begin() + (long)o + 1, n.begin() + (long)(o + 1 + len));
}

// seg33:0764 (Str eines Longint)
std::string Str(long v) { return std::to_string(v); }

// seg7:13da: Betrag * Waehrungsfaktor mit zwei Nachkommastellen (seg7:108b). Der Tausenderpunkt steht wie im
// Original fuenf Stellen vor der letzten Ziffer, also erst ab acht Ziffern und dort an falscher Stelle.
std::string FormatCents(const data::HouseTables& h, long value) {
    std::string s = std::to_string((long long)value * h.currencyFactor);
    const char dec = h.thousandsSep == '.' ? ',' : '.', sep = h.thousandsSep;
    const int neg = !s.empty() && s[0] == '-' ? 1 : 0;
    while ((int)s.size() - neg < 3) s.insert((size_t)neg, 1, '0');       // Insert('0', s, neg + 1)
    int p = (int)s.size() - 1;
    s.insert((size_t)p - 1, 1, dec);                                     // Insert(dec, s, p)
    for (p -= 5; neg + 2 <= p; p -= 3) s.insert((size_t)p - 1, 1, sep);
    return s;
}

// Was seg8:1899 ueber die Zelle sammelt
struct CellInfo {
    int art = InfoboxData::ART_GROUND;
    int obj = 255, ground = 2, height = 0;                      // +0x1A1, +0x1A3, +0x1A2
    int sitePos = -1;                                            // Eintrag in Liste 3 (+0x1B2)
    const save::Bytes* entry = nullptr;                          // Eintrag in Liste 1/2 (+0x1B6)
    int roadValue = 0, condition = 0, used = 0;                  // +0x1A5, +0x1A6, +0x1AF
    long income = 0, rate = 0;                                   // +0x1A7, +0x1AB
    const save::Bytes* island = nullptr;                         // +0x1BA
};

// seg7:154c: Ankerzelle (linke obere) des Gebaeudes auf (i,j)
void Anchor(const save::MapFile& m, const data::GameData& gd, int i, int j, int& ai, int& aj) {
    const int obj = m.object[i * MAPN + j];
    const std::vector<int>& nr = gd.hausNr[(size_t)obj];
    const int cells = nr[5] ? nr[5] : 1, w = nr[3] ? nr[3] : 1;
    const int v = m.variant[i * MAPN + j] % cells;
    ai = i - v % w; aj = j - v / w;
}

CellInfo Classify(const InfoboxContext& c, const Infobox& box) {
    CellInfo ci;
    const save::MapFile& m = c.map;
    const int i = box.i, j = box.j;
    if (i < 0 || i > 250 || j < 0 || j > 250) return ci;         // seg7:1fc2: ausserhalb -> Ozean
    if (box.islandMode && IslandAt(m, i, j) != 0) {
        const int nr = IslandAt(m, i, j);
        for (const save::Bytes& r : m.game.lists[LIST_ISLANDS]) if (U16(r, 0) == nr) { ci.island = &r; break; }   // seg14:2591
        ci.art = InfoboxData::ART_ISLAND;
        return ci;
    }
    const size_t cell = (size_t)i * MAPN + j;
    ci.obj = m.object[cell]; ci.ground = m.ground[cell]; ci.height = MaxCorner(m, i, j);
    if (IsNoBuilding(ci.obj)) {
        ci.art = ((ci.ground >= 10 && ci.ground <= 0x3a) || (ci.ground >= 0x5f && ci.ground <= 100)) ? InfoboxData::ART_ROAD : InfoboxData::ART_GROUND;
        return ci;
    }
    const int kind = c.houses.info[(size_t)ci.obj][5];
    ci.art = ArtOfKind(kind);
    if (ci.obj == BUILDING_SITE) {                               // seg16:1995: Bauauftrag, dessen Flaeche (i,j) enthaelt
        const std::vector<save::Bytes>& sites = m.game.lists[LIST_SITES];
        for (size_t n = 0; n < sites.size(); n++) {
            const save::Bytes& s = sites[n];
            const int x = S16(s, 1), y = S16(s, 3), b = U8(s, 7);
            if (x <= i && y <= j && b < (int)c.gd.hausNr.size() &&
                i < c.gd.hausNr[(size_t)b][3] + x && j < c.gd.hausNr[(size_t)b][4] + y) { ci.sitePos = (int)n; break; }
        }
        return ci;
    }
    // seg16:17a0 / 169a: Eintrag der Ankerzelle in Liste 1 (Unterkunft) oder 2 (Betrieb)
    int ai, aj; Anchor(m, c.gd, i, j, ai, aj);
    const int cls = BookingClass(kind);
    const int list = cls == 0 ? LIST_LODGING : (cls == 1 || cls == 2) ? LIST_BUSINESS : -1;
    if (list < 0) return ci;
    for (const save::Bytes& e : m.game.lists[list]) {
        if (S16(e, 3) != ai || S16(e, 5) != aj) continue;
        ci.entry = &e;
        ci.condition = U8(e, 7); ci.roadValue = U8(e, 2);
        if (list == LIST_LODGING) {
            ci.used = S16(e, 0x10); ci.rate = S32(e, 0x12);
            ci.income = (long)((int32_t)ci.used * (int32_t)ci.rate);
        } else {
            ci.used = U8(e, 0x15); ci.rate = S32(e, 0x16);
            ci.income = (long)((int32_t)ci.used * (int32_t)ci.rate / 100);
        }
        break;
    }
    return ci;
}

// ------------------------------------------------------------------ Zeichnen ins Infoimage

void Blit(render::Framebuffer& fb, const data::Atlas& a, int sx, int sy, int w, int h, int dx, int dy) {
    for (int y = 0; y < h; y++) {
        const int ty = dy + y, ay = sy + y;
        if (ty < 0 || ty >= fb.h || ay < 0 || ay >= a.h) continue;
        for (int x = 0; x < w; x++) {
            const int tx = dx + x, ax = sx + x;
            if (tx < 0 || tx >= fb.w || ax < 0 || ax >= a.w) continue;
            fb.px[(size_t)ty * fb.w + tx] = a.pal[a.idx[(size_t)ay * a.w + ax]];
        }
    }
}

struct Painter {
    const InfoboxContext& c;
    Infobox& box;
    const CellInfo& ci;
    int y = 3, w = 0;                                            // +0x19D, +0x19F

    void Text(int x, int ty, int width, int align, const std::string& s) {
        DrawTextBox(box.image, c.font, x, ty, width, align, s, FONT_BLACK);
    }

    std::string Name(int b) const { return b >= 0 && (size_t)b < c.houses.names.size() ? c.houses.names[(size_t)b] : std::string(); }
    int Capacity() const { return ci.obj < (int)c.houses.info.size() ? (int16_t)c.houses.info[(size_t)ci.obj][3] : 0; }

    // seg8:014b: Zeile z
    void Row(int z) {
        const InfoboxData& d = c.data;
        const save::MapFile& m = c.map;
        const data::HouseTables& h = c.houses;
        std::string label = d.rowTexts[z][0], value;
        const int cell = box.i * MAPN + box.j;
        switch (z) {
        case 0: {                                                // Name, bei Unterkuenften und Lokalen mit Klasse
            const int kind = h.info[(size_t)ci.obj][5];
            value = Name(ci.obj);
            if (kind >= 0 && kind <= 2) value += "   " + Str(ci.entry ? U8(*ci.entry, 1) : 0) + "_*";
            break; }
        case 1:                                                  // Bodenbeschreibung oder Gebaeude der Baustelle
            if (ci.obj == BUILDING_SITE) value = ci.sitePos >= 0 ? Name(U8(m.game.lists[LIST_SITES][(size_t)ci.sitePos], 7)) : std::string();
            else if (ci.ground == 2) value = d.groundTexts[ci.height == 0 ? 0 : 1];
            else if (ci.ground == 1) value = d.groundTexts[2];
            else if (ci.ground == 0) value = d.groundTexts[3];
            else if (ci.ground == 4) value = d.groundTexts[4];
            else if (ci.ground >= 10 && ci.ground <= 0x18) value = d.groundTexts[5];
            else if (ci.ground >= 0x19 && ci.ground <= 0x27) value = d.groundTexts[6];
            else if (ci.ground >= 0x28 && ci.ground <= 0x36) value = d.groundTexts[7];
            else if ((ci.ground >= 0x37 && ci.ground <= 0x3a) || (ci.ground >= 0x5f && ci.ground <= 100)) value = d.groundTexts[8];
            else if (ci.ground > 0x3a && ci.ground < 0x5f) value = d.groundTexts[9];
            break;
        case 3: value = PlayerName(m.game, m.owner[cell]); break;
        case 4: value = data::FormatPrice(h, ci.income); break;
        case 5: value = data::FormatPrice(h, ci.obj < (int)h.prices.size() ? h.prices[(size_t)ci.obj].upkeep : 0); break;
        case 6: value = Str(ci.used) + "/" + Str(Capacity()); break;
        case 7: value = Str((long)((int32_t)Capacity() * ci.used / 100)) + "/" + Str(Capacity()); break;
        case 8: value = data::FormatPrice(h, ci.entry ? S32(*ci.entry, 0x12) / 4 : 0); break;
        case 9: {
            value = FormatCents(h, DailyPrice());
            if (ci.entry) label = d.priceLabels[PriceColumn(h, U8(*ci.entry, 0))];
            break; }
        case 10: value = Str(ci.condition * 100 / 0x7f); break;
        case 11: {
            const int rest = ci.sitePos >= 0 ? S16(m.game.lists[LIST_SITES][(size_t)ci.sitePos], 5) : 0;
            const std::vector<std::string>& o = h.otherTexts;
            value = (o.size() > 20 ? o[19] : std::string()) + " " + Str(rest) + " " + (o.size() > 20 ? o[20] : std::string());
            break; }
        case 12: value = Str(ci.height * 3); break;
        case 14: value = Str(ci.island ? U8(*ci.island, 4) : 0); break;
        case 15: value = Str(ci.island ? S32(*ci.island, 0xee) : 0); break;
        case 16: value = Str(ci.island ? U16(*ci.island, 0x352) : 0); break;
        default: break;
        }
        const InfoboxData::RowLayout& L = d.layout[z];
        if (L.textX2) Text(L.textX1, y, L.textX2 - L.textX1, d.align[z][0], label);
        if (L.valueX2) Text(L.valueX1, y, L.valueX2 - L.valueX1, d.align[z][2], value);
        if (L.unitX2) Text(L.unitX1, y, L.unitX2 - L.unitX1, d.align[z][1], d.rowTexts[z][1]);
        y += L.height;
        w = std::max(w, L.width);
    }

    // (Preis * 100 / 30) / Kapazitaet: Tagespreis je Gast in Pfennig/Waehrungsfaktor (seg8:057b, seg8:0c96)
    long DailyPrice() const {
        if (!ci.entry) return 0;
        const int b = U8(*ci.entry, 0);
        const int cap = (int16_t)c.houses.info[(size_t)b][3];
        const int32_t v = S32(*ci.entry, 0x16) * 100 / 30;
        return cap ? (long)(v / cap) : 0;
    }

    // seg8:0afe / 098d
    void Button(int b) {
        Infobox::ButtonState& s = box.buttons[b];
        s.shown = true; s.pressed = false; s.y = y;
        DrawButton(c.data, box, c.font, b);
    }
    static void DrawButton(const InfoboxData& d, Infobox& box, const Font& font, int b) {
        const InfoboxData::Button& B = d.buttons[b];
        const Infobox::ButtonState& s = box.buttons[b];
        Blit(box.image, d.images[s.pressed ? B.imagePressed : B.image], 0, 0, B.w, B.h, B.x, s.y);
        const int o = s.pressed ? 1 : 0;                         // gedrueckt: Text um einen Pixel nach rechts unten (seg8:0a44)
        DrawTextBox(box.image, font, B.x + o, s.y + 2 + o, B.w, 1, B.text, FONT_BLACK);
    }

    // seg8:0d3a: Knopfzeile z
    void ButtonRow(int z) {
        const InfoboxData& d = c.data;
        for (int b = 0; b < InfoboxData::BUTTONS; b++) if (d.buttonsInRow[z][b]) Button(b);
        const InfoboxData::ButtonRow& R = d.buttonRows[z];
        if (R.withText) {                                        // seg8:0b40
            if (z == 2) Text(R.textX, y, R.textW, 0, ci.entry ? d.priceLabels[PriceColumn(c.houses, U8(*ci.entry, 0))] : d.priceLabels[10]);
            else Text(R.textX, y, R.textW, 0, R.text);
        }
        if (R.withValue) {                                       // seg8:0c00
            const std::string dm = c.houses.otherTexts.size() > 5 ? c.houses.otherTexts[5] : std::string();
            if (z == 1) Text(R.valueX, y, R.valueW, 1, data::FormatPrice(c.houses, ci.entry ? S32(*ci.entry, 0x12) / 4 : 0) + " " + dm);
            else if (z == 2) Text(R.valueX, y, R.valueW, 1, FormatCents(c.houses, DailyPrice()) + " " + dm);
        }
        y += R.height;
        w = std::max(w, R.width);
    }
};

// seg8:1b92: Fensterbild neu aufbauen
void Render(Infobox& box, const InfoboxContext& c) {
    const InfoboxData& d = c.data;
    box.image.Resize(d.maxW, d.maxH);
    Blit(box.image, d.back, 0, 0, d.maxW, d.maxH, 0, 0);
    const CellInfo ci = Classify(c, box);
    Painter p{ c, box, ci };
    for (Infobox::ButtonState& s : box.buttons) s = Infobox::ButtonState();
    for (int z = 0; z < InfoboxData::ROWS; z++) if (d.rows[ci.art][z]) p.Row(z);       // seg8:1a75
    if (box.persistent) {
        const save::MapFile& m = c.map;
        const bool inMap = box.i >= 0 && box.i <= 250 && box.j >= 0 && box.j <= 250;
        const size_t cell = inMap ? (size_t)box.i * MAPN + box.j : 0;
        if (inMap && m.owner[cell] < 2 && m.ground[cell] != 2) {
            for (int z = 0; z < InfoboxData::BUTTON_ROWS; z++) if (d.rowsOfArt[ci.art][z]) p.ButtonRow(z);
        } else {
            p.ButtonRow(7);
        }
    }
    p.y += 2;
    // Raender aus INFOBOX.BMP: rechts die Spalten 283..286, unten die Zeilen 203..206
    Blit(box.image, d.back, 0x11b, 0, 4, p.y, p.w - 3, 0);
    Blit(box.image, d.back, 0, 0xcb, p.w - 1, 4, 0, p.y - 3);
    box.w = p.w; box.h = p.y;
}

bool Hit(const InfoboxData& d, const Infobox& box, int b, int x, int y) {   // seg8:2478, Grenzen eingeschlossen
    const InfoboxData::Button& B = d.buttons[b];
    const int by = box.buttons[b].y;
    return x >= B.x && y >= by && x <= B.x + B.w && y <= by + B.h;
}

}

// ------------------------------------------------------------------ Oeffnen, Schliessen, Bedienung

void OpenInfobox(Infobox& box, const InfoboxContext& c, int i, int j, int mx, int my, bool persistent, int screenW, int screenH) {
    box.persistent = persistent;                                 // seg5:19cd / 19ed: DS:64B8
    box.islandMode = false;
    box.visible = true;
    box.i = i; box.j = j;
    Render(box, c);                                              // seg8:1ccf
    box.left = mx + 20 + box.w < screenW ? mx + 10 : mx - 10 - box.w;
    box.top = my + 20 + box.h < screenH ? my + 10 : my - 10 - box.h;
}

void CloseInfobox(Infobox& box) {
    box.visible = false;                                         // seg8:1ee0: Hoehe 0
    box.persistent = false;
}

InfoboxEvents UpdateInfobox(Infobox& box, const InfoboxContext& c, int mx, int my, bool pressed, bool released, int key) {
    InfoboxEvents ev;
    if (!box.visible || !box.persistent) return ev;
    const int x = mx - box.left, y = my - box.top;
    ev.mouseOver = x >= 0 && y >= 0 && x < box.w && y < box.h;
    if (key == 13 || key == 27) { CloseInfobox(box); return ev; }       // FormKeyDown seg8:284b
    const InfoboxData& d = c.data;
    if (pressed && ev.mouseOver)                                 // InfoimageMouseDown seg8:2742
        for (int b = 0; b < InfoboxData::BUTTONS; b++)
            if (box.buttons[b].shown && Hit(d, box, b, x, y)) {
                box.buttons[b].pressed = true;
                Painter::DrawButton(d, box, c.font, b);
                audio::Sound(audio::SND_BUTTON_HI);              // seg8:2793
            }
    if (released)                                                // InfoimageMouseUp seg8:27b4
        for (int b = 0; b < InfoboxData::BUTTONS; b++) {
            if (!box.buttons[b].shown || !box.buttons[b].pressed) continue;
            box.buttons[b].pressed = false;
            Painter::DrawButton(d, box, c.font, b);
            audio::Sound(audio::SND_BUTTON_LO);                  // seg8:2808
            if (Hit(d, box, b, x, y)) ev.action = b;
        }
    // seg8:24d6. 0 Renovieren, 1/2 Miete bzw. Preis -/+, 3 Bestechen, 4 Verkaufen (game::actions, danach neu aufbauen)
    game::ActionResult r;
    switch (ev.action) {
    case 0: r = game::Renovate(c.map, c.gd, c.houses, 1, box.i, box.j); Render(box, c); break;
    case 1: r = game::ChangePrice(c.map, c.gd, c.houses, box.i, box.j, -1); Render(box, c); break;
    case 2: r = game::ChangePrice(c.map, c.gd, c.houses, box.i, box.j, +1); Render(box, c); break;
    case 3: r = game::Bribe(c.map, c.gd, c.houses, 1, box.i, box.j); Render(box, c); break;
    case 4: if (game::Sell(c.map, c.gd, c.houses, box.i, box.j)) Render(box, c); break;   // seg3:3006 (Ereignis 9)
    case 5: case 6: CloseInfobox(box); break;                    // Abbruch, OK
    case 8: CloseInfobox(box); ev.overview = true; break;        // Uebersicht: Gebaeudeuebersicht
    case 7: ShowIslandInfo(box, c); break;                       // Insel-Info
    default: break;
    }
    ev.message = r.message;
    return ev;
}

void ShowIslandInfo(Infobox& box, const InfoboxContext& c) {
    box.islandMode = true;                                       // seg8:1e83 -> 1ccf mit der eigenen Lage
    Render(box, c);
}

void DrawInfobox(render::Framebuffer& fb, const Infobox& box) {
    if (!box.visible) return;
    for (int y = 0; y < box.h; y++) {
        const int ty = box.top + y;
        if (ty < 0 || ty >= fb.h || y >= box.image.h) continue;
        for (int x = 0; x < box.w; x++) {
            const int tx = box.left + x;
            if (tx < 0 || tx >= fb.w || x >= box.image.w) continue;
            fb.px[(size_t)ty * fb.w + tx] = box.image.px[(size_t)y * box.image.w + x];
        }
    }
}

}
