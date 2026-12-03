#include "uebersicht.h"
#include "../data/files.h"
#include "../audio/audio.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <sstream>

namespace ui {

typedef UebersichtData::Rect Rect;

namespace {

using save::MAPN;
enum { WORLD_W = 0x3ea, WORLD_H = 0x1f6 };                       // 1002 x 502
// Rechtecke je Groesse (Lage[g][k]); Bilder: 1 Titel, 4 Umschalter, 5 Rollbalken N/S, 9 Karte, 10 Menue
enum { R_ALL = 0, R_TITLE = 1, R_CLOSEBOX = 2, R_SIZEBOX = 3, R_TOGGLE = 4, R_NS = 5, R_NS_UP = 6, R_NS_TRACK = 7,
       R_NS_DOWN = 8, R_MAP = 9, R_MENU = 10, R_WO = 11, R_WO_LEFT = 12, R_WO_TRACK = 13, R_WO_RIGHT = 14,
       R_MODES = 15, R_MODE0 = 16, R_CLOSE = 21 };
enum : uint16_t { DS_HEIGHT = 0x5500, DS_GROUND = 0x5504, DS_OBJECT = 0x5508, DS_SHAPE = 0x550c, DS_OWNER = 0x5514,
                  DS_OCCUPANCY = 0x5518, DS_LAGE = 0x5524, DS_COLORS = 0x0073 };
// Rahmen der Hauptansicht je Blickrichtung (DS:3D80, 20 Bytes): Breite, Hoehe, Maske x/y, Bild x/y in UERECHT,
// Versatz x/y zur linken oberen Ecke, Abstand der Mitte x/y (Klick)
const int kFrame[4][10] = { { 40, 40, 0, 0, 40, 0, 0, 0, 20, 12 }, { 55, 25, 0, 130, 0, 155, 15, 4, 20, 8 },
                            { 40, 40, 0, 40, 40, 40, 0, 15, 20, 12 }, { 55, 25, 0, 80, 0, 105, 0, -1, 20, 13 } };

bool InSet1358(int o) { return o == 12 || o == 36 || o == 255; }                       // Palme, Strandleben, leer
bool InSet1378(int o) { return o == 11 || o == 12 || o == 36 || o == 52 || o == 255; } // keine Gebaeude
bool Road(int g) { return (g >= 10 && g <= 0x3a) || (g >= 0x5f && g <= 100); }

struct Cell {
    const UebersichtContext& c; int i, j; size_t at;
    int G() const { return c.map.ground[at]; }
    int O() const { return c.map.object[at]; }
    int H() const { return c.map.height[at]; }
    int S() const { return c.map.shape[at]; }
    int Owner() const { return c.map.owner[at]; }
    int Kind() const { return O() < (int)c.houses.info.size() ? c.houses.info[(size_t)O()][5] : -1; }
    int Color(int p) const { return c.map.PlayerColor(p); }   // DS:0073 + p; Farben DS:0074..007B (8-Byte-Feld), Besitzer 0 -> DS:0073 = 0
    int HeightShade() const { return G() == 1 ? std::min(0x24, (H() - 3) * 2) : H() * 2 + 0x1a; }   // seg24:04b1 u. a.
};

// Spalte (x 0x30..0x3C) und Zeile (y 0..0x24) der Farbtabelle je Darstellungsart (seg24:045f..0dd2)
void ColorOf(const Cell& z, int view, bool shade, int& x, int& y) {
    const int g = z.G(), o = z.O();
    switch (view) {
    case 0:                                                      // Besitzer
        if (shade) {                                             // seg24:04b1 / 045f
            x = (g == 1 && InSet1358(o)) ? 0x32 : 0x30;
            if (Road(g)) y = 0x18; else if (g >= 0x3b && g <= 0x5e) y = 0x1a;
            else if (!InSet1358(o)) y = (z.Color(z.Owner()) - 1) * 2;
            else y = z.HeightShade();
        } else {                                                 // seg24:0684 / 05f8
            x = !InSet1358(o) ? 0x30 : g == 1 ? 0x36 : (g == 0 || g == 4) ? 0x34 : 0x30;
            if (Road(g)) y = 0x18; else if (g >= 0x3b && g <= 0x5e) y = 0x1a;
            else if (!InSet1358(o)) y = (z.Color(z.Owner()) - 1) * 2;
            else y = z.S() * 2;
        }
        break;
    case 1:                                                      // Gebaeudearten
        if (shade) x = !InSet1378(o) ? 0x38 : (g == 1 && InSet1358(o)) ? 0x32 : 0x30;   // seg24:098c
        else x = !InSet1378(o) ? 0x38 : !InSet1358(o) ? 0x30 : g == 1 ? 0x36 : (g == 0 || g == 4) ? 0x34 : 0x30;   // seg24:0b57
        if (Road(g)) y = 0x18; else if (g >= 0x3b && g <= 0x5e) y = 0x1a;
        else if (!InSet1358(o)) y = z.Kind() * 2 + 2;            // seg24:0a0a / 0c10
        else y = shade ? z.HeightShade() : z.S() * 2;
        break;
    case 2: {                                                    // Lagequalitaet: seg24:0d28 / 0d18
        const save::Bytes& L = z.c.map.game.Ptr(DS_LAGE);
        const size_t li = (size_t)(z.i / 2) * 126 + (size_t)(z.j / 2);
        const int v = li < L.size() ? L[li] : 0;
        x = 0x3a; y = 0x24 - v * 0x24 / 0xff;
        break; }
    case 3:                                                      // Natur: seg24:0dd2 / 0dc2
        x = 0x38;
        if (o == 12) y = 0x1e;
        else if (!InSet1378(o)) y = z.Kind() == 6 ? 0x20 : 0x22;
        else if (Road(g)) y = 0x22;
        else y = (g >= 0x37 && g <= 0x5e) ? 0x20 : 0x24;
        break;
    case 4:                                                      // Auslastung: seg24:0d63 / 0d53
        x = 0x3c;
        y = !InSet1378(o) ? 0x20 - (int)((long)z.c.map.occupancy[z.at] * 32 / 100) : 0x24;
        break;
    default:                                                     // Grundansicht
        if (shade) {                                             // seg24:07df / 0786
            x = (g == 1 || (g > 0x18 && g < 0x28)) ? 0x32 : 0x30;
            if (g >= 0x37 && g <= 0x5e) y = 0x1a;
            else y = (g == 1 || (g > 0x18 && g < 0x28)) ? std::min(0x24, (z.H() - 3) * 2) : z.H() * 2 + 0x1a;
        } else {                                                 // seg24:0934 / 08a8
            if (g >= 0x37 && g <= 0x5e) { x = 0x30; y = 0x1a; }
            else { x = (g == 1 || (g > 0x18 && g < 0x28)) ? 0x36 : 0x34; y = z.S() * 2; }
        }
        break;
    }
}

void Blit(render::Framebuffer& fb, const data::Atlas& a, int sx, int sy, int w, int h, int dx, int dy,
          int cx1 = -100000, int cy1 = -100000, int cx2 = 100000, int cy2 = 100000) {
    for (int y = 0; y < h; y++) {
        const int ty = dy + y, ay = sy + y;
        if (ty < 0 || ty >= fb.h || ty < cy1 || ty > cy2 || ay < 0 || ay >= a.h) continue;
        for (int x = 0; x < w; x++) {
            const int tx = dx + x, ax = sx + x;
            if (tx < 0 || tx >= fb.w || tx < cx1 || tx > cx2 || ax < 0 || ax >= a.w) continue;
            fb.px[(size_t)ty * fb.w + tx] = a.pal[a.idx[(size_t)ay * a.w + ax]];
        }
    }
}
// Maske (AND) und Bild (OR) wie BitBlt SRCAND/SRCPAINT: Bildpunkte, deren Maske 0 (schwarz) ist, werden gesetzt
void BlitMasked(render::Framebuffer& fb, const data::Atlas& a, int mx, int my, int ix, int iy, int w, int h, int dx, int dy,
                int cx1, int cy1, int cx2, int cy2) {
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const int tx = dx + x, ty = dy + y;
            if (tx < cx1 || tx > cx2 || ty < cy1 || ty > cy2 || tx < 0 || ty < 0 || tx >= fb.w || ty >= fb.h) continue;
            if (mx + x >= a.w || my + y >= a.h || ix + x >= a.w || iy + y >= a.h) continue;
            const uint32_t m = a.pal[a.idx[(size_t)(my + y) * a.w + mx + x]], p = a.pal[a.idx[(size_t)(iy + y) * a.w + ix + x]];
            uint32_t& d = fb.px[(size_t)ty * fb.w + tx];
            d = (d & m) | p;
        }
}

int ClampI(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }

// Port-Zugabe (breite Komfortansicht, ohne Gegenstueck im Original): Der Rahmen der Hauptansicht ist im Original ein festes
// Bild fuer das 624 x 404 grosse Kartenbild (Rechteck 40 x 25). Ist das Kartenbild des Ports groesser (Bild - Rollbalken 16,
// Leisten 59 + 17), waechst das Rechteck im selben Massstab um dw/dh; im 640 x 480-Bild bleibt alles wie im Original.
void FrameGrow(int screenW, int screenH, int& dw, int& dh) {
    const int mw = screenW - 16, mh = screenH - 76;
    dw = screenW > 0 && mw > 624 ? (40 * mw + 312) / 624 - 40 : 0;
    dh = screenH > 0 && mh > 404 ? (25 * mh + 202) / 404 - 25 : 0;
}

// Rollbalken: Bereich 0 .. Bild - Ausschnitt (seg24:411b / 4135), Markenlage A = 16 bis B (seg24:1e96 / 25cb):
// lage = ((max - min) * A + (wert - min) * (B - A)) / (max - min); zurueck seg24:1f52 / 26a8.
int MaxY(const Rect* L) { return WORLD_H - L[R_MAP].H(); }
int MaxX(const Rect* L) { return WORLD_W - L[R_MAP].W(); }
int SpanNS(const Rect* L) { return L[R_NS].H() - 0x10 - 0x13; }    // B senkrecht: Hoehe des Balkens - 16 - 19
int SpanWO(const Rect* L) { return L[R_WO_TRACK].W(); }             // B waagerecht: Breite der Bahn
int ThumbPos(int value, int max, int span) {
    if (max <= 0) return 16;
    return (int)(((long long)max * 16 + (long long)value * (span - 16)) / max);
}
int ThumbValue(int pos, int max, int span) {
    if (span == 16) return 0;
    return (int)(((long long)max * (pos - 16)) / (span - 16));      // ganzzahlig, zur Null hin (seg34:14e1)
}
// seg24:20f2 / 2869: Wert um d verschieben, auf den Bereich begrenzen; der Ausschnitt folgt (seg24:1a6e)
void ScrollNS(Uebersicht& u, const Rect* L, int d) { u.scrollY = ClampI(u.scrollY + d, 0, MaxY(L)); }
void ScrollWO(Uebersicht& u, const Rect* L, int d) { u.scrollX = ClampI(u.scrollX + d, 0, MaxX(L)); }
int TimerStep(int mode) { return mode == 1 ? -5 : mode == 2 ? -0x1e : mode == 3 ? 0x1e : mode == 4 ? 5 : 0; }   // NSScrolltimerTimer seg24:216e, WOScrolltimerTimer seg24:28e5

}

// Hilfsroutinen des Originals (TUebersichtsmap2), im Port in Update/Draw enthalten:
//   seg24:02e9 Treffer im Rechteck Lage[Groesse][k] (Rect::Has), seg24:31f8 Teil des Grundbilds neu zeichnen (Draw ganz),
//   seg24:1349 Rahmen der Hauptansicht zeichnen, seg24:1485 Rahmen loeschen (Draw ganz), seg24:1765 Kartenbild ganz,
//   seg24:171b Kartenstreifen nach dem Rollen, seg24:17cf Zellen eines Bereichs zeichnen (Kartenbild in Draw),
//   seg24:1a6e Ausschnitt verschieben (ScrollNS/ScrollWO), seg24:1e25 Marken nach dem Ausschnitt (ThumbPos),
//   seg24:21c7 und seg24:293e Rollzeitgeber an (timerNS/timerWO), seg24:21fa und seg24:2971 aus,
//   seg24:3363 Lage der Bauteile je Groesse setzen, seg24:346a Bilder je Groesse (lage[size], title[size] ...).
UebersichtData LoadUebersicht() {                             // seg24:41ad (aus seg24:4538): UEBERMAP.TXT, UEBERMAP.DAT
    UebersichtData d;
    std::vector<std::string> l = data::ReadTextLines("DATA\\UEBERMAP.DAT");
    std::vector<Rect> all;
    for (const std::string& line : l) {
        std::istringstream s(line); int v[4];
        if (s >> v[0] >> v[1] >> v[2] >> v[3]) all.push_back({ v[0], v[1], v[2], v[3] });
    }
    if (all.size() < 6 + 2 * UebersichtData::RECTS) throw data::Error("UEBERMAP.DAT: zu wenige Rechtecke");
    for (int k = 0; k < 6; k++) d.pressed[k] = all[(size_t)k];
    for (int g = 0; g < 2; g++) for (int k = 0; k < UebersichtData::RECTS; k++) d.lage[g][k] = all[(size_t)(6 + g * UebersichtData::RECTS + k)];
    std::vector<std::string> t = data::ReadTextLines("TEXTE\\UEBERMAP.TXT");
    d.caption = t.size() > 1 ? t[1] : std::string();
    d.colors = data::LoadBmp("UEBERMA2.BMP"); d.frame = data::LoadBmp("UERECHT.BMP");
    d.title[0] = data::LoadBmp("UEBIGUEB.BMP"); d.title[1] = data::LoadBmp("UESMAUEB.BMP");
    d.sizePressed[0] = data::LoadBmp("UEBIGPRE.BMP"); d.sizePressed[1] = data::LoadBmp("UESMAPRE.BMP");
    d.toggle[0] = data::LoadBmp("UEHOEBUT.BMP"); d.toggle[1] = data::LoadBmp("UESCHBUT.BMP");
    d.togglePressed[0] = data::LoadBmp("UEHOEPRE.BMP"); d.togglePressed[1] = data::LoadBmp("UESCHPRE.BMP");
    d.menu[0] = data::LoadBmp("UEBIGMEN.BMP"); d.menu[1] = data::LoadBmp("UESMAMEN.BMP");
    d.menuPressed = data::LoadBmp("UEMENPRE.BMP");
    d.scrollNS[0] = data::LoadBmp("UEBIGNS.BMP"); d.scrollNS[1] = data::LoadBmp("UESMANS.BMP");
    d.scrollThumbs = data::LoadBmp("SCROLL1.BMP");
    d.closePressed = data::LoadBmp("CLOSEPRE.BMP");
    d.arrowN = data::LoadBmp("SCRBUTNO.BMP"); d.arrowS = data::LoadBmp("SCRBUTSU.BMP");   // seg7:3466..3502
    d.arrowW = data::LoadBmp("SCRBUTWE.BMP"); d.arrowE = data::LoadBmp("SCRBUTOS.BMP");
    return d;
}

void LoadUebersichtState(Uebersicht& u, const save::SaveGame& g) {
    // Formularfelder im Spielstand (seg24:50de): +0x198 Knopf, +0x199 Darstellung, +0x19F Schattierung, +0x213 Groesse
    auto byte = [&](uint16_t code, int def) {
        const int f = save::SaveGame::FindFieldByCode(24, code);
        return f >= 0 && !g.fields[(size_t)f].empty() ? (int)g.fields[(size_t)f][0] : def;
    };
    u.mode = byte(0x50f5, 10); u.view = byte(0x510e, 5); u.shade = byte(0x5172, 1) == 1; u.size = byte(0x51bd, 0) & 1;
    if (u.view > 5) u.view = 5;
}

// Nach Laden/Spielbeginn (seg3:26fa/2820) setzt seg24:3fab Groesse 0, Darstellung 0xA (seg24:303e), Titel (seg24:3553)
// und Marken (seg24:1e25) zurueck; im Port beginnt jede Sitzung mit neuen Fensterobjekten (main: goto session).
void OpenUebersicht(Uebersicht& u, const UebersichtContext& c, int viewX, int viewY, int screenW, int screenH) {
    const Rect& m = c.data.lage[u.size][R_MAP];
    // seg24:4079: Ausschnitt so, dass die Hauptansicht (40 x 26) in der Mitte liegt (breit: der gewachsene Rahmen)
    int dw, dh; FrameGrow(screenW, screenH, dw, dh);
    u.scrollX = ClampI(viewX + 1 + 20 + dw / 2 - m.W() / 2, 0, WORLD_W - m.W());
    u.scrollY = ClampI(viewY + 13 + dh / 2 - m.H() / 2, 0, WORLD_H - m.H());
    u.visible = true;
    u.pressedButton = -1;
    u.arrowNS = u.arrowWO = u.timerNS = u.timerWO = 0; u.dragNS = u.dragWO = false;
    audio::Sound(audio::SND_AUF);                                // seg24:418a
}

void CloseUebersicht(Uebersicht& u) { audio::Sound(audio::SND_ZU); u.visible = false; u.pressedButton = -1; }   // seg24:3f84

bool UebersichtHelp(const Uebersicht& u, const UebersichtData& d, int mx, int my, int& k, int& x, int& y) {
    if (!u.visible || u.dragging) return false;
    const Rect* L = d.lage[u.size];
    const int bx = mx - u.left - L[R_MENU].x1, by = my - u.top - L[R_MENU].y1;
    for (int n = 0; n < 5; n++) {
        const Rect& r = L[R_MODE0 + n];
        if (!r.Has(bx, by)) continue;
        k = n; x = r.x1 + L[R_MENU].x1 + u.left; y = r.y2 + L[R_MENU].y1 + u.top;
        return true;
    }
    return false;
}

UebersichtEvents UpdateUebersicht(Uebersicht& u, const UebersichtContext& c, int mx, int my, bool pressed, bool released, int key,
                                  bool leftDown, double dt, int screenW, int screenH, int vk, int rot,
                                  bool rightPressed, int curX, int curY) {
    UebersichtEvents ev;
    if (!u.visible) return ev;
    const UebersichtData& d = c.data;
    const Rect* L = d.lage[u.size];
    const int x = mx - u.left, y = my - u.top;
    ev.mouseOver = L[R_ALL].Has(x, y);
    if (key == 27 || key == 13) { CloseUebersicht(u); ev.closed = true; ev.keyUsed = true; return ev; }
    // FormKeyDown seg24:4c95: 1..5 bzw. F1..F5 Darstellungsknopf (seg24:303e), Pfeile/Pos1/Ende/Bild/Num-Block rollen um
    // 20 Pixel, Leertaste blendet aus (seg30:201c), alle anderen Tasten gehen an den Hauptschirm (seg24:4e0b -> seg5:2e09)
    // Jeder Rollschritt ueber Tasten: seg24:4c59 (Ausschnitt seg24:1a6e, Marken seg24:1e25, neu zeichnen)
    if (vk) {
        int n = (vk >= '1' && vk <= '5') ? vk - '1' : (vk >= 0x70 && vk <= 0x74) ? vk - 0x70 : -1;
        if (n >= 0) {
            const int b = R_MODE0 + n;
            if (u.mode == b) { u.mode = 10; u.view = 5; } else { u.mode = b; u.view = n; }
            ev.keyUsed = true;
        }
        static const int kNav[][4] = { { 0x23, 0x61, -1, 1 }, { 0x28, 0x62, 0, 1 }, { 0x22, 0x63, 1, 1 }, { 0x25, 0x64, -1, 0 },
            { 0x27, 0x66, 1, 0 }, { 0x24, 0x67, -1, -1 }, { 0x26, 0x68, 0, -1 }, { 0x21, 0x69, 1, -1 } };
        for (const auto& k : kNav) if (vk == k[0] || vk == k[1]) {
            ScrollWO(u, d.lage[u.size], k[2] * 0x14); ScrollNS(u, d.lage[u.size], k[3] * 0x14); ev.keyUsed = true;
        }
        if (vk == 0x20) ev.keyUsed = true;         // seg24:4de9: nur der Hauptschirm kommt nach vorn (main), das Fenster bleibt offen
    }
    const int menuX = x - L[R_MENU].x1, menuY = y - L[R_MENU].y1, titleX = x - L[R_TITLE].x1, titleY = y - L[R_TITLE].y1;
    const int nsY = y - L[R_NS].y1, nsH = L[R_NS].H();
    // Rollzeitgeber (Interval 25, seg24:216e / 28e5): solange die Taste gehalten wird, je Takt ein Schritt
    if (u.timerNS || u.timerWO) {
        u.timerTime += dt;
        while (u.timerTime >= 0.025) {
            u.timerTime -= 0.025;
            if (u.timerNS) ScrollNS(u, L, TimerStep(u.timerNS));
            if (u.timerWO) ScrollWO(u, L, TimerStep(u.timerWO));
        }
    }
    // Marke ziehen (seg24:2421 / 2e01, nur bei gehaltener linker Taste)
    if (leftDown && u.dragNS) {
        const int p = ClampI(nsY - u.grabNS, 0, nsH - 0xe);
        ScrollNS(u, L, ThumbValue(p, MaxY(L), SpanNS(L)) - u.scrollY);
    }
    if (leftDown && u.dragWO) {
        const int p = ClampI(menuX - u.grabWO, 0, L[R_WO_TRACK].x2 - 0xe);
        ScrollWO(u, L, ThumbValue(p, MaxX(L), SpanWO(L)) - u.scrollX);
    }
    if (pressed && ev.mouseOver && L[R_NS].Has(x, y)) {                                            // NSScrollbildMouseDown seg24:222b
        const int t = ThumbPos(u.scrollY, MaxY(L), SpanNS(L));
        audio::Sound(audio::SND_BUTTON_MI);
        if (nsY < 0x10) { u.arrowNS = 1; ScrollNS(u, L, -5); u.timerNS = 1; }
        else if (nsY >= nsH - 0x10) { u.arrowNS = 2; ScrollNS(u, L, 5); u.timerNS = 4; }
        else if (nsY < t) { ScrollNS(u, L, -0x1e); u.timerNS = 2; }
        else if (nsY > t + 0xf) { ScrollNS(u, L, 0x1e); u.timerNS = 3; }
        else { u.grabNS = nsY - t; u.dragNS = true; }
        u.timerTime = 0;
    }
    if (pressed && ev.mouseOver) {                                                                 // MenubildMouseDown seg24:29a2
        if (L[R_WO_LEFT].Has(menuX, menuY)) {
            u.arrowWO = 1; audio::Sound(audio::SND_BUTTON_MI); ScrollWO(u, L, -5); u.timerWO = 1; u.timerTime = 0;
        } else if (L[R_WO_RIGHT].Has(menuX, menuY)) {
            u.arrowWO = 2; audio::Sound(audio::SND_BUTTON_MI); ScrollWO(u, L, 5); u.timerWO = 4; u.timerTime = 0;
        } else if (L[R_WO_TRACK].Has(menuX, menuY)) {
            const int t = ThumbPos(u.scrollX, MaxX(L), SpanWO(L));
            if (menuX < t) { ScrollWO(u, L, -0x1e); u.timerWO = 2; }
            else if (menuX > t + 0xf) { ScrollWO(u, L, 0x1e); u.timerWO = 3; }
            else { u.grabWO = menuX - t; u.dragWO = true; }
            audio::Sound(audio::SND_BUTTON_MI); u.timerTime = 0;
        }
    }
    if (released) {                                                                                // seg24:24a1 / 2e99
        u.arrowNS = u.arrowWO = u.timerNS = u.timerWO = 0; u.dragNS = u.dragWO = false;
    }
    if (u.dragNS || u.dragWO || u.timerNS || u.timerWO) ev.mouseOver = true;
    if (pressed && ev.mouseOver) {
        for (int b = R_MODE0; b <= R_CLOSE; b++) if (L[b].Has(menuX, menuY)) {                   // MenubildMouseDown seg24:29a2
            u.pressedButton = b;
            audio::Sound(b == R_CLOSE ? audio::SND_BUTTON_HI : audio::SND_BUTTON_MI);   // seg24:2df8 / 2bf4..2c98
        }
        // UeberschriftbildMouseDown seg24:3ac3: links das Schliessfeld (bis Rechteck 2 x2), rechts ab Rechteck 3 das
        // Groessenfeld (je Ton 8, gedrueckte Bilder CLOSEPRE bzw. UEBIGPRE/UESMAPRE), dazwischen Ziehen
        if (L[R_TITLE].Has(x, y)) {
            if (titleX <= L[R_CLOSEBOX].x2) { u.pressedButton = R_CLOSEBOX; audio::Sound(audio::SND_BUTTON_HI); }
            else if (titleX >= L[R_SIZEBOX].x1) { u.pressedButton = R_SIZEBOX; audio::Sound(audio::SND_BUTTON_HI); }
            else { u.dragging = true; u.grabX = x; u.grabY = y; }
        }
        if (L[R_TOGGLE].Has(x, y)) { u.shade = !u.shade; audio::Sound(audio::SND_BUTTON_HI); }   // UmschaltbildMouseUp seg24:1d21, Ton beim Druck seg24:1d18
        if (L[R_MAP].Has(x, y)) u.mapDrag = true;                                                   // MapBildMouseDown seg24:37f5
    }
    if (leftDown && u.dragging && screenW > 0) {                                                  // seg24:3c9b
        u.left = std::max(0, std::min(screenW - L[R_ALL].W(), mx - u.grabX));
        u.top = std::max(0, std::min(screenH - 0x10, my - u.grabY));
    }
    // MapBildMouseDown seg24:37f5 (linke Taste) und MapBildMouseMove seg24:39b1 (gehalten, Maus in der Karte):
    // Haupt+0x408 = ((x - DS:3D90[r]) + Ausschnitt x) div 2, Haupt+0x40A = (y - DS:3D92[r]) + Ausschnitt y (Rahmenmitte);
    // MapBildMouseUp seg24:3aab zeichnet nur neu. Die rechte Taste verschiebt im Original den Ausschnitt der Karte.
    // seg24:39b1 nimmt die Maus bis einschliesslich Breite/Hoehe des Kartenbilds (0 <= X <= +0x22, 0 <= Y <= +0x24)
    const int mapX = x - L[R_MAP].x1, mapY = y - L[R_MAP].y1;
    if (u.mapDrag && (pressed || leftDown) && mapX >= 0 && mapX <= L[R_MAP].W() && mapY >= 0 && mapY <= L[R_MAP].H()) {
        const int* f = kFrame[rot & 3];
        int dw, dh; FrameGrow(screenW, screenH, dw, dh);                // breit: Mitte des gewachsenen Rahmens
        ev.jump = true;
        ev.m408 = ((x - L[R_MAP].x1 - f[8] - dw / 2) + u.scrollX) / 2;
        ev.m40a = (y - L[R_MAP].y1 - f[9] - dh / 2) + u.scrollY;
    }
    if (released || !leftDown) u.mapDrag = false;
    // MapBildMouseDown seg24:38b4, nur die rechte Taste allein (Shift = ssRight): den Ausschnitt der Karte auf die
    // Zeigerstelle ruecken - GetCursorPos minus Mitte des Kartenbilds ((x2 - x1) div 2, (y2 - y1) div 2), dann
    // seg24:1a6e (verschieben, begrenzt) und seg24:1e25 (Marken)
    if (rightPressed && !leftDown && ev.mouseOver && L[R_MAP].Has(x, y)) {
        ScrollWO(u, L, curX - u.left - L[R_MAP].x1 - (L[R_MAP].x2 - L[R_MAP].x1) / 2);
        ScrollNS(u, L, curY - u.top - L[R_MAP].y1 - (L[R_MAP].y2 - L[R_MAP].y1) / 2);
    }
    if (u.mapDrag) ev.mouseOver = true;
    if (released && u.dragging) u.dragging = false;                                                // seg24:3d2b: Hoehe zurueck
    if (u.dragging) ev.mouseOver = true;
    if (released && u.pressedButton == R_SIZEBOX) {                                                // seg24:3d2b: Groesse beim Loslassen
        u.pressedButton = -1;
        audio::Sound(audio::SND_BUTTON_LO);
        if (L[R_TITLE].Has(x, y) && titleX >= L[R_SIZEBOX].x1 && titleX <= L[R_SIZEBOX].x2) {     // seg24:3e73
            const int cx = u.scrollX + L[R_MAP].W() / 2, cy = u.scrollY + L[R_MAP].H() / 2;
            u.size ^= 1;
            const Rect& m = d.lage[u.size][R_MAP];
            u.scrollX = ClampI(cx - m.W() / 2, 0, WORLD_W - m.W()); u.scrollY = ClampI(cy - m.H() / 2, 0, WORLD_H - m.H());
        }
    }
    if (released && L[R_TOGGLE].Has(x, y)) audio::Sound(audio::SND_BUTTON_LO);                   // seg24:1e13
    if (released && u.pressedButton >= 0) {                                                        // MenubildMouseUp seg24:2e99
        const int b = u.pressedButton;
        u.pressedButton = -1;
        if (b == R_CLOSE || b == R_CLOSEBOX) audio::Sound(audio::SND_BUTTON_LO);                   // seg24:2ff7 / 3d65, auch ausserhalb
        if (b == R_CLOSEBOX ? L[R_CLOSEBOX].Has(titleX, titleY) : L[b].Has(menuX, menuY)) {
            if (b == R_CLOSE || b == R_CLOSEBOX) { CloseUebersicht(u); ev.closed = true; }
            else if (u.mode == b) { u.mode = 10; u.view = 5; }                                     // seg24:303e
            else { u.mode = b; u.view = b - R_MODE0; }
        }
    }
    return ev;
}

void DrawUebersicht(render::Framebuffer& fb, const Uebersicht& u, const UebersichtContext& c, int viewX, int viewY, int rot) {
    if (!u.visible) return;
    const UebersichtData& d = c.data;
    const Rect* L = d.lage[u.size];
    const int ox = u.left, oy = u.top;
    // Titel mit Text (seg24:3553), Umschalter, Rollbalken, Menue
    Blit(fb, d.title[u.size], 0, 0, L[R_TITLE].W(), L[R_TITLE].H(), ox + L[R_TITLE].x1, oy + L[R_TITLE].y1);
    DrawTextBox(fb, c.font, ox + L[R_TITLE].x1, oy + L[R_TITLE].y1 + 2, L[R_TITLE].x2, 1, d.caption, FONT_BLACK);
    Blit(fb, u.shade ? d.toggle[1] : d.toggle[0], 0, 0, L[R_TOGGLE].W(), L[R_TOGGLE].H(), ox + L[R_TOGGLE].x1, oy + L[R_TOGGLE].y1);
    if (u.dragging) return;                                      // seg24:3ac3: beim Ziehen nur die Titelzeile (Hoehe 16)
    Blit(fb, d.scrollNS[u.size], 0, 0, L[R_NS].W(), L[R_NS].H(), ox + L[R_NS].x1, oy + L[R_NS].y1);
    Blit(fb, d.menu[u.size], 0, 0, L[R_MENU].W(), L[R_MENU].H(), ox + L[R_MENU].x1, oy + L[R_MENU].y1);
    const int menuX = ox + L[R_MENU].x1, menuY = oy + L[R_MENU].y1;
    if (u.mode >= R_MODE0 && u.mode < R_CLOSE) {                 // gedrueckter Darstellungsknopf (seg24:303e)
        const Rect& s = d.pressed[u.mode - R_MODE0];
        Blit(fb, d.menuPressed, s.x1, s.y1, 0x20, 0x20, menuX + L[u.mode].x1, menuY + L[u.mode].y1);
    }
    if (u.pressedButton == R_CLOSE) {
        const Rect& s = d.pressed[5];
        Blit(fb, d.menuPressed, s.x1, s.y1, L[R_CLOSE].W(), L[R_CLOSE].H(), menuX + L[R_CLOSE].x1, menuY + L[R_CLOSE].y1);
    }
    const std::vector<std::string>& o = c.houses.otherTexts;    // seg24:3eee: "Schliessen" (SONSTIGE-Text 13)
    DrawTextBox(fb, c.font, menuX + L[R_CLOSE].x1, menuY + L[R_CLOSE].y1 + 8, L[R_CLOSE].x2 - L[R_CLOSE].x1, 1,
                o.size() > 13 ? o[13] : std::string(), FONT_BLACK);
    if (u.pressedButton == R_CLOSEBOX)                           // seg24:3b56: CLOSEPRE bei 0,0
        Blit(fb, d.closePressed, 0, 0, 16, 16, ox + L[R_TITLE].x1 + L[R_CLOSEBOX].x1, oy + L[R_TITLE].y1 + L[R_CLOSEBOX].y1);
    if (u.pressedButton == R_SIZEBOX)                            // seg24:3bd8: Groessenfeld gedrueckt
        Blit(fb, d.sizePressed[u.size], 0, 0, 16, 16, ox + L[R_TITLE].x1 + L[R_SIZEBOX].x1, oy + L[R_TITLE].y1 + L[R_SIZEBOX].y1);

    // Rollbalken-Marken (seg24:200e / 2785) aus SCROLL1.BMP. Das Original setzt eine Marke mit seg24:1e73 / seg24:25a8:
    // Bahn aus dem Grundbild zurueck (seg24:20a5 / seg24:281c, Bild +0x206/+0x20A bzw. Teil je Groesse), Wert +0x1C4 /
    // +0x1CA, dann Marke zeichnen; der Port zeichnet alles jedes Bild.
    const int mw = L[R_MAP].W(), mh = L[R_MAP].H();
    {
        const int tx = ThumbPos(u.scrollX, MaxX(L), SpanWO(L)), ty = ThumbPos(u.scrollY, MaxY(L), SpanNS(L));
        const int nsX0 = ox + L[R_NS].x1, nsY0 = oy + L[R_NS].y1;
        BlitMasked(fb, d.scrollThumbs, 0, 0, 0x14, 0, 0x14, 0x10, menuX + tx, menuY, -100000, -100000, 100000, 100000);
        BlitMasked(fb, d.scrollThumbs, 0, 0x10, 0x10, 0x10, 0x10, 0x13, nsX0, nsY0 + ty, -100000, -100000, 100000, 100000);
        // gedrueckte Pfeile (seg24:222b / 29a2)
        if (u.arrowNS == 1) Blit(fb, d.arrowN, 0, 0, 16, 16, nsX0, nsY0);
        if (u.arrowNS == 2) Blit(fb, d.arrowS, 0, 0, 16, 16, nsX0, nsY0 + L[R_NS].H() - 16);
        if (u.arrowWO == 1) Blit(fb, d.arrowW, 0, 0, 16, 16, menuX, menuY);
        if (u.arrowWO == 2) Blit(fb, d.arrowE, 0, 0, 16, 16, menuX + L[R_WO_RIGHT].x1, menuY);
    }

    // Kartenbild (seg24:0eeb): Meereskachel 48 x 38, dann je 2 x 2-Block die Farbe der Zelle
    // Zelle (i, j) -> Bildpunkt im Original: x = ((i - j) + 0xFA) * 2 - Ausschnitt x (+0x1B0, seg24:0422), y = i + j -
    // Ausschnitt y (+0x1B2, seg24:0443). seg24:1684 zeichnet damit nach jeder Aenderung den Bereich (i1,j1)..(i2,j2) neu
    // (seg24:173e); der Port zeichnet das Kartenbild jedes Bild ganz und rechnet umgekehrt vom Bildpunkt zur Zelle.
    const int mx0 = ox + L[R_MAP].x1, my0 = oy + L[R_MAP].y1, mx1 = mx0 + mw - 1, my1 = my0 + mh - 1;
    for (int ty = 0; ty < mh; ty += 0x26)
        for (int tx = 0; tx < mw; tx += 0x30)
            Blit(fb, d.colors, 0, 0, 0x30, 0x26, mx0 + tx, my0 + ty, mx0, my0, mx1, my1);
    for (int x = -2; x <= mw + 2; x += 2)
        for (int y = -1; y <= mh + 1; y += 2) {
            // Bildpunkt -> Zelle und Teilpunkt (seg24:038d, aus seg24:0eeb)
            const int wx = x + u.scrollX, wy = y + u.scrollY, half = wx / 2;
            const int j = (wy - half + 0x4e2) / 2 - 500, subY = (wy - half + 0xfa) % 2;
            const int i = (wy + half + 0x2ee) / 2 - 500, subX = wx % 2;
            if (i < 0 || i > 250 || j < 0 || j > 250) continue;
            const size_t at = (size_t)i * MAPN + (size_t)j;
            if (c.map.ground[at] == 2) continue;
            const Cell z{ c, i, j, at };
            int cx, cy; ColorOf(z, u.view, u.shade, cx, cy);
            Blit(fb, d.colors, cx, cy, 2, 2, mx0 + x - subX - 2, my0 + y - subY, mx0, my0, mx1, my1);
        }
    // Rahmen der Hauptansicht (seg24:1349)
    const int* f = kFrame[rot & 3];
    const int fx = mx0 + viewX - u.scrollX - f[6], fy = my0 + viewY - u.scrollY - f[7];
    int dw, dh; FrameGrow(fb.w, fb.h, dw, dh);
    if (dw == 0 && dh == 0) { BlitMasked(fb, d.frame, f[2], f[3], f[4], f[5], f[0], f[1], fx, fy, mx0, my0, mx1, my1); return; }
    // breit (Port-Zugabe, FrameGrow): Rechteck (im Bild bei ax/ay, 40 x 25, 1 Pixel weiss) gewachsen, die Blickmarke des
    // Bildes (15 Pixel an der Seite, je Richtung unten/links/oben/rechts) mittig an dieselbe Seite
    static const int kRect[4][2] = { { 0, 0 }, { 15, 0 }, { 0, 15 }, { 0, 0 } };
    static const int kMark[4][4] = { { 0, 25, 40, 15 }, { 0, 0, 15, 25 }, { 0, 0, 40, 15 }, { 40, 0, 15, 25 } };   // x, y, w, h
    const int r = rot & 3, ax = kRect[r][0], ay = kRect[r][1];
    const int rx = fx + ax, ry = fy + ay, rw = 40 + dw, rh = 25 + dh;
    const int* k = kMark[r];
    const int kx = r == 1 ? rx - 15 : r == 3 ? rx + rw : rx + dw / 2;
    const int ky = r == 0 ? ry + rh : r == 2 ? ry - 15 : ry + dh / 2;
    BlitMasked(fb, d.frame, f[2] + k[0], f[3] + k[1], f[4] + k[0], f[5] + k[1], k[2], k[3], kx, ky, mx0, my0, mx1, my1);
    const uint32_t white = d.frame.pal[d.frame.idx[(size_t)(f[5] + ay) * d.frame.w + f[4] + ax]];
    auto put = [&](int x, int y) {
        if (x >= mx0 && x <= mx1 && y >= my0 && y <= my1 && x >= 0 && y >= 0 && x < fb.w && y < fb.h) fb.px[(size_t)y * fb.w + x] = white;
    };
    for (int x = rx; x < rx + rw; x++) { put(x, ry); put(x, ry + rh - 1); }
    for (int y = ry; y < ry + rh; y++) { put(rx, y); put(rx + rw - 1, y); }
}

}
