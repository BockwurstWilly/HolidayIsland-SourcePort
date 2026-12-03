#include "ende.h"
#include "../data/files.h"
#include "../data/housedata.h"
#include "../audio/audio.h"
#include <algorithm>

namespace ui {

namespace {

enum { WIN_W = 185, WIN_H = 85 };                               // seg5:3b5f: DS:18BE + 1, DS:18C0 + 1
struct Rect { int x1, y1, x2, y2; };
const Rect kRects[8] = { { 0, 0, 184, 84 }, { 0, 0, 15, 15 }, { 16, 0, 184, 15 }, { 8, 24, 176, 50 },
                         { 10, 61, 88, 76 }, { 10, 61, 87, 75 }, { 98, 61, 176, 76 }, { 98, 61, 175, 75 } };
enum { R_CLOSE = 1, R_TITLE = 2, R_LABEL = 3, R_CANCEL = 5, R_OK = 7 };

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
bool InRect(int k, int x, int y) { const Rect& r = kRects[k]; return x >= r.x1 && x <= r.x2 && y >= r.y1 && y <= r.y2; }   // seg5:347d (Rechtecke DS:18C0, seg7:1517)

}

EndeData LoadEndeData() {
    EndeData d;
    d.back = data::LoadBmp("EXITFORM.BMP");
    d.buttonPressed = data::LoadBmp("BILBUTPR.BMP");
    d.closePressed = data::LoadBmp("CLOSEPRE.BMP");
    const std::vector<std::string> s = data::ReadTextLines(data::OtherTextsPath());   // DS:734E, 256 Bytes je Text
    auto text = [&](size_t k) { const size_t i = 3 + 2 * k; return i < s.size() ? s[i] : std::string(); };
    d.title = text(1); d.label = text(2); d.ok = text(3); d.cancel = text(4);
    return d;
}

void OpenEnde(Ende& e, int screenW, int screenH) {
    e.visible = true;
    e.left = (screenW - (WIN_W - 1)) / 2;                          // (DS:54FC - DS:18BE) / 2
    e.top = (screenH - (WIN_H - 1)) / 2;
    e.pressed = 0;
}

EndeEvents UpdateEnde(Ende& e, int mx, int my, bool pressed, bool released, bool leftDown, int key, int vk,
                      int screenW, int screenH) {
    EndeEvents ev;
    if (!e.visible) return ev;
    const int x = mx - e.left, y = my - e.top;
    ev.mouseOver = InRect(0, x, y) || e.pressed != 0;
    if (key == 27 || vk == 0x20) { e.visible = false; ev.closed = true; return ev; }   // seg5:3d30
    if (key == 13) { e.visible = false; ev.quit = true; return ev; }
    if (pressed) {                                                 // seg5:37dd
        if (InRect(R_CLOSE, x, y)) { e.pressed = R_CLOSE; audio::Sound(audio::SND_BUTTON_HI); }     // seg5:381a
        else if (InRect(R_CANCEL, x, y)) { e.pressed = R_CANCEL; audio::Sound(audio::SND_BUTTON_HI); }   // seg5:3853
        else if (InRect(R_OK, x, y)) { e.pressed = R_OK; audio::Sound(audio::SND_BUTTON_HI); }           // seg5:388b
        else if (InRect(R_TITLE, x, y)) { e.pressed = R_TITLE; e.grabX = x; e.grabY = y; }
    }
    if (leftDown && e.pressed == R_TITLE) {                        // seg5:38d4
        e.left = std::max(0, std::min(screenW - WIN_W, mx - e.grabX));
        e.top = std::max(0, std::min(screenH - WIN_H, my - e.grabY));
    }
    if (released && e.pressed) {                                   // seg5:395f
        const int k = e.pressed;
        e.pressed = 0;
        if (k != R_TITLE) audio::Sound(audio::SND_BUTTON_LO);      // seg5:3990/39da/3a27
        if ((k == R_CLOSE || k == R_CANCEL) && InRect(k, x, y)) { e.visible = false; ev.closed = true; }
        if (k == R_OK && InRect(k, x, y)) { e.visible = false; ev.quit = true; }
    }
    return ev;
}

void DrawEnde(render::Framebuffer& fb, const Ende& e, const EndeData& d, const Font& font) {
    if (!e.visible) return;
    const int ox = e.left, oy = e.top;
    Blit(fb, d.back, 0, 0, WIN_W, WIN_H, ox, oy);
    if (e.pressed == R_CLOSE) Blit(fb, d.closePressed, 0, 0, 16, 16, ox, oy);
    const Rect& t = kRects[R_TITLE];                               // seg5:3aad: Titel gelb, Hinweis Farbe 7
    DrawTextBox(fb, font, ox + t.x1, oy + t.y1 + 1, t.x2 - t.x1, 1, d.title, FONT_YELLOW);
    const Rect& l = kRects[R_LABEL];
    DrawTextBox(fb, font, ox + l.x1, oy + l.y1, l.x2 - l.x1, 1, d.label, FONT_BLUE);
    struct B { int img; const std::string* text; };
    for (const B& b : { B{ 4, &d.cancel }, B{ 6, &d.ok } }) {
        const Rect& r = kRects[b.img];
        if (e.pressed == b.img + 1) {                              // seg5:36ce / 3588
            Blit(fb, d.buttonPressed, 0, 0, r.x2 - r.x1 + 1, r.y2 - r.y1 + 1, ox + r.x1, oy + r.y1);
            DrawTextBox(fb, font, ox + r.x1 + 3, oy + r.y1 + 2, r.x2 - r.x1, 1, *b.text, FONT_BLACK);
        } else {   // seg5:367c: Rechteck aus DS:6616 zurueck (seg5:34ca), Text seg5:3603
            DrawTextBox(fb, font, ox + r.x1 + 2, oy + r.y1 + 1, r.x2 - r.x1, 1, *b.text, FONT_BLACK);
        }
    }
}

}
