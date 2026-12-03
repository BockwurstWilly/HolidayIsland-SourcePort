#include "geldmenue.h"
#include "../data/files.h"
#include "../game/sim.h"
#include "../audio/audio.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace ui {

typedef GeldmenueData::Rect Rect;

namespace {

// Rechteck-Nummern in GELDMENU.DAT
enum {
    R_ALL = 0, R_TITLE_IMG = 1, R_BODY_IMG = 2, R_MENU_IMG = 3,
    R_TITLE = 4, R_CLOSEBOX = 5, R_DRAG = 6, R_TITLE_TEXT = 7,
    R_MENU = 8, R_PAGE0 = 9, R_CLOSE = 15, R_CLOSE_TEXT = 16,
    R_BODY = 17, R_ADV_TEXT = 25, R_ADV_COST = 26, R_RENOV_TEXT = 27, R_LABEL0 = 28,
    R_CURVE = 111, R_CURVE_TITLE = 112, R_AXIS_TOP = 113, R_AXIS_MID = 114, R_AXIS_BOTTOM = 115,
    R_DATE_LEFT = 116, R_DATE_RIGHT = 117
};
// Textarten seg15:0dea: Ausrichtung und Farbe; 4..7 loeschen vorher den Hintergrund des Rechtecks
enum { T_RIGHT = 0, T_CENTER = 1, T_LEFT = 2, T_YELLOW = 3, T_RIGHT_CLR = 4, T_CENTER_CLR = 5, T_LEFT_CLR = 6,
       T_NEG_CLR = 7, T_PRESSED = 8, T_CENTER2 = 9 };

enum : uint16_t { DS_PLAYER_VALUES = 0x6f24, DS_ADV_FACTOR = 0x64c6, DS_RENOVATION = 0x1334, DS_INSURANCE = 0x0072,
                  DS_PLAYER_COLORS = 0x0073 };

int32_t L32(const save::Bytes& b, size_t o) {
    return o + 3 < b.size() ? (int32_t)(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24) : 0;
}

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

}

// Hilfsroutinen (seg15): seg15:0294 Treffer im Rechteck k (Rect::Has), seg15:1100 gedrueckte Knopfbilder zeichnen
// (Draw mit m.pressed), seg15:270f Werte der Geldkonten schreiben (Draw, Seite Finanzen/Bilanz).
GeldmenueData LoadGeldmenue() {
    GeldmenueData d;
    d.title = data::LoadBmp("GELDUEB.BMP"); d.menu = data::LoadBmp("GELDMENU.BMP");
    d.pages[0] = data::LoadBmp("GELDFIN.BMP"); d.pages[1] = data::LoadBmp("GELDBIL.BMP"); d.pages[2] = data::LoadBmp("GELDSTAT.BMP");
    d.players = data::LoadBmp("SPIELER.BMP");
    d.closePressed = data::LoadBmp("CLOSEPRE.BMP"); d.menuPressed = data::LoadBmp("GELDMEPR.BMP");
    d.overview = data::LoadBmp("GELDB5.BMP"); d.overviewPressed = data::LoadBmp("GELDB5PR.BMP");
    d.check = data::LoadBmp("GELDCH.BMP"); d.checkPressed = data::LoadBmp("GELDCHPR.BMP");
    d.buttonPressed = data::LoadBmp("GELDB1PR.BMP"); d.plusPressed = data::LoadBmp("GELDB7PR.BMP");
    d.minusPressed = data::LoadBmp("GELDB2PR.BMP"); d.closeButtonPressed = data::LoadBmp("GELDB3PR.BMP");

    // GELDMENU.DAT (seg15:2bfa): je Gruppe eine Kopfzeile bzw. Leerzeile, Rechtecke mit Read(Integer)
    std::vector<std::string> l = data::ReadTextLines("DATA\\GELDMENU.DAT");
    int n = 0;
    for (const std::string& line : l) {
        int v[4]; const char* p = line.c_str(); int k = 0;
        for (; k < 4; k++) { char* e; long x = strtol(p, &e, 10); if (e == p) break; v[k] = (int)x; p = e; }
        if (k == 4 && n < GeldmenueData::RECTS) d.rects[n++] = { v[0], v[1], v[2], v[3] };
    }
    if (n != GeldmenueData::RECTS) throw data::Error("GELDMENU.DAT: " + std::to_string(n) + " statt 118 Rechtecke");
    // GELDMENU.TXT: Kopfzeile, 25 Texte, "Schliessen"
    std::vector<std::string> t = data::ReadTextLines("TEXTE\\GELDMENU.TXT");
    for (size_t k = 0; k < 25; k++) d.texts[k] = k + 1 < t.size() ? t[k + 1] : std::string();
    d.closeText = t.size() > 26 ? t[26] : std::string();
    // MODATYP.TXT: Kopfzeile, 8 Werbestufen (DS:64B0), Kopfzeile, 6 Renovierungsstufen (DS:64B4)
    std::vector<std::string> m = data::ReadTextLines("TEXTE\\MODATYP.TXT");
    for (size_t k = 0; k < 8; k++) d.advertising[k] = k + 1 < m.size() ? m[k + 1] : std::string();
    for (size_t k = 0; k < 6; k++) d.renovation[k] = k + 10 < m.size() ? m[k + 10] : std::string();
    // SONSTIGE.TXT: Liste ab "ButtontoTextHilfetexte" (Kopfzeile von "Buttonhilfe" mitgezaehlt); Kurventitel
    // Index DS:328E[Seite] = 29..34
    std::vector<std::string> s = data::ReadTextLines(data::OtherTextsPath());
    size_t head = 0;
    while (head < s.size() && s[head].find("ButtontoTextHilfetexte") == std::string::npos) head++;
    static const int idx[6] = { 29, 30, 31, 32, 33, 34 };
    for (int p = 0; p < 6; p++) { size_t at = head + 1 + (size_t)idx[p]; d.curveTitles[p] = at < s.size() ? s[at] : std::string(); }
    return d;
}

namespace {

struct Painter {
    const GeldmenueContext& c;
    const Geldmenue& m;
    render::Framebuffer& fb;
    int ox, oy;                                                  // Lage des Bildes (Titel, Koerper oder Menue) im Puffer

    const Rect& R(int n) const { return c.data.rects[n]; }
    // seg15:0b76: zu welchem Bild gehoert Rechteck n
    void Origin(int n) {
        int img = (n >= 17 && n <= 117) ? R_BODY_IMG : (n >= 8 && n <= 16) ? R_MENU_IMG : R_TITLE_IMG;
        ox = m.left + R(img).x1; oy = m.top + R(img).y1;
    }
    // seg15:0be5/0cef: Rechteck n aus dem Hintergrundbild seines Bildes wiederherstellen
    const data::Atlas& Back(int n) const {
        if (n >= 17 && n <= 117) return c.data.pages[m.page == 0 ? 0 : m.page == 1 ? 1 : 2];
        if (n >= 8 && n <= 16) return c.data.menu;
        return c.data.title;
    }
    void Restore(int n) {
        Origin(n);
        const Rect& r = R(n);
        Blit(fb, Back(n), r.x1, r.y1, r.x2 - r.x1 + 1, r.y2 - r.y1 + 1, ox + r.x1, oy + r.y1);
    }
    // seg15:0dea
    void Text(const std::string& s, int kind, int n) {
        if (kind >= T_RIGHT_CLR && kind <= T_NEG_CLR) Restore(n);
        Origin(n);
        const Rect& r = R(n);
        const int w = r.x2 - r.x1 + 1;
        int align = 0, x = ox + r.x1, y = oy + r.y1; FontColor col = FONT_BLACK;
        switch (kind) {
        case T_RIGHT: case T_RIGHT_CLR: align = 2; break;
        case T_CENTER: case T_CENTER_CLR: case T_CENTER2: align = 1; break;
        case T_LEFT: case T_LEFT_CLR: align = 0; break;
        case T_YELLOW: align = 1; col = FONT_YELLOW; break;
        case T_NEG_CLR: align = 2; col = FONT_MESSAGE; break;
        case T_PRESSED: align = 1; x++; y++; break;
        }
        DrawTextBox(fb, c.font, x, y, w, align, s, col);
    }
    std::string Dm() const { return c.houses.otherTexts.size() > 5 ? c.houses.otherTexts[5] : std::string(); }
    std::string Money(long v) const { return data::FormatPrice(c.houses, v); }
};

// Konto k (0x52..0x6E) aus dem Spielstand; die Konten 0x6C..0x6E fuellt seg15:2ab8 beim Oeffnen
int32_t Account(save::MapFile& map, int k) { return game::BalanceAccount(map.game, k); }

// seg2:05d9(1): Werbekosten im Monat = Wert +0x40 mal Werbestufe mal DS:64C6 (wie in game::MonthStep)
int32_t AdvertisingCost(const save::SaveGame& g) {
    const save::Bytes& pv = g.Ptr(DS_PLAYER_VALUES);
    return (int32_t)((uint32_t)L32(pv, 0x40) * (uint32_t)(pv.empty() ? 0 : pv[0]) * g.U32(DS_ADV_FACTOR));
}

void DrawCurves(Painter& p, save::MapFile& map) {
    const GeldmenueContext& c = p.c;
    const int fi = save::SaveGame::FindFieldByCode(15, 0x3cc0);
    if (fi < 0) return;
    const save::Bytes& blk = map.game.fields[(size_t)fi];
    const size_t base = (size_t)(p.m.page - 2) * 0xf0a;
    if (base + 0xf0a > blk.size()) return;
    const int32_t top = L32(blk, base + 0xf00), bottom = L32(blk, base + 0xf04);
    const int count = blk[base + 0xf08], start = blk[base + 0xf09];
    const Rect& r = c.data.rects[R_CURVE];
    p.Origin(R_CURVE);
    const int32_t d = top / 2 - bottom / 2;                     // seg15:16b7
    if (d != 0 && count > 1) {
        const double y2 = r.y2 - 1, y1 = r.y1;
        const double slope = (y1 - y2) / d / 2.0, offset = ((double)top * y2 - (double)bottom * y1) / d / 2.0;
        const long width = (long)(r.x2 - 1 - r.x1);
        const int players = map.game.PlayerCount();
        auto value = [&](int k, int pl) { return L32(blk, base + (size_t)((start + k) % 120) * 0x20 + (size_t)pl * 4 - 4); };
        auto ypos = [&](int32_t v) { return (int)std::nearbyint(v * slope + offset); };
        for (int pl = players; pl >= 1; pl--) {
            // DS:0073 + Spieler: die Farben liegen im Spielstand als ein 8-Byte-Feld ab DS:0074 (Spieler 1..8). Bis b6a9d5d
            // las der Port je Spieler ein eigenes Feld und brach bei Spieler 2..8 mit "kein Feld fuer DS:0075.." ab
            // (26_300: Kurvenseite mit drei Gegnern).
            const save::Bytes& colors = map.game.Ds((uint16_t)(DS_PLAYER_COLORS + 1));
            const int color = (size_t)(pl - 1) < colors.size() ? colors[(size_t)pl - 1] : 1;
            auto dot = [&](int x, int y) {                          // seg15:14b4: 2x2 aus SPIELER.BMP
                Blit(p.fb, c.data.players, (color - 1) * 2, 0, 2, 2, p.ox + x, p.oy + y);
            };
            for (int k = 1; k <= count - 1; k++) {
                const int xa = r.x1 + (int)((long)(k - 1) * width / (count - 1)), ya = ypos(value(k - 1, pl));
                const int xb = r.x1 + (int)((long)k * width / (count - 1)), yb = ypos(value(k, pl));
                // seg15:151b: Linie, entlang der laengeren Achse Punkt fuer Punkt
                if (std::abs(xb - xa) < std::abs(yb - ya)) {
                    int ys = ya, ye = yb, xs = xa, xe = xb;
                    if (ys > ye) { std::swap(ys, ye); std::swap(xs, xe); }
                    for (int y = ys; y <= ye; y++) dot(xs + (int)std::nearbyint((double)(y - ys) * (xe - xs) / (ye - ys)), y);
                } else {
                    for (int x = xa; x <= xb; x++)
                        dot(x, xb == xa ? ya : ya + (int)std::nearbyint((double)(x - xa) * (yb - ya) / (xb - xa)));
                }
            }
        }
    }
    // Achsenwerte und Datum
    const bool money = p.m.page == 2 || p.m.page == 3;
    const int32_t mid = (int32_t)(((int64_t)top + bottom) / 2);
    auto label = [&](int32_t v) { return money ? p.Money(v) + " " + p.Dm() : std::to_string(v); };
    const int kind = money ? T_LEFT : T_RIGHT;
    p.Text(label(top), kind, R_AXIS_TOP);
    p.Text(label(mid), kind, R_AXIS_MID);
    p.Text(label(bottom), kind, R_AXIS_BOTTOM);
    // seg7:0263/02ef: Monat und Jahr vor 120 Monaten, fruehestens Januar 1996; seg7:032c/0357: aktueller Monat
    const save::Bytes& r4 = map.game.raw4;
    const int month = r4.size() > 1 ? r4[1] : 1, year = r4.size() > 3 ? (r4[2] | r4[3] << 8) : 1996;
    static std::vector<std::string> months;
    if (months.empty()) months = data::ReadTextLines("TEXTE\\MONATE.TXT");
    auto mname = [&](int mo) { return mo >= 1 && (size_t)mo <= months.size() ? months[(size_t)mo - 1] : std::string(); };
    const int total = (year - 1996) * 12 + month;
    p.Text(mname(total <= 120 ? 1 : month) + " " + std::to_string(std::max(year - 10, 1996)), T_LEFT, R_DATE_LEFT);
    p.Text(mname(month) + " " + std::to_string(year), T_RIGHT, R_DATE_RIGHT);
}

}

// Nach Laden/Spielbeginn (seg3:26fa/2820) zeichnet seg15:2630 Seite (seg15:1452, nur wenn offen) und Menueleiste
// (seg15:1f79) neu; der Port zeichnet beides jedes Bild.
void OpenGeldmenue(Geldmenue& m, const GeldmenueContext& c, int screenW) {
    m.visible = true;
    // Seite (+0x188) bleibt wie beim letzten Schliessen; 0 nur beim Anlegen des Formulars (seg15:2e73)
    m.pressed = 0;
    if (!m.placed) {                                             // seg15:2e6c (FormCreate): DS:54FC - 440, Top 0
        m.left = screenW - c.data.rects[R_ALL].x2;               // danach bleibt die Lage (Spielstand seg3:08d7, Ziehen)
        m.top = 0;
        m.placed = true;
    }
    c.map.game.balanceShown = true;                              // seg15:2b3a -> 1452: Saldo und Geldkonten neu
    game::BalanceRefresh(c.map.game);
    audio::Sound(audio::SND_AUF);                                // seg15:2b90
    audio::Sound(m.page == 1 ? audio::SND_PAYEDIT : audio::SND_AUF);   // seg15:2ba2 / 2bab (Seite +0x188)
}

void CloseGeldmenue(Geldmenue& m) { audio::Sound(audio::SND_ZU); m.visible = false; m.pressed = 0; }   // seg15:2bb9

bool GeldmenueHelp(const Geldmenue& m, const GeldmenueData& d, int mx, int my, int& k, int& x, int& y) {
    if (!m.visible || m.dragging) return false;                  // +0x2A sichtbar, +0x696 = 0
    const Rect& bar = d.rects[R_MENU_IMG];
    const int bx = mx - m.left - bar.x1, by = my - m.top - bar.y1;
    for (int n = 0; n < 6; n++) {
        const Rect& r = d.rects[R_PAGE0 + n];
        if (!r.Has(bx, by)) continue;
        k = n; x = r.x1 + bar.x1 + m.left; y = r.y2 + bar.y1 + m.top;
        return true;
    }
    return false;
}

GeldmenueEvents UpdateGeldmenue(Geldmenue& m, const GeldmenueContext& c, int mx, int my, bool pressed, bool released, int key,
                                bool leftDown, int screenW, int screenH, int vk, bool alt) {
    GeldmenueEvents ev;
    if (!m.visible) return ev;
    const GeldmenueData& d = c.data;
    const int w = d.rects[R_ALL].x2 + 1, h = d.rects[R_ALL].y2 - 1;
    ev.mouseOver = mx >= m.left && my >= m.top && mx < m.left + w && my < m.top + h;
    if (key == 27 || key == 13) { CloseGeldmenue(m); ev.closed = true; ev.keyUsed = true; return ev; }
    // FormKeyDown seg15:39bf: Leertaste blendet aus (seg30:201c), <-/-> blaettern (DS:3232/3238, seg15:20e7), 1..6 Seite,
    // Alt+F4 schliesst (seg15:3b0e); alle anderen Tasten gehen an den Hauptschirm (seg15:3afe -> seg5:2e09)
    if (vk) {
        static const int kPrev[6] = { 5, 0, 1, 2, 3, 4 }, kNext[6] = { 1, 2, 3, 4, 5, 0 };
        const int pg = std::max(0, std::min(5, m.page));
        if (alt) { if (vk == 0x73) { CloseGeldmenue(m); ev.closed = true; ev.keyUsed = true; } }
        else if (vk == 0x20) ev.keyUsed = true;   // seg15:39f3: nur der Hauptschirm kommt nach vorn (main), das Fenster bleibt offen
        else if (vk == 0x25) { m.page = kPrev[pg]; ev.keyUsed = true; }
        else if (vk == 0x27) { m.page = kNext[pg]; ev.keyUsed = true; }
        else if (vk >= '1' && vk <= '6') { m.page = vk - '1'; ev.keyUsed = true; }
    }
    // Menueleiste (MenuImageMouseDown/Up seg15:09f7/0add): Seitenknoepfe wirken beim Druck, Schliessen beim Loslassen
    const int menuX = mx - m.left - d.rects[R_MENU_IMG].x1, menuY = my - m.top - d.rects[R_MENU_IMG].y1;
    const int titleX = mx - m.left - d.rects[R_TITLE_IMG].x1, titleY = my - m.top - d.rects[R_TITLE_IMG].y1;
    if (pressed && ev.mouseOver) {
        if (d.rects[R_CLOSE].Has(menuX, menuY)) { m.pressed = R_CLOSE; audio::Sound(audio::SND_BUTTON_HI); }   // seg15:0a73
        else if (menuX >= 8 && menuY >= 5 && menuX < 8 + 0x70 && menuY < 5 + 0x20) m.pressed = 1;   // Gebaeudeuebersicht (seg25:083b)
        else if (d.rects[R_CLOSEBOX].Has(titleX, titleY)) { m.pressed = R_CLOSEBOX; audio::Sound(audio::SND_BUTTON_HI); }   // seg15:0862
        else if (d.rects[R_DRAG].Has(titleX, titleY)) { m.dragging = true; m.grabX = mx - m.left; m.grabY = my - m.top; }   // seg15:0867
        else for (int k = 0; k < 6; k++) if (d.rects[R_PAGE0 + k].Has(menuX, menuY)) {   // DS:3235[Rechteck]
            if (m.page != k) audio::Sound(audio::SND_BUTTON_MI);        // seg15:0ac6: nur bei Seitenwechsel
            m.page = k;
        }
        // Seite Finanzen (BildImageMouseDown seg15:0300): Haekchen Versicherung schaltet sofort (seg25:0797 -> DS:0072),
        // Knoepfe Renovierung -/+ (0x12/0x13), Werbung -/+ (0x14/0x15), Geld leihen (0x17), Kredit tilgen (0x18) drueckt es
        const int bodyX = mx - m.left - d.rects[R_BODY_IMG].x1, bodyY = my - m.top - d.rects[R_BODY_IMG].y1;
        if (m.page == 0) {
            if (bodyX >= 242 && bodyY >= 124 && bodyX <= 242 + 0x82 && bodyY <= 124 + 0x12) {
                save::Bytes& f = c.map.game.Ds(DS_INSURANCE);
                if (!f.empty()) f[0] = f[0] ? 0 : 1;
            }
            for (int n : { 0x17, 0x18, 0x12, 0x13, 0x14, 0x15 }) if (d.rects[n].Has(bodyX, bodyY)) { m.pressed = n; audio::Sound(audio::SND_BUTTON_HI); }   // seg15:0385..04c8
        }
    }
    if (leftDown && m.dragging && screenW > 0) {                 // seg15:08e0: nur auf dem Bildschirm, Hoehe 16
        m.left = std::max(0, std::min(screenW - w, mx - m.grabX));
        m.top = std::max(0, std::min(screenH - 0x10, my - m.grabY));
    }
    if (released) m.dragging = false;                            // seg15:09c1: Hoehe zurueck
    if (m.dragging) ev.mouseOver = true;
    if (released && m.pressed) {
        const int n = m.pressed;
        m.pressed = 0;
        if (n == 1) {                                            // Gebaeudeuebersicht (seg17:0ea8)
            if (menuX >= 8 && menuY >= 5 && menuX < 8 + 0x70 && menuY < 5 + 0x20) ev.overview = true;
        } else if (n == R_CLOSE || n == R_CLOSEBOX) {
            audio::Sound(audio::SND_BUTTON_LO);                  // seg15:099b / 0b43, auch ausserhalb
            const bool hit = n == R_CLOSE ? d.rects[R_CLOSE].Has(menuX, menuY) : d.rects[R_CLOSEBOX].Has(titleX, titleY);
            if (hit) { CloseGeldmenue(m); ev.closed = true; }
        } else {                                                 // BildImageMouseUp seg15:04d3
            audio::Sound(audio::SND_BUTTON_LO);                  // seg15:054a..080e, auch ausserhalb
            const int bodyX = mx - m.left - d.rects[R_BODY_IMG].x1, bodyY = my - m.top - d.rects[R_BODY_IMG].y1;
            if (d.rects[n].Has(bodyX, bodyY)) {
                save::SaveGame& g = c.map.game;
                save::Bytes& renov = g.Ds(DS_RENOVATION);
                save::Bytes& pv = g.Ptr(DS_PLAYER_VALUES);
                static const uint8_t kRenovLess[6] = { 0, 2, 3, 4, 5, 0 }, kRenovMore[6] = { 5, 1, 1, 2, 3, 4 };   // DS:329A / DS:3294
                switch (n) {
                case 0x12: if (!renov.empty() && renov[0] < 6) renov[0] = kRenovLess[renov[0]]; break;
                case 0x13: if (!renov.empty() && renov[0] < 6) renov[0] = kRenovMore[renov[0]]; break;
                case 0x14: if (!pv.empty()) pv[0] = (uint8_t)std::max(0, pv[0] - 1); break;
                case 0x15: if (!pv.empty()) pv[0] = (uint8_t)std::min(7, pv[0] + 1); break;
                case 0x17: case 0x18: {                          // seg16:05c6 / 061b mit Betrag DS:64CA, dann seg15:2ab8
                    const int32_t amount = (int32_t)g.U32(0x64ca);
                    if (n == 0x17) game::Borrow(g, 1, amount); else game::Repay(g, 1, amount);
                    game::BalanceRefresh(g);
                    break; }
                default: break;
                }
            }
        }
    }
    return ev;
}

void DrawGeldmenue(render::Framebuffer& fb, const Geldmenue& m, const GeldmenueContext& c) {
    if (!m.visible) return;
    const GeldmenueData& d = c.data;
    Painter p{ c, m, fb, 0, 0 };
    // Titel (seg15:1f3f): Leiste und "FINANZEN" (SONSTIGE-Text 14) gelb
    p.Restore(R_TITLE);
    if (m.pressed == R_CLOSEBOX) { p.Origin(R_CLOSEBOX); Blit(fb, d.closePressed, 0, 0, 16, 16, p.ox + d.rects[R_CLOSEBOX].x1, p.oy + d.rects[R_CLOSEBOX].y1); }
    p.Text(c.houses.otherTexts.size() > 14 ? c.houses.otherTexts[14] : std::string(), T_YELLOW, R_TITLE_TEXT);
    if (m.dragging) return;                                      // seg15:08c6: beim Ziehen nur die Titelzeile

    // Koerper (seg15:1eeb): Bausteine der anderen Seiten verbergen (seg15:1ba5, VMT+0x10), Hintergrund der Seite,
    // Beschriftungen (seg15:28d3), Werte (seg15:270f), Kurven (seg15:16b7), Bausteine (seg15:1d1f)
    p.Restore(R_BODY);
    save::MapFile& map = c.map;
    if (m.page == 0) {
        p.Text(d.texts[0], T_LEFT, R_LABEL0);                    // Werbung:
        p.Text(d.texts[2], T_LEFT, R_LABEL0 + 2);                // Automatische Renovierung:
        p.Text(d.texts[1], T_LEFT, R_LABEL0 + 1);                // Werbekosten im Monat:
        p.Text(d.texts[23], T_LEFT, R_LABEL0 + 23);              // Guthaben:
        p.Text(d.texts[24], T_LEFT, R_LABEL0 + 24);              // Schulden:
        for (int n = 0x4f; n <= 0x51; n++) p.Text(p.Dm(), T_LEFT, n);
        p.Text(d.texts[4], T_CENTER, R_LABEL0 + 4);              // Geld leihen
        p.Text(d.texts[5], T_CENTER, R_LABEL0 + 5);              // Kredit tilgen
        const save::Bytes& pv = map.game.Ptr(DS_PLAYER_VALUES);
        const int adv = pv.empty() ? 0 : pv[0], renov = map.game.U8(DS_RENOVATION);
        p.Text(adv < 8 ? d.advertising[adv] : std::string(), T_CENTER_CLR, R_ADV_TEXT);
        p.Text(p.Money(AdvertisingCost(map.game)) + " " + p.Dm(), T_RIGHT_CLR, R_ADV_COST);
        p.Text(renov < 6 ? d.renovation[renov] : std::string(), T_CENTER_CLR, R_RENOV_TEXT);
        for (int k = 0x6c; k <= 0x6e; k++) { const int32_t v = Account(map, k); p.Text(p.Money(v), v < 0 ? T_NEG_CLR : T_RIGHT_CLR, k); }
        // Bausteine (seg15:2e6c, seg25): Versicherung mit Haekchen (DS:0072), Beschriftungen, Kosten (seg2:062c)
        p.Origin(R_BODY);
        const bool insured = map.game.U8(DS_INSURANCE) != 0;
        Blit(fb, insured ? d.checkPressed : d.check, 0, 0, 18, 18, p.ox + 242, p.oy + 124);
        DrawTextBox(fb, c.font, p.ox + 242 + 24, p.oy + 124 + 2, 130 - 24, 1, d.texts[3], FONT_BLACK);
        const std::vector<std::string>& o = c.houses.otherTexts;
        DrawTextBox(fb, c.font, p.ox + 10, p.oy + 124 + 2, 200, 0, o.size() > 22 ? o[22] : std::string(), FONT_BLACK);
        DrawTextBox(fb, c.font, p.ox + 20, p.oy + 145 + 2, 190, 0, o.size() > 23 ? o[23] : std::string(), FONT_BLACK);
        const int32_t cost = insured ? game::PlayerAssetValue(map, c.houses, 1) / 0x78 : 0;
        DrawTextBox(fb, c.font, p.ox + 266, p.oy + 145 + 2, 104, 2, p.Money(cost) + " " + p.Dm(), FONT_BLACK);
        // gedrueckter Knopf (seg15:1178): Kredit GELDB1PR mit Text um (1,1) versetzt, Minus GELDB7PR, Plus GELDB2PR
        if (m.pressed >= 0x12 && m.pressed <= 0x18 && m.pressed != 0x16) {
            const Rect& r = d.rects[m.pressed];
            const data::Atlas& img = (m.pressed == 0x17 || m.pressed == 0x18) ? d.buttonPressed
                                   : (m.pressed == 0x12 || m.pressed == 0x14) ? d.plusPressed : d.minusPressed;
            p.Origin(m.pressed);
            Blit(fb, img, 0, 0, r.x2 - r.x1 + 1, r.y2 - r.y1 + 1, p.ox + r.x1, p.oy + r.y1);
            if (m.pressed == 0x17) p.Text(d.texts[4], T_PRESSED, 0x20);
            if (m.pressed == 0x18) p.Text(d.texts[5], T_PRESSED, 0x21);
        }
    } else if (m.page == 1) {
        for (int k = 0x22; k <= 0x34; k++) p.Text(d.texts[k - R_LABEL0], T_LEFT, k);
        for (int n = 0x35; n <= 0x51; n++) p.Text(p.Dm(), T_LEFT, n);
        for (int k = 0x52; k <= 0x6e; k++) { const int32_t v = Account(map, k); p.Text(p.Money(v), v < 0 ? T_NEG_CLR : T_RIGHT_CLR, k); }
    } else {
        p.Text(d.curveTitles[m.page], T_CENTER, R_CURVE_TITLE);
        DrawCurves(p, map);
    }

    // Menueleiste (seg15:1f79): Leiste, gedrueckter Seitenknopf aus GELDMEPR, Schliessen, Gebaeudeuebersicht
    p.Restore(R_MENU);
    const Rect& pg = d.rects[R_PAGE0 + m.page];
    p.Origin(R_MENU);
    Blit(fb, d.menuPressed, pg.x1 - d.rects[R_PAGE0].x1, pg.y1 - d.rects[R_PAGE0].y1, pg.x2 - pg.x1 + 1, pg.y2 - pg.y1 + 1, p.ox + pg.x1, p.oy + pg.y1);
    if (m.pressed == R_CLOSE) {
        const Rect& r = d.rects[R_CLOSE];
        Blit(fb, d.closeButtonPressed, 0, 0, r.x2 - r.x1 + 1, r.y2 - r.y1 + 1, p.ox + r.x1, p.oy + r.y1);
        p.Text(d.closeText, T_PRESSED, R_CLOSE_TEXT);
    } else {
        p.Text(d.closeText, T_CENTER2, R_CLOSE_TEXT);
    }
    Blit(fb, m.pressed == 1 ? d.overviewPressed : d.overview, 0, 0, 0x70, 0x20, p.ox + 8, p.oy + 5);   // Gebaeudeuebersicht (seg25:083b: x 8, y 5, 112 x 32)
    const std::vector<std::string>& o = c.houses.otherTexts;
    DrawTextBox(fb, c.font, p.ox + 8, p.oy + 5 + 9, 0x70, 1, o.size() > 21 ? o[21] : std::string(), FONT_BLACK);
    (void)map;
}

}
