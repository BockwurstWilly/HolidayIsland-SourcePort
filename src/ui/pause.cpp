#include "pause.h"

namespace ui {

namespace { enum { WIN_W = 0x15e, WIN_H = 0xd2 }; }   // seg9:3a60: ClientHeight 210, ClientWidth 350

PauseData LoadPause() { PauseData d; d.picture = data::LoadBmp("PAUSE1.BMP"); return d; }   // seg9:3b1b

void OpenPause(Pause& p, int screenW, int screenH) {
    p.visible = true;
    p.left = screenW / 2 - 0xaf; p.top = screenH / 2 - 0x69;    // seg9:3a7a
}

bool UpdatePause(Pause& p, int mx, int my, bool pressed, int vk) {
    if (!p.visible) return false;
    const bool inside = mx >= p.left && my >= p.top && mx < p.left + WIN_W && my < p.top + WIN_H;
    if ((pressed && inside) || vk) { p.visible = false; return true; }   // seg9:3bf4 / 3c05 -> seg9:3bac
    return false;
}

void DrawPause(render::Framebuffer& fb, const Pause& p, const PauseData& d) {
    if (!p.visible || d.picture.w <= 0 || d.picture.h <= 0) return;
    for (int y = 0; y < WIN_H; y++) {                            // seg9:3b70: StretchBlt auf die Bildgroesse
        const int ty = p.top + y; if (ty < 0 || ty >= fb.h) continue;
        const int sy = y * d.picture.h / WIN_H;
        for (int x = 0; x < WIN_W; x++) {
            const int tx = p.left + x; if (tx < 0 || tx >= fb.w) continue;
            const int sx = x * d.picture.w / WIN_W;
            fb.px[(size_t)ty * fb.w + tx] = d.picture.pal[d.picture.idx[(size_t)sy * d.picture.w + sx]];
        }
    }
}

}
