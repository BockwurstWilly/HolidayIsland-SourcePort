#include "baumenue.h"
#include "../data/files.h"
#include "../audio/audio.h"
#include <algorithm>
#include <cstdlib>

namespace ui {

typedef BauMenueData::Rect Rect;

// Rechteck-Nummern in BAUMENU.DAT "Lage der Dinge" (je Fenstergroesse gleich belegt)
enum {
    R_ALL = 0, R_CLOSE = 1, R_TITLE = 2, R_HEADING = 3, R_UP = 4, R_UP_HIT = 5, R_DOWN = 6, R_DOWN_HIT = 7,
    R_LIST = 8, R_PREVIEW = 9, R_ROTATE = 10, R_NAME = 11,
    R_PRICE_L = 13, R_PRICE = 14, R_CURRENCY = 15, R_TIME_L = 16, R_TIME = 17, R_TIME_UNIT = 18,
    R_UPKEEP_L = 19, R_UPKEEP = 20, R_UPKEEP_UNIT = 21, R_CAP_L = 22, R_CAP = 23, R_CAP_UNIT = 24,
    R_INCOME_L = 25, R_INCOME = 26, R_INCOME_UNIT = 27,
    R_CLOSEBTN = 28, R_CLOSEBTN_HIT = 29, R_BUILD = 30, R_BUILD_HIT = 31
};
// Feld +0x1EB beim Ziehen an der Titelleiste
enum { PRESS_DRAG = 2 };
// Texte in BAUMENU.TXT, zweiter Abschnitt
enum { T_PRICE, T_TIME, T_UPKEEP, T_PER_MONTH, T_CAPACITY, T_GUESTS, T_RENT, T_TURNOVER, T_CLOSE, T_BUILD };

static const int LIST_ROW_H = 15;
static const int LIST_ROWS[2] = { 7, 11 };                               // DS:14CA / DS:14CC
// Pfeiltasten im Fenster (FormKeyDown seg4:3290): Nachbar-Rubrik aus DS:14C5 / DS:14D1
static const int PREV_CAT[12] = { 20, 9, 10, 11, 12, 13, 14, 15, 15, 17, 18, 19 };
static const int NEXT_CAT[12] = { 10, 11, 12, 13, 14, 15, 17, 17, 18, 19, 20, 9 };

static bool IsMenuCat(int c) { return (c >= 9 && c <= 15) || (c >= 17 && c <= 20); }

bool HotelsLocked(int scenario) { return scenario == 10 && data::Extended(); }

BauMenueData LoadBauMenue() {                                   // FormCreate seg4:2d12: Bilder, Texte, Lagen
    BauMenueData d;
    d.win[0] = data::LoadBmp("BAUWIN1.BMP"); d.win[1] = data::LoadBmp("BAUWIN2.BMP");
    d.backGrass = data::LoadBmp("BACKGRAS.BMP"); d.backSand = data::LoadBmp("BACKSAND.BMP");
    d.buttonPressed = data::LoadBmp("BMBUTPRE.BMP");
    d.rotate = data::LoadBmp("BMDREHBU.BMP"); d.rotatePressed = data::LoadBmp("BMDRBUPR.BMP");
    d.upPressed = data::LoadBmp("BMUPPRES.BMP"); d.downPressed = data::LoadBmp("BMDOWNPR.BMP");
    d.closePressed = data::LoadBmp("CLOSEPRE.BMP");      // DS:54BC, vom Hauptfenster geladen (seg1:24a5)

    // BAUMENU.TXT (seg4:080f): Kopfzeile, 12 Ueberschriften, Kopfzeile, 10 weitere Texte
    std::vector<std::string> t = data::ReadTextLines("TEXTE\\BAUMENU.TXT");
    for (size_t i = 1; i <= 12; i++) d.headings.push_back(i < t.size() ? t[i] : std::string());
    for (size_t i = 14; i < 24; i++) d.labels.push_back(i < t.size() ? t[i] : std::string());

    // BAUMENU.DAT: je Rubrik eine Kopfzeile und 20 Zeilen mit 4 Zahlen (Read), dann "Lage der Dinge" mit
    // Feldern zu je 5 Zeichen (Copy/Delete)
    std::vector<std::string> l = data::ReadTextLines("DATA\\BAUMENU.DAT");
    size_t k = 0;
    auto line = [&]() -> const std::string& {
        if (k >= l.size()) throw data::Error("BAUMENU.DAT: Datei zu kurz");
        return l[k++];
    };
    for (int c = 0; c < BauMenueData::CATS; c++) {
        line();
        d.count[c] = 0;
        for (int r = 0; r < BauMenueData::ROWS; r++) {
            const char* p = line().c_str();
            for (int col = 0; col < 4; col++) {
                char* end; long v = strtol(p, &end, 10);
                if (end == p) throw data::Error("BAUMENU.DAT: Zahl fehlt in Zeile " + std::to_string(k));
                d.entries[c][r][col] = (int)v; p = end;
            }
            if (d.entries[c][r][0] != -1) d.count[c]++;
        }
    }
    line();
    for (int lay = 0; lay < 2; lay++)
        for (int n = 0; n < BauMenueData::RECTS; n++) {
            std::string s = line();
            int v[4];
            for (int f = 0; f < 4; f++) {
                std::string field = s.substr(0, 5); s.erase(0, std::min<size_t>(5, s.size()));
                v[f] = atoi(field.c_str());
            }
            d.rects[lay][n] = { v[0], v[1], v[2], v[3] };
        }
    d.houses = data::LoadHouseTables();
    return d;
}

// --- Zustand ------------------------------------------------------------------------------------------

// Inhalt aus dem Zustand: das Original aendert ihn zur Laufzeit (seg4:23f8 / 26b9)
static void EnsureEntries(BauMenue& m, const BauMenueData& d) {
    if (m.entriesLoaded) return;
    std::copy(&d.entries[0][0][0], &d.entries[0][0][0] + sizeof d.entries / sizeof(int), &m.entries[0][0][0]);
    std::copy(d.count, d.count + BauMenueData::CATS, m.count);
    m.entriesLoaded = true;
}
static int RowCount(const BauMenue& m, int cat) { return m.count[cat - BauMenueData::FIRST_CAT]; }
static const int* Entry(const BauMenue& m, int cat, int row) { return m.entries[cat - BauMenueData::FIRST_CAT][row]; }
static bool Rotatable(const BauMenue& m) { return Entry(m, m.cat, m.selRow[m.cat])[1] != -1; }

// seg4:16c8, erster Teil: gewaehltes Gebaeude aus Zeile und Drehstellung
static void SelectBuilding(BauMenue& m, const BauMenueData& d) {
    const int* e = Entry(m, m.cat, m.selRow[m.cat]);
    m.building = Rotatable(m) ? e[m.variant[m.cat]] : e[0];
}

// Nach Laden/Spielbeginn (seg3:26fa/2820) setzt seg4:2a17 Rubrik (+0x1AC = DS:6056), Zeile (+0x1AD = DS:5FBE), Lage
// (+0x1EC) und Fenstergroesse neu und zeichnet; der Port leitet dieselben Felder beim Oeffnen ab.
void OpenBauMenue(BauMenue& m, const BauMenueData& d, int cat, int screenW, int screenH) {
    if (!IsMenuCat(cat)) return;
    EnsureEntries(m, d);
    if (m.left < 0) {                       // FormCreate (seg4:2fa2): rechts am Rand, unter der Werkzeugleiste
        m.left = screenW - 410 - 1;         // 410 = Breite des Formulars im Entwurf
        m.top = (screenH - 480) / 2 + 59;
    }
    m.cat = cat;
    m.layout = (cat == 10 || cat == 14 || cat == 18) ? 1 : 0;     // seg4:2b01
    m.pressed = 0;
    const Rect& all = d.rects[m.layout][R_ALL];
    m.left = std::min(m.left, screenW - (all.x2 + 1) - 1);
    SelectBuilding(m, d);
    m.visible = true; m.armed = false; m.behind = false; m.opens++;
    audio::Sound(audio::SND_AUF);                       // seg4:2c68
}

void CloseBauMenue(BauMenue& m) {
    if (m.visible) { audio::Sound(audio::SND_ZU); m.closes++; }   // seg4:2c76 (seg3:2c06: nur wenn sichtbar); seg4:2c90 Fokus
    m.visible = false; m.pressed = 0; m.behind = false;
}

void RemoveFromBauMenue(BauMenue& m, const BauMenueData& d, int b) {
    EnsureEntries(m, d);
    // seg4:26b9: Rubrik aus HAUSDATA Spalte 5 ueber DS:00EA, erste Zeile, in der b in einer Spalte steht
    static const int CAT_OF_KIND[12] = { 9, 10, 11, 12, 13, 14, 15, -1, 17, 18, 19, 20 };
    int kind = (b >= 0 && b < data::HouseTables::COUNT) ? d.houses.info[(size_t)b][5] : -1;
    if (kind < 0 || kind >= 12 || CAT_OF_KIND[kind] < 0) return;
    const int c = CAT_OF_KIND[kind] - BauMenueData::FIRST_CAT;
    int found = -1;
    for (int r = 0; r < m.count[c] && found < 0; r++)
        for (int col = 0; col < 4; col++) if (m.entries[c][r][col] == b) { found = r; break; }
    if (found < 0) return;
    for (int r = found; r <= m.count[c] - 2; r++)
        for (int col = 0; col < 4; col++) m.entries[c][r][col] = m.entries[c][r + 1][col];
    for (int col = 0; col < 4; col++) m.entries[c][m.count[c] - 1][col] = -1;
    m.count[c]--;
    m.selRow[c + BauMenueData::FIRST_CAT] = 0;
}

namespace {
enum { SF_ENTRIES = 0x34d3, SF_ROW = 0x351e, SF_COUNT = 0x3537, SF_TURN = 0x3550, SF_SCROLL = 0x35b5 };   // Lesestellen in seg4:34a0
const save::Bytes* StateField(const save::SaveGame& g, uint16_t code, size_t size) {
    const int f = save::SaveGame::FindFieldByCode(4, code);
    return f >= 0 && g.fields[(size_t)f].size() == size ? &g.fields[(size_t)f] : nullptr;
}
int Word(const save::Bytes& b, size_t at) { return (int16_t)(b[at] | b[at + 1] << 8); }
void PutWord(save::Bytes& b, size_t at, int v) { b[at] = (uint8_t)v; b[at + 1] = (uint8_t)((unsigned)v >> 8); }
}

void LoadBauMenueState(BauMenue& m, const BauMenueData& d, const save::SaveGame& g) {
    EnsureEntries(m, d);
    const int C = BauMenueData::CATS, F = BauMenueData::FIRST_CAT;
    const save::Bytes* e = StateField(g, SF_ENTRIES, (size_t)C * 20 * 4 * 2);
    const save::Bytes* r = StateField(g, SF_ROW, (size_t)C * 2);
    const save::Bytes* n = StateField(g, SF_COUNT, (size_t)C * 2);
    const save::Bytes* t = StateField(g, SF_TURN, (size_t)C);
    const save::Bytes* s = StateField(g, SF_SCROLL, (size_t)C * 2);
    if (!e || !r || !n || !t || !s) return;                     // Spielstand ohne Abschnitt: Werte aus FormCreate
    for (int c = 0; c < C; c++) {
        for (int row = 0; row < 20; row++)
            for (int col = 0; col < 4; col++) m.entries[c][row][col] = Word(*e, (size_t)((c * 20 + row) * 4 + col) * 2);
        m.count[c] = std::max(0, std::min(20, Word(*n, (size_t)c * 2)));
        m.selRow[c + F] = std::max(0, std::min(std::max(m.count[c] - 1, 0), Word(*r, (size_t)c * 2)));
        m.variant[c + F] = (*t)[(size_t)c] & 3;
        m.scroll[c + F] = std::max(0, Word(*s, (size_t)c * 2));
    }
    m.entriesLoaded = true;
}

void StoreBauMenueState(const BauMenue& m, const BauMenueData& d, save::SaveGame& g) {
    if (!m.entriesLoaded) { BauMenue fresh = m; EnsureEntries(fresh, d); if (fresh.entriesLoaded) StoreBauMenueState(fresh, d, g); return; }
    const int C = BauMenueData::CATS, F = BauMenueData::FIRST_CAT;
    auto field = [&](uint16_t code, size_t size) -> save::Bytes* {
        const int f = save::SaveGame::FindFieldByCode(4, code);
        return f >= 0 && g.fields[(size_t)f].size() == size ? &g.fields[(size_t)f] : nullptr;
    };
    save::Bytes* e = field(SF_ENTRIES, (size_t)C * 20 * 4 * 2);
    save::Bytes* r = field(SF_ROW, (size_t)C * 2);
    save::Bytes* n = field(SF_COUNT, (size_t)C * 2);
    save::Bytes* t = field(SF_TURN, (size_t)C);
    save::Bytes* s = field(SF_SCROLL, (size_t)C * 2);
    for (int c = 0; c < C; c++) {
        if (e) for (int row = 0; row < 20; row++)
            for (int col = 0; col < 4; col++) PutWord(*e, (size_t)((c * 20 + row) * 4 + col) * 2, m.entries[c][row][col]);
        if (r) PutWord(*r, (size_t)c * 2, m.selRow[c + F]);
        if (n) PutWord(*n, (size_t)c * 2, m.count[c]);
        if (t) (*t)[(size_t)c] = (uint8_t)m.variant[c + F];
        if (s) PutWord(*s, (size_t)c * 2, m.scroll[c + F]);
    }
}

void AddToBauMenue(BauMenue& m, const BauMenueData& d, const data::GameData& gd, int b) {
    EnsureEntries(m, d);
    static const int CAT_OF_KIND[12] = { 9, 10, 11, 12, 13, 14, 15, -1, 17, 18, 19, 20 };   // DS:00EA
    const int kind = (b >= 0 && b < data::HouseTables::COUNT) ? d.houses.info[(size_t)b][5] : -1;
    if (kind < 0 || kind >= 12 || CAT_OF_KIND[kind] < 0) return;
    const int c = CAT_OF_KIND[kind] - BauMenueData::FIRST_CAT;
    if (m.count[c] >= BauMenueData::ROWS) return;               // seg4:23f8: nur unter 20 Zeilen
    int* row = m.entries[c][m.count[c]];
    row[0] = b;
    if (b == 0x71 || b == 0x75 || b == 0x58 || b == 0x5c || b == 0x60 || b == 0x64 || b == 0x68) {
        row[1] = b + 1; row[2] = b + 2; row[3] = b + 3;
    } else {
        const int v = (size_t)b < gd.hausNr.size() && gd.hausNr[(size_t)b].size() > 1 ? gd.hausNr[(size_t)b][1] : b;   // DS:54F2 + b*16 + 2
        if (v == b) { row[1] = row[2] = row[3] = -1; }
        else { row[1] = v; row[2] = b; row[3] = v; }
    }
    m.count[c]++;
}

bool BauMenueButton(BauMenue& m, const BauMenueData& d, int n, int screenW, int screenH) {
    // seg3:2c8b: der Knopf der offenen Rubrik ist gedrueckt (DS:651A). Erneut gedrueckt schliesst er das
    // Fenster bzw. oeffnet es wieder; ein anderer Knopf loest ihn und schliesst das Fenster. Der Zweig "Knopf 6..0x15 schon
    // gedrueckt" ist seg3:2b60: Rubrik mit offenem Fenster -> DS:6056 = 0x16, Knopf loesen (2ac7), schliessen (seg4:2c71);
    // Rubrik ohne Fenster -> wieder oeffnen (seg4:2b01) und Knopf druecken (2b4c); andere Werkzeuge -> 0x16 und loesen
    // (in main: Strasse, Abriss, Gelaende, Sabotage schalten ab); immer DS:634C = 0 (kein Strassenziehen).
    bool active = m.visible || m.armed;
    if (IsMenuCat(n) && active && m.cat == n) {
        if (m.visible) { CloseBauMenue(m); m.armed = false; }
        else OpenBauMenue(m, d, n, screenW, screenH);
        return true;
    }
    if (n >= 6 && n <= 22) { CloseBauMenue(m); m.armed = false; }
    if (IsMenuCat(n)) { OpenBauMenue(m, d, n, screenW, screenH); return true; }
    return false;
}

BauMenueEvents UpdateBauMenue(BauMenue& m, const BauMenueData& d, int mx, int my, bool pressed, bool released,
                              bool doubleClick, int key, int curX, int curY, int screenW, int screenH) {
    BauMenueEvents ev;
    if (!m.visible || m.behind) return ev;
    const Rect* r = d.rects[m.layout];
    int x = mx - m.left, y = my - m.top;
    ev.mouseOver = r[R_ALL].Has(x, y) || m.pressed != 0;

    if (key == 27) { CloseBauMenue(m); ev.closed = true; return ev; }
    if (key == 13) { CloseBauMenue(m); m.armed = true; return ev; }
    if (key == 37 || key == 39) {
        const int* next = key == 37 ? PREV_CAT : NEXT_CAT;
        ev.switchTo = next[m.cat - BauMenueData::FIRST_CAT];
        if (m.noHotels && ev.switchTo == HOTEL_CAT) ev.switchTo = next[HOTEL_CAT - BauMenueData::FIRST_CAT];   // seg4:32fc / 332f (1997)
        return ev;
    }

    if (m.pressed == PRESS_DRAG) {          // BaumenuebildMouseMove seg4:0461 (Feld +0x1EB = 2): GetCursorPos - Versatz,
        m.left = std::max(0, curX - m.dragX); m.top = std::max(0, curY - m.dragY);   // auf 0..Bildschirm - Fenster begrenzt
        if (screenW > 0) m.left = std::min(m.left, screenW - (r[R_ALL].x2 + 1));
        if (screenH > 0) m.top = std::min(m.top, screenH - (r[R_ALL].y2 + 1));
    }

    if (pressed && r[R_ALL].Has(x, y)) {    // BaumenuebildMouseDown (seg4:0208)
        if (r[R_CLOSE].Has(x, y)) { m.pressed = R_CLOSE; audio::Sound(audio::SND_BUTTON_HI); }              // seg4:024b
        else if (Rotatable(m) && r[R_ROTATE].Has(x, y)) { m.pressed = R_ROTATE; audio::Sound(audio::SND_BUTTON_HI); }   // seg4:0292
        else if (r[R_UP_HIT].Has(x, y)) { m.pressed = R_UP_HIT; audio::Sound(audio::SND_BUTTON_HI); }       // seg4:02d1
        else if (r[R_DOWN_HIT].Has(x, y)) { m.pressed = R_DOWN_HIT; audio::Sound(audio::SND_BUTTON_HI); }   // seg4:0310
        else if (r[R_LIST].Has(x, y)) {     // seg4:237f
            int row = (y - r[R_LIST].y1) / LIST_ROW_H + m.scroll[m.cat];
            if (row >= 0 && row <= RowCount(m, m.cat) - 1) { m.selRow[m.cat] = row; SelectBuilding(m, d); }
            audio::Sound(audio::SND_BUTTON_HI);                                                             // seg4:0368
            if (doubleClick) { CloseBauMenue(m); m.armed = true; return ev; }
        }
        else if (r[R_BUILD_HIT].Has(x, y)) { m.pressed = R_BUILD_HIT; audio::Sound(audio::SND_BUTTON_HI); }         // seg4:03b7
        else if (r[R_CLOSEBTN_HIT].Has(x, y)) { m.pressed = R_CLOSEBTN_HIT; audio::Sound(audio::SND_BUTTON_HI); }   // seg4:03f5
        if (r[R_TITLE].Has(x, y)) { m.pressed = PRESS_DRAG; m.dragX = curX - m.left; m.dragY = curY - m.top; }   // seg4:041e GetCursorPos
    }
    if (released && m.pressed) {            // BaumenuebildMouseUp (seg4:04e7)
        int p = m.pressed; m.pressed = 0;
        if (p != PRESS_DRAG) audio::Sound(audio::SND_BUTTON_LO);   // seg4:0516..070e, auch ausserhalb des Knopfs
        if (p != PRESS_DRAG && r[p].Has(x, y)) {
            switch (p) {
                case R_CLOSE: case R_CLOSEBTN_HIT: CloseBauMenue(m); ev.closed = true; break;
                case R_BUILD_HIT: CloseBauMenue(m); m.armed = true; break;
                case R_ROTATE: m.variant[m.cat] = (m.variant[m.cat] + 1) % 4; SelectBuilding(m, d); break;
                case R_UP_HIT: m.scroll[m.cat] = std::max(m.scroll[m.cat] - 1, 0); break;
                case R_DOWN_HIT:
                    m.scroll[m.cat] = std::min(m.scroll[m.cat] + 1, std::max(RowCount(m, m.cat) - LIST_ROWS[m.layout], 0));
                    break;
            }
        }
    }
    return ev;
}

// --- Zeichnen -----------------------------------------------------------------------------------------

// Bildausschnitt deckend kopieren (BitBlt SRCCOPY)
static void Copy(render::Framebuffer& fb, const data::Atlas& a, int sx, int sy, int w, int h, int dx, int dy) {
    for (int y = 0; y < h; y++) {
        int ty = dy + y, ay = sy + y; if (ty < 0 || ty >= fb.h || ay < 0 || ay >= a.h) continue;
        for (int x = 0; x < w; x++) {
            int tx = dx + x, ax = sx + x; if (tx < 0 || tx >= fb.w || ax < 0 || ax >= a.w) continue;
            fb.px[(size_t)ty * fb.w + tx] = a.pal[a.idx[(size_t)ay * a.w + ax]];
        }
    }
}

struct Painter {
    render::Framebuffer& fb; const BauMenue& m; const BauMenueData& d; const Font& font;
    const Rect* r;
    // Rechteck n aus dem Fensterbild wiederherstellen (seg4:11ce; beliebiges Rechteck x1,y1,x2,y2 aus dem Bild der Lage
    // +0x190/+0x194: seg4:1468, z. B. Listenzeilen in seg4:1917)
    void Restore(int n) const { const Rect& q = r[n]; Copy(fb, d.win[m.layout], q.x1, q.y1, q.x2 - q.x1 + 1, q.y2 - q.y1 + 1, m.left + q.x1, m.top + q.y1); }
    // Bild an die linke obere Ecke von Rechteck n, Groesse des Rechtecks
    void Put(int n, const data::Atlas& a) const { const Rect& q = r[n]; Copy(fb, a, 0, 0, q.x2 - q.x1 + 1, q.y2 - q.y1 + 1, m.left + q.x1, m.top + q.y1); }
    // seg4:1502: Rechteck wiederherstellen, Text eine Zeile hoeher als das Rechteck, Breite x2-x1
    void Field(int n, int align, FontColor color, const std::string& text) const {
        Restore(n);
        DrawTextBox(fb, font, m.left + r[n].x1, m.top + r[n].y1 - 1, r[n].x2 - r[n].x1, align, text, color);
    }
    // seg4:15e1: Knopftext, mittig, eine Zeile tiefer, ohne Hintergrund
    void ButtonText(int n, const std::string& text) const {
        DrawTextBox(fb, font, m.left + r[n].x1, m.top + r[n].y1 + 1, r[n].x2 - r[n].x1, 1, text, FONT_BLACK);
    }
};

// Vorschaubild (seg4:0e4d / 0b9a): Bloecke des Gebaeudes im 31-Pixel-Raster, mittig im Vorschaurechteck,
// auf dessen Groesse beschnitten
static void DrawPreview(const Painter& p, const data::GameData& gd, int view) {
    const Rect& box = p.r[R_PREVIEW];
    const int W = box.x2 - box.x1 + 1, H = box.y2 - box.y1 + 1;
    int b = p.m.building;
    if (b < 0 || (size_t)b >= gd.hausNr.size()) return;
    // seg11:0997 (Teil 0): bei Blickrichtung 1 und 3 zeigt das Original das gedrehte Gebaeude.
    // Weitere Sonderfaelle (Flughaefen bei Richtung 1 bis 3, Bruecken) sind noch nicht gelesen.
    if (b != 0x0b && b != 0x34 && b != 0 && b != 0x15 && b != 0x0c && b != 0x1f && b != 0x24 && (view == 1 || view == 3)) {
        int turned = gd.hausNr[(size_t)b][1];
        if (turned >= 0 && (size_t)turned < gd.hausNr.size()) b = turned;
    }
    const data::Row& n = gd.hausNr[(size_t)b];     // Variationen, Gedreht, Hauspos, xBloecke, yBloecke, Bloecke, gesamt, WoistGrafik
    const data::Atlas* a = gd.HouseAtlas(n[7]);
    int first = n[2], xb = n[3], yb = n[4];
    if (!a || first < 0 || (size_t)first >= gd.hausPos.size() || gd.hausPos[(size_t)first].empty()) return;
    int s = xb + yb, totalW = s * 31, totalH = gd.hausPos[(size_t)first][6] + s * 16;
    int ox = (W - totalW) / 2, oy = (H - totalH) / 2 + gd.hausPos[(size_t)first][6];
    for (int i = 0; i < xb; i++)
        for (int j = 0; j < yb; j++) {
            size_t t = (size_t)(first + i + j * xb);
            if (t >= gd.hausPos.size() || gd.hausPos[t].empty()) continue;
            const data::Row& q = gd.hausPos[t];    // Hoehe, Breite, x, y, Maskex, Maskey, ytab, xtab
            int X = (yb - 1 - j + i) * 31 + ox + q[7], Y = oy - q[6] + (i + j) * 16;
            for (int yy = std::max(0, -Y); yy < q[0] && Y + yy < H; yy++)
                for (int xx = std::max(0, -X); xx < q[1] && X + xx < W; xx++) {
                    int mx = q[4] + xx, my = q[5] + yy, sx = q[2] + xx, sy = q[3] + yy;
                    if (mx >= a->w || my >= a->h || sx >= a->w || sy >= a->h) continue;
                    if (a->idx[(size_t)my * a->w + mx] != 0) continue;
                    int fx = p.m.left + box.x1 + X + xx, fy = p.m.top + box.y1 + Y + yy;
                    if (fx < 0 || fy < 0 || fx >= p.fb.w || fy >= p.fb.h) continue;
                    p.fb.px[(size_t)fy * p.fb.w + fx] = a->pal[a->idx[(size_t)sy * a->w + sx]];
                }
        }
}

void DrawBauMenue(render::Framebuffer& fb, const BauMenue& m, const BauMenueData& d, const data::GameData& gd,
                  const Font& font, int view) {
    if (!m.visible || m.behind) return;
    const Rect* r = d.rects[m.layout];
    Painter p{ fb, m, d, font, r };
    const data::HouseTables& h = d.houses;
    const std::vector<std::string>& L = d.labels;
    const int cat = m.cat, c = cat - BauMenueData::FIRST_CAT;

    p.Restore(R_ALL);                                                    // seg4:2b01 -> 11ce(0)
    // seg4:1b5e: Ueberschrift und Beschriftungen
    p.Field(R_HEADING, 1, FONT_YELLOW, d.headings[(size_t)c]);
    p.Field(R_PRICE_L, 0, FONT_BLACK, L[T_PRICE]);
    p.Field(R_CURRENCY, 0, FONT_BLACK, h.otherTexts.size() > 5 ? h.otherTexts[5] : std::string());
    p.Field(R_TIME_L, 0, FONT_BLACK, L[T_TIME]);
    p.Field(R_UPKEEP_L, 0, FONT_BLACK, L[T_UPKEEP]);
    p.Field(R_UPKEEP_UNIT, 0, FONT_BLACK, L[T_PER_MONTH]);
    p.Field(R_CAP_L, 0, FONT_BLACK, L[T_CAPACITY]);
    p.Field(R_CAP_UNIT, 0, FONT_BLACK, L[T_GUESTS]);
    p.Field(R_INCOME_L, 0, FONT_BLACK, (cat == 9 || cat == 10) ? L[T_RENT] : L[T_TURNOVER]);
    p.Field(R_INCOME_UNIT, 0, FONT_BLACK, L[T_PER_MONTH]);
    p.ButtonText(R_BUILD, L[T_BUILD]);
    p.ButtonText(R_CLOSEBTN, L[T_CLOSE]);
    // seg4:1a43: Liste ab der Rollstellung, gewaehlte Zeile weiss
    for (int vis = 0, row = m.scroll[cat]; vis < LIST_ROWS[m.layout] && row < RowCount(m, cat); vis++, row++) {
        int y = r[R_LIST].y1 + 2 + vis * LIST_ROW_H;                    // seg4:1917
        Copy(fb, d.win[m.layout], r[R_LIST].x1, y + 1, r[R_LIST].x2 - r[R_LIST].x1 + 1, LIST_ROW_H, m.left + r[R_LIST].x1, m.top + y + 1);
        int b = Entry(m, cat, row)[0];
        // Liste mit den Kurznamen (DS:7366), unter der Vorschau der lange Name (DS:736A)
        const std::string& name = (b >= 0 && (size_t)b < h.shortNames.size()) ? h.shortNames[(size_t)b] : std::string();
        DrawTextBox(fb, font, m.left + r[R_LIST].x1 + 2, m.top + y, 200, 0, name, row == m.selRow[cat] ? FONT_WHITE : FONT_BLACK);
    }
    // seg4:16c8: Werte des gewaehlten Gebaeudes
    int b = m.building;
    if (b >= 0 && b < data::HouseTables::COUNT) {
        const std::vector<int>& info = h.info[(size_t)b];
        const data::HouseTables::Price& pr = h.prices[(size_t)b];
        p.Field(R_NAME, 1, FONT_WHITE, h.names[(size_t)b]);
        p.Field(R_PRICE, 2, FONT_BLACK, data::FormatPrice(h, pr.price));
        p.Field(R_TIME, 2, FONT_BLACK, std::to_string(info[1]));
        p.Field(R_TIME_UNIT, 0, FONT_BLACK, info[2] >= 0 && info[2] < 8 ? h.timeUnits[(size_t)info[2]] : std::string());
        p.Field(R_UPKEEP, 2, FONT_BLACK, data::FormatPrice(h, pr.upkeep));
        p.Field(R_INCOME, 2, FONT_BLACK, data::FormatPrice(h, pr.income));
        p.Field(R_CAP, 2, FONT_BLACK, std::to_string(info[3]));
        p.Put(R_PREVIEW, info[7] != 0 ? d.backGrass : d.backSand);    // seg4:10a9
        DrawPreview(p, gd, view);
    }
    if (Rotatable(m)) p.Put(R_ROTATE, m.pressed == R_ROTATE ? d.rotatePressed : d.rotate);   // seg4:1374 / 1e6d

    // gedrueckte Knoepfe (seg4:1d7d, 2171, 2278, 1f61, 2069); losgelassen zeichnet das Original Rechteck und Text neu
    // (seg4:1d23: Rechteck 0x1E, Text +0x900; seg4:1d50: Rechteck 0x1C, Text +0x800; je seg4:11ce und seg4:15e1)
    switch (m.pressed) {
        case R_CLOSE: p.Put(R_CLOSE, d.closePressed); break;
        case R_UP_HIT: p.Put(R_UP, d.upPressed); break;
        case R_DOWN_HIT: p.Put(R_DOWN, d.downPressed); break;
        case R_BUILD_HIT: p.Put(R_BUILD, d.buttonPressed); p.ButtonText(R_BUILD_HIT, L[T_BUILD]); break;
        case R_CLOSEBTN_HIT: p.Put(R_CLOSEBTN, d.buttonPressed); p.ButtonText(R_CLOSEBTN_HIT, L[T_CLOSE]); break;
    }
}

}
