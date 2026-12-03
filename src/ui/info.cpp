#include "info.h"
#include "../data/files.h"

namespace ui {

namespace {

enum { WIN_W = 0x280, WIN_H = 0x1e0 };                          // seg7:3c41: 640 x 480

void Blit(render::Framebuffer& fb, const data::Atlas& a, int w, int h, int dx, int dy) {
    for (int y = 0; y < h && y < a.h; y++) {
        const int ty = dy + y;
        if (ty < 0 || ty >= fb.h) continue;
        for (int x = 0; x < w && x < a.w; x++) {
            const int tx = dx + x;
            if (tx < 0 || tx >= fb.w) continue;
            fb.px[(size_t)ty * fb.w + tx] = a.pal[a.idx[(size_t)y * a.w + x]];
        }
    }
}
bool InClose(int x, int y) { return x >= 0 && y >= 0 && x <= 16 && y <= 16; }   // seg25:006b, 16 x 16 bei (0,0)

}

InfoData LoadInfoData() {
    InfoData d;
    // 1997 EXE seg8:3925 (old seg7:3c42): UPGRADE\CREDITS.BMP instead of GRAFIK\CREDITS.BMP
    d.back = data::Extended() ? data::LoadBmpFile("UPGRADE\\CREDITS.BMP") : data::LoadBmp("CREDITS.BMP");
    d.close = data::LoadBmp("CLOSE.BMP"); d.closePressed = data::LoadBmp("CLOSEPRE.BMP");
    return d;
}

void OpenCredits(Credits& c, int screenW, int screenH) {
    c.visible = true;
    c.left = (screenW - WIN_W) / 2; c.top = (screenH - WIN_H) / 2;   // seg7:3e0c: (DS:54FC - 640) / 2
    c.pressed = false;
}

CreditsEvents UpdateCredits(Credits& c, int mx, int my, bool pressed, bool released, int key) {
    CreditsEvents ev;
    if (!c.visible) return ev;
    (void)key;                                                   // das Formular hat keine Tastenbehandlung
    const int x = mx - c.left, y = my - c.top;
    ev.mouseOver = true;                                         // Vollbild, alles darunter gesperrt
    if (pressed && InClose(x, y)) c.pressed = true;              // seg7:3ec4
    if (released && c.pressed) {                                 // seg7:3f22 -> 3e6f: verbergen, Optionen frei
        c.pressed = false;
        if (InClose(x, y)) { c.visible = false; ev.closed = true; }
    }
    return ev;
}

void DrawCredits(render::Framebuffer& fb, const Credits& c, const InfoData& d) {
    if (!c.visible) return;
    Blit(fb, d.back, WIN_W, WIN_H, c.left, c.top);
    Blit(fb, c.pressed ? d.closePressed : d.close, 16, 16, c.left, c.top);
}

}
