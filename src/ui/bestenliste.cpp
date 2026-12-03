#include "bestenliste.h"
#include "../data/files.h"
#include "../data/housedata.h"
#include "../audio/audio.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>

namespace ui {

namespace {

enum { WIN_W = 0x280, WIN_H = 0x12c };                           // seg9:2bf0: 640 x 300
enum { TABLE = 0x1252, RANK = 0x1d5, GOAL = 0x43 };
struct Btn { int x, y, w, h; };
const Btn kClose = { 0x210, 0x109, 100, 0x14 }, kClear = { 0x1a5, 0x109, 100, 0x14 };   // seg25:083b
// Optionsfelder (seg25:072c, 160 x 16): Ziel 1..6 und 0 (Standardspiel); Text HIGHSCOR.TXT 4..10
struct Radio { int x, y, goal, text; };
const Radio kRadios[7] = { { 8, 0xed, 1, 4 }, { 8, 0x101, 2, 5 }, { 8, 0x115, 3, 6 }, { 0xc0, 0xed, 4, 7 },
                           { 0xc0, 0x101, 5, 8 }, { 0xc0, 0x115, 6, 9 }, { 0x188, 0xed, 0, 10 } };
// Extended version (FormCreate seg14:2cb4): 13 fields 126 x 13 in four columns (x 3, 129, 265, 421; y 230, 247, 264,
// 281): goals 1..4 | 5, 6, 8, 9 | 10..13 | Standardspiel. Text: HIGHSCOR.TXT 4..10, HIGHSCO2.TXT for 8..13 (text -1..-6).
enum { R2_W = 0x7e, R2_H = 0xd };
const Radio kRadios2[13] = {
    { 3, 0xe6, 1, 4 }, { 3, 0xf7, 2, 5 }, { 3, 0x108, 3, 6 }, { 3, 0x119, 4, 7 },
    { 0x81, 0xe6, 5, 8 }, { 0x81, 0xf7, 6, 9 }, { 0x81, 0x108, 8, -1 }, { 0x81, 0x119, 9, -2 },
    { 0x109, 0xe6, 10, -3 }, { 0x109, 0xf7, 11, -4 }, { 0x109, 0x108, 12, -5 }, { 0x109, 0x119, 13, -6 },
    { 0x1a5, 0xe6, 0, 10 } };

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
bool In(int x, int y, int bx, int by, int w, int h) { return x >= bx && y >= by && x <= bx + w && y <= by + h; }
// DS:51E0: Tonordner nach SETUP.DAT (SOUND bzw. SOUNDLO), aus der Tonschicht
std::filesystem::path TableFile() { return std::filesystem::path(data::DataDir()) / audio::GetDirs().sound / "HIGHSCOR.WAV"; }
// 1997 seg14:1c83 / 20c4: second table in UPGRADE\ (DS:5404)
std::filesystem::path TableFile2() { return std::filesystem::path(data::DataDir()) / "UPGRADE" / "HIGHSCO2.WAV"; }

// Offset of rank r of the shown goal and the table that holds it (1997: combined table DS:7708, 14 slots per rank)
std::vector<uint8_t>& Table(Bestenliste& b) { return b.goal >= 8 ? b.table2 : b.table; }
const std::vector<uint8_t>& Table(const Bestenliste& b) { return b.goal >= 8 ? b.table2 : b.table; }
size_t Offset(const Bestenliste& b, int r) { return (size_t)r * RANK + (size_t)(b.goal >= 8 ? b.goal - 7 : b.goal) * GOAL; }

std::string Pascal(const std::vector<uint8_t>& t, size_t o, size_t max) {
    if (o >= t.size()) return std::string();
    const size_t n = std::min<size_t>(std::min<size_t>(t[o], max), t.size() - o - 1);
    return std::string(t.begin() + (long)o + 1, t.begin() + (long)(o + 1 + n));
}

void WriteFile(const std::filesystem::path& p, const std::vector<uint8_t>& t) {
    FILE* f = _wfopen(p.wstring().c_str(), L"wb");
    if (!f) return;
    fwrite(t.data(), 1, t.size(), f);
    fclose(f);
}
void Write(const Bestenliste& b) {                               // seg9:2517 (1997 seg14:1f52: both tables)
    WriteFile(TableFile(), b.table);
    if (data::Extended()) WriteFile(TableFile2(), b.table2);
}
void ReadTable(const std::filesystem::path& p, std::vector<uint8_t>& t) {
    t.assign(TABLE, 0);                                          // seg9:24a8
    if (FILE* f = _wfopen(p.wstring().c_str(), L"rb")) {
        const size_t n = fread(t.data(), 1, t.size(), f);
        (void)n;
        fclose(f);
    }
}

}

BestenData LoadBestenData() {
    BestenData d;
    d.back = data::LoadBmp("HIGHSCOR.BMP");
    d.button = data::LoadBmp("HIGHBU.BMP"); d.buttonPressed = data::LoadBmp("HIGHBUPR.BMP");
    d.radio = data::LoadBmp("STRAKN.BMP"); d.radioPressed = data::LoadBmp("STRAKNPR.BMP");
    d.close = data::LoadBmp("CLOSE.BMP"); d.closePressed = data::LoadBmp("CLOSEPRE.BMP");
    d.texts = data::ReadTextLines("TEXTE\\HIGHSCOR.TXT");         // seg9:284c
    d.texts.resize(16);
    d.extended = data::Extended();
    if (d.extended) {                                            // 1997 seg14:2493 / 29ac
        d.back = data::LoadBmpFile("UPGRADE\\HIGHSCO2.BMP");
        d.radio2 = data::LoadBmpFile("UPGRADE\\STRAKN2.BMP"); d.radio2Pressed = data::LoadBmpFile("UPGRADE\\STRAKN2P.BMP");
        d.extNames = data::ReadTextLines("UPGRADE\\HIGHSCO2.TXT");
        d.extNames.resize(6);
    }
    return d;
}

void OpenBestenliste(Bestenliste& b, int goal, int screenW, int screenH) {
    b.visible = true;
    b.left = (screenW - WIN_W) / 2; b.top = (screenH - WIN_H) / 2;   // seg9:2bf0
    if (!data::Extended()) b.goal = goal >= 0 && goal <= 6 ? goal : 0;
    else if ((goal >= 0 && goal <= 6) || (goal >= 8 && goal <= 13)) b.goal = goal;   // seg14:3046 (goal 7: no field, stays)
    b.pressed = 0;
    ReadTable(TableFile(), b.table);
    if (data::Extended()) ReadTable(TableFile2(), b.table2);     // seg14:1c83
    else b.table2.clear();
}

BestenEvents UpdateBestenliste(Bestenliste& b, int mx, int my, bool pressed, bool released, int key) {
    BestenEvents ev;
    if (!b.visible) return ev;
    const int x = mx - b.left, y = my - b.top;
    ev.mouseOver = (x >= 0 && y >= 0 && x < WIN_W && y < WIN_H) || b.pressed != 0;
    if (key == 27) { b.visible = false; ev.closed = true; return ev; }
    if (pressed) {                                               // seg9:31bc
        if (In(x, y, 0, 0, 16, 16)) b.pressed = 1;
        else if (In(x, y, kClose.x, kClose.y, kClose.w, kClose.h)) b.pressed = 2;
        else if (In(x, y, kClear.x, kClear.y, kClear.w, kClear.h)) b.pressed = 3;
        if (data::Extended()) { for (const Radio& r : kRadios2) if (In(x, y, r.x, r.y, R2_W, R2_H)) b.goal = r.goal; }   // seg14:07ee..1958
        else for (const Radio& r : kRadios) if (In(x, y, r.x, r.y, 0xa0, 0x10)) b.goal = r.goal;   // seg9:1f38..23d6
    }
    if (released && b.pressed) {                                 // seg9:3347
        const int k = b.pressed;
        b.pressed = 0;
        if ((k == 1 && In(x, y, 0, 0, 16, 16)) || (k == 2 && In(x, y, kClose.x, kClose.y, kClose.w, kClose.h))) {
            b.visible = false; ev.closed = true;                 // seg9:1b5c (Rueckrufe Schliessfeld seg9:1ba5, Knopf seg9:1bc2)
        }
        if (k == 3 && In(x, y, kClear.x, kClear.y, kClear.w, kClear.h)) {   // seg9:1ca7: zehn Plaetze des Ziels leeren
            std::vector<uint8_t>& t = Table(b);
            if (t.size() == TABLE)
                for (int r = 0; r < 10; r++) {
                    const size_t o = Offset(b, r);
                    t[o] = 0; t[o + 0x15] = 0; t[o + 0x2e] = 0;
                    for (int i = 0; i < 4; i++) t[o + 0x2a + (size_t)i] = 0;
                }
            Write(b);
        }
    }
    return ev;
}

void DrawBestenliste(render::Framebuffer& fb, const Bestenliste& b, const BestenData& d, const Font& font) {
    if (!b.visible) return;
    const int ox = b.left, oy = b.top;
    Blit(fb, d.back, 0, 0, WIN_W, WIN_H, ox, oy);
    if (b.pressed == 1) Blit(fb, d.closePressed, 0, 0, 16, 16, ox, oy);
    auto text = [&](int x, int y, int w, const std::string& s, FontColor c) { DrawTextBox(fb, font, ox + x, oy + y, w, 1, s, c); };
    text(0x10, 0, 0x270, d.texts[0], FONT_YELLOW);               // seg9:2579
    text(0, d.extended ? 0xd6 : 0xdc, 0x280, d.texts[3], FONT_BLACK);   // 1997 seg14:2352: y 0xD6
    for (int k = 0; k < 5; k++) text(0x80 * k, 0x20, 0x80, d.texts[(size_t)11 + k], FONT_MESSAGE);
    const std::vector<uint8_t>& t = Table(b);
    for (int r = 0; r < 10 && t.size() == TABLE; r++) {          // seg9:1d49 (1997 seg14:05ff, same)
        const size_t o = Offset(b, r);
        const int y = 0x30 + 0x10 * r;
        text(0, y, 0x80, r == 9 ? "..." : std::to_string(r + 1), FONT_BLACK);
        text(0x80, y, 0x80, Pascal(t, o, 20), FONT_BLACK);
        text(0x100, y, 0x80, Pascal(t, o + 0x15, 20), FONT_BLACK);
        const int32_t pts = (int32_t)(t[o + 0x2a] | t[o + 0x2b] << 8 | t[o + 0x2c] << 16 | (uint32_t)t[o + 0x2d] << 24);
        text(0x180, y, 0x80, std::to_string(pts), FONT_BLACK);
        text(0x200, y, 0x80, Pascal(t, o + 0x2e, 19), FONT_BLACK);
    }
    if (d.extended) {
        for (const Radio& r : kRadios2) {                        // seg3:2523: text at x + h + 5, y + (h - 12) / 2, width w - h - 3
            Blit(fb, b.goal == r.goal ? d.radio2Pressed : d.radio2, 0, 0, R2_H, R2_H, ox + r.x, oy + r.y);
            const std::string& name = r.text >= 0 ? d.texts[(size_t)r.text] : d.extNames[(size_t)(-r.text - 1)];
            DrawTextBox(fb, font, ox + r.x + R2_H + 5, oy + r.y + (R2_H - 12) / 2, R2_W - R2_H - 3, 0, name, FONT_BLACK);
        }
    } else
        for (const Radio& r : kRadios) {
            Blit(fb, b.goal == r.goal ? d.radioPressed : d.radio, 0, 0, 16, 16, ox + r.x, oy + r.y);
            DrawTextBox(fb, font, ox + r.x + 32, oy + r.y + 2, 0xa0 - 32, 0, d.texts[(size_t)r.text], FONT_BLACK);
        }
    for (int k = 2; k <= 3; k++) {
        const Btn& bt = k == 2 ? kClose : kClear;
        const bool p = b.pressed == k;
        Blit(fb, p ? d.buttonPressed : d.button, 0, 0, bt.w, bt.h, ox + bt.x, oy + bt.y);
        DrawTextBox(fb, font, ox + bt.x + (p ? 1 : 0), oy + bt.y + (bt.h - 14) / 2 + (p ? 1 : 0), bt.w, 1,
                    d.texts[(size_t)(k == 2 ? 1 : 2)], FONT_BLACK);
    }
}

}
