#include "regler.h"
#include <algorithm>

namespace ui {

namespace {

// Lage entlang des Reglers und Groesse der Pfeile: waagerecht x / Hoehe, senkrecht y / Breite
int Along(const Regler& r, int px, int py) { return r.Horizontal() ? px - r.x : py - r.y; }
int Arrow(const Regler& r) { return r.Horizontal() ? r.h : r.w; }
int Length(const Regler& r) { return r.Horizontal() ? r.w : r.h; }
int Span(const Regler& r) { return Length(r) - 3 * Arrow(r); }

void Blit(render::Framebuffer& fb, const data::Atlas& a, int w, int h, int dx, int dy) {
    for (int y = 0; y < h; y++) {
        const int ty = dy + y;
        if (ty < 0 || ty >= fb.h || y >= a.h) continue;
        for (int x = 0; x < w; x++) {
            const int tx = dx + x;
            if (tx < 0 || tx >= fb.w || x >= a.w) continue;
            fb.px[(size_t)ty * fb.w + tx] = a.pal[a.idx[(size_t)y * a.w + x]];
        }
    }
}

}

bool ReglerHit(const Regler& r, int px, int py) {
    return px >= r.x && py >= r.y && px <= r.x + r.w && py <= r.y + r.h;
}

int ReglerThumb(const Regler& r) {
    if (r.hi == r.lo) return 0;
    return (int)((long)(r.v - r.lo) * Span(r) / (r.hi - r.lo));
}

bool ReglerDown(Regler& r, int px, int py) {
    if (!ReglerHit(r, px, py) || r.hi == r.lo) return false;
    const int rel = Along(r, px, py), a = Arrow(r), t = ReglerThumb(r);
    int part;
    if (rel <= a) part = 0;
    else if (rel <= a + t) part = 1;
    else if (rel <= 2 * a + t) part = 2;
    else if (rel <= Length(r) - a) part = 3;
    else part = 4;
    // seg25:0e21
    r.part = part;
    bool changed = false;
    if (part == 0 || part == 4) changed = true;                          // Pfeil gedrueckt zeigen (VMT+0x1C)
    else if (part == 1) { r.v = std::max(r.lo, r.v - r.page); r.part = 5; changed = true; }
    else if (part == 3) { r.v = std::min(r.hi, r.v + r.page); r.part = 5; changed = true; }
    r.grab = rel - (t + a);                                              // seg25:11d0 / 1372
    return changed;
}

bool ReglerMove(Regler& r, int px, int py) {
    if (r.part != 2 || !ReglerHit(r, px, py) || r.hi == r.lo) return false;
    const int span = Span(r);
    const int rel = std::max(0, std::min(span, Along(r, px, py) - r.grab - Arrow(r)));
    const int old = r.v;
    r.v = r.lo + (int)(((long)rel * (r.hi - r.lo) + span / 2) / span);
    return r.v != old;
}

bool ReglerUp(Regler& r, int px, int py) {
    if (!ReglerHit(r, px, py) || r.hi == r.lo) return false;
    const int rel = Along(r, px, py), a = Arrow(r), t = ReglerThumb(r);
    int part;
    if (rel <= a) part = 0;
    else if (rel <= a + t) part = 1;
    else if (rel <= 2 * a + t) part = 2;
    else if (rel <= Length(r) - a) part = 3;
    else part = 4;
    // seg25:0f10: nur ueber dem gedrueckten Teil; Pfeile schalten um den kleinen Schritt
    bool changed = false;
    if (part == r.part) {
        if (part == 0) { r.v = std::max(r.lo, r.v - r.small); changed = true; }
        if (part == 4) { r.v = std::min(r.hi, r.v + r.small); changed = true; }
    }
    r.part = 5;                                                          // seg25:0fd7
    return changed;
}

void DrawRegler(render::Framebuffer& fb, const Regler& r, int ox, int oy, const data::Atlas& dec, const data::Atlas& decPressed,
                const data::Atlas& inc, const data::Atlas& incPressed, const data::Atlas& thumb, const data::Atlas& panel) {
    const int x = ox + r.x, y = oy + r.y, a = Arrow(r);
    const int pos = a + ReglerThumb(r);
    if (r.Horizontal()) {
        Blit(fb, panel, r.w - 2 * a, a, x + a, y);
        Blit(fb, r.part == 0 ? decPressed : dec, a, a, x, y);
        Blit(fb, r.part == 4 ? incPressed : inc, a, a, x + r.w - a, y);
        if (r.hi != r.lo) Blit(fb, thumb, a, a, x + pos, y);
    } else {
        Blit(fb, panel, a, r.h - 2 * a, x, y + a);
        Blit(fb, r.part == 0 ? decPressed : dec, a, a, x, y);
        Blit(fb, r.part == 4 ? incPressed : inc, a, a, x, y + r.h - a);
        if (r.hi != r.lo) Blit(fb, thumb, a, a, x, y + pos);
    }
}

}
