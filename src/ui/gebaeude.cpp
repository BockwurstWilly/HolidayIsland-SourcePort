#include "gebaeude.h"
#include "../data/files.h"
#include "../game/actions.h"
#include "../game/sim.h"
#include <algorithm>
#include <cstdint>

namespace ui {

namespace {

enum { WIN = 0x140, ROWS = 12, ROW_H = 16, LIST_Y = 0x30 };
enum { LIST_LODGING = 1, LIST_BUSINESS = 2 };
// Bausteine (seg17:145f): Rollbalken x 299, y 49, 16 x 197; Knoepfe 80 x 20 bei (8,261) und (96,261);
// Pfeile 16 x 16 bei (182,265) und (267,265); Schliessfeld (0,0)
enum { SB_X = 299, SB_Y = 49, SB_W = 16, SB_H = 197 };
struct Btn { int x, y, w, h; };
const Btn kBtn[5] = { { 0, 0, 16, 16 }, { 8, 261, 80, 20 }, { 96, 261, 80, 20 }, { 182, 265, 16, 16 }, { 267, 265, 16, 16 } };
// Listenregler (seg25:09eb bei seg17:1962): Minimum 0, Maximum Zahl der Eintraege - 12 (seg17:04c2), Wert = erste Zeile
Regler& SyncList(Gebaeude& g, int maxScroll) {
    Regler& r = g.list;
    r.x = SB_X; r.y = SB_Y; r.w = SB_W; r.h = SB_H; r.lo = 0; r.hi = maxScroll; r.v = std::min(g.scroll, maxScroll);
    return r;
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
int S16(const save::Bytes& b, size_t o) { return o + 1 < b.size() ? (int16_t)(b[o] | b[o + 1] << 8) : 0; }
int32_t S32(const save::Bytes& b, size_t o) {
    return o + 3 < b.size() ? (int32_t)(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24) : 0;
}
bool In(int px, int py, const Btn& b) { return px >= b.x && py >= b.y && px < b.x + b.w && py < b.y + b.h; }

// seg17:02d9: Eintraege der Liste 1 (Bauart 0/1) bzw. 2, Besitzer der Ankerzelle 1, Bauart gleich, hoechstens 500
std::vector<save::Bytes*> Entries(const GebaeudeContext& c, int kind) {
    std::vector<save::Bytes*> out;
    std::vector<save::Bytes>& list = c.map.game.lists[(kind == 0 || kind == 1) ? LIST_LODGING : LIST_BUSINESS];
    for (save::Bytes& e : list) {
        if (out.size() >= 0x1f5 || e.empty() || e[0] >= c.houses.info.size()) continue;
        const int x = S16(e, 3), y = S16(e, 5);
        if (!save::MapFile::InMap(x, y) || c.map.owner[x * save::MAPN + y] != 1) continue;
        if (c.houses.info[e[0]][5] != kind) continue;
        out.push_back(&e);
    }
    return out;
}
bool Lodging(int kind) { return kind == 0 || kind == 1; }
int Capacity(const GebaeudeContext& c, const save::Bytes& e) { return (int16_t)c.houses.info[e[0]][3]; }

}

GebaeudeData LoadGebaeude(const Hud& hud) {
    GebaeudeData d;
    d.back = data::LoadBmp("MENU.BMP");
    d.scrollUp = data::LoadBmp("MENUSCU.BMP"); d.scrollUpPressed = data::LoadBmp("MENUSCUP.BMP");
    d.scrollDown = data::LoadBmp("MENUSCD.BMP"); d.scrollDownPressed = data::LoadBmp("MENUSCDP.BMP");
    d.left = data::LoadBmp("IBBLNK.BMP"); d.leftPressed = data::LoadBmp("IBBLNKPR.BMP");
    d.right = data::LoadBmp("IBBRTS.BMP"); d.rightPressed = data::LoadBmp("IBBRTSPR.BMP");
    d.thumb = data::LoadBmp("MENUSCLI.BMP"); d.track = data::LoadBmp("MENUSCRL.BMP");
    d.button = data::LoadBmp("MENUBU.BMP"); d.buttonPressed = data::LoadBmp("MENUBUPR.BMP");
    d.load = data::LoadBmp("MENUAUS.BMP");
    d.close = data::LoadBmp("CLOSE.BMP"); d.closePressed = data::LoadBmp("CLOSEPRE.BMP");
    d.tabs = hud.buttons; d.tabsPressed = hud.buttonsPressed;                 // DS:600A / DS:6006
    std::vector<std::string> t = data::ReadTextLines("TEXTE\\UMENU.TXT");
    for (size_t k = 0; k < 11; k++) d.texts[k] = k < t.size() ? t[k] : std::string();
    std::vector<std::string> ib = data::ReadTextLines("TEXTE\\INFOBOX.TXT");   // Zeilen 72..81 (siehe infobox.cpp)
    for (size_t k = 0; k < 10; k++) d.priceLabels[k] = 71 + k < ib.size() ? ib[71 + k] : std::string();
    return d;
}

void OpenGebaeude(Gebaeude& g, int screenW, int screenH) {
    g.visible = true;
    g.left = (screenW - WIN) / 2; g.top = (screenH - WIN) / 2;   // seg17:0ea8
    g.scroll = 0; g.pressed = -1;
}

// seg17:0e92 (Form.Close seg31:56ce); seg17:02bc schliesst ueber DS:6FB4 und gibt die Puffer frei (seg17:1b24)
void CloseGebaeude(Gebaeude& g) { g.visible = false; g.pressed = -1; }

GebaeudeEvents UpdateGebaeude(Gebaeude& g, const GebaeudeContext& c, int mx, int my, bool pressed, bool released, int key, int vk,
                              bool leftDown, int screenW, int screenH) {
    GebaeudeEvents ev;
    if (!g.visible) return ev;
    const int x = mx - g.left, y = my - g.top;
    ev.mouseOver = x >= 0 && y >= 0 && x < WIN && y < WIN;
    if (key == 27 || vk == 0x20) { CloseGebaeude(g); ev.closed = true; return ev; }   // FormKeyDown seg17:202b: Esc/Leertaste
    const std::vector<save::Bytes*> list = Entries(c, g.kind);
    const int maxScroll = std::max((int)list.size() - ROWS, 0);
    int keyButton = -1;
    // FormKeyDown seg17:202b: R Renovieren (+0x1BC), Enter Springe hin (+0x2D2), +/- Miete (+0x4FE/+0x3E8), <-/-> Reiter,
    // Pfeil hoch/runter Auswahl (Liste +0x73A)
    if (key == 13 || vk == 0x0d) keyButton = 2;
    if (vk == 'R') keyButton = 1;
    if (vk == 0xbb || vk == 0x6b) keyButton = 4;
    if (vk == 0xbd || vk == 0x6d) keyButton = 3;
    if (vk == 0x25 || vk == 0x27) {
        int k = g.kind + (vk == 0x25 ? -1 : 1);
        if (k == 7) k = vk == 0x25 ? 6 : 8;
        if (k >= 0 && k <= 11) { g.kind = k; g.scroll = 0; g.selected = -1; }
    }
    if ((vk == 0x26 || vk == 0x28) && !list.empty()) {
        g.selected = std::max(0, std::min((int)list.size() - 1, g.selected + (vk == 0x26 ? -1 : 1)));
        if (g.selected < g.scroll) g.scroll = g.selected;
        if (g.selected >= g.scroll + ROWS) g.scroll = std::min(maxScroll, g.selected - ROWS + 1);
    }
    // bildMouseDown seg17:1c3b: Druck auf die Titelzeile rechts vom Schliessfeld zieht das Fenster (+0x72A = 1, Hoehe 16);
    // bildMouseMove seg17:1e54 verschiebt (begrenzt auf DS:54FC/54FE), bildMouseUp seg17:1f18 gibt die Hoehe zurueck
    if (pressed && ev.mouseOver && x >= 0x10 && y >= 0 && y < 0x10) { g.dragging = true; g.grabX = x; g.grabY = y; }
    if (leftDown && g.dragging && screenW > 0) {
        g.left = std::max(0, std::min(screenW - WIN, mx - g.grabX));
        g.top = std::max(0, std::min(screenH - 0x10, my - g.grabY));
    }
    if (released || !leftDown) g.dragging = false;
    if (g.dragging) { ev.mouseOver = true; return ev; }
    if (pressed && ev.mouseOver) {                                 // seg17:1c3b
        if (x > 7 && x < 0x11c && y > 0x11e && y < 0x139) {       // Reiter
            int k = (x - 8) / 25; if (k > 6) k++;
            g.kind = k; g.scroll = 0;
        }
        if (x > 7 && x < 0x12d && y > 0x2f && y < 0xf1) g.selected = (y - 0x30) / ROW_H + g.scroll;
        for (int b = 0; b < 5; b++) if (In(x, y, kBtn[b])) g.pressed = b;
        Regler& r = SyncList(g, maxScroll);                        // seg17:1d03: seg25:0fe3
        if (ReglerDown(r, x, y)) g.scroll = r.v;
    }
    {
        Regler& r = SyncList(g, maxScroll);                        // bildMouseMove seg17:1e70 / bildMouseUp seg17:1f2e
        if (ReglerMove(r, x, y)) g.scroll = r.v;
        if (released && ReglerUp(r, x, y)) g.scroll = r.v;
    }
    if ((released && g.pressed >= 0) || keyButton >= 0) {
        const int b = keyButton >= 0 ? keyButton : g.pressed;
        if (keyButton < 0) { g.pressed = -1; if (!In(x, y, kBtn[b])) return ev; }
        const bool sel = g.selected >= 0 && g.selected < (int)list.size();
        const int ax = sel ? S16(*list[(size_t)g.selected], 3) : 0, ay = sel ? S16(*list[(size_t)g.selected], 5) : 0;
        switch (b) {
        case 0: CloseGebaeude(g); ev.closed = true; break;
        case 1: if (sel) ev.message = game::Renovate(c.map, c.gd, c.houses, 1, ax, ay).message; break;   // seg17:014c
        case 2: if (sel) { ev.jump = true; ev.jumpI = ax; ev.jumpJ = ay; } break;                        // seg17:017f
        case 3: if (sel) game::ChangePrice(c.map, c.gd, c.houses, ax, ay, -1); break;                     // seg17:01b2
        case 4: if (sel) game::ChangePrice(c.map, c.gd, c.houses, ax, ay, +1); break;                     // seg17:0235
        default: break;
        }
    }
    return ev;
}

void DrawGebaeude(render::Framebuffer& fb, const Gebaeude& g, const GebaeudeContext& c) {
    if (!g.visible) return;
    const GebaeudeData& d = c.data;
    const int ox = g.left, oy = g.top;
    const data::HouseTables& h = c.houses;
    Blit(fb, d.back, 0, 0, WIN, g.dragging ? 0x10 : WIN, ox, oy);
    Blit(fb, g.pressed == 0 ? d.closePressed : d.close, 0, 0, 16, 16, ox, oy);
    // Kopf (seg17:0ea8)
    const std::string dm = h.otherTexts.size() > 5 ? h.otherTexts[5] : std::string();
    DrawTextBox(fb, c.font, ox + 0x10, oy + 1, WIN, 1, d.texts[0], FONT_YELLOW);
    if (g.dragging) return;                                      // beim Ziehen nur die Titelzeile (seg17:1e36)
    DrawTextBox(fb, c.font, ox + 8, oy + 0x20, 100, 0, d.texts[1], FONT_BLACK);
    DrawTextBox(fb, c.font, ox + 0x50, oy + 0x20, 0x46, 0, d.texts[2] + "_%", FONT_BLACK);
    DrawTextBox(fb, c.font, ox + 0xaa, oy + 0x20, 0x3c, 0, d.texts[3] + "_%", FONT_BLACK);
    DrawTextBox(fb, c.font, ox + 0xcd, oy + 0x20, 100, 2, d.texts[4] + "_" + dm, FONT_BLACK);
    // Reiter (seg17:0bfb): Werkzeugknoepfe 9..20 ohne Strasse, der gewaehlte gedrueckt
    for (int i = 0; i < 11; i++) {
        const int k = i < 7 ? i : i + 1, sx = k * 25 + 0x108;
        Blit(fb, k == g.kind ? d.tabsPressed : d.tabs, sx, 0, 25, 25, ox + 8 + i * 25, oy + 0x11e);
    }
    const bool lodging = Lodging(g.kind);
    std::string priceLabel = d.texts[6] + "_" + d.texts[7];      // Miete DM/W
    if (!lodging) {                                               // seg7:0465(Bauart): Preisbeschriftung (nicht gelesen)
        static const uint8_t byKind[11] = { 2, 0, 0, 1, 3, 4, 5, 10, 2, 6, 6 };
        const int col = g.kind >= 0 && g.kind <= 10 ? byKind[g.kind] : 10;
        priceLabel = (col < 10 ? d.priceLabels[col] : std::string()) + "_" + dm;
    }
    DrawTextBox(fb, c.font, ox + 0xb4, oy + 0xf9, 0x67, 1, priceLabel, FONT_BLACK);
    // Liste (seg17:02d9)
    const std::vector<save::Bytes*> list = Entries(c, g.kind);
    for (int r = 0; r < ROWS; r++) {
        const int n = r + g.scroll;
        if (n >= (int)list.size()) break;
        const save::Bytes& e = *list[(size_t)n];
        const FontColor col = n == g.selected ? FONT_BLUE : FONT_BLACK;    // DS:337C: 9 bzw. 7
        const int y = LIST_Y + r * ROW_H, cap = std::max(1, Capacity(c, e));
        DrawTextBox(fb, c.font, ox + 8, oy + y, 100, 0, e[0] < h.shortNames.size() ? h.shortNames[e[0]] : std::string(), col);
        const int pct = lodging ? S16(e, 0x10) * 100 / cap : (e.size() > 0x15 ? e[0x15] : 0);
        const int cond = (e.size() > 7 ? e[7] : 0) * 100 / 127;
        auto box = [&](int v, int x) {
            const int idx = std::max(0, std::min(9, 9 - (v - 1) / 10));
            Blit(fb, d.load, idx * 32, 0, 32, 16, ox + x, oy + y - 1);
            DrawTextBox(fb, c.font, ox + x, oy + y, 32, 1, std::to_string(v), col);
        };
        box(pct, 0x6c);
        box(cond, 0xb4);
        const int32_t income = lodging ? S16(e, 0x10) * S32(e, 0x12) : (int32_t)((e.size() > 0x15 ? e[0x15] : 0) * S32(e, 0x16) / 100);
        const int32_t upkeep = e[0] < h.prices.size() ? (int32_t)h.prices[e[0]].upkeep : 0;
        DrawTextBox(fb, c.font, ox + 0xbe, oy + y, 100, 2, data::FormatPrice(h, income - upkeep), col);
    }
    // Wert der gewaehlten Zeile (Miete je Woche bzw. Tagespreis); Feld aus MENU.BMP (200,67) nach (200,265), seg17:02d9
    Blit(fb, d.back, 200, 0x43, 0x43, 0x10, ox + 200, oy + 0x109);
    if (g.selected >= 0 && g.selected < (int)list.size()) {
        const save::Bytes& e = *list[(size_t)g.selected];
        std::string v;
        if (lodging) v = data::FormatPrice(h, S32(e, 0x12) / 4);
        else {
            const long cents = (long)S32(e, 0x16) * 100 / 30 / std::max(1, Capacity(c, e)) * h.currencyFactor;
            std::string s = std::to_string(cents);
            while (s.size() < 3) s.insert(0, 1, '0');
            s.insert(s.size() - 2, 1, h.thousandsSep == '.' ? ',' : '.');
            v = s;
        }
        DrawTextBox(fb, c.font, ox + 200, oy + 265, 0x43, 1, v, FONT_BLACK);
    }
    // Knoepfe und Rollbalken
    auto btn = [&](int b, const data::Atlas& n, const data::Atlas& p) { Blit(fb, g.pressed == b ? p : n, 0, 0, kBtn[b].w, kBtn[b].h, ox + kBtn[b].x, oy + kBtn[b].y); };
    btn(1, d.button, d.buttonPressed); btn(2, d.button, d.buttonPressed);
    for (int b = 1; b <= 2; b++) {
        const int o = g.pressed == b ? 1 : 0;
        DrawTextBox(fb, c.font, ox + kBtn[b].x + o, oy + kBtn[b].y + 3 + o, kBtn[b].w, 1, d.texts[(size_t)b + 8], FONT_BLACK);
    }
    btn(3, d.left, d.leftPressed); btn(4, d.right, d.rightPressed);
    Regler r = g.list;                                             // seg25:0aec
    r.x = SB_X; r.y = SB_Y; r.w = SB_W; r.h = SB_H; r.lo = 0; r.hi = std::max((int)list.size() - ROWS, 0); r.v = std::min(g.scroll, r.hi);
    DrawRegler(fb, r, ox, oy, d.scrollUp, d.scrollUpPressed, d.scrollDown, d.scrollDownPressed, d.thumb, d.track);

}

}
