#include "sprite_draw.h"
#include "../game/ds_tables.inc"              // DS:00AC (Hoehe je Hangform), DS:37A2 (Nachbarzellen)
#include <algorithm>
#include <utility>
#include <vector>

namespace render {

using data::Atlas;
using data::GameData;
using data::Row;
using save::MAPN;

namespace {

enum { REC = 40, FIRST = 0x24, LAST_REC = 0x640, DS_SPRITES = 0x6fd6 };

int DsW(int a) {
    using namespace game::dsconst;
    if (a >= LO && a + 1 < HI) return (int16_t)(kBlob[a - LO] | kBlob[a - LO + 1] << 8);
    if (a >= LO2 && a + 1 < HI2) return (int16_t)(kBlob2[a - LO2] | kBlob2[a - LO2 + 1] << 8);
    return 0;
}

// DS:120C..121A: Fundament unter geneigten Gebaeuden in GFXHAUS1 (Hoehe, Breite, x, y, Maske x, Maske y, ytab, xtab)
const int kFundament[8] = { 25, 62, 186, 70, 124, 70, -16, 0 };

// Zugriff auf Karte und Spielstand wie die Hilfsroutinen des Originals
struct View {
    const save::MapFile& map;
    int rot, x0, y0, half;
    explicit View(const save::MapFile& m) : map(m) {
        const save::Bytes& o = m.game.Ds(0x5530);
        rot = m.game.U8(0x007c) & 3;
        x0 = (int16_t)(o[0] | o[1] << 8); y0 = (int16_t)(o[2] | o[3] << 8);
        half = (int16_t)m.game.U16(0x5534);
    }
    static bool Inner(int x, int y) { return x > 0 && x < 0xfa && y > 0 && y < 0xfa; }
    int Obj(int x, int y) const { return Inner(x, y) ? map.object[(size_t)x * MAPN + y] : 0xff; }      // seg1:3dc9
    int Var(int x, int y) const { return Inner(x, y) ? map.variant[(size_t)x * MAPN + y] : 0; }        // seg1:3ed1
    int Shape(int x, int y) const { return Inner(x, y) ? map.shape[(size_t)x * MAPN + y] : 0x10; }     // seg1:3e8d
    int H(int x, int y) const { return map.height[(size_t)x * MAPN + y]; }
    int MaxHeight(int x, int y) const {                                                                 // seg7:1fdb
        if (!Inner(x, y)) return 0;
        return std::max(std::max(H(x - 1, y - 1), H(x, y - 1)), std::max(H(x - 1, y), H(x, y)));
    }
    int CornerHeight(int x, int y) const {                                     // seg18:4c27 (seg7:1f93, seg11:075e)
        if (x < 0 || x > 250 || y < 0 || y > 250) return 0;
        switch (rot) {
        case 0: return H(x, y);
        case 1: return x < 1 ? 0 : H(x - 1, y);
        case 2: return (x < 1 || y < 1) ? 0 : H(x - 1, y - 1);
        default: return y < 1 ? 0 : H(x, y - 1);
        }
    }
    int ViewShape(int x, int y) const {                                                                 // seg18:4bfa
        const save::Bytes& t = map.game.Ptr(0x667e);
        const size_t k = (size_t)rot * 19 + (size_t)Shape(x, y);
        return k < t.size() ? t[k] : 0;
    }
    // seg11:245b (wie game/sprite_move.inc, Visible): liegt die Zelle im Ausschnitt?
    bool Visible(int x, int y) const {
        const int dx = x - x0, dy = y - y0, s = half;
        int a, b, c, d;
        switch (rot) {
        case 0: a = dx - dy + s - 1; b = a + 1; c = dx + dy + 1; d = c; break;
        case 2: { const int t = dx - dy + s - 1, u = dx + dy + 1; a = 0x13 - (t + 1); b = 0x13 - t; c = 0x1a - u; d = 0x1a - u; break; }
        case 1: { a = dy + dx - 1; b = a + 1; const int t = dx - dy + s - 1; d = 0x13 - t; c = d - 1; break; }
        default: { const int t = dx + dy - 1; a = 0x19 - (t + 1); b = 0x19 - t; c = dx - dy + s - 1; d = c + 1; break; }
        }
        const int h = MaxHeight(x, y);
        return a <= 0x13 && b >= 0 && h * 9 / 32 + 1 <= d && h * 9 / 32 + 0x2a >= c;
    }
    // Spalte (DS:6FFC) und Zeile (DS:6FFA) der Zelle im Ausschnitt, je Blickrichtung (seg18:30ba, seg18:3a19)
    void ColRow(int x, int y, int& col, int& row) const {
        const int dx = x - x0, dy = y - y0;
        switch (rot) {
        case 0: col = (dx - dy + 1000) / 2 - 500; row = dx + dy; break;
        case 2: col = 10 - ((dx - dy + 1000) / 2 - 500); row = 0x1a - (dx + dy); break;
        case 3: row = dx - dy; col = 0xd - ((dx + dy + 1000) / 2 - 500); break;
        default: col = (dx + dy + 1000) / 2 - 500; row = 0x13 - (dx - dy); break;
        }
    }
};

// Grafikseite DS:5FC0[n] -> Atlas. Gebaeude (HAUSNR WoistGrafik) und Sprites (ANIMDAT1 Spalte 10) teilen die Seiten.
const Atlas* Page(const GameData& gd, int n) {
    if (const Atlas* a = gd.HouseAtlas(n)) return a;
    return gd.SpritePage(n);
}

// BitBlt(SRCAND) mit der Maske, dann BitBlt(SRCINVERT) mit dem Bild auf dasselbe Rechteck. Das Original arbeitet auf
// den Farbwerten der Bitmaps; der Port rechnet ebenso auf RGB. Quellpunkte ausserhalb der Grafik und Zielpunkte
// ausserhalb des Puffers fallen weg; Breite oder Hoehe <= 0 zeichnen nichts.
void MaskBlit(Framebuffer& fb, const Atlas& a, int sx, int sy, int mx, int my, int w, int h, int dx, int dy) {
    if (w <= 0 || h <= 0) return;
    for (int v = 0; v < h; v++) {
        const int ty = dy + v, ys = sy + v, ym = my + v;
        if (ty < 0 || ty >= fb.h || ys < 0 || ys >= a.h || ym < 0 || ym >= a.h) continue;
        for (int u = 0; u < w; u++) {
            const int tx = dx + u, xs = sx + u, xm = mx + u;
            if (tx < 0 || tx >= fb.w || xs < 0 || xs >= a.w || xm < 0 || xm >= a.w) continue;
            uint32_t& d = fb.px[(size_t)ty * fb.w + tx];
            d = (d & a.pal[a.idx[(size_t)ym * a.w + xm]]) ^ a.pal[a.idx[(size_t)ys * a.w + xs]];
        }
    }
}

// seg11:0997 (wie render/maprender.cpp, ObjectRow): Gebaeude o mit Variante v in der Blickrichtung rot. Liefert das
// gedrehte Gebaeude (Byte, auf das der Zeiger zeigt) und den Blockindex vor dem letzten "mod gesamt".
int RotateObject(const GameData& gd, int rot, int& o, int v) {
    static const uint8_t k1A8E[16] = { 0, 1, 2, 3, 1, 0, 3, 2, 0, 1, 2, 3, 1, 0, 3, 2 };
    static const uint8_t k1A9E[24] = { 0, 1, 2, 3, 4, 5, 1, 2, 3, 0, 5, 4, 2, 3, 0, 1, 4, 5, 3, 0, 1, 2, 5, 4 };
    if (o == 0x0b) return v >= 0 && v < 4 ? k1A8E[rot * 4 + v] : v;
    if (o == 0x34) return v >= 0 && v < 6 ? k1A9E[rot * 6 + v] : v;
    if (o == 0 || o == 0x15 || o == 0x0c || o == 0x1f || o == 0x24) return v;
    if (o < 0 || (size_t)o >= gd.hausNr.size()) return v;
    const Row& n0 = gd.hausNr[(size_t)o];
    const int total = std::max(1, n0[6]), xb = std::max(1, n0[3]), yb = std::max(1, n0[4]), i = v % total;
    int r;
    switch (rot) {                                              // seg11:0811
    case 1: r = (xb - 1 - i % xb) * yb + i / xb; break;
    case 2: r = xb * yb - 1 - i; break;
    case 3: r = (i % xb) * yb + (yb - 1 - i / xb); break;
    default: r = i; break;
    }
    if (rot == 1 || rot == 3) o = n0[1];                        // gedrehtes Haus
    if (rot == 1 || rot == 2) o = o == 0x28 ? 0x51 : o == 0x2c ? 0x53 : o == 0x30 ? 0x55 : o;
    if (rot == 2 || rot == 3) o = o == 0x29 ? 0x52 : o == 0x2d ? 0x54 : o == 0x31 ? 0x56 : o;
    static const int kGroups[7] = { 0x58, 0x5c, 0x60, 0x64, 0x68, 0x71, 0x75 };
    for (int b : kGroups) if (o >= b && o < b + 4) { o = b + (o - b + rot) % 4; break; }
    return r & 0xff;
}

// Arten, deren Hoehe seg18:3496 aus der groessten Eckhoehe nimmt (Sprungtabelle seg18:399F)
bool HeightFromMax(int kind) {
    return (kind >= 0x1a && kind <= 0x1f) || (kind >= 0x26 && kind <= 0x29) || (kind >= 0x2e && kind <= 0x34) ||
           (kind >= 0x3b && kind <= 0x45) || (kind >= 0x47 && kind <= 0x50);
}

// Verdeckung (seg18:3a19, param_4 = 1): Nachbarzellen vor dem Sprite (k, Zelle x/y, Rechteck sx/sy/w/h im Kartenbild)
// neu zeichnen. Beschnitten wird wie im Original (je Fall eigen, teils gar nicht).
void Occluders(Framebuffer& fb, const GameData& gd, const View& vw, int kind, int x, int y, int sx, int sy, int w, int h,
               int ox, int oy) {
    int col, row;
    vw.ColRow(x, y, col, row);
    const int par = row & 1;
    // Lage der Zelle aus Tabelleneintrag e im Kartenbild (vor dem Abzug der Hoehe)
    auto place = [&](int e, int xtab, int& X, int& Y) {
        const int base = 0x37a2 + vw.rot * 0xf0 + e * 8, c = DsW(base + 4), r = DsW(base + 6);
        switch (vw.rot) {
        case 0: Y = (r + row) * 16; X = col * 64 + (c + par) * 32 + xtab + vw.half * 32; break;
        case 2: Y = (r + row) * 16; X = col * 64 + (c - par) * 32 + xtab - vw.half * 32; break;
        case 3: X = col * 64 + (c - par) * 32 + xtab; Y = vw.half * 16 + (r + row) * 16; break;
        default: X = col * 64 + (c + (1 - par)) * 32 + xtab; Y = (1 - vw.half) * 16 + (r + row) * 16; break;
        }
    };
    // Gebaeude der Nachbarzelle e: gedrehter HAUSPOS-Eintrag, false wenn keins
    auto cellObject = [&](int e, int& cx, int& cy, int& o, const Row*& pos) {
        const int base = 0x37a2 + vw.rot * 0xf0 + e * 8;
        cx = DsW(base) + x; cy = DsW(base + 2) + y;
        if (!(cx > 0 && cx < 0xfa && cy > 0 && cy < 0xfa)) return false;
        o = vw.Obj(cx, cy);
        if (o >= 0xfe) return false;
        const int d = RotateObject(gd, vw.rot, o, vw.Var(cx, cy));
        if (o < 0 || (size_t)o >= gd.hausNr.size()) return false;
        const Row& n = gd.hausNr[(size_t)o];
        const size_t pi = (size_t)n[2] + (size_t)(d % std::max(1, n[6]));
        if (pi >= gd.hausPos.size() || gd.hausPos[pi].size() < 12) return false;
        pos = &gd.hausPos[pi];
        return true;
    };
    // 1. Fundament der Zellen 0..2 (nicht fuer Art 0x3B): bei geneigtem Boden und HAUSPOS "Fundament?" = 1
    if (kind != 0x3b)
        for (int e = 0; e <= 2; e++) {
            int cx, cy, o; const Row* pos = nullptr;
            if (!cellObject(e, cx, cy, o, pos)) continue;
            if (vw.Shape(cx, cy) == 0x10 || (*pos)[9] != 1) continue;
            const int hm = vw.MaxHeight(cx, cy);
            int X, Y;
            place(e, kFundament[7], X, Y);
            int oy2 = Y - ((hm - 1) * 9 + kFundament[6]) - 0x19;
            int objW = kFundament[1], objH, srcX = kFundament[2], srcY = kFundament[3], mX = kFundament[4], mY = kFundament[5];
            if (!(oy2 < h + sy && X < sx + w && sx < X + kFundament[1])) continue;
            if (sx < X) objW = w - (X - sx);
            else if (X + kFundament[1] < sx + w) {
                objW = kFundament[1] + X - sx; mX = kFundament[4] + sx - X; srcX = kFundament[2] + sx - X; X = sx;
            } else { mX = kFundament[4] + sx - X; srcX = kFundament[2] + sx - X; objW = w; X = sx; }
            if (sy < oy2) objH = h - (oy2 - sy);
            else { objH = h; mY = kFundament[5] + sy - oy2; srcY = kFundament[3] + sy - oy2; oy2 = sy; }
            if (const Atlas* a = Page(gd, 1)) MaskBlit(fb, *a, srcX, srcY, mX, mY, objW, objH, X + ox, oy2 + oy);
        }
    // 2. Gebaeude der Zellen 1..29 (param_1 = 1 bis 0x1D), ausser HAUSPOS "Spriteinfo" = 1 und bei Fahrzeugen
    //    (Arten 0x11..0x16) "Spriteinfo" = 2
    for (int e = 1; e <= 0x1d; e++) {
        int cx, cy, o; const Row* pos = nullptr;
        if (!cellObject(e, cx, cy, o, pos)) continue;
        const Row& p = *pos;
        if (p[11] == 1) continue;
        if (kind >= 0x11 && kind <= 0x16 && p[11] == 2) continue;
        const int hm = vw.MaxHeight(cx, cy), page = gd.hausNr[(size_t)o][7];
        int objH = p[0], objW = p[1], srcX = p[2], srcY = p[3], mX = p[4], mY = p[5];
        int X, Y;
        place(e, p[7], X, Y);
        int oy2 = Y - ((hm - 1) * 9 + p[6]) - 0x19;
        if (!(oy2 < h + sy && X < sx + w && sx < X + objW)) continue;
        if (sx < X) { if (sx + w <= X + objW) objW = w - (X - sx); }
        else if (X + objW < sx + w) { objW = objW + X - sx; mX = mX + sx - X; srcX = srcX + sx - X; X = sx; }
        else { mX = mX + sx - X; srcX = srcX + sx - X; objW = w; X = sx; }
        if (sy < oy2) { if (sy + h <= oy2 + objH) objH = h - (oy2 - sy); }
        else if (oy2 + objH < sy + h) { objH = objH + oy2 - sy; mY = mY + sy - oy2; srcY = srcY + sy - oy2; oy2 = sy; }
        else { objH = h; mY = mY + sy - oy2; srcY = srcY + sy - oy2; oy2 = sy; }
        if (const Atlas* a = Page(gd, page)) MaskBlit(fb, *a, srcX, srcY, mX, mY, objW, objH, X + ox, oy2 + oy);
    }
}

// seg18:3496 fuer den Satz k: Bildgroesse aus ANIMDAT1 (Hoehe, Breite), Hoehenwert DS:6084, Lage ueber seg18:30ba;
// schreibt +0x0C/+0x0E (Lage), +0x10/+0x12 (Breite, Hoehe) und +0x14 = 0. Liefert den Sortierschluessel DS:703C.
int Place(const View& vw, save::Bytes& spr, const GameData& gd, int k) {
    const size_t p = (size_t)k * REC;
    auto W = [&](int o) { return (int)(int16_t)(spr[p + (size_t)o] | spr[p + (size_t)o + 1] << 8); };
    auto SetW = [&](int o, int v) { spr[p + (size_t)o] = (uint8_t)v; spr[p + (size_t)o + 1] = (uint8_t)(v >> 8); };
    const int kind = spr[p + 0x17], x = W(0), y = W(2);
    const int frame = W(0x0a);
    const Row* f = (frame >= 0 && (size_t)frame < gd.animFrames.size() && gd.animFrames[(size_t)frame].size() >= 2)
                       ? &gd.animFrames[(size_t)frame] : nullptr;
    const int fh = f ? (*f)[0] : 0, fw = f ? (*f)[1] : 0;
    int lift;
    if (HeightFromMax(kind)) lift = vw.MaxHeight(x, y) * 9;
    else {
        const int sh = vw.ViewShape(x, y);
        lift = (vw.CornerHeight(x, y) - 1) * 9 + DsW(0xac + sh * 2);
        if (k == 0) lift = (vw.CornerHeight(x, y) - 1) * 9;
    }
    int col, row, sx, sy;
    vw.ColRow(x, y, col, row);
    const int offX = W(4), offY = W(6);
    switch (vw.rot) {                                                           // seg18:30ba
    case 0: sx = offX + col * 64 + (row & 1) * 32 - 0x20 + vw.half * 32; sy = offY + row * 16 - 0x19 - lift; break;
    case 2: sx = offX + col * 64 - (row & 1) * 32 - 0x20 - vw.half * 32; sy = offY + row * 16 - 0x19 - lift; break;
    case 3: sx = offX + col * 64 - (row & 1) * 32 - 0x20; sy = offY + row * 16 - 0x19 - lift + vw.half * 16; break;
    default: sx = offX + col * 64 + (1 - (row & 1)) * 32 - 0x20; sy = offY + row * 16 - 0x19 - lift + (1 - vw.half) * 16; break;
    }
    spr[p + 0x14] = 0;
    SetW(0x0c, sx); SetW(0x0e, sy); SetW(0x10, fw); SetW(0x12, fh);
    int key = sy;
    if (kind == 7 || kind == 8 || kind == 9 || kind == 0x2e) key += 2000;
    if (kind == 0x0a || kind == 0x0b || kind == 0x0c || kind == 0x2f) key += 1000;
    return key;
}

}   // namespace

void CollectSprites(save::MapFile& map, const GameData& gd, int wideCols, int wideRows) {
    std::vector<std::pair<int16_t, int16_t>>& list = map.game.spriteDrawList;
    list.clear();
    save::Bytes& spr = map.game.Ptr(DS_SPRITES);
    const View vw(map);
    auto W = [&](size_t p, int o) { return (int)(int16_t)(spr[p + (size_t)o] | spr[p + (size_t)o + 1] << 8); };
    for (int k = FIRST; k <= LAST_REC; k++) {                                   // seg18:385d
        const size_t p = (size_t)k * REC;
        if (p + REC > spr.size()) break;
        const int kind = spr[p + 0x17];
        if (kind == 0 || spr[p + 0x16] != 1) continue;
        const int x = W(p, 0), y = W(p, 2);
        if (wideCols > 0) {                                                     // breite Ansicht des Ports
            int col, row;
            vw.ColRow(x, y, col, row);
            if (col < -2 || col > wideCols || row < -4 || row > wideRows + vw.MaxHeight(x, y) * 9 / 16 + 4) continue;
        } else if (!vw.Visible(x, y)) continue;
        list.push_back({ (int16_t)k, (int16_t)Place(vw, spr, gd, k) });        // seg18:3496, seg18:3083
    }
    // seg18:3727: Bubblesort, tauscht nur bei echt kleinerem Nachfolger -> stabil
    std::stable_sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
}

void PlaceSprite(save::MapFile& map, const GameData& gd, int k) {
    save::Bytes& spr = map.game.Ptr(DS_SPRITES);
    if (k < 0 || (size_t)(k + 1) * REC > spr.size()) return;
    Place(View(map), spr, gd, k);
}

void DrawToolSprites(Framebuffer& fb, const GameData& gd, const save::MapFile& map, int tool, int count, int ox, int oy) {
    const save::Bytes& spr = map.game.Ptr(DS_SPRITES);
    const auto draw = [&](int k) {                                              // seg18:3a19 Modus 4 bzw. 2, ohne Verdeckung
        const size_t p = (size_t)k * REC;
        if (p + REC > spr.size()) return;
        auto W = [&](int o) { return (int)(int16_t)(spr[p + (size_t)o] | spr[p + (size_t)o + 1] << 8); };
        const int frame = W(0x0a);
        if (frame < 0 || (size_t)frame >= gd.animFrames.size() || gd.animFrames[(size_t)frame].size() < 11) return;
        const Row& f = gd.animFrames[(size_t)frame];
        if (const Atlas* a = Page(gd, f[10])) MaskBlit(fb, *a, f[2], f[3], f[4], f[5], f[1], f[0], W(0x0c) + ox, W(0x0e) + oy);
    };
    if (tool == 6 || tool == 7) { draw(0); return; }                            // seg19:156f
    if (tool < 8 || tool > 0x15) return;
    for (int k = 1; k <= count; k++) draw(k);                                   // seg19:162e: Marken 1..DS:6FCE
    if (tool == 8 || tool == 0x15) draw(0);                                     // seg19:1706 / 179d
}

void DrawSprites(Framebuffer& fb, const GameData& gd, const save::MapFile& map, int ox, int oy,
                 const std::function<void(int, int, int32_t)>& money) {
    const save::Bytes& spr = map.game.Ptr(DS_SPRITES);
    const View vw(map);
    auto W = [&](size_t p, int o) { return (int)(int16_t)(spr[p + (size_t)o] | spr[p + (size_t)o + 1] << 8); };
    for (const auto& e : map.game.spriteDrawList) {                             // seg18:38c4
        const size_t p = (size_t)e.first * REC;
        if (p + REC > spr.size() || spr[p + 0x16] == 0) continue;
        const int kind = spr[p + 0x17], sx = W(p, 0x0c), sy = W(p, 0x0e);
        if (kind == 1) {                                                        // seg18:4a7d
            if (money) money(sx + ox, sy + oy, (int32_t)((uint32_t)(uint16_t)W(p, 0x1a) | (uint32_t)(uint16_t)W(p, 0x1c) << 16));
            continue;
        }
        const int frame = W(p, 0x0a);                                           // seg18:3a19 Modus 2
        if (frame < 0 || (size_t)frame >= gd.animFrames.size() || gd.animFrames[(size_t)frame].size() < 11) continue;
        const Row& f = gd.animFrames[(size_t)frame];
        if (const Atlas* a = Page(gd, f[10])) MaskBlit(fb, *a, f[2], f[3], f[4], f[5], f[1], f[0], sx + ox, sy + oy);
        if (spr[p + 0x15] == 0) Occluders(fb, gd, vw, kind, W(p, 0), W(p, 2), sx, sy, f[1], f[0], ox, oy);
    }
}

}
