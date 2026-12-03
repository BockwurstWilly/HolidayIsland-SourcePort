#include "font.h"
#include "../data/files.h"
#include <cstdlib>
#include <vector>

namespace ui {

static void LoadMap256(const char* name, int* out) {
    // 256 Zahlen der Reihe nach, Zeilenumbrueche ohne Bedeutung
    std::vector<uint8_t> d = data::ReadFile(std::string("DATA\\") + name);
    std::string text((const char*)d.data(), d.size());
    const char* s = text.c_str(); int n = 0;
    while (n < 256) {
        while (*s == ' ' || *s == '\r' || *s == '\n' || *s == '\t') s++;
        char* end; long v = strtol(s, &end, 10);
        if (end == s) break;
        out[n++] = (int)v; s = end;
    }
    if (n != 256) throw data::Error(std::string(name) + ": erwartet 256 Zahlen");
}

Font LoadFont() {
    Font f;
    f.bmp = data::LoadBmp("FONT.BMP");
    LoadMap256("FONTDAT1.DAT", f.cell);                  // seg7:2972 (aus seg7:2b19): Tabellen DS:65DA / DS:65DE
    LoadMap256("FONTDAT2.DAT", f.width);
    return f;
}

int TextWidth(const Font& f, const std::string& text) {
    int w = 0;
    for (unsigned char c : text) w += f.width[c];
    return w;
}

std::string FitText(const Font& f, std::string text, int w) {
    while (!text.empty() && TextWidth(f, text) > w) text.pop_back();
    return text;
}

static void DrawChar(render::Framebuffer& fb, const Font& f, int x, int y, unsigned char c, FontColor color) {
    int sx = f.cell[c] * Font::CELL_W, sy = (int)color * Font::CELL_H;
    if (sx + Font::CELL_W > f.bmp.w || sy + Font::CELL_H > f.bmp.h) return;
    for (int yy = 0; yy < Font::CELL_H; yy++) {
        int dy = y + yy; if (dy < 0 || dy >= fb.h) continue;
        for (int xx = 0; xx < Font::CELL_W; xx++) {
            int dx = x + xx; if (dx < 0 || dx >= fb.w) continue;
            if (f.bmp.idx[(size_t)yy * f.bmp.w + sx + xx] != 0) continue;          // Maske
            fb.px[(size_t)dy * fb.w + dx] = f.bmp.pal[f.bmp.idx[(size_t)(sy + yy) * f.bmp.w + sx + xx]];
        }
    }
}

void DrawTextBox(render::Framebuffer& fb, const Font& f, int x, int y, int width, int align, const std::string& text, FontColor color) {
    const int L = (int)text.size();
    if (L == 0) return;
    enum { MAXLINES = 64 };                      // das Original hat Platz fuer 10 Zeilen und prueft nicht
    auto ch = [&](int i) { return (unsigned char)text[(size_t)i - 1]; };   // 1-basiert wie der Pascal-String
    auto w = [&](int i) { return f.width[ch(i)]; };
    auto place = [&](int lineW) { return align == 1 ? (width - lineW) / 2 : align == 2 ? width - lineW : 0; };
    int ends[MAXLINES + 1] = {}, offs[MAXLINES + 1] = {};
    ends[1] = 1;
    int lines = 0;
    if (L > 1) {
        int i = 1, lastSpace = 1, line = 0, cur = 0, curAtSpace = 0;
        bool noSpace = true;
        while (L > i && line < MAXLINES - 1) {
            int start = i;
            while (w(i) + cur <= width && L > i) {
                if (ch(i) == ' ') { lastSpace = i; curAtSpace = cur; noSpace = false; }
                cur += w(i); i++;
            }
            bool lastLine = L <= i && line == 0;
            if (L > lastSpace && ch(i) != ' ' && L > i && w(i) + cur > width) {   // Wort ragt ueber den Rand
                i = lastSpace; cur = curAtSpace;
                if (noSpace) i = L;
                ends[++line] = i;
                offs[line] = place(cur);
            } else {
                if (noSpace) i = L;
                ends[++line] = i;
                if (noSpace || lastLine) offs[line] = place(cur + w(i));          // letztes Zeichen mitzaehlen
                else offs[line] = align == 1 ? (width - cur) / 2 : place(cur + w(i));
            }
            cur = 0;
            if (i <= start && i < L) break;      // Schutz: im Original eine Endlosschleife (zu langes Wort nach Umbruch)
        }
        lines = line;
    } else {
        offs[1] = place(w(1));
    }
    // Ausgabe: Zeile k umfasst die Zeichen ends[k-1]+1 .. ends[k]
    int line = 1, px = x + offs[1];
    for (int k = 0; k <= lines && line <= MAXLINES; k++) {
        for (int j = ends[line - 1] + 1; j <= ends[line]; j++) { DrawChar(fb, f, px, y, ch(j), color); px += w(j); }
        line++; y += Font::CELL_H;
        if (line <= MAXLINES) px = x + offs[line];
    }
}

void DrawText(render::Framebuffer& fb, const Font& f, int x, int y, const std::string& text, FontColor color) {
    for (unsigned char c : text) {
        int sx = f.cell[c] * Font::CELL_W, sy = (int)color * Font::CELL_H;
        if (sx + Font::CELL_W <= f.bmp.w && sy + Font::CELL_H <= f.bmp.h) {
            for (int yy = 0; yy < Font::CELL_H; yy++) {
                int dy = y + yy; if (dy < 0 || dy >= fb.h) continue;
                for (int xx = 0; xx < Font::CELL_W; xx++) {
                    int dx = x + xx; if (dx < 0 || dx >= fb.w) continue;
                    if (f.bmp.idx[(size_t)yy * f.bmp.w + sx + xx] != 0) continue;          // Maske
                    fb.px[(size_t)dy * fb.w + dx] = f.bmp.pal[f.bmp.idx[(size_t)(sy + yy) * f.bmp.w + sx + xx]];
                }
            }
        }
        x += f.width[c];
    }
}

}
