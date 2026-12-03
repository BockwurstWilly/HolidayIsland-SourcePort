#include "kompass.h"
#include "../audio/audio.h"
#include <algorithm>

namespace ui {

namespace {

enum { WIN_W = 0x3c, WIN_H = 0x4c, BTN = 0x14 };   // seg8:2e9c: Breite 60, Hoehe 76; Knoepfe 20 x 20
// Lage der Radioknoepfe je Richtung (seg8:2c04, Knopfkomponente: erst Top, dann Left)
const int kBtnX[4] = { 0x14, 0x03, 0x14, 0x25 }, kBtnY[4] = { 0x35, 0x24, 0x13, 0x24 };

void Blit(render::Framebuffer& fb, const data::Atlas& a, int w, int h, int dx, int dy, int clipH) {
    for (int y = 0; y < h && y < clipH; y++) {
        const int ty = dy + y;
        if (ty < 0 || ty >= fb.h || y >= a.h) continue;
        for (int x = 0; x < w; x++) {
            const int tx = dx + x;
            if (tx < 0 || tx >= fb.w || x >= a.w) continue;
            fb.px[(size_t)ty * fb.w + tx] = a.pal[a.idx[(size_t)y * a.w + x]];
        }
    }
}
bool In(int x, int y, int bx, int by, int w, int h) { return x >= bx && y >= by && x < bx + w && y < by + h; }

}

KompassData LoadKompass() {
    KompassData d;
    d.back = data::LoadBmp("KOMP.BMP");
    d.close = data::LoadBmp("CLOSE.BMP"); d.closePressed = data::LoadBmp("CLOSEPRE.BMP");
    static const char* names[4][2] = { { "KOMPSU.BMP", "KOMPSUPR.BMP" }, { "KOMPWE.BMP", "KOMPWEPR.BMP" },
                                       { "KOMPNO.BMP", "KOMPNOPR.BMP" }, { "KOMPOS.BMP", "KOMPOSPR.BMP" } };
    for (int r = 0; r < 4; r++) { d.button[r] = data::LoadBmp(names[r][0]); d.buttonPressed[r] = data::LoadBmp(names[r][1]); }
    return d;
}

void OpenKompass(Kompass& k, int screenW) {
    if (!k.placed) { k.left = screenW - WIN_W; k.top = 0; k.placed = true; }   // seg8:2edb
    k.visible = true; k.pressed = 0; k.dragging = false;
}

void CloseKompass(Kompass& k) { k.visible = false; k.pressed = 0; k.dragging = false; }

KompassEvents UpdateKompass(Kompass& k, int rot, int mx, int my, bool pressed, bool released, bool leftDown,
                            int screenW, int screenH) {
    KompassEvents ev;
    if (!k.visible) return ev;
    const int x = mx - k.left, y = my - k.top;
    const int h = k.dragging ? 0x10 : WIN_H;
    ev.mouseOver = In(x, y, 0, 0, WIN_W, h) || k.pressed || k.dragging;
    if (pressed && In(x, y, 0, 0, WIN_W, h)) {                     // seg8:3329
        bool hit = false;
        for (int r = 0; r < 4 && !hit; r++)
            if (In(x, y, kBtnX[r], kBtnY[r], BTN, BTN)) {
                hit = true;
                if (r != (rot & 3)) { audio::Sound(audio::SND_BUTTON_MI); ev.rotate = r; }   // seg25:0666, seg3:15d2
            }
        if (!hit && In(x, y, 0, 0, 16, 16)) { hit = true; k.pressed = 1; audio::Sound(audio::SND_BUTTON_HI); }
        if (!hit && y > 15 && y <= WIN_H && x >= 0 && x < 16) { k.dragging = true; k.grabX = x; k.grabY = y; }
    }
    if (leftDown && k.dragging) {                                  // seg8:346f
        k.left = std::max(0, std::min(screenW - WIN_W, mx - k.grabX));
        k.top = std::max(0, std::min(screenH - 0x10, my - k.grabY));
    }
    if (released) {                                                // seg8:34fc
        if (k.pressed == 1) {
            audio::Sound(audio::SND_BUTTON_LO);
            if (In(x, y, 0, 0, 16, 16)) { CloseKompass(k); ev.closed = true; }   // seg8:2b5b
        }
        k.pressed = 0; k.dragging = false;
    }
    return ev;
}

void DrawKompass(render::Framebuffer& fb, const Kompass& k, const KompassData& d, int rot) {
    if (!k.visible) return;
    const int clip = k.dragging ? 0x10 : WIN_H;
    Blit(fb, d.back, WIN_W, WIN_H, k.left, k.top, clip);
    Blit(fb, k.pressed == 1 ? d.closePressed : d.close, 16, 16, k.left, k.top, clip);
    for (int r = 0; r < 4; r++) {                                  // seg25:05d6: Quadrat Hoehe x Hoehe aus dem Bild
        const data::Atlas& a = r == (rot & 3) ? d.buttonPressed[r] : d.button[r];
        Blit(fb, a, BTN, BTN, k.left + kBtnX[r], k.top + kBtnY[r], clip - kBtnY[r]);
    }
}

}
