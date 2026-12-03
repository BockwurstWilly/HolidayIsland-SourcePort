#include "laden.h"
#include "dateimenue.h"
#include "../data/files.h"
#include "../data/housedata.h"
#include <algorithm>

namespace ui {

namespace {

enum { WIN_W = 0x92, WIN_H = 0xd2 };                            // seg8:3b46: 146 x 210
enum { L_X = 0x18, L_Y = 0x2e, L_W = 0x60, L_H = 0x6c, L_ROW = 15, L_ROWS = L_H / L_ROW };
enum { A_X = 0x39, A_UP_Y = 0x19, A_DOWN_Y = 0x9f, A_W = 0x1c, A_H = 0x11 };
enum { B_X = 0x22, B_Y = 0xba, B_W = 0x4e, B_H = 0x11 };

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
bool In(int x, int y, int bx, int by, int w, int h) { return x >= bx && y >= by && x <= bx + w && y <= by + h; }   // seg25:006b
bool CanUp(const Laden& l) { return l.first > 1; }                                           // seg25:03cc
bool CanDown(const Laden& l) { return (int)l.files.size() - L_ROWS >= l.first; }             // seg25:03e7

void Load(Laden& l, LadenEvents& ev) {                          // seg8:3836 -> seg8:3a95 (Name + ".map" nach DS:1322, Startform zu, Startzustand 0x3E8, +0x190 = 1)
    if (l.sel <= 0 || l.sel > (int)l.files.size()) return;     // seg25:0409: Auswahl gueltig
    ev.load = data::SaveGamePath(l.files[(size_t)l.sel - 1]);
    l.visible = false;
}

}

LadenData LoadLadenData() {
    LadenData d;
    d.back = data::LoadBmp("DATWIN2A.BMP");
    d.close = data::LoadBmp("CLOSE.BMP"); d.closePressed = data::LoadBmp("CLOSEPRE.BMP");
    d.button = data::LoadBmp("DATB1.BMP"); d.buttonPressed = data::LoadBmp("DATB1PR.BMP");
    d.list = data::LoadBmp("DATLISTE.BMP");
    d.up = data::LoadBmp("DATUP.BMP"); d.upPressed = data::LoadBmp("DATUPPR.BMP");
    d.down = data::LoadBmp("DATDOW.BMP"); d.downPressed = data::LoadBmp("DATDOWPR.BMP");
    const std::vector<std::string> s = data::ReadTextLines(data::OtherTextsPath());
    if (s.size() > 3 + 2 * 7) d.load = s[3 + 2 * 7];
    return d;
}

void OpenLaden(Laden& l, int screenW, int screenH) {
    l.visible = true;
    l.left = (screenW - WIN_W) / 2;                             // (DS:54FC - Breite) / 2
    l.top = screenH - WIN_H;                                    // DS:54FE - Hoehe: unten am Bildrand
    l.pressed = 0;
    // seg8:3a13; Liste wie im Dateimenue: seg8:3983 liest MAPS\*.map (alte Kette frei seg8:385b, Name anhaengen
    // seg8:389d), seg8:390d holt den n-ten Namen (Kette DS:6ED4)
    l.files = ListSaveGames();
    l.sel = 0; l.first = 1;
}

LadenEvents UpdateLaden(Laden& l, int mx, int my, bool pressed, bool released, bool doubleClick, int key) {
    LadenEvents ev;
    if (!l.visible) return ev;
    const int x = mx - l.left, y = my - l.top;
    ev.mouseOver = (x >= 0 && y >= 0 && x < WIN_W && y < WIN_H) || l.pressed != 0;
    const int n = (int)l.files.size();
    if (key == 27) { l.visible = false; ev.closed = true; return ev; }
    if (key == 13) { Load(l, ev); return ev; }
    if (pressed) {                                              // seg8:3e24
        if (In(x, y, L_X, L_Y, L_W, L_H)) {                     // seg25:0431 (Rueckruf seg8:36a2)
            const int row = (y - L_Y) / L_ROW + l.first;
            if (doubleClick) { if (row == l.sel) { Load(l, ev); return ev; } }
            else l.sel = row > n ? 0 : row;
        }
        if (In(x, y, 0, 0, 16, 16)) l.pressed = 1;
        else if (In(x, y, B_X, B_Y, B_W, B_H)) l.pressed = 2;
        else if (CanDown(l) && In(x, y, A_X, A_DOWN_Y, A_W, A_H)) l.pressed = 4;
        else if (CanUp(l) && In(x, y, A_X, A_UP_Y, A_W, A_H)) l.pressed = 3;
    }
    if (released && l.pressed) {                                // seg8:3ef5; Knoepfe seg25:0998 (loesen, neu zeichnen, bei Treffer VMT+8)
        const int k = l.pressed;
        l.pressed = 0;
        if (k == 1 && In(x, y, 0, 0, 16, 16)) { l.visible = false; ev.closed = true; return ev; }   // seg8:3817, schliesst und gibt frei (seg8:3dfa)
        if (k == 2 && In(x, y, B_X, B_Y, B_W, B_H)) Load(l, ev);
        if (k == 3 && In(x, y, A_X, A_UP_Y, A_W, A_H) && CanUp(l)) l.first--;          // seg8:36d5
        if (k == 4 && In(x, y, A_X, A_DOWN_Y, A_W, A_H) && CanDown(l)) l.first++;      // seg8:3776
    }
    return ev;
}

void DrawLaden(render::Framebuffer& fb, const Laden& l, const LadenData& d, const Font& font) {
    if (!l.visible) return;
    const int ox = l.left, oy = l.top;
    Blit(fb, d.back, 0, 0, WIN_W, WIN_H, ox, oy);
    Blit(fb, l.pressed == 1 ? d.closePressed : d.close, 0, 0, 16, 16, ox, oy);
    Blit(fb, d.list, 0, 0, L_W, L_H, ox + L_X, oy + L_Y);      // seg3:1838
    const int last = std::min((int)l.files.size(), l.first + L_ROWS - 1);
    for (int r = l.first; r <= last; r++)
        DrawTextBox(fb, font, ox + L_X, oy + L_Y + (r - l.first) * L_ROW, L_W, 1, FitText(font, l.files[(size_t)r - 1], L_W),
                    r == l.sel ? FONT_WHITE : FONT_BLACK);
    if (CanUp(l)) Blit(fb, l.pressed == 3 ? d.upPressed : d.up, 0, 0, A_W, A_H, ox + A_X, oy + A_UP_Y);
    if (CanDown(l)) Blit(fb, l.pressed == 4 ? d.downPressed : d.down, 0, 0, A_W, A_H, ox + A_X, oy + A_DOWN_Y);
    const bool p = l.pressed == 2;                              // seg3:1432: Knopfbild (seg25:08cb: gedrueckt +0x10, sonst +0xC), Text mittig
    Blit(fb, p ? d.buttonPressed : d.button, 0, 0, B_W, B_H, ox + B_X, oy + B_Y);
    DrawTextBox(fb, font, ox + B_X + (p ? 1 : 0), oy + B_Y + (B_H - 14) / 2 + (p ? 1 : 0), B_W, 1, d.load, FONT_BLACK);
}

}
